#include "arisa32/asset_input.h"
#include "arisa32/audio.h"
#include "arisa32/resource.h"
#include "arisa32/scenario_titles.h"
#include "arisa32/movie.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <future>
#include <cctype>
#include <cstdlib>
#include <iostream>

#define CHECK(ok) do { if (!(ok)) { std::cerr << "failed line " << __LINE__ << '\n'; return 1; } } while (0)

static int music_replay(const std::string& root, std::string manifest) {
    using namespace dc4;
    using namespace std::chrono_literals;
    constexpr size_t frames = 8192;
    for (int i = 0; i < 5; ++i)
        manifest += std::to_string(28 + frames) + "\tMusic/" + std::to_string(i) + ".pcm\n";
    std::promise<void> started, release, stopping, stopped;
    auto wait_for_selection = release.get_future();
    auto wait_for_stop = stopped.get_future();
    std::atomic<int> skipped{0};
    CHECK(mount_bridge(root, manifest, [&](uint32_t id, uint64_t block, uint8_t* dst, size_t n, BridgeStream stream) {
        if (id == 0 && !stream.size && n == 8) { std::fill_n(dst, n, 1); return true; }
        if (!stream.replay || stream.size != n || n != frames + 28 || block) return false;
        if (id == 2) { started.set_value(); wait_for_selection.wait_for(3s); }
        if (id == 3) ++skipped;
        if (id == 5) return false;
        if (id == 6) { stopping.set_value(); wait_for_stop.wait_for(3s); }
        std::fill_n(dst, 28, 0);
        std::copy_n("XPCM", 4, dst);
        dst[5] = frames >> 8;
        dst[12] = dst[14] = dst[24] = 1;
        dst[16] = dst[20] = 0x44;
        dst[17] = dst[21] = 0xac;
        dst[26] = 8;
        std::fill_n(dst + 28, frames, uint8_t(128 + id));
        return true;
    }));
    CHECK(configure_resources(root));
    AudioEngine mixer;
    auto play = [&](int i) {
        return mixer.play_replay_file(root + "/music/" + std::to_string(i) + ".pcm", {true, 16, frames}, true);
    };
    auto ready = [&] {
        auto end = std::chrono::steady_clock::now() + 3s;
        while (mixer.replay_pending() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(1ms);
        return !mixer.replay_pending();
    };
    CHECK(mixer.play_pcm(0, {256, 256}, 44100, 2, {true}));
    CHECK(play(0) && started.get_future().wait_for(2s) == std::future_status::ready);
    std::vector<int16_t> samples(6000);
    mixer.render_pcm(samples.data(), 3000);
    CHECK(mixer.replay_pending() && std::all_of(samples.begin(), samples.end(), [](auto s) { return s == 256; }));
    std::vector<uint8_t> ui;
    CHECK(read_asset(root + "/mes/main.mes", &ui) && ui.size() == 8);
    CHECK(play(1) && play(2) && mixer.seek_channel_fraction(0, 0.5));
    release.set_value();
    CHECK(ready() && !mixer.take_replay_failure() && !skipped && mixer.channel_position(0) == frames / 2);
    mixer.render_pcm(samples.data(), 3000);
    CHECK(samples.front() == 256 && samples.back() == 1024 && !mixer.channel_playing(1));
    CHECK(std::is_sorted(samples.begin(), samples.end()));
    CHECK(play(3) && ready() && mixer.take_replay_failure() && !mixer.take_replay_failure());
    mixer.render_pcm(samples.data(), 3000);
    CHECK(samples.front() == 1024 && samples.back() == 1024 && mixer.channel_playing(0));
    CHECK(play(4) && stopping.get_future().wait_for(2s) == std::future_status::ready);
    mixer.stop_bgm();
    stopped.set_value();
    mixer.shutdown();
    CHECK(!mixer.channel_playing(0) && !mixer.replay_pending());
    unmount_bridge();
    return 0;
}

static int scenario_titles(const std::string& root) {
    using namespace dc4;
    namespace fs = std::filesystem;
    std::vector<std::vector<uint8_t>> files{{0, 0, 0, 0, 0x69, 0x99, 0, 0}, {0}};
    std::string manifest = "8\tMES/main.mes\n1\tGRP/bg.crx\n";
    auto add = [&](const std::string& name, std::vector<uint8_t> data) {
        manifest += std::to_string(data.size()) + "\t" + name + "\n";
        files.push_back(std::move(data));
    };
    auto script = [](char title) {
        return std::vector<uint8_t>{0,0,0,0,0x69,0x99, 0x42,'s','c','e','0',0,
            0x45,uint8_t(title),0, 0x35,'s','c','e','0',0, 0x2e,1,'a',0,0};
    };
    auto marriage = [](const std::string& title) {
        std::vector<uint8_t> bytes{0,0,0,0,0x72,0x9d,0, 0x3d,'s','c','e','0',0,
            0x56,0x34,2,44,0,11,0,1,0, 0x44,'@','s',0x81,0x9f};
        bytes.insert(bytes.end(), title.begin(), title.end());
        bytes.insert(bytes.end(), {0, 0x44,'@','s','X',0, 0x34,'s','c','e','0',0,
            0x62,3,0,4,0,7,0,0,0, 0x34,'s','e','t',0, 0x66,3,0,4,0,7,0,0,0,
            0x38,'M','A','R','_','0','1','0','1','_','F','1',0,0});
        return bytes;
    };
    auto harmony = [](const std::string& title, uint8_t version = 0xab) {
        std::vector<uint8_t> bytes{0,0,0,0,0xb6,version,0, 0x54,'s','c','e','4',0,
            0x5d,'N','o','t',' ','a',' ','t','i','t','l','e',0,
            0x76,8,2,46,0,135,0,1,0, 0x5d,'@','s',0x81,0x9f};
        bytes.insert(bytes.end(), title.begin(), title.end());
        bytes.insert(bytes.end(), {0x81,0x9f,0, 0x76,8,2,46,0,135,0,2,0, 0x5d,'X',0,
            0x4b,'s','c','e','4',0, 0x82,99,0,100,0,4,0,0,0,
            0x4b,'s','e','t',0, 0x86,99,0,100,0,4,0,0,0, 0x3c,0,
            'D','C','4','_','S','E','N','2','0','1','8','1','2','1','4','A','2',0, 0x4f,
            'D','C','4','_','S','E','N','2','0','1','8','1','2','1','4','A','2',0,0});
        return bytes;
    };
    auto mount = [&] {
        return mount_bridge(root, manifest, [&](uint32_t id, uint64_t block, uint8_t* dst, size_t n, BridgeStream) {
            const auto offset = block * bridge_block_bytes;
            if (id >= files.size() || offset + n > files[id].size()) return false;
            std::copy_n(files[id].data() + offset, n, dst);
            return true;
        });
    };
    add("MES/SCE_01.MES", script('J'));
    add("id_data/mes/sce_01.mes", script('I'));
    add("eng_data/MeS/sce_01.mes", script('E'));
    add("MES/sce_end.mes", script('X'));
    add("MES/unrelated.mes", script('X'));
    add("MES/sce_mar.mes", marriage("Base"));
    add("id_data/MES/sce_mar.mes", marriage("Permulaan yang baru"));
    add("ph/MES/sce_com.mes", harmony("Original title"));
    add("ph/id_Data/AdvData/MES/sce_com.mes", harmony("Pagi Seperti Biasanya"));
    add("ph/eng_data/MES/sce_com.mes", harmony("A normal morning"));
    add("ph/MES/sce_end.mes", harmony("Ignored ending"));
    add("ph/MES/unrelated.mes", harmony("Ignored file"));
    add("standard/MES/sce_com.mes", harmony("Not a Plus Harmony title", 0xaa));
    CHECK(mount());
    CHECK(configure_resources(root, root + "/id_data"));
    CHECK(extract_overlay_scenario_titles(root)["a"] == "J");
    CHECK(extract_overlay_scenario_titles(root + "/id_data")["a"] == "I");
    CHECK(extract_overlay_scenario_titles(root + "/eng_data")["a"] == "E");
    CHECK(extract_overlay_scenario_titles(root + "/jp_data").empty());
    CHECK(extract_overlay_scenario_titles(root)["mar_0101_f1"] == "Base");
    CHECK(extract_overlay_scenario_titles(root + "/id_data")["mar_0101_f1"] == "Permulaan yang baru");
    const std::map<std::string, std::string> ph{{"dc4_sen20181214a2", "Original title"}};
    CHECK(extract_overlay_scenario_titles(root + "/ph") == ph);
    CHECK(extract_overlay_scenario_titles(root + "/ph/id_data")["dc4_sen20181214a2"] == "Pagi Seperti Biasanya");
    CHECK(extract_overlay_scenario_titles(root + "/ph/eng_data")["dc4_sen20181214a2"] == "A normal morning");
    CHECK(extract_overlay_scenario_titles(root + "/standard").empty());
    unmount_bridge();
    files[2] = script('K');
    CHECK(mount());
    CHECK(extract_overlay_scenario_titles(root)["a"] == "K");
    unmount_bridge();
    CHECK(configure_resources(""));

    const char* sample = std::getenv("ARISA_TITLE_GAME");
    if (!sample || !*sample) return 0;
    files.resize(2);
    manifest = "8\tMES/main.mes\n1\tGRP/bg.crx\n";
    std::map<std::string, std::string> original;
    bool translated = false;
    for (const std::string pack : {"AdvData", "id_data", "eng_data", "jp_data"}) {
        const auto dir = fs::u8path(sample) / pack;
        if (!fs::is_directory(dir / "MES")) continue;
        const auto local = extract_overlay_scenario_titles(dir.u8string());
        if (local.empty()) continue;
        if (pack == "AdvData") original = local;
        if (pack == "id_data") {
            translated = std::any_of(local.begin(), local.end(), [&](const auto& item) {
                const auto base = original.find(item.first);
                return base != original.end() && !item.second.empty() && base->second != item.second;
            });
        }
        const auto prefix = pack == "AdvData" ? std::string() : pack + "/";
        for (const auto& entry : fs::directory_iterator(dir / "MES")) {
            auto name = entry.path().filename().u8string();
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (!entry.is_regular_file() || name.rfind("sce_", 0) != 0 || entry.path().extension().empty()) continue;
            std::vector<uint8_t> data;
            CHECK(read_asset_exact(entry.path().u8string(), &data));
            add(prefix + "MES/" + name, std::move(data));
        }
        CHECK(mount());
        CHECK(configure_resources(root, prefix.empty() ? "" : root + "/" + pack));
        CHECK(extract_overlay_scenario_titles(prefix.empty() ? root : root + "/" + pack) == local);
        unmount_bridge();
        CHECK(configure_resources(""));
        std::cout << pack << ": " << local.size() << " matching titles\n";
    }
    CHECK(!original.empty());
    std::cout << (translated ? "Indonesian captions differ from base\n"
                            : "No differing Indonesian caption table in this sample\n");
    return 0;
}

int main() {
    using namespace dc4;
    const auto root = (std::filesystem::temp_directory_path() / "bridge-test" / "AdvData").generic_u8string();
    CHECK(scenario_titles(root) == 0);
    const std::string manifest = "8\tMES/main.mes\n524295\tGRP/BG.CRX\n";
    int calls = 0;
    bool connected = true;
    const ReadBlock reader = [&](uint32_t id, uint64_t block, uint8_t* dst, size_t n, BridgeStream stream) {
        ++calls;
        if (!connected || stream.size || stream.replay) return false;
        if (!id && !block && n == 8) {
            const uint8_t script[8] = {0, 0, 0, 0, 0x6c, 0x63, 0, 0};
            std::copy_n(script, n, dst);
            return true;
        }
        if (id != 1 || block > 2 || n != (block == 2 ? 7 : bridge_block_bytes)) return false;
        std::fill_n(dst, n, uint8_t(block + 1));
        return true;
    };
    for (const auto* bad : {"a\tx\n", "1\t../x\n", "1\t/abs\n", "1\tgrp/bg.crx\n", "1\tgrp\n",
                            "1\tx//y\n", "1\td:x\n", "1\tx\tfoo\n", "1\tgrp/bg.crx/b\n", "1\tx"}) {
        CHECK(!mount_bridge(root, manifest + bad, reader));
    }
    const std::string spring = "8\tMES/TITLE_01.mes\n1\tGRP/bg.crx\n1\tMES/story_select.mes\n";
    CHECK(!mount_bridge(root, spring, reader));
    CHECK(mount_bridge(root, spring + "1\tMES/scr_bgm.mes\n",
        [](uint32_t id, uint64_t block, uint8_t* dst, size_t n, BridgeStream) {
            if (id || block || n != 8) return false;
            const uint8_t title[8] = {0, 0, 0, 0, 0x69, 0x3b, 0, 0};
            std::copy_n(title, n, dst);
            return true;
        }));
    CHECK(is_dc2sc_game(root));
    unmount_bridge();
    CHECK(mount_bridge(root, manifest, reader, bridge_block_bytes));
    CHECK(!mount_bridge(root, manifest, reader));
    CHECK(configure_resources(root));
    CHECK(is_dcsv_game(root));
    CHECK(asset_exists(root + "/mes/Main.MES"));
    CHECK(!asset_exists(root + "/SaveData/file"));
    CHECK(bridge_children(root + "/grp").size() == 1);
    CHECK(resolve_original_asset(root, "../private").empty());
    CHECK(!bridge_path(root + "2/GRP/BG.CRX"));
    AssetInput file(root + "/grp/bg.crx", std::ios::binary | std::ios::ate);
    CHECK(file && file.tellg() == 524295);
    file.seekg(bridge_block_bytes - 2);
    char buf[4] = {};
    file.read(buf, 4);
    CHECK(file && buf[0] == 1 && buf[1] == 1 && buf[2] == 2 && buf[3] == 2);
    const int count = calls;
    CHECK(file.peek() == 2 && file.get() == 2 && calls == count);
    CHECK(file.tellg() == bridge_block_bytes + 3);
    file.seekg(-1, std::ios::end);
    CHECK(file.get() == 3 && file.get() == EOF);
    file.clear();
    file.seekg(-1, std::ios::beg);
    CHECK(!file);
    file.clear();
    connected = false;
    file.seekg(0);
    CHECK(!file.read(buf, 4));
    connected = true;
    file.clear();
    file.seekg(0);
    CHECK(file.read(buf, 4) && buf[0] == 1);
    unmount_bridge();
    file.seekg(0);
    CHECK(!file.read(buf, 4));
    CHECK(!bridge_path(root));
    std::vector<uint8_t> large(bridge_block_bytes * 5 + 7);
    std::vector<size_t> transfers;
    bool fail = true;
    const auto combined = [&](uint32_t id, uint64_t block, uint8_t* dst, size_t size, BridgeStream stream) {
        if (id != 2 || stream.size || size > bridge_max_blocks * bridge_block_bytes) return false;
        transfers.push_back(size);
        for (size_t i = 0; i < size; ++i) dst[i] = uint8_t(block + 1 + i / bridge_block_bytes);
        return !fail;
    };
    const auto full = manifest + std::to_string(large.size()) + "\tGRP/large.crx\n";
    CHECK(!mount_bridge(root, full, combined, bridge_cache_bytes, bridge_max_blocks + 1));
    CHECK(mount_bridge(root, full, combined, bridge_cache_bytes, bridge_max_blocks));
    AssetInput big(root + "/grp/large.crx");
    CHECK(!big.read(reinterpret_cast<char*>(large.data()), large.size()));
    fail = false;
    big.clear();
    big.seekg(0);
    CHECK(big.read(reinterpret_cast<char*>(large.data()), large.size()));
    CHECK(transfers == (std::vector<size_t>{4 * bridge_block_bytes, 4 * bridge_block_bytes, bridge_block_bytes + 7}));
    for (size_t i = 0; i < large.size(); ++i) CHECK(large[i] == 1 + i / bridge_block_bytes);
    big.seekg(bridge_block_bytes - 2);
    CHECK(big.read(buf, sizeof(buf)) && buf[1] == 1 && buf[2] == 2 && transfers.size() == 3);
    unmount_bridge();
    const std::string packs = manifest + "1\tMES/title.mes\n1\tid_data/MES/title.mes\n"
        "1\tid_data/GRP/bg.crx\n1\teng_data/MES/title.mes\n1\tid_data/MOVIE/start.mpg\n"
        "1\tjp_data/MES/title.mes\n1\tjp_data/MOVIE/start.mpg\n";
    CHECK(mount_bridge(root, packs, [&](uint32_t id, uint64_t block, uint8_t* dst, size_t n, BridgeStream stream) {
        if (id < 2) return reader(id, block, dst, n, stream);
        if (n != 1 || block != 0) return false;
        *dst = uint8_t(id);
        return true;
    }));
    const auto idPack = root + "/id_Data";
    CHECK(configure_resources(root, idPack));
    std::vector<uint8_t> data;
    CHECK(read_asset(root + "/mes/TITLE.mes", &data) && data == std::vector<uint8_t>{3});
    CHECK(read_asset(root + "/grp/bg.crx", &data) && data == std::vector<uint8_t>{4});
    CHECK(read_asset(root + "/MES/main.mes", &data) && data.size() == 8);
    CHECK(asset_file(resolve_movie_file(root, idPack, "id", "start.mpg")));
    CHECK(configure_resources(root, root + "/eng_data"));
    CHECK(read_asset(root + "/MES/title.mes", &data) && data == std::vector<uint8_t>{5});
    CHECK(configure_resources(root, root + "/jp_data"));
    CHECK(get_language() == Language::Japanese);
    CHECK(read_asset(root + "/MES/title.mes", &data) && data == std::vector<uint8_t>{7});
    CHECK(asset_file(resolve_movie_file(root, root + "/jp_data", "jp", "start.mpg")));
    CHECK(configure_resources(root));
    CHECK(read_asset(root + "/MES/title.mes", &data) && data == std::vector<uint8_t>{2});
    unmount_bridge();
    const auto movie = manifest + std::to_string(large.size()) + "\tMOVIE/intro.mpg\n";
    CHECK(mount_bridge(root, movie, [&](uint32_t id, uint64_t block, uint8_t* dst, size_t n, BridgeStream stream) {
        if (id != 2 || stream.size != large.size() || stream.replay || n > bridge_block_bytes || block > 5) return false;
        std::fill_n(dst, n, uint8_t(block + 1));
        return true;
    }, bridge_cache_bytes, bridge_max_blocks));
    AssetInput video(root + "/movie/intro.mpg", std::ios::binary, AssetInput::Use::Movie);
    video.seekg(-7, std::ios::end);
    CHECK(video.get() == 6);
    video.seekg(0);
    CHECK(video.read(reinterpret_cast<char*>(large.data()), large.size()));
    for (size_t i = 0; i < large.size(); ++i) CHECK(large[i] == 1 + i / bridge_block_bytes);
    unmount_bridge();
    CHECK(music_replay(root, manifest) == 0);
    CHECK(configure_resources(""));
    return 0;
}
