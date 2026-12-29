#include "arisa32/scenario_titles.h"

#include "arisa32/asset_input.h"
#include "arisa32/mesfile.h"
#include "arisa32/mesopcode.h"
#include "arisa32/messtream.h"
#include "arisa32/resource.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <unordered_map>

namespace dc4 {
namespace {

std::string to_lower_ascii(std::string value) {
    for (char& ch : value) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return value;
}

bool is_sce_button_label(const std::string& lower) {
    if (lower.size() <= 3 || lower.rfind("sce", 0) != 0) return false;
    return std::all_of(lower.begin() + 3, lower.end(),
                       [](unsigned char ch) { return ch >= '0' && ch <= '9'; });
}

bool strip_prefix(std::string* text, const char* token, size_t len) {
    if (text->size() < len || text->compare(0, len, token, len) != 0) return false;
    text->erase(0, len);
    return true;
}

bool strip_suffix(std::string* text, const char* token, size_t len) {
    if (text->size() < len || text->compare(text->size() - len, len, token, len) != 0) return false;
    text->resize(text->size() - len);
    return true;
}

void trim_ascii_whitespace(std::string* text) {
    auto is_space = [](unsigned char ch) {
        return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
    };
    while (!text->empty() && is_space(static_cast<unsigned char>(text->front())))
        text->erase(text->begin());
    while (!text->empty() && is_space(static_cast<unsigned char>(text->back())))
        text->pop_back();
}

std::string clean_scenario_caption(std::string text) {
    strip_prefix(&text, "@s", 2);
    std::replace(text.begin(), text.end(), '$', ' ');
    bool changed = true;
    while (changed) {
        changed = false;
        trim_ascii_whitespace(&text);
        changed |= strip_prefix(&text, "\x81\x9F", 2);  // SJIS ◆
        changed |= strip_suffix(&text, "\x81\x9F", 2);
        changed |= strip_prefix(&text, "\xE2\x97\x86", 3);  // UTF-8 ◆
        changed |= strip_suffix(&text, "\xE2\x97\x86", 3);
        changed |= strip_prefix(&text, "\x81\x40", 2);  // SJIS fullwidth space
        changed |= strip_suffix(&text, "\x81\x40", 2);
        changed |= strip_prefix(&text, "\xE3\x80\x80", 3);  // UTF-8 fullwidth space
        changed |= strip_suffix(&text, "\xE3\x80\x80", 3);
    }
    // Only normalize ASCII underscores here; multi-byte captions (Shift-JIS
    // trail byte 0x5F or UTF-8) are normalized after charset decoding.
    const bool pure_ascii = std::all_of(text.begin(), text.end(), [](unsigned char ch) {
        return ch < 0x80;
    });
    if (pure_ascii) {
        const bool has_latin = std::any_of(text.begin(), text.end(), [](unsigned char ch) {
            return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
        });
        if (has_latin) std::replace(text.begin(), text.end(), '_', ' ');
    }
    trim_ascii_whitespace(&text);
    return text;
}

std::string normalize_script_stem(std::string raw) {
    std::replace(raw.begin(), raw.end(), '\\', '/');
    const size_t slash = raw.find_last_of('/');
    if (slash != std::string::npos) raw = raw.substr(slash + 1);
    raw = to_lower_ascii(std::move(raw));
    if (raw.size() > 4 && raw.compare(raw.size() - 4, 4, ".mes") == 0)
        raw.resize(raw.size() - 4);
    return raw;
}

std::filesystem::path find_mes_dir_ci(const std::filesystem::path& dir) {
    if (bridge_path(dir)) {
        for (const auto& candidate : {dir / "MES", dir / "AdvData" / "MES"})
            if (bridge_directory(candidate)) return candidate;
        return {};
    }
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return {};
    std::filesystem::path advdata;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_directory(ec)) continue;
        const std::string lower = to_lower_ascii(entry.path().filename().string());
        if (lower == "mes") return entry.path();
        if (lower == "advdata") advdata = entry.path();
    }
    if (advdata.empty()) return {};
    for (const auto& entry : std::filesystem::directory_iterator(advdata, ec)) {
        if (!entry.is_directory(ec)) continue;
        if (to_lower_ascii(entry.path().filename().string()) == "mes") return entry.path();
    }
    return {};
}

void extract_from_sce_file(const std::filesystem::path& path,
                           std::map<std::string, std::string>* out) {
    if (to_lower_ascii(path.extension().u8string()) != ".mes") return;
    const auto stem = to_lower_ascii(path.stem().u8string());
    if (stem.rfind("sce_", 0) != 0 || stem == "sce_end") return;
    MesFile mes;
    std::vector<uint8_t> bytes;
    if (!read_asset_exact(path.u8string(), &bytes) || !mes.load(bytes.data(), bytes.size())) return;

    std::unordered_map<std::string, std::string> label_to_caption;
    std::unordered_map<std::string, int> label_to_index;
    std::unordered_map<int, std::string> index_to_script;

    std::string active_button_label;
    std::string active_label;
    int pending_compare_index = -1;

    MesStream stream(mes);
    MesCommand raw;
    Opcode previous_op = Opcode::UNKNOWN;
    while (stream.next(&raw)) {
        const MesCommand cmd = mes_engine_command(raw);
        // Dearest Marriage uses 0x44 for scene captions. In classic D.C. II it denotes a choice.
        // Plus Harmony's 0x5D string is a caption only after CONTROL_CAPTION.
        const bool scene_caption = (raw.dc2dm && raw.op == 0x44) || (raw.classic_dc2() && raw.op == 0x45) ||
            (mes.version == 0x00ABB6 && raw.op == 0x5D && raw.kind == CmdKind::Str &&
             previous_op == Opcode::CONTROL_CAPTION);
        const auto op = scene_caption ? Opcode::CAPTION : cmd.opcode();
        previous_op = cmd.opcode();
        switch (op) {
        case Opcode::LIST_TAG:
        case Opcode::JUMP:
        case Opcode::ENTRY: {
            const std::string target = to_lower_ascii(cmd.str);
            if (is_sce_button_label(target)) active_button_label = target;
            break;
        }
        case Opcode::CAPTION: {
            if (active_button_label.empty()) break;
            const std::string caption = clean_scenario_caption(cmd.str);
            if (!caption.empty() && label_to_caption.find(active_button_label) == label_to_caption.end())
                label_to_caption.emplace(active_button_label, caption);
            active_button_label.clear();
            break;
        }
        case Opcode::LABEL:
            active_label = to_lower_ascii(cmd.str);
            active_button_label.clear();
            break;
        case Opcode::ASSIGN:
            if (is_sce_button_label(active_label) &&
                ((cmd.words[0] == 3 && cmd.words[1] == 4) ||
                 (cmd.words[0] == 99 && cmd.words[1] == 100)))
                label_to_index[active_label] = int(cmd.words[2]);
            break;
        case Opcode::COMPARE:
            if ((cmd.words[0] == 3 && cmd.words[1] == 4) ||
                (cmd.words[0] == 99 && cmd.words[1] == 100))
                pending_compare_index = int(cmd.words[2]);
            break;
        case Opcode::TRANSFER: {
            const std::string stem = normalize_script_stem(cmd.str);
            if (stem.empty()) break;
            if (pending_compare_index >= 0) {
                index_to_script[pending_compare_index] = stem;
                pending_compare_index = -1;
            } else if (is_sce_button_label(active_label)) {
                const auto found = label_to_caption.find(active_label);
                if (found != label_to_caption.end()) (*out)[stem] = found->second;
            }
            break;
        }
        default:
            break;
        }
    }

    for (const auto& entry : label_to_index) {
        const auto cap = label_to_caption.find(entry.first);
        const auto script = index_to_script.find(entry.second);
        if (cap == label_to_caption.end() || script == index_to_script.end()) continue;
        (*out)[script->second] = cap->second;
    }
}

}  // namespace

std::map<std::string, std::string> extract_overlay_scenario_titles(const std::string& overlay_dir) {
    std::map<std::string, std::string> titles;
    if (overlay_dir.empty()) return titles;
    const auto mes_dir = find_mes_dir_ci(std::filesystem::u8path(overlay_dir));
    if (mes_dir.empty()) return titles;
    if (bridge_path(mes_dir)) {
        for (const auto& path : bridge_children(mes_dir)) extract_from_sce_file(path, &titles);
        return titles;
    }

    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(mes_dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        extract_from_sce_file(entry.path(), &titles);
    }
    return titles;
}

}  // namespace dc4
