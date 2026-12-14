import tempfile
import unittest
from pathlib import Path

import generate_palette_tables as generator


class PaletteCaptureTest(unittest.TestCase):
    def test_literal_colors_and_comments(self):
        source = '''static const List<Color> sample = [
          Color(0xff123456), // ordinary literal
          /* comment */ Color.fromARGB(255, 1, 2, 3),
        ];'''
        self.assertEqual(generator.colors(source, 'sample'), [0xff123456, 0xff010203])

    def test_expressions_and_duplicate_tables_are_rejected(self):
        with self.assertRaises(ValueError):
            generator.colors('static const List<Color> sample = [Color(0xff000000 | 1)];', 'sample')
        with self.assertRaises(ValueError):
            generator.indices('static const List<int> sample = [0, 1 + 2];', 'sample')
        with self.assertRaises(ValueError):
            generator.indices('static const List<int> sample = [0];' * 2, 'sample')

    def test_independent_mono_wire_fields(self):
        wire, width, height = generator.raw_wire(0, 2)
        self.assertEqual((width, height), (2, 1))
        self.assertEqual(wire, bytes.fromhex('13 00 00 05 00 22'))

    def test_existing_corpus_is_immutable_and_idempotent(self):
        with tempfile.TemporaryDirectory() as task_directory:
            destination = Path(task_directory) / 'palettes'
            files = {'manifest.json': b'{}', 'one.rgba': b'\x00\x00\x00\xff'}
            generator.publish_corpus(destination, files)
            generator.publish_corpus(destination, files)
            before = {path.name: path.read_bytes() for path in destination.iterdir()}
            with self.assertRaises(ValueError):
                generator.publish_corpus(destination, {**files, 'one.rgba': b'changed'})
            self.assertEqual({path.name: path.read_bytes() for path in destination.iterdir()}, before)


if __name__ == '__main__':
    unittest.main()
