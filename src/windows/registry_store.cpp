#include "windows/registry_store.h"
#include "windows/module_state.h"
#include "windows/com_boundary.h"
#include <shlobj.h>
#include <algorithm>

namespace mcoimg {
namespace {
struct Key { HKEY value = nullptr; ~Key() { if (value) RegCloseKey(value); } };
void Check(LSTATUS status) { if (status != ERROR_SUCCESS) throw RegistrationError(static_cast<std::uint32_t>(status)); }
struct RegistrationLock {
    HANDLE value = nullptr;
    RegistrationLock() {
        value = CreateMutexW(nullptr, FALSE, L"Global\\MCOimgShell.Registration.1");
        if (!value) throw RegistrationError(GetLastError());
        const auto status = WaitForSingleObject(value, 10000);
        if (status != WAIT_OBJECT_0 && status != WAIT_ABANDONED) {
            CloseHandle(value); value = nullptr; throw RegistrationError(ERROR_BUSY);
        }
    }
    ~RegistrationLock() { if (value) { ReleaseMutex(value); CloseHandle(value); } }
};
std::wstring ModuleFile() {
    for (DWORD size = 260; size <= 32768; size = std::min(size * 2, DWORD{32768})) {
        std::wstring path(size, L'\0'); const auto length = GetModuleFileNameW(ShellModule(), path.data(), size);
        if (!length) throw RegistrationError(GetLastError());
        if (length < size) { path.resize(length); return path; }
        if (size == 32768) break;
    }
    throw RegistrationError(ERROR_FILENAME_EXCED_RANGE);
}
}
std::wstring WindowsRegistrationRegistry::Path(const RegistryAddress& address) const {
    if (address.key.empty() || address.key.find(L'\0') != std::wstring::npos || address.name.find(L'\0') != std::wstring::npos)
        throw RegistrationError(ERROR_INVALID_PARAMETER);
    return prefix_.empty() ? address.key : prefix_ + L"\\" + address.key;
}
OptionalRegistryValue WindowsRegistrationRegistry::Read(const RegistryAddress& address) {
    Key key; const auto opened = RegOpenKeyExW(root_, Path(address).c_str(), 0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key.value);
    if (opened == ERROR_FILE_NOT_FOUND || opened == ERROR_PATH_NOT_FOUND) return {};
    Check(opened);
    const DWORD limit = address == RegistrationJournal() ? 4 * 1024 * 1024 : 1024 * 1024;
    for (unsigned attempt = 0; attempt < 4; ++attempt) {
        DWORD type = 0, size = 0;
        auto status = RegQueryValueExW(key.value, address.name.c_str(), nullptr, &type, nullptr, &size);
        if (status == ERROR_FILE_NOT_FOUND) return {};
        Check(status); if (size > limit) throw RegistrationError(ERROR_FILE_TOO_LARGE);
        RegistryValue value{type, std::vector<std::uint8_t>(size)};
        status = RegQueryValueExW(key.value, address.name.c_str(), nullptr, &type, value.bytes.data(), &size);
        if (status == ERROR_MORE_DATA) continue;
        if (status == ERROR_FILE_NOT_FOUND) return {};
        Check(status); if (size > value.bytes.size()) throw RegistrationError(ERROR_RETRY);
        value.type = type; value.bytes.resize(size); return value;
    }
    throw RegistrationError(ERROR_RETRY);
}
void WindowsRegistrationRegistry::Put(const RegistryAddress& address, const OptionalRegistryValue& value) {
    Key key;
    const auto path = Path(address);
    if (!value) {
        const auto opened = RegOpenKeyExW(root_, path.c_str(), 0, KEY_SET_VALUE | KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key.value);
        if (opened == ERROR_FILE_NOT_FOUND || opened == ERROR_PATH_NOT_FOUND) return;
        Check(opened);
        const auto status = RegDeleteValueW(key.value, address.name.c_str());
        if (status != ERROR_FILE_NOT_FOUND) Check(status);
    } else {
        const DWORD limit = address == RegistrationJournal() ? 4 * 1024 * 1024 : 1024 * 1024;
        if (value->bytes.size() > limit) throw RegistrationError(ERROR_FILE_TOO_LARGE);
        Check(RegCreateKeyExW(root_, path.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE,
              KEY_SET_VALUE | KEY_QUERY_VALUE | KEY_WOW64_64KEY, nullptr, &key.value, nullptr));
        Check(RegSetValueExW(key.value, address.name.c_str(), 0, value->type, value->bytes.data(), static_cast<DWORD>(value->bytes.size())));
    }
    if (address == RegistrationJournal()) Check(RegFlushKey(key.value));
}
HRESULT RegisterShellModule(bool install, bool image_only) noexcept {
    return ComBoundary([&]() -> HRESULT {
        try {
            RegistrationLock lock;
            WindowsRegistrationRegistry registry(HKEY_LOCAL_MACHINE);
            const auto path = ModuleFile();
            if (install) RegisterShell(registry, path, image_only ? RegistrationMode::image_only : RegistrationMode::all);
            else UnregisterShell(registry, path);
            SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
            return S_OK;
        } catch (const RegistrationError& error) { return HRESULT_FROM_WIN32(error.code); }
    });
}
HRESULT RecoverShellRegistration() noexcept {
    return ComBoundary([&]() -> HRESULT {
        try {
            RegistrationLock lock;
            WindowsRegistrationRegistry registry(HKEY_LOCAL_MACHINE);
            if (InspectRegistration(registry).pending) {
                RecoverRegistration(registry);
                SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
            }
            return S_OK;
        } catch (const RegistrationError& error) { return HRESULT_FROM_WIN32(error.code); }
    });
}
HRESULT CopyRegistrationInfo(RegistrationRegistry& registry, LPWSTR path, DWORD capacity,
                             DWORD* required, BOOL* pending, DWORD* managed) noexcept {
    if (path && capacity) path[0] = L'\0';
    if (required) *required = 0;
    if (pending) *pending = FALSE;
    if (managed) *managed = 0;
    if (!required || !pending || !managed || (!path && capacity)) return E_POINTER;
    return ComBoundary([&]() -> HRESULT {
        try {
            const auto status = InspectRegistration(registry);
            *required = static_cast<DWORD>(status.module.size() + 1);
            *pending = status.pending ? TRUE : FALSE;
            *managed = static_cast<DWORD>(status.managed);
            if (!path || capacity < *required) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
            std::copy(status.module.begin(), status.module.end(), path); path[status.module.size()] = L'\0';
            return S_OK;
        } catch (const RegistrationError& error) { return HRESULT_FROM_WIN32(error.code); }
    });
}
HRESULT ShellRegistrationInfo(LPWSTR path, DWORD capacity, DWORD* required, BOOL* pending, DWORD* managed) noexcept {
    WindowsRegistrationRegistry registry(HKEY_LOCAL_MACHINE);
    return CopyRegistrationInfo(registry, path, capacity, required, pending, managed);
}
}
