#include "windows/module_state.h"
#include <atomic>
#include <limits>

namespace mcoimg {
namespace {
HMODULE module = nullptr;
std::atomic<ULONG> objects{0}, locks{0};
}
void SetShellModule(HMODULE value) noexcept { module = value; }
HMODULE ShellModule() noexcept { return module; }
ComObjectLifetime::ComObjectLifetime() noexcept { ++objects; }
ComObjectLifetime::~ComObjectLifetime() { --objects; }
HRESULT LockShellServer(BOOL lock) noexcept {
    auto current = locks.load();
    for (;;) {
        if ((lock && current == (std::numeric_limits<ULONG>::max)()) || (!lock && current == 0)) return E_UNEXPECTED;
        if (locks.compare_exchange_weak(current, lock ? current + 1 : current - 1)) return S_OK;
    }
}
HRESULT CanUnloadShell() noexcept { return objects.load() == 0 && locks.load() == 0 ? S_OK : S_FALSE; }
}
