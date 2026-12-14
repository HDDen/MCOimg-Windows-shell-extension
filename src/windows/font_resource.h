#pragma once
#include "windows/memory_font.h"

namespace mcoimg {
// The caller passes the containing DLL/EXE module, never a path or a font name.
// Font bytes are copied into owned memory; no global font registration occurs.
std::vector<std::uint8_t> ReadEmbeddedFont(HMODULE module);
}
