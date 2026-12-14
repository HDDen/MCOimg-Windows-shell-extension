#include "windows/module_state.h"
#include <unknwn.h>
#include "windows/registry_store.h"
#include <cwchar>

namespace mcoimg {
HRESULT ShellClassFactory(REFCLSID clsid, REFIID iid, void** output) noexcept;
}
extern "C" BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) mcoimg::SetShellModule(module);
    // Keep thread notifications required by the static CRT. No COM/font/GDI
    // initialization, registry access or other work is performed under loader lock.
    return TRUE;
}
extern "C" HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID iid, void** output) {
    return mcoimg::ShellClassFactory(clsid, iid, output);
}
extern "C" HRESULT WINAPI DllCanUnloadNow() { return mcoimg::CanUnloadShell(); }
extern "C" HRESULT WINAPI DllRegisterServer() { return mcoimg::RegisterShellModule(true, false); }
extern "C" HRESULT WINAPI DllUnregisterServer() { return mcoimg::RegisterShellModule(false, false); }
extern "C" HRESULT WINAPI DllInstall(BOOL install, LPCWSTR command) {
    if (command && std::wcscmp(command, L"recover") == 0)
        return install ? mcoimg::RecoverShellRegistration() : E_INVALIDARG;
    const bool image_only = command && std::wcscmp(command, L"mcoimg-only") == 0;
    if (command && *command && !image_only && std::wcscmp(command, L"all") != 0) return E_INVALIDARG;
    return mcoimg::RegisterShellModule(install != FALSE, image_only);
}
extern "C" HRESULT WINAPI MCOimgRegistrationInfo(LPWSTR path, DWORD capacity, DWORD* required, BOOL* pending, DWORD* managed) {
    return mcoimg::ShellRegistrationInfo(path, capacity, required, pending, managed);
}
