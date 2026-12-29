#include "arisa32/asset_input.h"
#include <algorithm>
#include <charconv>
#include <cstring>
#include <fstream>
#include <list>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

namespace dc4 {
namespace {
namespace fs = std::filesystem;
std::string key(std::string name) {
    for (auto& c : name) {
        if (c == '\\') c = '/';
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    }
    return name;
}
struct Entry { uint32_t id; uint64_t size; BridgeStream stream{}; };
struct Block { uint64_t id; std::vector<uint8_t> data; };
struct Mount {
    std::string root;
    ReadBlock reader;
    size_t budget = 0, used = 0, window = 1;
    std::unordered_map<std::string, Entry> files;
    std::unordered_set<std::string> directories;
    std::mutex mutex;
    std::list<Block> lru;
    std::unordered_map<uint64_t, std::list<Block>::iterator> cached;

    bool add(std::string line) {
        auto tab = line.find('\t');
        if (tab == std::string::npos || files.size() >= 50000) return false;
        uint64_t size = 0;
        auto parsed = std::from_chars(line.data(), line.data() + tab, size);
        if (parsed.ec != std::errc() || parsed.ptr != line.data() + tab || !size || size > (1ull << 36)) return false;
        auto name = key(line.substr(tab + 1));
        if (name.empty() || name.size() > 512 || name.back() == '/' || name.find(':') != std::string::npos ||
            std::any_of(name.begin(), name.end(), [](unsigned char ch){ return ch < 32 || ch == 127; })) return false;
        size_t start = 0;
        for (unsigned depth = 0; ; ++depth) {
            const auto end = name.find('/', start);
            if (depth > 12 || name[start] == '.' || start == end) return false;
            if (end == std::string::npos) break;
            auto dir = name.substr(0, end);
            if (files.count(dir)) return false;
            directories.emplace(std::move(dir));
            start = end + 1;
        }
        if (directories.count(name)) return false;
        return files.emplace(name, Entry{uint32_t(files.size()), size}).second;
    }
    bool relative(const fs::path& path, std::string* name) const {
        auto s = key(path.generic_u8string());
        if (s == root) { name->clear(); return true; }
        if (s.size() <= root.size() || s[root.size()] != '/' || s.compare(0, root.size(), root)) return false;
        *name = s.substr(root.size() + 1);
        return true;
    }
    void cache(uint64_t id, std::vector<uint8_t> bytes) {
        while (used + bytes.size() > budget || lru.size() >= 512) {
            used -= lru.back().data.size();
            cached.erase(lru.back().id);
            lru.pop_back();
        }
        used += bytes.size();
        lru.push_front({id, std::move(bytes)});
        cached.emplace(id, lru.begin());
    }

    bool fetch(Entry e, uint64_t block, uint64_t id, uint64_t end, std::unique_lock<std::mutex>& guard) {
        // Android batches sequential media requests ahead of the decoder.
        const uint64_t start = block * bridge_block_bytes;
        size_t count = 1;
        while (!e.stream.size && count < window && start + count * bridge_block_bytes < end && !cached.count(id + count)) ++count;
        const size_t n = size_t(std::min<uint64_t>(count * bridge_block_bytes, e.size - start));
        std::vector<uint8_t> bytes(n);
        // A slow song must not hold up a cached UI sprite or button sound.
        auto read_block = reader;
        guard.unlock();
        const bool ok = read_block(e.id, block, bytes.data(), n, e.stream);
        guard.lock();
        if (!reader || !ok) return false;
        if (count == 1) {
            if (!cached.count(id)) cache(id, std::move(bytes));
            return true;
        }
        for (size_t at = 0; at < n; at += bridge_block_bytes) {
            if (cached.count(id + at / bridge_block_bytes)) continue;
            size_t limit = std::min(n, at + bridge_block_bytes);
            cache(id + at / bridge_block_bytes, std::vector<uint8_t>(bytes.begin() + at, bytes.begin() + limit));
        }
        return true;
    }

    bool read(Entry e, uint64_t offset, char* dest, size_t length) {
        if (offset > e.size || length > e.size - offset) return false;
        std::unique_lock<std::mutex> guard(mutex);
        if (!reader) return false;
        while (length) {
            const auto block = offset / bridge_block_bytes;
            const uint64_t id = (uint64_t(e.id) << 32) | block;
            auto found = cached.find(id);
            if (found == cached.end()) {
                if (!fetch(e, block, id, offset + length, guard)) return false;
                found = cached.find(id);
                if (found == cached.end()) return false;
            }
            lru.splice(lru.begin(), lru, found->second);
            const auto& bytes = lru.front().data;
            size_t at = size_t(offset % bridge_block_bytes), n = std::min(length, bytes.size() - at);
            std::memcpy(dest, bytes.data() + at, n);
            dest += n;
            offset += n;
            length -= n;
        }
        return true;
    }
};
std::shared_ptr<Mount> current;
class RemoteBuffer final : public std::streambuf {
    std::shared_ptr<Mount> mount_;
    Entry entry_;
    char scratch_[4096];
    uint64_t next_ = 0;
    uint64_t position() const { return next_ - (gptr() ? egptr() - gptr() : 0); }
public:
    RemoteBuffer(std::shared_ptr<Mount> mount, Entry entry) : mount_(std::move(mount)), entry_(entry) {}
    int_type underflow() override {
        const size_t n = size_t(std::min<uint64_t>(sizeof(scratch_), entry_.size - next_));
        if (!n || !mount_->read(entry_, next_, scratch_, n)) return traits_type::eof();
        next_ += n;
        setg(scratch_, scratch_, scratch_ + n);
        return traits_type::to_int_type(*gptr());
    }
    std::streamsize xsgetn(char* dst, std::streamsize count) override {
        if (count <= 0) return 0;
        next_ = position();
        setg(nullptr, nullptr, nullptr);
        auto n = size_t(std::min<uint64_t>(count, entry_.size - next_));
        if (!mount_->read(entry_, next_, dst, n)) return 0;
        next_ += n;
        return std::streamsize(n);
    }
    pos_type seekoff(off_type off, std::ios::seekdir dir, std::ios::openmode) override {
        int64_t base = dir == std::ios::cur ? position() : dir == std::ios::end ? entry_.size : 0;
        if (off < -base || off > int64_t(entry_.size) - base) return pos_type(-1);
        setg(nullptr, nullptr, nullptr);
        next_ = base + off;
        return pos_type(next_);
    }
    pos_type seekpos(pos_type pos, std::ios::openmode mode) override {
        return seekoff(off_type(pos), std::ios::beg, mode);
    }
};
}

bool mount_bridge(const std::string& root, const std::string& manifest, ReadBlock reader, size_t budget, size_t window) {
    auto path = fs::u8path(root);
    if (current || !reader || !path.is_absolute() || key(path.filename().u8string()) != "advdata" ||
        !window || window > bridge_max_blocks || budget < bridge_block_bytes ||
        manifest.empty() || manifest.size() > 8 * 1024 * 1024) return false;
    auto m = std::make_shared<Mount>();
    m->root = key(path.lexically_normal().generic_u8string());
    m->budget = budget;
    m->window = std::min(window, budget / bridge_block_bytes);
    m->reader = std::move(reader);
    for (size_t i = 0; i < manifest.size();) {
        auto end = manifest.find('\n', i);
        if (end == std::string::npos || !m->add(manifest.substr(i, end - i))) return false;
        i = end + 1;
    }
    const bool spring = m->files.count("mes/title_01.mes") && m->files.count("mes/story_select.mes") &&
                        m->files.count("mes/scr_bgm.mes");
    if ((!m->files.count("mes/main.mes") && !spring) || !m->directories.count("grp")) return false;
    current = std::move(m);
    return true;
}
void unmount_bridge() {
    auto old = std::move(current);
    if (!old) return;
    std::lock_guard<std::mutex> guard(old->mutex);
    old->reader = {};
    old->cached.clear();
    old->lru.clear();
}
bool bridge_path(const fs::path& path) {
    std::string name;
    return current && current->relative(path, &name);
}
bool bridge_directory(const fs::path& path) {
    std::string name;
    return current && current->relative(path, &name) && (name.empty() || current->directories.count(name));
}
std::vector<fs::path> bridge_children(const fs::path& path) {
    std::vector<fs::path> files;
    std::string prefix;
    if (!current || !current->relative(path, &prefix)) return files;
    if (!prefix.empty()) prefix += '/';
    for (const auto& f : current->files) {
        if (!f.first.compare(0, prefix.size(), prefix) && f.first.find('/', prefix.size()) == std::string::npos)
            files.push_back(path / fs::u8path(f.first.substr(prefix.size())));
    }
    std::sort(files.begin(), files.end());
    return files;
}
bool asset_file(const fs::path& path) {
    std::string name;
    if (current && current->relative(path, &name)) return current->files.count(name) != 0;
    std::error_code ec;
    return fs::is_regular_file(path, ec);
}
uintmax_t asset_length(const fs::path& path, std::error_code& ec) {
    std::string name;
    if (!current || !current->relative(path, &name)) return fs::file_size(path, ec);
    auto it = current->files.find(name);
    if (it == current->files.end()) { ec = std::make_error_code(std::errc::no_such_file_or_directory); return uintmax_t(-1); }
    ec.clear();
    return it->second.size;
}
AssetInput::AssetInput(const fs::path& path, openmode mode, Use use) : std::istream(nullptr) {
    std::string name;
    if (current && current->relative(path, &name)) {
        auto it = current->files.find(name);
        if (it == current->files.end()) return;
        auto entry = it->second;
        if (use != Use::Asset) entry.stream = {entry.size, use == Use::MusicReplay};
        buffer_ = std::make_unique<RemoteBuffer>(current, entry);
    } else {
        auto file = std::make_unique<std::filebuf>();
        if (!file->open(path, in | binary)) return;
        buffer_ = std::move(file);
    }
    rdbuf(buffer_.get());
    if (mode & ate) seekg(0, end);
}
}  // namespace dc4
