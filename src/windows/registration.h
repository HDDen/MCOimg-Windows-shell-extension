#pragma once
#include <cstdint>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace mcoimg {
struct RegistryAddress {
    std::wstring key, name;
    bool operator==(const RegistryAddress& other) const { return key == other.key && name == other.name; }
    bool operator<(const RegistryAddress& other) const { return key < other.key || (key == other.key && name < other.name); }
};
struct RegistryValue {
    std::uint32_t type;
    std::vector<std::uint8_t> bytes;
    bool operator==(const RegistryValue& other) const { return type == other.type && bytes == other.bytes; }
    bool operator!=(const RegistryValue& other) const { return !(*this == other); }
};
using OptionalRegistryValue = std::optional<RegistryValue>;
class RegistrationError : public std::runtime_error {
public:
    explicit RegistrationError(std::uint32_t value) : std::runtime_error("Shell registration failed"), code(value) {}
    std::uint32_t code;
};
class RegistrationRegistry {
public:
    virtual ~RegistrationRegistry() = default;
    virtual OptionalRegistryValue Read(const RegistryAddress& address) = 0;
    // Deletes only this value when absent. Never recursively deletes a key.
    virtual void Put(const RegistryAddress& address, const OptionalRegistryValue& value) = 0;
};
enum class RegistrationMode { all, image_only };
struct RegistrationEntry { RegistryAddress address; RegistryValue desired; };
struct RegistrationStatus { std::wstring module; std::size_t managed = 0; bool pending = false; };
const RegistryAddress& RegistrationJournal();
std::vector<RegistrationEntry> RegistrationPlan(const std::wstring& module, RegistrationMode mode);
RegistrationStatus InspectRegistration(RegistrationRegistry& registry);
void RecoverRegistration(RegistrationRegistry& registry);
void RegisterShell(RegistrationRegistry& registry, const std::wstring& module, RegistrationMode mode);
void UnregisterShell(RegistrationRegistry& registry, const std::wstring& module);
}
