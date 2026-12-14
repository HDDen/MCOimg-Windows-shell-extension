#include "windows/registration.h"
#include "windows/shell_ids.h"
#include <windows.h>
#include <objbase.h>
#include <algorithm>
#include <exception>
#include <filesystem>
#include <map>
#include <set>
#include <utility>

namespace mcoimg {
namespace {
constexpr std::size_t kJournalLimit = 4 * 1024 * 1024, kEntryLimit = 128;
constexpr const wchar_t* kClasses = L"Software\\Classes\\";
constexpr const wchar_t* kPreviewList = L"Software\\Microsoft\\Windows\\CurrentVersion\\PreviewHandlers";
constexpr const wchar_t* kApproved = L"Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Approved";
constexpr const wchar_t* kThumbnail = L"{E357FCCD-A995-4576-B01F-234630154E96}";
constexpr const wchar_t* kPreview = L"{8895B1C6-B41F-4C1C-A562-0D564250836F}";
void Require(bool valid) { if (!valid) throw RegistrationError(ERROR_INVALID_DATA); }
std::wstring Guid(REFGUID value) {
    wchar_t text[40]{}; Require(StringFromGUID2(value, text, 40) > 0); return text;
}
RegistryValue String(const std::wstring& text) {
    Require(text.size() <= 32768 && text.find(L'\0') == std::wstring::npos);
    RegistryValue value{REG_SZ, {}}; value.bytes.reserve((text.size() + 1) * 2);
    for (const auto c : text) { value.bytes.push_back(static_cast<std::uint8_t>(c)); value.bytes.push_back(static_cast<std::uint8_t>(c >> 8)); }
    value.bytes.push_back(0); value.bytes.push_back(0); return value;
}
void ModulePath(const std::wstring& path) {
    Require(!path.empty() && path.size() <= 32768 && path.find(L'\0') == std::wstring::npos && std::filesystem::path(path).is_absolute());
}
struct Saved { RegistryAddress address; OptionalRegistryValue original; RegistryValue installed; };
struct State { std::wstring module; std::vector<Saved> values; };
struct Change { RegistryAddress address; OptionalRegistryValue before, after; };
struct Pending { OptionalRegistryValue undo; std::vector<Change> changes; };
struct Journal { State state; std::optional<Pending> pending; };
const std::set<RegistryAddress>& Allowed() {
    static const auto allowed = [] {
        std::set<RegistryAddress> result;
        for (const auto& entry : RegistrationPlan(L"C:\\Synthetic\\MCOimgShell.dll", RegistrationMode::all)) result.insert(entry.address);
        return result;
    }();
    return allowed;
}
struct Writer {
    std::vector<std::uint8_t> bytes;
    void Integer(std::uint32_t value) {
        Require(bytes.size() <= kJournalLimit - 4);
        for (unsigned i = 0; i < 4; ++i) bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
    }
    void Blob(const std::vector<std::uint8_t>& data) {
        Require(data.size() <= kJournalLimit); Integer(static_cast<std::uint32_t>(data.size()));
        Require(data.size() <= kJournalLimit - bytes.size()); bytes.insert(bytes.end(), data.begin(), data.end());
    }
    void Text(const std::wstring& text) {
        Require(text.size() <= 32768 && text.find(L'\0') == std::wstring::npos);
        Integer(static_cast<std::uint32_t>(text.size()));
        for (const auto c : text) Integer(static_cast<std::uint32_t>(c));
    }
    void Address(const RegistryAddress& address) { Require(Allowed().count(address) != 0); Text(address.key); Text(address.name); }
    void Value(const OptionalRegistryValue& value) {
        Integer(value ? 1 : 0); if (value) { Integer(value->type); Blob(value->bytes); }
    }
};
struct Reader {
    const std::vector<std::uint8_t>& bytes; std::size_t offset = 0;
    std::uint32_t Integer() {
        Require(offset <= bytes.size() && bytes.size() - offset >= 4);
        std::uint32_t value = 0; for (unsigned i = 0; i < 4; ++i) value |= static_cast<std::uint32_t>(bytes[offset++]) << (8 * i);
        return value;
    }
    std::vector<std::uint8_t> Blob() {
        const auto size = Integer(); Require(size <= bytes.size() - offset);
        const auto begin = bytes.begin() + static_cast<std::ptrdiff_t>(offset); offset += size; return {begin, begin + size};
    }
    std::wstring Text() {
        const auto count = Integer(); Require(count <= 32768); std::wstring text;
        for (std::uint32_t i = 0; i < count; ++i) { const auto c = Integer(); Require(c > 0 && c <= 65535); text.push_back(static_cast<wchar_t>(c)); }
        return text;
    }
    RegistryAddress Address() {
        RegistryAddress address{Text(), Text()}; Require(Allowed().count(address) != 0); return address;
    }
    OptionalRegistryValue Value() {
        const auto present = Integer(); Require(present <= 1); if (!present) return {};
        const auto type = Integer(); return RegistryValue{type, Blob()};
    }
};
RegistryValue Encode(const Journal& journal) {
    Writer writer;
    writer.Integer(0x524f434d); writer.Integer(1); writer.Text(journal.state.module);
    Require(journal.state.values.size() <= kEntryLimit); writer.Integer(static_cast<std::uint32_t>(journal.state.values.size()));
    for (const auto& saved : journal.state.values) { writer.Address(saved.address); writer.Value(saved.original); writer.Value(saved.installed); }
    writer.Integer(journal.pending ? 1 : 0);
    if (journal.pending) {
        writer.Value(journal.pending->undo);
        Require(journal.pending->changes.size() <= kEntryLimit); writer.Integer(static_cast<std::uint32_t>(journal.pending->changes.size()));
        for (const auto& change : journal.pending->changes) { writer.Address(change.address); writer.Value(change.before); writer.Value(change.after); }
    }
    return {REG_BINARY, std::move(writer.bytes)};
}
Journal Decode(const OptionalRegistryValue& value, bool allow_pending = true) {
    if (!value) return {};
    Require(value->type == REG_BINARY && value->bytes.size() <= kJournalLimit);
    Reader reader{value->bytes}; Require(reader.Integer() == 0x524f434d && reader.Integer() == 1);
    Journal journal; journal.state.module = reader.Text();
    const auto count = reader.Integer(); Require(count <= kEntryLimit);
    Require(journal.state.module.empty() == (count == 0));
    if (count) ModulePath(journal.state.module);
    std::set<RegistryAddress> seen;
    for (std::uint32_t i = 0; i < count; ++i) {
        auto address = reader.Address(); Require(seen.insert(address).second);
        auto original = reader.Value(); auto installed = reader.Value(); Require(installed.has_value());
        journal.state.values.push_back({std::move(address), std::move(original), std::move(*installed)});
    }
    const auto pending = reader.Integer(); Require(pending <= 1 && (!pending || allow_pending));
    if (pending) {
        journal.pending.emplace(); journal.pending->undo = reader.Value();
        Decode(journal.pending->undo, false); // A transaction never nests another pending transaction.
        const auto changes = reader.Integer(); Require(changes <= kEntryLimit); seen.clear();
        for (std::uint32_t i = 0; i < changes; ++i) {
            auto address = reader.Address(); Require(seen.insert(address).second);
            auto before = reader.Value(); auto after = reader.Value();
            journal.pending->changes.push_back({std::move(address), std::move(before), std::move(after)});
        }
    }
    Require(reader.offset == reader.bytes.size()); return journal;
}
void Rollback(RegistrationRegistry& registry, const Journal& journal) {
    Require(journal.pending.has_value());
    for (auto it = journal.pending->changes.rbegin(); it != journal.pending->changes.rend(); ++it)
        if (registry.Read(it->address) == it->after) registry.Put(it->address, it->before);
    registry.Put(RegistrationJournal(), journal.pending->undo);
}
void Commit(RegistrationRegistry& registry, const OptionalRegistryValue& previous, State next, std::vector<Change> changes) {
    Journal transaction{std::move(next), Pending{previous, std::move(changes)}};
    const auto pending = Encode(transaction); // Validate/allocate the complete write-ahead record first.
    const auto stable = transaction.state.values.empty() ? OptionalRegistryValue{} : OptionalRegistryValue{Encode({transaction.state, {}})};
    bool started = false;
    try {
        registry.Put(RegistrationJournal(), pending); started = true;
        for (const auto& change : transaction.pending->changes) {
            if (registry.Read(change.address) != change.before) throw RegistrationError(ERROR_RETRY);
            registry.Put(change.address, change.after);
        }
        for (const auto& change : transaction.pending->changes)
            if (registry.Read(change.address) != change.after) throw RegistrationError(ERROR_RETRY);
        registry.Put(RegistrationJournal(), stable);
    } catch (...) {
        const auto failure = std::current_exception();
        if (!started) {
            try { started = registry.Read(RegistrationJournal()) == OptionalRegistryValue{pending}; }
            catch (...) { throw RegistrationError(ERROR_RECOVERY_FAILURE); }
        }
        if (started) {
            try {
                // Reassert the pending journal if failure happened during final commit.
                registry.Put(RegistrationJournal(), pending); Rollback(registry, transaction);
            } catch (...) { throw RegistrationError(ERROR_RECOVERY_FAILURE); }
        }
        std::rethrow_exception(failure);
    }
}
}
const RegistryAddress& RegistrationJournal() {
    static const RegistryAddress address{L"Software\\MCOimg\\ShellExtension", L"RegistrationJournal"}; return address;
}
std::vector<RegistrationEntry> RegistrationPlan(const std::wstring& module, RegistrationMode mode) {
    ModulePath(module);
    if (mode != RegistrationMode::all && mode != RegistrationMode::image_only) throw RegistrationError(ERROR_INVALID_PARAMETER);
    std::vector<RegistrationEntry> entries;
    const auto put = [&](const std::wstring& key, const std::wstring& name, const std::wstring& text) {
        entries.push_back({{key, name}, String(text)});
    };
    const auto component = [&](REFCLSID clsid, const std::wstring& extension, bool preview) {
        const auto id = Guid(clsid), key = std::wstring(kClasses) + L"CLSID\\" + id;
        const auto label = std::wstring(L"MCOimg ") + (preview ? L"Preview " : L"Thumbnail ") + extension;
        put(key, L"", label); put(key + L"\\InprocServer32", L"", module);
        put(key + L"\\InprocServer32", L"ThreadingModel", L"Apartment");
        put(kApproved, id, label);
        if (preview) { put(key, L"AppID", L"{6D2B5079-2F0B-48DD-AB7F-97CEC514D30B}"); put(kPreviewList, id, label); }
        put(kClasses + extension + L"\\shellex\\" + (preview ? kPreview : kThumbnail), L"", id);
    };
    component(kThumbnailImage, L".mcoimg", false); component(kPreviewImage, L".mcoimg", true);
    if (mode == RegistrationMode::all) { component(kThumbnailBin, L".bin", false); component(kPreviewBin, L".bin", true); }
    return entries;
}
RegistrationStatus InspectRegistration(RegistrationRegistry& registry) {
    const auto journal = Decode(registry.Read(RegistrationJournal()));
    return {journal.state.module, journal.state.values.size(), journal.pending.has_value()};
}
void RecoverRegistration(RegistrationRegistry& registry) {
    const auto journal = Decode(registry.Read(RegistrationJournal())); if (journal.pending) Rollback(registry, journal);
}
void RegisterShell(RegistrationRegistry& registry, const std::wstring& module, RegistrationMode mode) {
    const auto wanted = RegistrationPlan(module, mode); // Reject invalid arguments before any recovery/mutation.
    RecoverRegistration(registry);
    const auto previous = registry.Read(RegistrationJournal()); const auto old = Decode(previous).state;
    std::map<RegistryAddress, Saved> saved;
    for (const auto& entry : old.values) saved.emplace(entry.address, entry);
    State next{module, {}}; std::vector<Change> changes;
    for (const auto& entry : wanted) {
        const auto current = registry.Read(entry.address); const auto found = saved.find(entry.address);
        if (found != saved.end()) {
            auto keep = found->second;
            if (current == OptionalRegistryValue{keep.installed}) {
                if (current != OptionalRegistryValue{entry.desired}) changes.push_back({entry.address, current, entry.desired});
                keep.installed = entry.desired;
            } // A third-party replacement stays untouched, including on repeated updates.
            next.values.push_back(std::move(keep)); saved.erase(found);
        } else {
            if (current == OptionalRegistryValue{entry.desired}) throw RegistrationError(ERROR_ALREADY_EXISTS); // No original backup to trust.
            next.values.push_back({entry.address, current, entry.desired}); changes.push_back({entry.address, current, entry.desired});
        }
    }
    for (const auto& remaining : saved)
        if (registry.Read(remaining.first) == OptionalRegistryValue{remaining.second.installed})
            changes.push_back({remaining.first, remaining.second.installed, remaining.second.original});
    Commit(registry, previous, std::move(next), std::move(changes));
}
void UnregisterShell(RegistrationRegistry& registry, const std::wstring& module) {
    ModulePath(module); RecoverRegistration(registry);
    const auto previous = registry.Read(RegistrationJournal()); const auto old = Decode(previous).state;
    if (old.values.empty()) return;
    if (CompareStringOrdinal(old.module.c_str(), -1, module.c_str(), -1, TRUE) != CSTR_EQUAL)
        throw RegistrationError(ERROR_REVISION_MISMATCH);
    std::vector<Change> changes;
    for (const auto& saved : old.values)
        if (registry.Read(saved.address) == OptionalRegistryValue{saved.installed}) changes.push_back({saved.address, saved.installed, saved.original});
    Commit(registry, previous, {}, std::move(changes));
}
}
