# Repository instructions

- This is the standalone native MCOimg Windows Shell extension. README.md is the
  source/documentation entry point. Read only guides relevant to the task.
- Preserve unrelated edits. Never commit or publish without explicit owner request.
- The owner runs builds, tests, generators, formatting and dependency changes.
  Prepare code and focused commands; do not execute those development commands.
  Read-only inspection and git diff --check are allowed.
- Before changing wire codecs or rasterization, preserve immutable golden data;
  the owner validates unchanged baseline behavior before implementation changes.
  Never regenerate expected pixels from a modified implementation as proof.
- Do not install/uninstall, change system registration or stop shell processes
  while developing unless the owner explicitly requests actual execution.
- Keep user guidance current. docs/archive is historical material, not active rules.
- Use synthetic fixtures; do not persist user files, secrets or personal identifiers.
