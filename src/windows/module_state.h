#pragma once
#include <windows.h>

namespace mcoimg {
void SetShellModule(HMODULE module) noexcept;
HMODULE ShellModule() noexcept;
class ComObjectLifetime {
public:
    ComObjectLifetime() noexcept;
    ~ComObjectLifetime();
    ComObjectLifetime(const ComObjectLifetime&) = delete;
    ComObjectLifetime& operator=(const ComObjectLifetime&) = delete;
};
HRESULT LockShellServer(BOOL lock) noexcept;
HRESULT CanUnloadShell() noexcept;
}
