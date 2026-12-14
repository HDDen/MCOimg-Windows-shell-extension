#pragma once
#include "windows/registration.h"
#include <windows.h>
#include <utility>

namespace mcoimg {
class WindowsRegistrationRegistry final : public RegistrationRegistry {
public:
    // Production uses HKLM and no prefix. Tests supply a private HKCU subtree.
    WindowsRegistrationRegistry(HKEY root, std::wstring prefix = {}) : root_(root), prefix_(std::move(prefix)) {}
    OptionalRegistryValue Read(const RegistryAddress& address) override;
    void Put(const RegistryAddress& address, const OptionalRegistryValue& value) override;
private:
    HKEY root_;
    std::wstring prefix_;
    std::wstring Path(const RegistryAddress& address) const;
};
HRESULT RegisterShellModule(bool install, bool image_only) noexcept;
HRESULT RecoverShellRegistration() noexcept;
HRESULT CopyRegistrationInfo(RegistrationRegistry& registry, LPWSTR path, DWORD capacity,
                             DWORD* required, BOOL* pending, DWORD* managed) noexcept;
HRESULT ShellRegistrationInfo(LPWSTR path, DWORD capacity, DWORD* required, BOOL* pending, DWORD* managed) noexcept;
}
