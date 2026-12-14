#include "windows/registration.h"
#include "windows/registry_store.h"
#include <objbase.h>
#include <algorithm>
#include <functional>
#include <iostream>
#include <map>
#include <set>

namespace {
using namespace mcoimg;
void Check(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
using Values = std::map<RegistryAddress, RegistryValue>;
const std::wstring kOld = L"C:\\Synthetic\\version-one\\MCOimgShell.dll";
const std::wstring kNew = L"C:\\Synthetic\\version-two\\MCOimgShell.dll";
const RegistryValue kForeign{REG_BINARY, {9, 0, 7, 255, 0}};
class Memory final : public RegistrationRegistry {
public:
    Values values;
    std::size_t writes = 0, fail = 0, reads = 0, fail_read = 0;
    bool persistent = false, fail_after = false;
    std::function<void(const RegistryAddress&)> after;
    OptionalRegistryValue Read(const RegistryAddress& address) override {
        if (++reads == fail_read) throw RegistrationError(ERROR_READ_FAULT);
        const auto found = values.find(address); return found == values.end() ? OptionalRegistryValue{} : found->second;
    }
    void Put(const RegistryAddress& address, const OptionalRegistryValue& value) override {
        ++writes;
        const bool damaged = fail && (writes == fail || (persistent && writes > fail));
        if (damaged && !fail_after) throw RegistrationError(ERROR_WRITE_FAULT);
        if (value) values[address] = *value; else values.erase(address);
        if (after) after(address);
        if (damaged) throw RegistrationError(ERROR_WRITE_FAULT);
    }
};
Values Baseline() {
    Values values; unsigned index = 0;
    for (const auto& entry : RegistrationPlan(kOld, RegistrationMode::all)) {
        // Existing value types/data are arbitrary; even an empty REG_NONE must survive.
        values[entry.address] = index % 3 == 0 ? RegistryValue{REG_NONE, {}} : RegistryValue{REG_BINARY, {static_cast<std::uint8_t>(index), 0, 255}};
        ++index;
    }
    values[{L"Software\\Classes\\.bin", L""}] = {REG_SZ, {'O', 0, 'l', 0, 'd', 0, 0, 0}};
    values[{L"Software\\Classes\\.bin\\DefaultIcon", L""}] = kForeign;
    values[{L"Software\\Classes\\.bin\\shell\\open\\command", L""}] = kForeign;
    return values;
}
template<class Action> void Error(Action action, DWORD expected) {
    bool caught = false;
    try { action(); } catch (const RegistrationError& error) { Check(error.code == expected, "Unexpected registration error"); caught = true; }
    Check(caught, "Expected registration failure did not occur");
}
void Roundtrip() {
    Memory registry; registry.values = Baseline(); const auto original = registry.values;
    const auto plan = RegistrationPlan(kOld, RegistrationMode::all);
    Check(plan.size() == 24 && RegistrationPlan(kOld, RegistrationMode::image_only).size() == 12, "Incomplete registration plan");
    std::set<RegistryAddress> addresses;
    for (const auto& entry : plan) Check(addresses.insert(entry.address).second, "Duplicate registration target");
    RegisterShell(registry, kOld, RegistrationMode::all);
    Check(!InspectRegistration(registry).pending && InspectRegistration(registry).managed == 24, "Uncommitted registration");
    const auto journal = registry.Read(RegistrationJournal());
    RegisterShell(registry, kOld, RegistrationMode::all);
    Check(registry.Read(RegistrationJournal()) == journal, "Repeat registration replaced the original backups");
    RegisterShell(registry, kNew, RegistrationMode::all);
    const auto updated = registry.values;
    Error([&] { UnregisterShell(registry, kOld); }, ERROR_REVISION_MISMATCH);
    Check(registry.values == updated, "Old DLL unregistered a newer installation");
    UnregisterShell(registry, kNew); Check(registry.values == original, "Uninstall did not exactly restore all original value types/data");
    UnregisterShell(registry, kNew); Check(registry.values == original, "Repeated uninstall changed values");
}
void ModesAndForeign() {
    Memory registry; registry.values = Baseline(); auto expected = registry.values;
    const auto all = RegistrationPlan(kOld, RegistrationMode::all), image = RegistrationPlan(kOld, RegistrationMode::image_only);
    const auto target = all.back().address;
    RegisterShell(registry, kOld, RegistrationMode::all); registry.values[target] = kForeign;
    expected[target] = kForeign;
    RegisterShell(registry, kNew, RegistrationMode::all);
    Check(registry.Read(target) == OptionalRegistryValue{kForeign}, "Update overwrote a third-party replacement");
    RegisterShell(registry, kNew, RegistrationMode::image_only);
    Check(InspectRegistration(registry).managed == 12 && registry.Read(target) == OptionalRegistryValue{kForeign}, "Disabling BIN touched foreign values");
    for (const auto& entry : all) if (std::none_of(image.begin(), image.end(), [&](const auto& kept) { return entry.address == kept.address; }))
        Check(registry.Read(entry.address) == OptionalRegistryValue{expected.at(entry.address)}, "BIN-only restore was incomplete");
    RegisterShell(registry, kNew, RegistrationMode::all); // Explicit opt-in captures the currently selected BIN handlers.
    UnregisterShell(registry, kNew); Check(registry.values == expected, "BIN re-enable lost its current handler backup");
}
void Failures() {
    Memory count; count.values = Baseline(); RegisterShell(count, kOld, RegistrationMode::all);
    for (std::size_t point = 1; point <= count.writes; ++point) {
        Memory registry; registry.values = Baseline(); const auto original = registry.values; registry.fail = point;
        Error([&] { RegisterShell(registry, kOld, RegistrationMode::all); }, ERROR_WRITE_FAULT);
        Check(registry.values == original, "Partial install did not roll back at every write boundary");
        Memory written; written.values = original; written.fail = point; written.fail_after = true;
        Error([&] { RegisterShell(written, kOld, RegistrationMode::all); }, ERROR_WRITE_FAULT);
        Check(written.values == original, "Failure after persistence/flush did not roll back");
    }
    for (std::size_t point = 1; point <= count.reads; ++point) {
        Memory registry; registry.values = Baseline(); const auto original = registry.values; registry.fail_read = point;
        Error([&] { RegisterShell(registry, kOld, RegistrationMode::all); }, ERROR_READ_FAULT);
        Check(registry.values == original, "Read failure left partial registration");
    }
    Memory registry; registry.values = Baseline(); const auto original = registry.values;
    registry.fail = 6; registry.persistent = true;
    Error([&] { RegisterShell(registry, kOld, RegistrationMode::all); }, ERROR_RECOVERY_FAILURE);
    Check(InspectRegistration(registry).pending, "Persistent write failure lost the recovery journal");
    registry.fail = 0; RecoverRegistration(registry); Check(registry.values == original, "Pending transaction recovery did not restore values");
    RegisterShell(registry, kOld, RegistrationMode::all); const auto installed = registry.values;
    registry.writes = 0; registry.fail = 3; registry.persistent = true;
    Error([&] { RegisterShell(registry, kNew, RegistrationMode::all); }, ERROR_RECOVERY_FAILURE);
    registry.fail = 0; RecoverRegistration(registry); Check(registry.values == installed, "Interrupted upgrade lost the prior journal/path");
    UnregisterShell(registry, kOld); Check(registry.values == original, "Recovered upgrade lost initial backups");
    Memory uninstall; uninstall.values = installed; uninstall.writes = 0;
    Memory uninstall_count; uninstall_count.values = installed; UnregisterShell(uninstall_count, kOld);
    for (std::size_t point = 1; point <= uninstall_count.writes; ++point) {
        uninstall.values = installed; uninstall.writes = 0; uninstall.fail = point;
        Error([&] { UnregisterShell(uninstall, kOld); }, ERROR_WRITE_FAULT);
        Check(uninstall.values == installed, "Partial uninstall did not restore the installed state");
    }
}
void ConcurrentAndCorrupt() {
    Memory registry; registry.values = Baseline(); auto expected = registry.values;
    const auto target = RegistrationPlan(kOld, RegistrationMode::all).front().address; bool changed = false;
    registry.after = [&](const RegistryAddress& address) {
        if (address == target && !changed) { changed = true; registry.values[target] = kForeign; }
    };
    Error([&] { RegisterShell(registry, kOld, RegistrationMode::all); }, ERROR_RETRY);
    expected[target] = kForeign; Check(registry.values == expected, "Rollback overwrote a concurrent foreign change");
    Memory corrupt; corrupt.values = Baseline(); corrupt.values[RegistrationJournal()] = {REG_BINARY, {1, 2, 3}};
    const auto original = corrupt.values;
    Error([&] { RegisterShell(corrupt, kOld, RegistrationMode::all); }, ERROR_INVALID_DATA);
    Check(corrupt.values == original && corrupt.writes == 0, "Corrupt journal caused registry writes");
    Memory orphan; const auto plan = RegistrationPlan(kOld, RegistrationMode::all); orphan.values[plan.back().address] = plan.back().desired;
    const auto orphaned = orphan.values;
    Error([&] { RegisterShell(orphan, kOld, RegistrationMode::all); }, ERROR_ALREADY_EXISTS);
    Check(orphan.values == orphaned && orphan.writes == 0, "Untracked own registration invented an original backup");
}
struct Sandbox {
    std::wstring prefix;
    Sandbox() {
        GUID id{}; Check(CoCreateGuid(&id) == S_OK, "Cannot create test registry identity");
        wchar_t text[40]{}; Check(StringFromGUID2(id, text, 40) > 0, "Cannot format test registry identity");
        prefix = std::wstring(L"Software\\MCOimgShell.RegistrationTests\\") + text;
    }
    ~Sandbox() {
        const std::wstring base = L"Software\\MCOimgShell.RegistrationTests\\";
        if (prefix.size() == base.size() + 38 && prefix.compare(0, base.size(), base) == 0 && prefix[base.size()] == L'{' && prefix.back() == L'}')
            RegDeleteTreeW(HKEY_CURRENT_USER, prefix.c_str()); // Only this fresh, private test subtree.
    }
};
void Native() {
    Sandbox sandbox;
    WindowsRegistrationRegistry registry(HKEY_CURRENT_USER, sandbox.prefix);
    DWORD required = 99, managed = 99; BOOL pending = TRUE; wchar_t path[256]{};
    Check(CopyRegistrationInfo(registry, path, 256, &required, &pending, &managed) == S_OK && required == 1 &&
          !pending && managed == 0 && !path[0], "Empty status query differs");
    const auto original = Baseline();
    for (const auto& entry : original) registry.Put(entry.first, entry.second);
    RegisterShell(registry, kOld, RegistrationMode::all); RegisterShell(registry, kNew, RegistrationMode::image_only);
    Check(InspectRegistration(registry).managed == 12, "Native registry mode mismatch");
    Check(CopyRegistrationInfo(registry, nullptr, 0, &required, &pending, &managed) == HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER) &&
          required == kNew.size() + 1 && managed == 12 && !pending, "Status size query differs");
    path[0] = L'x';
    Check(CopyRegistrationInfo(registry, path, 1, &required, &pending, &managed) == HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER) && !path[0],
          "Small status buffer leaked output");
    Check(CopyRegistrationInfo(registry, path, 256, &required, &pending, &managed) == S_OK && path == kNew,
          "Status module query differs");
    UnregisterShell(registry, kNew);
    Check(!registry.Read(RegistrationJournal()), "Native journal not removed");
    for (const auto& entry : original) Check(registry.Read(entry.first) == OptionalRegistryValue{entry.second}, "Native backup bytes/type changed");
}
}
int main() {
    try {
        Roundtrip(); ModesAndForeign(); Failures(); ConcurrentAndCorrupt(); Native();
        std::cout << "Registration ownership, modes, every write failure, pending recovery and private HKCU round trips passed; no Shell registrations\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    return 0;
}
