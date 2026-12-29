#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <istream>
#include <memory>
#include <string>
#include <vector>

namespace dc4 {
constexpr size_t bridge_block_bytes = 256 * 1024;
constexpr size_t bridge_max_blocks = 4;
constexpr size_t bridge_cache_bytes = 12 * 1024 * 1024;
struct BridgeStream {
    uint64_t size = 0;
    bool replay = false;
};
using ReadBlock = std::function<bool(uint32_t file, uint64_t block, uint8_t* dst, size_t size, BridgeStream stream)>;
// Mount only while the engine is stopped. The reader gets numeric IDs, never local paths.
bool mount_bridge(const std::string& root, const std::string& manifest, ReadBlock reader,
                  size_t budget = bridge_cache_bytes, size_t window = 1);
void unmount_bridge();
bool bridge_path(const std::filesystem::path& path);
bool bridge_directory(const std::filesystem::path& path);
std::vector<std::filesystem::path> bridge_children(const std::filesystem::path& path);
bool asset_file(const std::filesystem::path& path);
uintmax_t asset_length(const std::filesystem::path& path, std::error_code& ec);

class AssetInput final : public std::istream {
public:
    enum class Use { Asset, Movie, MusicReplay };
    explicit AssetInput(const std::filesystem::path& path, openmode mode = binary, Use use = Use::Asset);
private:
    std::unique_ptr<std::streambuf> buffer_;
};
}  // namespace dc4
