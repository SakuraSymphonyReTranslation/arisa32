#include "arisa32/save_paths.h"
#include "arisa32/resource.h"

#include <iterator>
#include <map>
#include <mutex>
#include <vector>

namespace dc4 {
namespace {
namespace fs = std::filesystem;
using DirectoryEntries = std::map<std::string, fs::path>;

DirectoryEntries directory_entries(const fs::path& directory) {
    DirectoryEntries entries;
    for (const auto& entry : fs::directory_iterator(directory))
        entries.emplace(save_lower(entry.path().filename().u8string()), entry.path());
    return entries;
}

int dcpc_record_slot(const std::string& name) {
    if (name == "dcpc00.dat" || name == "autosave.dc4sav") return 101;
    return save_slot_number(name, kDcpcMesVersion);
}

std::vector<std::string> dcpc_companions(const std::string& record) {
    std::vector<std::string> names;
    for (const char* suffix : {".arisa", ".icon", ".txt", ".png", ".preview.bmp", ".preview.txt"})
        names.push_back(record + suffix);
    if (save_lower(fs::u8path(record).extension().u8string()) == ".dat") {
        const auto stem = record.substr(0, record.size() - 4);
        for (const char* suffix : {".png", ".bmp", ".jpg", ".jpeg"})
            names.push_back(stem + suffix);
    }
    return names;
}

bool contents_match(const fs::path& first, const fs::path& second) {
    if (!fs::is_regular_file(second) || fs::file_size(first) != fs::file_size(second)) return false;
    std::ifstream a(first, std::ios::binary), b(second, std::ios::binary);
    using ByteIterator = std::istreambuf_iterator<char>;
    return a && b && std::equal(ByteIterator(a), ByteIterator(), ByteIterator(b), ByteIterator());
}

void copy_missing(const fs::path& source, const fs::path& target, DirectoryEntries& existing) {
    const auto name = save_lower(target.filename().u8string());
    if (existing.count(name)) return;

    const auto temporary = target.parent_path() / fs::u8path(".arisa32-migrate-" + name + ".tmp");
    try {
        fs::copy_file(source, temporary, fs::copy_options::overwrite_existing);
        std::error_code ignored;
        const auto stamp = fs::last_write_time(source, ignored);
        if (!ignored) fs::last_write_time(temporary, stamp, ignored);
        if (!fs::exists(target)) fs::rename(temporary, target);
        fs::remove(temporary, ignored);
        existing.emplace(name, target);
    } catch (...) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        throw;
    }
}

void migrate_dcpc_source(const fs::path& source, const fs::path& target, DirectoryEntries& existing) {
    if (source.empty() || !fs::is_directory(source) || fs::equivalent(source, target)) return;
    const auto legacy = directory_entries(source);
    std::map<int, std::string> occupied;
    for (const auto& entry : existing) {
        const int slot = dcpc_record_slot(entry.first);
        if (slot >= 0) occupied.emplace(slot, entry.first);
    }

    for (const auto& [name, path] : legacy) {
        const int slot = dcpc_record_slot(name);
        if (slot < 0 || !fs::is_regular_file(path)) continue;
        const auto found = existing.find(name);
        if (found == existing.end() && occupied.count(slot)) continue;

        const auto record = found == existing.end() ? target / path.filename() : found->second;
        const auto companions = dcpc_companions(record.filename().u8string());
        if (found == existing.end()) {
            const bool has_orphan = std::any_of(companions.begin(), companions.end(),
                [&](const auto& companion) { return existing.count(save_lower(companion)) != 0; });
            if (has_orphan) continue;
            copy_missing(path, record, existing);
            occupied.emplace(slot, name);
        }
        if (!contents_match(path, record)) continue;

        for (const auto& companion : companions) {
            const auto legacy_companion = legacy.find(save_lower(companion));
            if (legacy_companion != legacy.end() && fs::is_regular_file(legacy_companion->second))
                copy_missing(legacy_companion->second, target / fs::u8path(companion), existing);
        }
    }

    const auto history = legacy.find("read-lines.txt");
    if (history != legacy.end() && fs::is_regular_file(history->second))
        copy_missing(history->second, target / "read-lines.txt", existing);
}
} // namespace

void migrate_dcpc_saves(const fs::path& data, const fs::path& target, const fs::path& internal) {
    static std::mutex mutex;
    const std::lock_guard<std::mutex> lock(mutex);
    const auto original_data = target.parent_path();
    const auto game_root = save_lower(original_data.filename().u8string()) == "advdata"
        ? original_data.parent_path() : original_data;
    auto existing = directory_entries(target);
    for (const auto& base : {original_data, data, game_root}) {
        const auto legacy = fs::u8path(resolve_original_asset(base.u8string(), "arisa32-saves/dcpc"));
        migrate_dcpc_source(legacy, target, existing);
    }
    migrate_dcpc_source(internal, target, existing);
}
} // namespace dc4
