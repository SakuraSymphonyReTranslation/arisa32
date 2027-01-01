#include "arisa32/resource.h"
#include "arisa32/asset_input.h"
#include "arisa32/mesopcode.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <mutex>

namespace dc4 {
namespace {
namespace fs = std::filesystem;
std::mutex resource_mutex;
fs::path base_root, overlay_root;
bool utf8_text = false;
std::map<std::string, std::string> resolutions;
std::string folded(std::string value) {
    for (char& ch : value) {
        if (ch == '\\') ch = '/';
        else if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
    }
    return value;
}
fs::path absolute_path(std::string path) {
    std::replace(path.begin(), path.end(), '\\', '/');
    std::error_code error;
    auto absolute = fs::absolute(fs::u8path(path), error);
    return (error ? fs::u8path(path) : absolute).lexically_normal();
}
fs::path case_path(fs::path root, const fs::path& relative) {
    if (bridge_path(root)) {
        if (relative.has_root_path()) return {};
        for (const auto& part : relative) if (part == "..") return {};
        const auto target = (root / relative).lexically_normal();
        return asset_file(target) || bridge_directory(target) ? target : fs::path();
    }
    std::error_code error;
    for (const auto& part : relative) {
        if (part == ".") continue;
        if (part == ".." || part.has_root_path()) return {};
        const auto direct = root / part;
        if (fs::exists(direct, error)) { root = direct; continue; }
        error.clear();
        bool found = false;
        for (fs::directory_iterator it(root, error), end; !error && it != end; it.increment(error)) {
            if (folded(it->path().filename().u8string()) == folded(part.u8string())) {
                root = it->path(); found = true; break;
            }
        }
        if (!found) return {};
    }
    return root;
}
uint32_t modern_mes_version(const fs::path& file) {
    AssetInput in(file, std::ios::binary | std::ios::ate);
    if (!in || in.tellg() < 7) return 0;
    const auto size = in.tellg();
    in.seekg(0);
    unsigned char count_bytes[4];
    if (!in.read(reinterpret_cast<char*>(count_bytes), 4)) return 0;
    const uint32_t count = uint32_t(count_bytes[0]) | (uint32_t(count_bytes[1]) << 8) |
        (uint32_t(count_bytes[2]) << 16) | (uint32_t(count_bytes[3]) << 24);
    const uint64_t offset = 4 + uint64_t(count) * 6;
    if (count > 0x100000 || offset + 3 > uint64_t(size)) return 0;
    in.seekg(std::streamoff(offset));
    unsigned char version[3];
    if (!in.read(reinterpret_cast<char*>(version), 3)) return 0;
    return version[0] | (uint32_t(version[1]) << 8) | (uint32_t(version[2]) << 16);
}
bool dalsegno_overlay_matches(const fs::path& overlay, uint32_t version) {
    if (!version || overlay.empty()) return true;
    const auto mes = case_path(overlay, "MES");
    if (mes.empty()) return true;
    // Bridge checks the pack while indexing. resolve_asset checks each requested MES again.
    if (bridge_path(mes)) return bridge_directory(mes);
    std::error_code error;
    for (fs::recursive_directory_iterator it(mes, error), end; !error && it != end; it.increment(error)) {
        const auto& path = it->path();
        if (folded(path.extension().u8string()) == ".mes" && it->is_regular_file(error) &&
            modern_mes_version(path) != version) return false;
        if (error) return false;
    }
    return !error;
}
uint32_t overlay_dalsegno_version = 0;
Language current_language = Language::Japanese;
std::map<std::string, std::string> ui_translations_id;
std::map<std::string, std::string> ui_translations_en;
std::map<std::u16string, std::u16string> ui_u16_id;
std::map<std::u16string, std::u16string> ui_u16_en;
bool ui_translations_loaded = false;

void init_builtin_ui_translations() {
    if (ui_translations_loaded) return;
    ui_translations_loaded = true;
    ui_translations_id = {
        {"◆タイトル名◆", "◆Nama Judul◆"},
        {"\x81\x9f\x83\x5e\x83\x43\x83\x67\x83\x8b\x96\xbc\x81\x9f", "◆Nama Judul◆"},
        {"実行エラー", "Terjadi kesalahan eksekusi"},
        {"\x8e\xc0\x8d\x73\x83\x47\x83\x89\x81\x5b", "Terjadi kesalahan eksekusi"},
        {"」を実行できません！", "」tidak dapat dijalankan!"},
        {"タイトル名なし", "Tanpa nama judul"},
        {"\x83\x5e\x83\x43\x83\x67\x83\x8b\x96\xbc\x82\xc8\x82\xb5", "Tanpa nama judul"},
        {"接続に失敗しました。", "Koneksi gagal."},
        {"\x90\xda\x91\xb1\x82\xc9\x8e\xb8\x94\x73\x82\xb5\x82\xdc\x82\xb5\x82\xbd\x81\x42", "Koneksi gagal."},
        {"ネットに接続しますよろしいですか？", "Ingin menyambung ke internet?"},
        {"D.C.4 ～ダ・カーポ4～", "D.C.4 ~Da Capo 4~"},
        {"空良", "Sora"},
        {"\x8b\xf3\x97\xc7", "Sora"},
        {"櫻井", "Sakurai"},
        {"\x9f\x4e\x88\xe4", "Sakurai"},
        {"戻る", "Kembali"},
        {"\x96\xdf\x82\xe9", "Kembali"},
        {"決定", "Pilih"},
        {"\x8c\x88\x92\xe8", "Pilih"},
        {"キャンセル", "Batal"},
        {"\x83\x4c\x83\x83\x83\x93\x83\x5a\x83\x8b", "Batal"},
        {"はい", "Ya"},
        {"\x82\xcd\x82\xa2", "Ya"},
        {"いいえ", "Tidak"},
        {"\x82\xa2\x82\xa2\x82\xa6", "Tidak"},
        {"終了しますか？", "Ingin keluar?"},
        {"\x8f\x49\x97\xb9\x82\xb5\x82\xdc\x82\xb7\x82\xa9\x81\x48", "Ingin keluar?"},
        {"Menu data could not be loaded", "Data menu tidak dapat dimuat"},
        {"Save/Load artwork unavailable", "Grafik Simpan/Muat tidak tersedia"},
        {"Saved snapshot", "Data tersimpan"},
        {"Saved data", "Data tersimpan"},
        {"No Data", "Tidak ada data"},
        {"Back", "Kembali"},
        {"SAVE", "SIMPAN"},
        {"LOAD", "MUAT"},
        {"CONFIG", "PENGATURAN"},
        {"TITLE", "JUDUL"},
        {"END", "KELUAR"},
        {"QUIT", "KELUAR"},
        {"AUTO", "OTOMATIS"},
        {"NEW", "TERBARU"},
        {"QLOAD", "MUAT CEPAT"},
        {"QSAVE", "SIMPAN CEPAT"},
        {"LOG", "CATATAN"},
        {"BACKLOG", "CATATAN"},
        {"SKIP", "LEWATI"},
        // Story/chapter titles
        {"学生特権", "Hak Istimewa Pelajar"},
        {"\x8a\x77\x90\xb6\x93\xc1\x8c\xa0", "Hak Istimewa Pelajar"},
        {"秘されしモノ", "Sesuatu yang Tersembunyi"},
        {"\x94\xe9\x82\xb3\x82\xea\x82\xb5\x83\x82\x83\x6d", "Sesuatu yang Tersembunyi"},
        {"願いの軌跡", "Jejak Harapan"},
        {"\x8a\xe8\x82\xa2\x82\xcc\x8b\x4f\x90\xd5", "Jejak Harapan"},
        {"奇跡を願っても", "Meski Mengharap Keajaiban"},
        {"\x8a\xef\x90\xd5\x82\xf0\x8a\xe8\x82\xc1\x82\xc4\x82\xe0", "Meski Mengharap Keajaiban"},
        {"今この手の中の幸福", "Kebahagiaan di Tangan Ini Sekarang"},
        {"\x8d\xa1\x82\xb1\x82\xcc\x8e\xe8\x82\xcc\x92\x86\x82\xcc\x8d\x4b\x95\x9f", "Kebahagiaan di Tangan Ini Sekarang"},
        {"愛という幸福", "Kebahagiaan Bernama Cinta"},
        {"恋という奇跡", "Keajaiban Bernama Cinta"},
        {"変わるもの、変わらないもの", "Yang Berubah, Yang Tak Berubah"},
        {"世界で一番大切な人", "Orang Paling Berharga di Dunia"}
    };

    ui_translations_en = {
        {"◆タイトル名◆", "◆Title Name◆"},
        {"\x81\x9f\x83\x5e\x83\x43\x83\x67\x83\x8b\x96\xbc\x81\x9f", "◆Title Name◆"},
        {"実行エラー", "Execution Error"},
        {"\x8e\xc0\x8d\x73\x83\x47\x83\x89\x81\x5b", "Execution Error"},
        {"タイトル名なし", "Untitled"},
        {"\x83\x5e\x83\x43\x83\x67\x83\x8b\x96\xbc\x82\xc8\x82\xb5", "Untitled"},
        {"戻る", "Back"},
        {"\x96\xdf\x82\xe9", "Back"},
        {"決定", "Select"},
        {"\x8c\x88\x92\xe8", "Select"},
        {"キャンセル", "Cancel"},
        {"\x83\x4c\x83\x83\x83\x93\x83\x5a\x83\x8b", "Cancel"},
        {"はい", "Yes"},
        {"\x82\xcd\x82\xa2", "Yes"},
        {"いいえ", "No"},
        {"\x82\xa2\x82\xa2\x82\xa6", "No"},
        {"終了しますか？", "Do you want to quit?"},
        {"\x8f\x49\x97\xb9\x82\xb5\x82\xdc\x82\xb7\x82\xa9\x81\x48", "Do you want to quit?"}
    };

    ui_u16_id = {
        {u"No Data", u"Tidak ada data"},
        {u"Saved data", u"Data tersimpan"},
        {u"Saved snapshot", u"Data tersimpan"},
        {u"SAVE", u"SIMPAN"},
        {u"LOAD", u"MUAT"},
        {u"Back", u"Kembali"},
        {u"AUTO", u"OTOMATIS"},
        {u"NEW", u"BARU"},
        {u"QLOAD", u"M.CEPAT"},
        {u"CONFIG", u"PENGATURAN"},
        {u"TITLE", u"JUDUL"},
        {u"END", u"KELUAR"},
        {u"戻る", u"Kembali"},
        {u"決定", u"Pilih"},
        {u"キャンセル", u"Batal"},
        {u"はい", u"Ya"},
        {u"いいえ", u"Tidak"},
        {u"Save/Load artwork unavailable", u"Grafik Simpan/Muat tidak tersedia"},
        {u"Menu data could not be loaded", u"Data menu tidak dapat dimuat"}
    };

    ui_u16_en = {
        {u"戻る", u"Back"},
        {u"決定", u"Select"},
        {u"キャンセル", u"Cancel"},
        {u"はい", u"Yes"},
        {u"いいえ", u"No"}
    };
}
}  // namespace

bool configure_resources(const std::string& base, const std::string& overlay,
                         const std::string& encoding) {
    std::lock_guard<std::mutex> lock(resource_mutex);
    base_root = base.empty() ? fs::path() : absolute_path(base);
    overlay_root = overlay.empty() ? fs::path() : absolute_path(overlay);
    const auto ds_ver = overlay.empty() ? 0 : dalsegno_game_version(base);
    const auto dc3_ver = overlay.empty() || ds_ver ? 0 : dc3_game_version(base);
    overlay_dalsegno_version = is_dalsegno_base_version(ds_ver) ? ds_ver : dc3_ver;
    const bool compatible = dalsegno_overlay_matches(overlay_root, overlay_dalsegno_version);
    if (!compatible) overlay_root.clear();
    utf8_text = compatible && (folded(encoding) == "utf-8" || folded(encoding) == "utf8");
    resolutions.clear();
    init_builtin_ui_translations();
    if (!overlay_root.empty()) {
        std::string ov = folded(overlay);
        if (folded(overlay_root.filename().u8string()) == "jp_data") {
            current_language = Language::Japanese;
        } else if (ov.find("indonesian") != std::string::npos || ov.find("id_data") != std::string::npos ||
            ov.find("/id") != std::string::npos || ov.find("\\id") != std::string::npos) {
            current_language = Language::Indonesian;
        } else if (ov.find("english") != std::string::npos || ov.find("eng_data") != std::string::npos ||
                   ov.find("/en") != std::string::npos || ov.find("\\en") != std::string::npos) {
            current_language = Language::English;
        }
    } else {
        current_language = Language::Japanese;
    }
    return compatible;
}

std::string resolve_original_asset(const std::string& directory, const std::string& relative) {
    return case_path(absolute_path(directory), fs::u8path(relative)).u8string();
}

std::string resolve_asset(const std::string& requested) {
    if (requested.empty()) return {};
    std::lock_guard<std::mutex> lock(resource_mutex);
    const auto cached = resolutions.find(requested);
    if (cached != resolutions.end()) return cached->second;
    const auto path = absolute_path(requested);
    auto result = path;
    auto relative = path.lexically_relative(base_root);
    // lexical_relative is case-sensitive, whereas the original engine isn't.
    if (!base_root.empty()) {
        const auto prefix = folded(base_root.generic_u8string()) + '/';
        const auto full = path.generic_u8string();
        if (folded(full).compare(0, prefix.size(), prefix) == 0)
            relative = fs::u8path(full.substr(prefix.size()));
        else relative.clear();
    } else relative.clear();
    if (!relative.empty() && *relative.begin() != "..") {
        const std::string category = folded(relative.begin()->u8string());
        if (!overlay_root.empty() && (category == "grp" || category == "mes" || category == "movie")) {
            bool skip_overlay = false;
            if (category == "movie") {
                const auto rel_str = folded(relative.u8string());
                if (rel_str.find("op") != std::string::npos || rel_str.find("opening") != std::string::npos) {
                    skip_overlay = true;
                }
            }
            if (!skip_overlay) {
                const auto translated = case_path(overlay_root, relative);
                if (!translated.empty() && asset_file(translated) &&
                    (category != "mes" || !overlay_dalsegno_version ||
                     modern_mes_version(translated) == overlay_dalsegno_version)) {
                    const auto text = translated.u8string();
                    resolutions[requested] = text;
                    return text;
                }
            }
        }
        const auto original = case_path(base_root, relative);
        if (!original.empty()) result = original;
    } else {
        const auto found = case_path(path.root_path(), path.relative_path());
        if (!found.empty()) result = found;
    }
    const auto text = result.u8string();
    if (asset_file(result)) resolutions[requested] = text;
    return text;
}

bool asset_exists(const std::string& path) {
    return asset_file(std::filesystem::u8path(resolve_asset(path)));
}
bool read_asset(const std::string& path, std::vector<uint8_t>* bytes) {
    return read_asset_exact(resolve_asset(path), bytes);
}
bool read_asset_exact(const std::string& path, std::vector<uint8_t>* bytes) {
    bytes->clear();
    const auto resolved = fs::u8path(path);
    std::error_code error;
    const auto size = asset_length(resolved, error);
    if (bridge_path(resolved) && size > 128ull * 1024 * 1024) return false;
    if (error || size > bytes->max_size() || size > uintmax_t(std::numeric_limits<std::streamsize>::max())) return false;
    AssetInput in(resolved);
    if (!in) return false;
    bytes->resize(static_cast<size_t>(size));
    if (size == 0 || in.read(reinterpret_cast<char*>(bytes->data()), static_cast<std::streamsize>(size))) return true;
    bytes->clear();
    return false;
}
bool prefers_utf8_text() {
    std::lock_guard<std::mutex> lock(resource_mutex);
    return utf8_text;
}
bool decode_utf8(const std::string& bytes, std::u16string* output) {
    if (!output) return false;
    std::u16string result;
    for (size_t i = 0; i < bytes.size();) {
        const unsigned char lead = bytes[i++];
        uint32_t code = lead;
        int count = 0;
        if (lead < 0x80) count = 0;
        else if (lead >= 0xC2 && lead <= 0xDF) { count = 1; code &= 0x1F; }
        else if (lead >= 0xE0 && lead <= 0xEF) { count = 2; code &= 0x0F; }
        else if (lead >= 0xF0 && lead <= 0xF4) { count = 3; code &= 7; }
        else return false;
        if (i + count > bytes.size()) return false;
        for (int n = 0; n < count; ++n) {
            const unsigned char byte = bytes[i++];
            if ((byte & 0xC0) != 0x80) return false;
            code = (code << 6) | (byte & 63);
        }
        if ((count == 1 && code < 0x80) || (count == 2 && code < 0x800) ||
            (count == 3 && code < 0x10000) || code > 0x10FFFF ||
            (code >= 0xD800 && code <= 0xDFFF)) return false;
        if (code == 0xFEFF && result.empty()) continue;
        if (code <= 0xFFFF) result.push_back(char16_t(code));
        else { code -= 0x10000; result.push_back(char16_t(0xD800 + (code >> 10))); result.push_back(char16_t(0xDC00 + (code & 1023))); }
    }
    *output = std::move(result);
    return true;
}

void set_language(Language lang) {
    std::lock_guard<std::mutex> lock(resource_mutex);
    current_language = lang;
}

Language get_language() {
    std::lock_guard<std::mutex> lock(resource_mutex);
    return current_language;
}

bool is_latin() {
    return get_language() != Language::Japanese;
}

std::string translate_ui(const std::string& text) {
    std::lock_guard<std::mutex> lock(resource_mutex);
    init_builtin_ui_translations();
    if (current_language == Language::Indonesian) {
        auto it = ui_translations_id.find(text);
        if (it != ui_translations_id.end()) return it->second;
    } else if (current_language == Language::English) {
        auto it = ui_translations_en.find(text);
        if (it != ui_translations_en.end()) return it->second;
    }
    return text;
}

std::u16string translate_ui(const std::u16string& text) {
    std::lock_guard<std::mutex> lock(resource_mutex);
    init_builtin_ui_translations();
    if (current_language == Language::Indonesian) {
        auto it = ui_u16_id.find(text);
        if (it != ui_u16_id.end()) return it->second;
    } else if (current_language == Language::English) {
        auto it = ui_u16_en.find(text);
        if (it != ui_u16_en.end()) return it->second;
    }
    return text;
}

int romanized_face_id(const std::u16string& name) {
    if (name.empty()) return -1;
    std::string s;
    for (char16_t ch : name) {
        if (ch < 0x80) s.push_back(char(std::tolower(int(ch))));
        else return -2;
    }
    static const std::pair<const char*, int> table[] = {
        {"ichito", 0},
        {"arisu", 1},
        {"arisa", 2},
        {"nino", 3},
        {"sorane", 4},
        {"hiyori", 5},
        {"shiina", 6},
        {"miu", 7},
        {"chiyoko", 8},
        {"choco", 9},
        {"suginami", 10},
        {"kanata", 11},
        {"gen", 12},
        {"izumi", 13},
        {"kotori", 15},
        {"alice", 16},
        {"cheshi", 17},
        {"choeshi", 17},
        {"azusa", 18},
        {"lala", 19},
        {"lili", 20},
        {"lulu", 21},
        {"saki", 22},
        {"naoki", 23},
        {"naozumi", 23},
        {"yuji", 24},
        {"yuuji", 24},
        {"reiji", 24},
        {"towako", 25},
        {"mitsumi", 26},
        {"masayoshi", 27},
        {"kaho", 28},
        {"kasumi", 28},
    };
    for (const auto& entry : table) {
        if (s == entry.first) return entry.second;
    }
    return -2;
}

bool is_dc4_or_dc4ph_game(const std::string& data_dir) {
    if (data_dir.empty()) return false;
    auto dir = fs::u8path(data_dir).lexically_normal();
    if (!dir.has_filename()) dir = dir.parent_path();
    if (folded(dir.filename().u8string()) == "advdata") dir = dir.parent_path();
    const auto title = folded(dir.filename().u8string());
    for (const char* kirikiri : {"sweet harmony", "dc4_sh", "dc4sh", "fortunate departures", "dc4_fd", "dc4fd",
            u8"スイートハーモニー", u8"スウィートハーモニー", u8"フォーチュネイトデパーチャーズ"}) {
        if (title.find(kirikiri) != std::string::npos) return false;
    }
    if (title.find("d.c.4") != std::string::npos || title.find("da capo 4") != std::string::npos ||
        title.find("dc4") != std::string::npos || title.find("da capo iv") != std::string::npos) {
        return true;
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    for (const char* cand : {
        "/MES/dc4_kyo20190204a1.mes", "/mes/dc4_kyo20190204a1.mes",
        "/MES/dc4_start.mes", "/mes/dc4_start.mes",
        "/MES/dc4_sen20181213b.mes", "/mes/dc4_sen20181213b.mes",
        "/MES/dc4_asu20190506c.mes", "/mes/dc4_asu20190506c.mes"
    }) {
        if (asset_file(fs::u8path(data_dir + cand))) return true;
    }
    fs::path parent = fs::u8path(data_dir).parent_path();
    if (fs::exists(parent / "DC4PHDL.exe", ec) ||
        fs::exists(parent / "DC4PHLauncher.exe", ec) ||
        fs::exists(parent / "DC4.exe", ec)) {
        return true;
    }
    return false;
}

bool is_dc2pc_game(const std::string& data_dir) {
    if (data_dir.empty()) return false;
    const auto mes = case_path(absolute_path(data_dir), "MES");
    if (mes.empty()) return false;
    // Aisia and Erika have dedicated endings in Plus Communication.
    return asset_file(case_path(mes, "ed_ais.mes")) && asset_file(case_path(mes, "ed_erk.mes"));
}

static bool has_classic_mes_version(const fs::path& script, uint16_t expected) {
    AssetInput in(script, std::ios::binary | std::ios::ate);
    if (!in || in.tellg() < 8) return false;
    const auto size = in.tellg();
    in.seekg(0);
    unsigned char count_bytes[4];
    if (!in.read(reinterpret_cast<char*>(count_bytes), 4)) return false;
    const uint32_t count = uint32_t(count_bytes[0]) | (uint32_t(count_bytes[1]) << 8) |
        (uint32_t(count_bytes[2]) << 16) | (uint32_t(count_bytes[3]) << 24);
    const uint64_t offset = 4 + uint64_t(count) * 4;
    if (count > 0x100000 || offset + 2 > uint64_t(size)) return false;
    in.seekg(std::streamoff(offset));
    unsigned char version[2];
    return in.read(reinterpret_cast<char*>(version), 2) &&
           (unsigned(version[0]) | (unsigned(version[1]) << 8)) == expected;
}

bool is_dcpc_game(const std::string& data_dir) {
    if (data_dir.empty()) return false;
    const auto main = case_path(case_path(absolute_path(data_dir), "MES"), "main.mes");
    return has_classic_mes_version(main, kDcpcMesVersion);
}

bool is_dcws_game(const std::string& data_dir) {
    if (data_dir.empty()) return false;
    const auto main = case_path(case_path(absolute_path(data_dir), "MES"), "main.mes");
    return has_classic_mes_version(main, kDcwsMesVersion) ||
           has_classic_mes_version(main, kDcwsXmasMesVersion);
}

bool is_dcsv_game(const std::string& data_dir) {
    if (data_dir.empty()) return false;
    const auto main = case_path(case_path(absolute_path(data_dir), "MES"), "main.mes");
    return has_classic_mes_version(main, kDcsvMesVersion);
}

bool is_dcas_game(const std::string& data_dir) {
    if (data_dir.empty()) return false;
    const auto main = case_path(case_path(absolute_path(data_dir), "MES"), "main.mes");
    return has_classic_mes_version(main, kDcasMesVersion);
}

bool is_dc1_fandisk_game(const std::string& data_dir) {
    return is_dcws_game(data_dir) || is_dcsv_game(data_dir) || is_dcas_game(data_dir);
}

bool is_dc1_game(const std::string& data_dir) {
    return is_dcpc_game(data_dir) || is_dc1_fandisk_game(data_dir);
}

bool is_dc2fl_game(const std::string& data_dir) {
    if (data_dir.empty()) return false;
    const auto mes = case_path(absolute_path(data_dir), "MES");
    if (mes.empty()) return false;
    if (!asset_file(case_path(mes, "sce_sel.mes")) || !asset_file(case_path(mes, "sce_sel01.mes")))
        return false;
    return has_classic_mes_version(case_path(mes, "main.mes"), 0x9C69);
}

bool is_dc2sc_game(const std::string& data_dir) {
    if (data_dir.empty()) return false;
    const auto mes = case_path(absolute_path(data_dir), "MES");
    if (mes.empty()) return false;
    if (!asset_file(case_path(mes, "story_select.mes")) || !asset_file(case_path(mes, "scr_bgm.mes")))
        return false;
    AssetInput in(case_path(mes, "title_01.mes"), std::ios::binary | std::ios::ate);
    if (!in || in.tellg() < 8) return false;
    const auto size = in.tellg();
    in.seekg(0);
    unsigned char count_bytes[4];
    if (!in.read(reinterpret_cast<char*>(count_bytes), 4)) return false;
    const uint32_t count = uint32_t(count_bytes[0]) | (uint32_t(count_bytes[1]) << 8) |
        (uint32_t(count_bytes[2]) << 16) | (uint32_t(count_bytes[3]) << 24);
    const uint64_t offset = 4 + uint64_t(count) * 4;
    if (count > 0x100000 || offset + 2 > uint64_t(size)) return false;
    in.seekg(std::streamoff(offset));
    unsigned char version[2];
    return in.read(reinterpret_cast<char*>(version), 2) &&
           version[0] == 0x69 && version[1] == 0x3B;
}

static bool has_prefixed_file(const fs::path& dir, const char* prefix, const char* expected_ext) {
    if (bridge_path(dir)) {
        for (const auto& item : bridge_children(dir)) {
            if (item.filename().u8string().rfind(prefix, 0) == 0 && item.extension() == expected_ext) return true;
        }
        return false;
    }
    std::error_code ec;
    const size_t prefix_len = std::strlen(prefix);
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const auto name = folded(it->path().filename().u8string());
        if (name.size() < prefix_len || name.compare(0, prefix_len, prefix) != 0) continue;
        const auto ext = folded(it->path().extension().u8string());
        std::error_code status_error;
        if (ext == expected_ext && it->is_regular_file(status_error)) return true;
    }
    return false;
}

static bool has_dalsegno_in_future_files(const fs::path& root, const fs::path& mes) {
    const auto has_dsif_file = [](const fs::path& dir, const char* ext) {
        return has_prefixed_file(dir, "dsif", ext) || has_prefixed_file(dir, "ds_if", ext);
    };
    if (has_dsif_file(mes, ".mes") || has_dsif_file(root, ".exe")) return true;
    return folded(root.filename().u8string()) == "advdata" && has_dsif_file(root.parent_path(), ".exe");
}

uint32_t dalsegno_game_version(const std::string& data_dir) {
    if (data_dir.empty()) return 0;
    const auto root = absolute_path(data_dir);
    const auto mes = case_path(root, "MES");
    const auto main = mes.empty() ? 0 : modern_mes_version(case_path(mes, "main.mes"));
    if (main == kDalSegnoInFutureMesVersion) return main;
    if (has_dalsegno_in_future_files(root, mes)) return kDalSegnoInFutureMesVersion;
    if (is_dalsegno_base_version(main) && modern_mes_version(case_path(mes, "DS_1129B_CM.mes")) == main) return main;
    const auto path = folded(root.u8string());
    if (path.find("dsif") != std::string::npos || path.find("in future") != std::string::npos ||
        path.find("d.s. i.f.") != std::string::npos || path.find("d.s.i.f.") != std::string::npos)
        return kDalSegnoInFutureMesVersion;
    return 0;
}

bool is_dalsegno_in_future_game(const std::string& data_dir) {
    return dalsegno_game_version(data_dir) == kDalSegnoInFutureMesVersion;
}

bool is_dalsegno_game(const std::string& data_dir) {
    return is_dalsegno_base_version(dalsegno_game_version(data_dir));
}

uint32_t dc3_game_version(const std::string& data_dir) {
    if (data_dir.empty()) return 0;
    const auto root = absolute_path(data_dir);
    const auto mes = case_path(root, "MES");
    const auto main = mes.empty() ? 0 : modern_mes_version(case_path(mes, "main.mes"));
    if (is_dc3_version(main)) return main;
    const fs::path parent = folded(root.filename().u8string()) == "advdata" ? root.parent_path() : root;
    if (has_prefixed_file(mes, "dc3pp_", ".mes") || has_prefixed_file(parent, "dc3pp", ".exe"))
        return kDc3PpMesVersion;
    if (has_prefixed_file(mes, "wy_", ".mes") || has_prefixed_file(parent, "dc3wy", ".exe"))
        return kDc3WyMesVersion;
    if (has_prefixed_file(mes, "dd_", ".mes") || has_prefixed_file(parent, "dc3dd", ".exe"))
        return kDc3DdMesVersion;
    const auto path = folded(root.u8string());
    if (path.find("dc3pp") != std::string::npos || path.find("platinum partner") != std::string::npos)
        return kDc3PpMesVersion;
    if (path.find("dc3wy") != std::string::npos || path.find("with you") != std::string::npos)
        return kDc3WyMesVersion;
    if (path.find("dc3dd") != std::string::npos || path.find("dream days") != std::string::npos ||
        path.find("dreamdays") != std::string::npos)
        return kDc3DdMesVersion;
    return 0;
}

bool is_dc3pp_game(const std::string& data_dir) {
    return dc3_game_version(data_dir) == kDc3PpMesVersion;
}

bool is_dc3wy_game(const std::string& data_dir) {
    return dc3_game_version(data_dir) == kDc3WyMesVersion;
}

bool is_dc3dd_game(const std::string& data_dir) {
    return dc3_game_version(data_dir) == kDc3DdMesVersion;
}

bool is_dc3_game(const std::string& data_dir) {
    return dc3_game_version(data_dir) != 0;
}

bool is_kotori_song_movie(const std::string& asset) {
    if (asset.empty()) return false;
    std::string lower = asset;
    for (char& c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
    return (lower.find("kotori_uta") != std::string::npos ||
            lower.find("ktr_uta") != std::string::npos ||
            lower.find("ktr01") != std::string::npos ||
            lower.find("ktr02") != std::string::npos);
}

}  // namespace dc4


