#include "arisa32/scene.h"
#include "arisa32/resource.h"
#include "arisa32/asset_input.h"
#include "arisa32/bgm.h"
#include "arisa32/mem_safe.h"
#include "arisa32/save_paths.h"
#include "dc2ty_scenario_titles.h"

#include <cmath>
#include <algorithm>
#include <charconv>
#include <ctime>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <optional>
#include <sstream>
#include <stdexcept>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace dc4scene {
namespace {
constexpr size_t kMaxSave = 2 * 1024 * 1024;
constexpr uint32_t kDcpcSpriteSnapshotVersion = 17;
constexpr uint32_t kDcpcPanSnapshotVersion = 18;
constexpr uint32_t kDcpcPetalSnapshotVersion = 19;
constexpr uint32_t kDcpcStorySnapshotVersion = 20;
constexpr uint32_t kDcpcSnapshotVersion = 21;
constexpr char kMagic[8] = {'D','C','4','S','A','V','E','\0'};
constexpr char kCompanionMagic[8] = {'A','R','I','S','A','P','C','\0'};
constexpr char kDalSegnoProfileMagic[8] = {'A','R','I','S','A','D','S','\0'};
constexpr size_t kDcpcSystemDataSize = 1748;
constexpr size_t kDc1FdSystemDataSize = 0x714;
constexpr size_t kDcasSystemDataSize = 0x724;
constexpr size_t kDcasSystemClearCount = 13;
constexpr size_t kDcpcSystemGivenNameOffset = 0x5C;
constexpr size_t kDcpcSystemGivenNameFieldSize = 20;
constexpr std::string_view kDcpcJapaneseGivenName = "\x8F\x83\x88\xEA";
constexpr size_t kDcpcSystemRoutesOffset = 0x70;
constexpr size_t kDcpcSystemVoiceOffset = 0xC5;
constexpr size_t kDcpcSystemCgOffset = 0xD4;
constexpr size_t kDcpcSystemReplayOffset = 0x2D4;
constexpr size_t kDc1FdSystemCgCount = 500;
constexpr size_t kDc1FdSystemReplayOffset = 0x2C8;
constexpr int kDalSegnoSettings[] = {5,7,8,9,10,11,12,14,15,26,27,28,29,30,190,194,
    197,198,199,200,201,202,203,205,206,207,208,209,210,211,212,213,214,218,221,222,225,237};
constexpr std::pair<int,size_t> kDalSegnoNativeSettings[] = {
    {5,0x48},{7,0x3C},{8,0x44},{9,0x4C},{10,0x24},{11,0x18},{12,0x2C},{14,0x34},{15,0x40},
    {26,4},{28,0x14},{29,0xC},{30,0x20},{237,0x50},{214,0x54},{213,0x60},{212,0x64},
    {211,0x68},{210,0x6C},{209,0x70},{208,0x5C},{207,0x58},{206,0x74},{205,0x80},
    {203,0x78},{225,0x7C},{202,0x88},{201,0x8C},{200,0x90},{199,0x150},{198,0x154},{197,0x158},{194,0x94},{190,0x78}};
int dalsegno_profile_bank_size(int bank) {
    switch (bank) {
    case 93: return 20;
    case 94: case 95: return 51;
    case 96: return 400;
    case 97: return 1200;
    case 98: return 650;
    case 100: return 150;
    default: return 0;
    }
}
uint64_t checksum(const std::vector<uint8_t>& bytes) {
    uint64_t value = 14695981039346656037ull;
    for (uint8_t b : bytes) { value ^= b; value *= 1099511628211ull; }
    return value;
}
struct Writer {
    std::vector<uint8_t> bytes;
    void u64(uint64_t value) { for (int i = 0; i < 8; ++i) bytes.push_back(uint8_t(value >> (i * 8))); }
    void u32(uint32_t value) { for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(value >> (i * 8))); }
    void number(double value) { uint64_t bits; std::memcpy(&bits, &value, 8); u64(bits); }
    void flag(bool value) { bytes.push_back(value ? 1 : 0); }
    void str(const std::string& value) {
        if (value.size() > 65536) throw std::runtime_error("save string too large");
        u32(uint32_t(value.size())); bytes.insert(bytes.end(), value.begin(), value.end());
    }
};
struct Reader {
    const std::vector<uint8_t>& bytes;
    size_t at = 0;
    void need(size_t count) const { if (at > bytes.size() || count > bytes.size() - at) throw std::runtime_error("truncated save"); }
    uint64_t u64() { need(8); uint64_t value = 0; for (int i = 0; i < 8; ++i) value |= uint64_t(bytes[at++]) << (i * 8); return value; }
    uint32_t u32() { need(4); uint32_t value = 0; for (int i = 0; i < 4; ++i) value |= uint32_t(bytes[at++]) << (i * 8); return value; }
    int32_t integer() { uint32_t bits = u32(); int32_t result; std::memcpy(&result, &bits, 4); return result; }
    double number() { uint64_t bits = u64(); double value; std::memcpy(&value, &bits, 8); if (!std::isfinite(value)) throw std::runtime_error("invalid save number"); return value; }
    bool flag() { need(1); const auto value = bytes[at++]; if (value > 1) throw std::runtime_error("invalid save flag"); return value != 0; }
    uint32_t count(uint32_t limit) { const auto value = u32(); if (value > limit) throw std::runtime_error("save collection too large"); return value; }
    std::string str(size_t limit = 65536) {
        size_t size = count(uint32_t(limit)); need(size);
        std::string value(reinterpret_cast<const char*>(bytes.data() + at), size); at += size;
        if (value.find('\0') != std::string::npos) throw std::runtime_error("embedded NUL in save string");
        return value;
    }
};
std::vector<uint8_t> pack_snapshot(uint32_t version, const std::vector<uint8_t>& payload) {
    if (payload.size() > kMaxSave) throw std::runtime_error("save exceeds size limit");
    Writer out;
    out.bytes.insert(out.bytes.end(), kMagic, kMagic + 8);
    out.u32(version);
    out.u32(uint32_t(payload.size()));
    out.u64(checksum(payload));
    out.bytes.insert(out.bytes.end(), payload.begin(), payload.end());
    return std::move(out.bytes);
}

bool resource_name(const std::string& name, bool allow_separator = true) {
    if (name.empty() || name.size() > 255 || name.find(':') != std::string::npos ||
        name.find("..") != std::string::npos || name[0] == '/' || name[0] == '\\') return false;
    if (!allow_separator && name.find_first_of("/\\") != std::string::npos) return false;
    return true;
}
constexpr int kDcpcMonthStarts[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365};

bool dcpc_valid_date(int month, int day, bool leap = false) {
    return month >= 1 && month <= 12 && day >= 1 &&
           day <= kDcpcMonthStarts[month] - kDcpcMonthStarts[month - 1] + (month == 2 && leap);
}

int dcpc_weekday(int month, int day) {
    return (kDcpcMonthStarts[month - 1] + day + 1) % 7;
}

std::pair<int, int> parse_mmdd_at(std::string_view text, size_t offset) {
    if (text.size() < offset + 4) return {};
    for (size_t i = 0; i < 4; ++i) {
        if (text[offset + i] < '0' || text[offset + i] > '9') return {};
    }
    const int month = 10 * (text[offset] - '0') + (text[offset + 1] - '0');
    const int day = 10 * (text[offset + 2] - '0') + (text[offset + 3] - '0');
    return dcpc_valid_date(month, day) ? std::make_pair(month, day) : std::pair<int, int>{};
}

std::pair<int, int> dcpc_script_date(const std::string& script) {
    const auto slash = script.find_last_of("/\\");
    const std::string_view base = slash == std::string::npos
        ? std::string_view(script) : std::string_view(script).substr(slash + 1);
    if (const auto direct = parse_mmdd_at(base, 0); direct.first) return direct;
    // DCSV.EXE 0x407A21: ms_<route>_<MMDD>_<seq> (optional '_' after 5th char).
    if (base.size() >= 9 && (base[0] == 'm' || base[0] == 'M') &&
        (base[1] == 's' || base[1] == 'S') && base[2] == '_') {
        size_t pos = 5;
        if (pos < base.size() && base[pos] == '_') ++pos;
        if (const auto dcsv = parse_mmdd_at(base, pos); dcsv.first) return dcsv;
    }
    // DCAS: as_<route3>_<MMDD>_<seq> (e.g. as_ktr_0318_01, as_izm_0319_01).
    if (base.size() >= 11 && (base[0] == 'a' || base[0] == 'A') &&
        (base[1] == 's' || base[1] == 'S') && base[2] == '_' && base[6] == '_') {
        if (const auto dcas = parse_mmdd_at(base, 7); dcas.first) return dcas;
    }
    // DCWS fallback: <route>_<MMDD>_<seq> (e.g. f_1221_a).
    if (base.size() >= 6 && std::isalpha(static_cast<unsigned char>(base[0])) && base[1] == '_') {
        if (const auto dcws = parse_mmdd_at(base, 2); dcws.first) return dcws;
    }
    return {};
}

std::u16string fullwidth_digits(int value) {
    std::u16string digits;
    for (char digit : std::to_string(value)) digits += char16_t(u'０' + digit - '0');
    return digits;
}

std::u16string dcpc_story_date(int month, int day, int weekday) {
    constexpr char16_t weekdays[] = u"日月火水木金土";
    if (!dcpc_valid_date(month, day) || weekday < 0 || weekday >= 7) return {};
    return fullwidth_digits(month) + u"月" + fullwidth_digits(day) + u"日（" + weekdays[weekday] + u"）";
}

// DCWS.EXE 0x407140: full-width <month>月<day> without trailing 日 or weekday.
std::u16string dcws_story_date(int month, int day) {
    if (!dcpc_valid_date(month, day)) return {};
    return fullwidth_digits(month) + u"月" + fullwidth_digits(day);
}
constexpr size_t kDcpcNativeSize = 0x1F44;
constexpr size_t kDcpcNativeBgm = 0x484;
constexpr size_t kDcpcNativeSe = 0x488;
constexpr size_t kDcpcNativePc = 0x48C;
constexpr size_t kDcpcNativeLabel = 0x490;
constexpr size_t kDcpcNativeHistoryLength = 0x494;
constexpr size_t kDcpcNativeStop = 0x498;
constexpr size_t kDcpcNativeHistory = 0x49C;
constexpr size_t kDcpcNativeVariables = 0xC6C;
constexpr size_t kDcpcStoryDate = 0xFF0;
constexpr size_t kDcpcNativeIcon = 0x1004;
constexpr size_t kDcpcNativeTimestamp = 0x1005;
constexpr size_t kDcpcHistoryLimit = (kDcpcNativeVariables - kDcpcNativeHistory) / 2;
constexpr size_t kDcpcNativeBackgroundPosition = 0x1134;
constexpr size_t kDcpcNativeSpritePosition = 0x113C;
constexpr size_t kDcpcNativePendingPosition = 0x114C;
constexpr size_t kDcpcNativeChipCount = 0x115C;
constexpr size_t kDcpcNativeChips = 0x1160;
constexpr size_t kDcpcNativePetals = 0x1F2C;
constexpr size_t kDcpcNativePetalDensity = 0x1F34;
constexpr size_t kDcpcChipLimit = 60;
constexpr size_t kDcpcNameSize = 128;
constexpr int kDcpcStorySheets[] = {1, 2, 3};

enum class DcpcStop : int32_t { Checkpoint = -1, Dialogue = 7, Choice = 9 };

struct StoryButtonLayout {
    uint32_t start = 0, resume = 0;
    int checkpoint = -1;
    std::array<std::string, 3> sheets;
};

// Only the story maps and alarm selectors use this form of input. Title,
// configuration and gallery menus also wait on 0x0A and must stay transient.
std::optional<StoryButtonLayout> story_button_layout(const dc4::MesFile& mes, const std::string& script,
                                                     uint32_t pc, int native_checkpoint = -1) {
    const bool dcpc = mes.dialect == dc4::MesDialect::DCPC;
    if (!dcpc && !mes.dc2pc_story_controls) return {};
    const auto name = dc4::save_lower(script);
    if (dcpc) {
        const bool map = name.size() == 12 && name.rfind("map", 0) == 0 && parse_mmdd_at(name, 3).first &&
                         (name[7] == 'b' || name[7] == 'c');
        const bool alarm = parse_mmdd_at(name, 0).first && name.compare(4, 3, "d_f") == 0;
        if (!map && !alarm) return {};
    } else if (name != "kimo_kko.mes" && name != "kimo_nnk.mes" && name.rfind("meza_", 0) != 0) return {};

    dc4::MesStream scan(mes);
    dc4::MesCommand c;
    StoryButtonLayout layout;
    int marker = -1;
    while (scan.next(&c)) {
        if (native_checkpoint < 0 && scan.pos() > pc) break;
        if (c.op == 0x04) marker = c.p1 | (c.p2 << 8);
        if (dcpc && c.op == 0x1B) layout.checkpoint = marker;
        if (!dcpc && c.op >= 0x31 && c.op <= 0x33) layout.sheets[c.op - 0x31] = c.str;
        if (c.op == 0x17 && marker >= 0) layout.start = c.pos;
        if (c.op != 0x0A || !layout.start) continue;
        const bool match = native_checkpoint < 0 ? scan.pos() == pc : native_checkpoint == layout.checkpoint;
        if (match && c.p1 == 0 && (!dcpc || layout.checkpoint >= 0)) {
            layout.resume = scan.pos();
            return layout;
        }
        layout.start = 0;
    }
    return {};
}

struct DcpcResume {
    uint32_t native_pc = 0;
    uint32_t vm_pc = 0;
    std::string speaker, line;
    std::vector<dc4::MesChoice> choices;
};

DcpcResume dcpc_resume(const dc4::MesFile& mes, int label, DcpcStop stop) {
    if (label < 0 || size_t(label) >= mes.labels.size())
        throw std::runtime_error("invalid D.C.P.C. save label");
    dc4::MesStream stream(mes);
    stream.seek(mes.labels[size_t(label)].offset);
    dc4::MesCommand command;
    const auto read = [&]() {
        if (!stream.next(&command)) throw std::runtime_error("truncated D.C.P.C. checkpoint");
        return command.op;
    };
    DcpcResume resume;
    switch (stop) {
    case DcpcStop::Checkpoint:
        if (read() != 0x1B) break;
        resume.native_pc = stream.pos();
        if (read() != 0x3B) break;
        resume.vm_pc = stream.pos();
        return resume;
    case DcpcStop::Dialogue:
        read();
        if (command.op == 0x35) read();
        if (command.op == 0x4B) {
            resume.speaker = std::move(command.str);
            read();
        }
        if (command.op != 0x4C) break;
        resume.line = std::move(command.str);
        resume.vm_pc = stream.pos();
        if (read() != 0x07) break;
        resume.native_pc = stream.pos();
        return resume;
    case DcpcStop::Choice:
        if (read() != 0x08) break;
        while (read() == 0x45 && resume.choices.size() < 16) {
            auto label_name = std::move(command.str);
            if (read() != 0x4D) break;
            resume.choices.push_back({std::move(label_name), std::move(command.str)});
        }
        if (command.op != 0x09 || resume.choices.empty()) break;
        resume.native_pc = resume.vm_pc = stream.pos();
        return resume;
    }
    throw std::runtime_error("D.C.P.C. save label does not match its checkpoint");
}

std::optional<DcpcResume> dcpc_dialogue_before_choice(const dc4::MesFile& mes,
                                                      const std::vector<uint16_t>& history) {
    for (auto label = history.rbegin(); label != history.rend(); ++label) {
        try {
            return dcpc_resume(mes, *label & 0x7FFF, DcpcStop::Dialogue);
        } catch (const std::runtime_error&) {
        }
    }
    return std::nullopt;
}

std::optional<DcpcResume> dcpc_dialogue_at_position(const dc4::MesFile& mes, uint32_t position, int label) {
    if (label >= 0) {
        try {
            auto resume = dcpc_resume(mes, label, DcpcStop::Dialogue);
            if (resume.vm_pc == position) return resume;
        } catch (const std::runtime_error&) {
        }
    }
    dc4::MesStream scan(mes);
    dc4::MesCommand command;
    DcpcResume resume;
    while (scan.pos() < position && scan.next(&command)) {
        if (command.op == 0x4B) resume.speaker = std::move(command.str);
        if (command.op != 0x4C) continue;
        if (scan.pos() == position) {
            resume.line = std::move(command.str);
            return resume;
        }
        resume.speaker.clear();
    }
    return std::nullopt;
}

void dcpc_put_integer(std::vector<uint8_t>& bytes, size_t at, int32_t value) {
    for (int i = 0; i < 4; ++i) bytes[at + i] = uint8_t(uint32_t(value) >> (8 * i));
}

std::string dcpc_read_name(const std::vector<uint8_t>& bytes, size_t at) {
    const auto begin = bytes.begin() + at;
    const auto end = std::find(begin, begin + kDcpcNameSize, 0);
    const std::string name(begin, end);
    if (end == begin + kDcpcNameSize || (!name.empty() && !resource_name(name)))
        throw std::runtime_error("invalid D.C.P.C. save resource");
    return name;
}

void dcpc_put_name(std::vector<uint8_t>& bytes, size_t at, const std::string& name) {
    if (name.empty()) return;
    if (name.size() >= kDcpcNameSize || !resource_name(name))
        throw std::runtime_error("invalid D.C.P.C. save resource");
    std::copy(name.begin(), name.end(), bytes.begin() + at);
}

constexpr size_t kDc1FdNativeSize = 0x292C;
constexpr size_t kDcasNativeSize = 0x2944;
constexpr size_t kDc1FdNativeDcwsBadge = 0x11EE;
constexpr size_t kDc1FdNativeDcwsDate = 0x1252;
constexpr size_t kDc1FdNativeStoryDate = 0x1374;
constexpr size_t kDc1FdNativeIcon = 0x1388;
constexpr size_t kDc1FdNativeTimestamp = 0x1389;

void stamp_native_timestamp(std::vector<uint8_t>& bytes, size_t offset) {
    const auto now = std::time(nullptr);
    std::tm date{};
#ifdef _WIN32
    if (localtime_s(&date, &now)) return;
#else
    if (!localtime_r(&now, &date)) return;
#endif
    const std::array<uint8_t, 5> fields{uint8_t(date.tm_mon + 1), uint8_t(date.tm_mday),
        uint8_t(date.tm_hour), uint8_t(date.tm_min), uint8_t(date.tm_year - 100)};
    std::copy(fields.begin(), fields.end(), bytes.begin() + offset);
}

void dcpc_stamp(std::vector<uint8_t>& bytes) {
    stamp_native_timestamp(bytes, kDcpcNativeTimestamp);
}

bool dcpc_native_record(const std::vector<uint8_t>& bytes) {
    return bytes.size() == kDcpcNativeSize && Reader{bytes}.u32() == 1;
}

bool dc1_fandisk_native_record(const std::vector<uint8_t>& bytes) {
    return (bytes.size() == kDc1FdNativeSize || bytes.size() == kDcasNativeSize) &&
           Reader{bytes}.u32() == 1;
}

std::u16string format_native_timestamp(const std::vector<uint8_t>& bytes, size_t offset) {
    const auto* fields = bytes.data() + offset;
    const int year = 2000 + fields[4], month = fields[0], day = fields[1];
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    if (!dcpc_valid_date(month, day, leap) || fields[2] > 23 || fields[3] > 59) return {};
    char stamp[32]{};
    const int length = std::snprintf(stamp, sizeof(stamp), "%04d %02d/%02d %02d:%02d",
                                    year, month, day, int(fields[2]), int(fields[3]));
    return std::u16string(stamp, stamp + length);
}

std::u16string dcpc_save_timestamp(const std::vector<uint8_t>& bytes) {
    return format_native_timestamp(bytes, kDcpcNativeTimestamp);
}

struct NativeSystemLayout {
    size_t size = 0;
    size_t bank100 = 0, bank96 = 0, bank97 = 0, bank98 = 0;
    size_t bank93 = 0, bank95 = 0;
    size_t shifted_from_78 = 0; // DC3WY/DC3DD insert var(99, 190) at +0x78, shifting +0x78..+0x94 by +4.
    size_t tail_199 = 0;        // Offset of var(99, 199); 198 = +4, 197 = +8.
};

NativeSystemLayout native_system_layout(uint32_t version) {
    if (dc4::is_dalsegno_base_version(version))
        return {0x4D18, 0xB8, 0x160, 0x2F0, 0x7A0, 0x44C8, 0x4520, 0, 0x150};
    if (dc4::is_dc3wy_version(version))
        return {0x4D20, 0xC0, 0x168, 0x2F8, 0x7A8, 0x44D0, 0x4528, 4, 0x158};
    if (dc4::is_dc3dd_version(version))
        return {0x536C, 0xCC, 0x174, 0x304, 0x7B4, 0x4B1C, 0x4B74, 4, 0x164};
    return {};
}

// Resolves a bank-99 setting offset in system.dat for DSAO, DC3WY, and DC3DD.
size_t native_setting_offset(const NativeSystemLayout& layout, int index, size_t base_offset) {
    if (index == 199) return layout.tail_199;
    if (index == 198) return layout.tail_199 ? layout.tail_199 + 4 : 0;
    if (index == 197) return layout.tail_199 ? layout.tail_199 + 8 : 0;
    if (index == 190) return layout.shifted_from_78 ? 0x78 : 0;
    if (base_offset >= 0x78 && base_offset <= 0x94) return base_offset + layout.shifted_from_78;
    return base_offset;
}

struct NativeSlotLayout {
    size_t size = 0;
    size_t checkpoint = 0, banks = 0, date = 0;
    size_t records = 0, record_count = 0, record_stride = 0;
    size_t priority_off = 0, active_flag_off = 0;
    int screen_w = 1280, screen_h = 720;
    size_t bgm = 0, se = 0, se_flag = 0;
    size_t preview = 0, speaker = 0, preview2 = 0;
    size_t given = 0, family = 0, tail_flag = 0;
};

NativeSlotLayout native_slot_layout(uint32_t version) {
    if (dc4::is_dalsegno_base_version(version)) {
        return {0x11AF8, 0x83C, 0x4318, 0x4566, 0x4C4C, 120, 0x1B0, 0x1A8, 0x1AC,
                1280, 720, 0x780, 0x7A8, 0x828, 0x117F8, 0x118FC, 0x119F4, 0x116E0, 0x116F4, 0x1173C};
    }
    if (dc4::is_dc3wy_version(version)) {
        return {0x12C40, 0x89C, 0x4378, 0x45C6, 0x4CC0, 120, 0x1D4, 0x1B8, 0x1BC,
                1024, 576, 0x7E0, 0x808, 0x888, 0x1293C, 0x12A40, 0x12B3C, 0, 0, 0};
    }
    if (dc4::is_dc3dd_version(version)) {
        return {0x1531C, 0xA74, 0x4550, 0x479E, 0x4E98, 130, 0x1EC, 0x1D0, 0x1D4,
                1024, 576, 0x9B8, 0x9E0, 0xA60, 0x1498C, 0x14A90, 0x14B90, 0, 0, 0};
    }
    return {};
}

struct DsCheckpoint {
    uint32_t resume, id, index, pc;
    explicit DsCheckpoint(const std::vector<uint8_t>& bytes, size_t offset = 0x83C) {
        Reader in{bytes, offset};
        resume = in.u32(); id = in.u32(); index = in.u32(); pc = in.u32();
    }
};
bool dalsegno_save_position(const dc4::MesFile& mes, const DsCheckpoint& position, bool empty_dialogue,
                           bool* automatic_save) {
    const auto [resume, id, index, pc] = position;
    dc4::MesStream scan(mes);
    dc4::MesCommand command;
    if (resume < pc || resume > mes.code.size()) return false;
    bool automatic = false, text_boundary = false, in_checkpoint = false;
    while (scan.pos() < resume && scan.next(&command)) {
        const auto engine_op = dc4::mes_engine_command(command).opcode();
        if (command.op == 3) {
            const bool offset_ok = index < mes.labels.size() &&
                (mes.labels[index].offset == scan.pos() ||
                 ((dc4::is_dc3wy_version(mes.version) || dc4::is_dc3dd_version(mes.version)) &&
                  mes.labels[index].offset == command.pos));
            in_checkpoint = offset_ok && mes.labels[index].id == id &&
                (unsigned(command.p1) | unsigned(command.p2) << 8) == index;
            text_boundary = in_checkpoint && (pc == scan.pos() || pc == command.pos);
        }
        if (command.pos == pc && command.kind == dc4::CmdKind::Text &&
            engine_op != dc4::Opcode::SPEAKER && in_checkpoint)
            text_boundary = true;
        if (engine_op == dc4::Opcode::CHECKPOINT && command.pos + command.size == resume) automatic = true;
    }
    // Native automatic saves retain the previous dialogue's table fields.
    automatic = automatic && empty_dialogue && pc == resume;
    if (automatic_save) *automatic_save = automatic;
    return (text_boundary || automatic) && scan.pos() == resume;
}

// A translation can change string lengths. Anchor the two streams at the same
// label and accept only corresponding command boundaries up to the saved PC.
bool map_dalsegno_offset(const dc4::MesFile& from, const dc4::MesFile& to, uint32_t offset, uint32_t* result) {
    if (from.version != to.version || offset > from.code.size()) return false;
    dc4::MesStream source(from), target(to);
    size_t anchor = from.labels.size();
    for (size_t i = 0; i < from.labels.size(); ++i) {
        if (from.labels[i].offset <= offset &&
            (anchor == from.labels.size() || from.labels[i].offset > from.labels[anchor].offset)) anchor = i;
    }
    if (anchor < from.labels.size()) {
        if (anchor >= to.labels.size() || from.labels[anchor].id != to.labels[anchor].id) return false;
        source.seek(from.labels[anchor].offset);
        target.seek(to.labels[anchor].offset);
    }
    dc4::MesCommand a, b;
    while (source.pos() < offset) {
        if (!source.next(&a) || !target.next(&b) || a.op != b.op) return false;
        if (a.kind != dc4::CmdKind::Text && (a.size != b.size ||
            !std::equal(from.code.begin()+a.pos, from.code.begin()+source.pos(), to.code.begin()+b.pos))) return false;
    }
    if (source.pos() != offset || target.pos() > to.code.size()) return false;
    *result = target.pos();
    return true;
}
bool valid_saved_chip(const UiChip& chip) {
    if (chip.w<0 || chip.w>16384 || chip.h<0 || chip.h>16384 || chip.sheet<0 || chip.sheet>255) return false;
    for (int value:{chip.dst_x,chip.dst_y,chip.src_x,chip.src_y})
        if (value < -65535 || value > 65535) return false;
    return true;
}
void atomic_write(const std::filesystem::path& target, const std::vector<uint8_t>& bytes) {
    auto temporary = target;
    temporary += ".tmp";
    if (!target.parent_path().empty()) std::filesystem::create_directories(target.parent_path());
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    if (!file) throw std::runtime_error("cannot create save: " + temporary.string());
    file.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    file.flush();
    if (!file) throw std::runtime_error("cannot write complete save");
    file.close();
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("cannot replace save (Windows error " + std::to_string(GetLastError()) + ")");
#else
    std::filesystem::rename(temporary, target);
#endif
}
void write_pc_companion(const std::filesystem::path& companion_path, const std::vector<uint8_t>& native,
                        const std::vector<uint8_t>& snapshot) {
    Writer companion;
    companion.bytes.insert(companion.bytes.end(), kCompanionMagic, kCompanionMagic + 8);
    companion.u64(checksum(native));
    companion.bytes.insert(companion.bytes.end(), snapshot.begin(), snapshot.end());
    atomic_write(companion_path, companion.bytes);
}

void write_pc_pair(const std::filesystem::path& target, const std::vector<uint8_t>& native,
                   const std::vector<uint8_t>& snapshot, bool ds = false) {
    const auto companion_path = ds ? target.parent_path() / (target.stem().string() + ".arisa.dat")
                                   : std::filesystem::path(target.string() + ".arisa");
    write_pc_companion(companion_path, native, snapshot);
    atomic_write(target, native);
}

bool unpack_pc_companion(const std::vector<uint8_t>& native, const std::vector<uint8_t>& companion,
                         std::vector<uint8_t>* snapshot) {
    if (companion.size() < 40 || std::memcmp(companion.data(), kCompanionMagic, 8) != 0) return false;
    Reader binding{companion, 8};
    if (binding.u64() != checksum(native)) return false;
    snapshot->assign(companion.begin() + 16, companion.end());
    return true;
}

bool read_bytes(const std::string& path, std::vector<uint8_t>* bytes) {
    dc4::AssetInput file(path, std::ios::binary | std::ios::ate);
    if (!file) return false;
    const auto size = file.tellg();
    if (size < 8 || size > std::streamoff(kMaxSave + 64)) return false;
    bytes->assign(size_t(size), 0); file.seekg(0);
    return bool(file.read(reinterpret_cast<char*>(bytes->data()), size));
}
bool load_ds_script(const std::string& root, const std::string& script, uint32_t version, dc4::MesFile* mes) {
    const auto path = dc4::resolve_original_asset(root, "MES/" + script);
    std::vector<uint8_t> source;
    return !path.empty() && read_bytes(path, &source) && mes->load(source.data(), source.size()) &&
           mes->version == version;
}

bool resolve_ds_checkpoint(const std::string& data, const std::string& script, const dc4::MesFile& active,
                           DsCheckpoint* checkpoint, bool empty, bool* automatic) {
    const auto translate = [&](const dc4::MesFile& source) {
        DsCheckpoint mapped = *checkpoint;
        if (!dalsegno_save_position(source, mapped, empty, nullptr) ||
            !map_dalsegno_offset(source, active, checkpoint->pc, &mapped.pc) ||
            !map_dalsegno_offset(source, active, checkpoint->resume, &mapped.resume) ||
            !dalsegno_save_position(active, mapped, empty, automatic)) return false;
        *checkpoint = mapped;
        return true;
    };
    // Arisa32 writes native slots in the original PC script's coordinates.
    dc4::MesFile source;
    const auto original = dc4::resolve_original_asset(data, "MES/" + script);
    if (original != dc4::resolve_asset(data + "/MES/" + script) &&
        load_ds_script(data, script, active.version, &source) && translate(source)) return true;
    if (dalsegno_save_position(active, *checkpoint, empty, automatic)) return true;
    // Imported PC slots can instead use the installed Indonesian script's offsets.
    for (const auto& root : {std::filesystem::path(data).parent_path(), std::filesystem::path(data)})
        for (const auto* patch : {"id_Data", "id"}) {
            auto folder = dc4::resolve_original_asset(root.u8string(), patch);
            if (!folder.empty() && load_ds_script(folder, script, active.version, &source) && translate(source)) return true;
        }
    // Cross-patch DC3WY/DC3DD saves can shift byte offsets while preserving label (index, id).
    if ((dc4::is_dc3wy_version(active.version) || dc4::is_dc3dd_version(active.version)) &&
        checkpoint->index < active.labels.size() && active.labels[checkpoint->index].id == checkpoint->id) {
        DsCheckpoint mapped = *checkpoint;
        const uint32_t label_off = active.labels[checkpoint->index].offset;
        dc4::MesStream scan(active);
        scan.seek(label_off);
        dc4::MesCommand cmd;
        while (scan.next(&cmd)) {
            const auto op = dc4::mes_engine_command(cmd).opcode();
            if (cmd.op == 3 && cmd.pos > label_off) break;
            if (empty && op == dc4::Opcode::CHECKPOINT) {
                mapped.pc = mapped.resume = scan.pos();
                if (dalsegno_save_position(active, mapped, empty, automatic)) { *checkpoint = mapped; return true; }
                break;
            }
            if (cmd.kind == dc4::CmdKind::Text && op != dc4::Opcode::SPEAKER) {
                mapped.pc = cmd.pos;
                mapped.resume = scan.pos();
                if (dalsegno_save_position(active, mapped, empty, automatic)) { *checkpoint = mapped; return true; }
                break;
            }
        }
    }
    return false;
}
void write_vm(Writer& out, const dc4::MesVmSnapshot& vm) {
    out.u32(vm.version); out.u64(vm.script_fingerprint); out.u32(vm.pc);
    out.u32(uint32_t(vm.variables.size()));
    for (const auto& item : vm.variables) { out.u32(item.first.first); out.u32(item.first.second); out.u32(uint32_t(item.second)); }
    out.str(vm.entry_label); out.u32(uint32_t(vm.choices.size()));
    for (const auto& choice : vm.choices) { out.str(choice.label); out.str(choice.text); }
    out.flag(vm.ended); out.flag(vm.transferring); out.flag(vm.waiting_for_choice);
    if (vm.version >= 2) { out.str(vm.family_name); out.str(vm.given_name); }
}
dc4::MesVmSnapshot read_vm(Reader& in) {
    dc4::MesVmSnapshot vm;
    vm.version = in.u32(); vm.script_fingerprint = in.u64(); vm.pc = in.u32();
    const auto count = in.count(8192);
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t bank = in.u32(), index = in.u32(); const int32_t value = in.integer();
        if (bank > 65535 || index > 65535 || !vm.variables.emplace(std::make_pair(uint16_t(bank), uint16_t(index)), value).second)
            throw std::runtime_error("invalid or duplicate saved variable");
    }
    vm.entry_label = in.str(256);
    const auto choices = in.count(64);
    for (uint32_t i = 0; i < choices; ++i) { dc4::MesChoice choice; choice.label = in.str(256); choice.text = in.str(); vm.choices.push_back(std::move(choice)); }
    vm.ended = in.flag(); vm.transferring = in.flag(); vm.waiting_for_choice = in.flag();
    if (vm.version >= 2) { vm.family_name = in.str(32); vm.given_name = in.str(32); }
    return vm;
}
void write_audio(Writer& out, const dc4::SceneAudioSnapshot& audio) {
    out.u32(audio.version); out.u32(uint32_t(audio.bgm_id)); out.u32(uint32_t(audio.bgm_mode));
    out.flag(audio.bgm_alternate); out.flag(audio.bgm_playing); out.number(audio.bgm_position_frames);
    out.u32(uint32_t(audio.looped_se.size()));
    for (const auto& se : audio.looped_se) { out.u32(uint32_t(se.id)); out.u32(uint32_t(se.channel)); out.number(se.position_frames); }
    out.str(audio.last_voice_name); out.u32(uint32_t(audio.bgm_volume)); out.u32(uint32_t(audio.saved_bgm_volume));
    for (const auto& group : audio.groups) {
        out.number(group.volume_db); out.number(group.volume_target_db); out.u64(group.volume_remaining_frames);
        out.number(group.pan); out.number(group.pan_target); out.u64(group.pan_remaining_frames);
    }
}
dc4::SceneAudioSnapshot read_audio(Reader& in) {
    dc4::SceneAudioSnapshot audio;
    audio.version = in.u32(); audio.bgm_id = in.integer(); audio.bgm_mode = in.integer();
    audio.bgm_alternate = in.flag(); audio.bgm_playing = in.flag(); audio.bgm_position_frames = in.number();
    auto count = in.count(3);
    for (uint32_t i = 0; i < count; ++i) { dc4::SceneLoopedSeSnapshot se; se.id = in.integer(); se.channel = in.integer(); se.position_frames = in.number(); audio.looped_se.push_back(se); }
    audio.last_voice_name = in.str(260); audio.bgm_volume = in.integer(); audio.saved_bgm_volume = in.integer();
    for (auto& group : audio.groups) {
        group.volume_db = in.number(); group.volume_target_db = in.number(); group.volume_remaining_frames = in.u64();
        group.pan = in.number(); group.pan_target = in.number(); group.pan_remaining_frames = in.u64();
    }
    return audio;
}
} // namespace

bool SceneRunner::story_button_wait() const {
    return dc2pc_button_wait_ && !dc2pc_scene_buttons_.empty() && script_wait_pending_ &&
        script_wait_ms_ == -1 && !dc2pc_transition_active_ && !scene_end_ && save_load_allowed() &&
        story_button_layout(mes_, script_name_, vm_.pos()).has_value();
}

bool SceneRunner::capture_state(std::vector<uint8_t>* bytes, std::string* capture_error) {
    return capture_state(bytes, capture_error, -1);
}

bool SceneRunner::capture_state(std::vector<uint8_t>* bytes, std::string* capture_error, int dcpc_save_icon) {
    try {
        if (!bytes) throw std::runtime_error("missing snapshot destination");
        if (!pending_movie_.empty() || (script_wait_pending_ && !story_button_wait()) || !screen_effect_.empty())
            throw std::runtime_error("wait for the current movie or timed sequence to finish before saving");
        flush_dalsegno_camera();
        dc4::MesVmSnapshot snapshot;
        std::string error;
        if (!vm_.capture_snapshot(&snapshot, &error)) throw std::runtime_error(error);
        if (dc4::is_dc1_dialect(mes_.dialect) && dcpc_save_icon >= 0 && dcpc_save_icon < kDcpcSaveIconCount)
            snapshot.variables[{9, 20}] = dcpc_save_icon;
        if (!resource_name(script_name_, false)) throw std::runtime_error("no scenario is loaded");
        Writer out;
        out.str(script_name_); write_vm(out, snapshot);
        out.str(current_line_); out.str(speaker_); out.flag(scene_end_); out.flag(message_visible_); out.flag(preserve_scene_);
        out.u32(uint32_t(transition_type_)); out.number(camera_scale_); out.number(camera_x_); out.number(camera_y_);
        out.u32(uint32_t(layers_.size()));
        for (const auto& layer : layers_) { out.u32(uint32_t(layer.first)); out.str(layer.second.name); }
        out.u32(uint32_t(sprites_.size()));
        for (const auto& sprite : sprites_) {
            out.str(sprite.name); out.str(sprite.image); out.number(sprite.scale);
            out.u32(uint32_t(sprite.x)); out.u32(uint32_t(sprite.y)); out.u32(uint32_t(sprite.alpha)); out.u32(uint32_t(sprite.z)); out.flag(sprite.visible);
            out.u32(uint32_t(sprite.cur_x)); out.u32(uint32_t(sprite.cur_y));
        }
        write_audio(out, scene_audio_.capture_snapshot());
        out.u32(camera_duration_); out.u32(uint32_t(camera_motion_.size()));
        for (const auto& motion : camera_motion_) {
            out.number(motion.from_scale); out.number(motion.to_scale);
            out.number(motion.from_x); out.number(motion.from_y);
            out.number(motion.to_x); out.number(motion.to_y);
            out.number(motion.elapsed_ms); out.number(motion.duration_ms);
        }
        // v5: face overlays retain their clean body asset across Save/Load.
        for (const auto& sprite : sprites_) out.str(sprite.expression);
        // v4: COMU phone chat state (visibility + timeline in scene order).
        out.flag(comu_visible_);
        out.u32(uint32_t(comu_items_.size()));
        for (const auto& item : comu_items_) {
            out.u32(uint32_t(item.contact));
            out.u32(uint32_t(item.stamp));
            out.str(item.text);
        }
        const bool ds = dc4::is_dalsegno_version(mes_.version);
        const bool dcpc = mes_.dialect == dc4::MesDialect::DCPC;
        const bool dc2_fx = (mes_.dialect == dc4::MesDialect::ClassicDM ||
                             dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version)) &&
                            (sakura_.active || rain_.active);
        const bool save_effects = ds ? (fairy_lights_.active || mask_.valid() || !ds_petals_.name.empty()) :
            is_dc3_profile_ ? (mask_.valid() || sakura_.active || rain_.active || fairy_lights_.active) :
            dc2_fx ? true :
            is_dc4_or_dc4ph_ && (mes_.version == 0xAAB6 || mes_.version == 0xABB6) &&
            (mask_.valid() || screen_effect_atlas_.valid() || sakura_.active || fairy_lights_.active || sheets_.count(28));
        const bool save_priority = std::any_of(sprites_.begin(), sprites_.end(),
            [](const BstSprite& sprite) { return sprite.priority != 50; });
        const bool ty = mes_.version == 0x5F69;
        const bool save_motion = ty || ds || dc4_message_faces() || std::any_of(sprites_.begin(), sprites_.end(),
            [](const BstSprite& sprite) { return sprite.moving(); });
        const bool extended = dcpc || save_priority || save_effects || save_motion;
        if (extended) {
            out.flag(!save_effects && dc2dm_ending_reference_valid_);
            out.flag(save_effects);
            for (const auto& sprite : sprites_) out.u32(uint32_t(sprite.priority));
        }
        if (!save_effects && dc2dm_ending_reference_valid_) out.number(dc2dm_ending_reference_elapsed_ms_);
        if (save_effects) {
            out.str(mask_.name);
            out.str(ds ? ds_petals_.name : screen_effect_atlas_.name);
            out.str(sakura_sheet_.name);
            const auto pending = sheets_.find(28);
            out.str(pending == sheets_.end() ? "" : pending->second.name);
            out.u32(effect_random_state_);
            out.flag(sakura_.active || rain_.active);
            out.u32(rain_.active ? 2u : uint32_t(sakura_.type));
            out.u32(rain_.active ? uint32_t(rain_.density) : uint32_t(sakura_.parameter));
            out.number(rain_.active ? 0.0 : sakura_.tick_remainder);
            out.u32(rain_.active ? 0u : uint32_t(sakura_.particles.size()));
            if (!rain_.active) for (const auto& p : sakura_.particles) {
                out.number(p.x); out.number(p.y); out.number(p.vy); out.number(p.scale);
                out.number(p.phase); out.number(p.amplitude);
                out.u32(p.row); out.u32(p.cell); out.u32(p.cell_ticks); out.u32(p.alpha);
            }
            out.str(fairy_light_sheet_.name);
            out.flag(fairy_lights_.active); out.u32(fairy_lights_.parameter);
            out.number(fairy_lights_.tick_remainder);
            out.u32(uint32_t(fairy_lights_.particles.size()));
            for (const auto& p : fairy_lights_.particles) {
                out.number(p.x); out.number(p.y); out.number(p.vy);
                out.number(p.phase); out.number(p.amplitude); out.number(p.alpha);
                out.u32(p.drift); out.u32(p.row); out.u32(p.cell); out.u32(p.cell_ticks);
                out.flag(p.brightening);
            }
        }
        if (save_motion) {
            out.number(dialogue_action_ms_);
            out.u32(sprite_wave_frames_); out.u32(sprite_wave_axis_);
            for (const auto& s : sprites_) {
                out.u32(s.fade.start_alpha); out.u32(s.fade.end_alpha);
                out.number(s.fade.rate_per_frame); out.number(s.fade.elapsed_frames); out.number(s.fade.duration_frames);
                out.number(s.motion_remainder); out.flag(s.relative_origin_valid);
                out.u32(uint32_t(s.relative_x)); out.u32(uint32_t(s.relative_y));
                out.u32(uint32_t(s.moves.size()));
                for (const auto& m : s.moves) {
                    out.u32(uint32_t(m.from_x)); out.u32(uint32_t(m.from_y));
                    out.u32(uint32_t(m.to_x)); out.u32(uint32_t(m.to_y));
                    out.u32(m.frames); out.u32(m.ticks);
                }
                for (const auto& waves : s.waves) {
                    out.u32(uint32_t(waves.size()));
                    for (const auto& w : waves) {
                        out.u32(uint32_t(w.amplitude)); out.u32(uint32_t(w.start)); out.u32(uint32_t(w.end));
                        out.u32(w.frames); out.u32(w.ticks); out.number(w.origin);
                    }
                }
            }
            for (const auto& batch : dialogue_batches_) {
                out.u32(uint32_t(batch.size()));
                for (const auto& c : batch) out.u32(c.pos);
            }
            out.u32(uint32_t(dialogue_actions_.size()));
            for (const auto& a : dialogue_actions_) { out.u32(a.kind); out.u32(a.index); out.number(a.due_ms); }
        }
        if (ty) {
            if (scene_chips_.size()>128) throw std::runtime_error("too many saved DC2TY scene chips");
            for (int slot = 6; slot <= 10; ++slot) {
                const auto sheet = sheets_.find(slot);
                if (sheet!=sheets_.end() && (sheet->second.name.size()>127 || !resource_name(sheet->second.name)))
                    throw std::runtime_error("invalid saved DC2TY sheet");
                out.str(sheet == sheets_.end() ? "" : sheet->second.name);
            }
            out.u32(uint32_t(scene_chips_.size()));
            for (const auto& chip : scene_chips_) {
                if (!valid_saved_chip(chip)) throw std::runtime_error("invalid saved DC2TY scene chip");
                out.u32(uint32_t(chip.dst_x)); out.u32(uint32_t(chip.dst_y));
                out.u32(uint32_t(chip.src_x)); out.u32(uint32_t(chip.src_y));
                out.u32(uint32_t(chip.w)); out.u32(uint32_t(chip.h));
                out.u32(uint32_t(chip.sheet)); out.flag(chip.valid);
            }
        }
        const bool save_ds_camera_lock = ds && !dc4::is_dalsegno_if_version(mes_.version) && ds_camera_locked_;
        if (ds) {
            out.u32(uint32_t(layers_.size()));
            for (const auto& layer : layers_) {
                const auto& image = layer.second;
                out.u32(layer.first); out.flag(image.native_placement);
                out.number(image.native_x); out.number(image.native_y);
                out.number(image.native_scale); out.u32(image.native_alpha);
            }
            out.u32(uint32_t(ds_background_motion_.size()));
            for (const auto& [slot, motion] : ds_background_motion_) {
                out.u32(slot);
                out.number(motion.from_x); out.number(motion.from_y);
                out.number(motion.to_x); out.number(motion.to_y);
                out.number(motion.elapsed_ms); out.number(motion.duration_ms);
            }
            out.u32(uint32_t(ds_camera_layers_.size()));
            for (const auto& item : ds_camera_layers_) {
                const auto& layer = item.second; const auto& motion = layer.motion;
                out.u32(uint32_t(item.first));
                out.number(layer.base_x); out.number(layer.base_y); out.number(layer.base_scale);
                out.number(motion.from_x); out.number(motion.from_y); out.number(motion.from_scale);
                out.number(motion.to_x); out.number(motion.to_y); out.number(motion.to_scale);
                out.number(motion.elapsed_ms); out.number(motion.duration_ms);
            }
            if (save_ds_camera_lock) out.flag(ds_camera_locked_);
        }
        if (dcpc) {
            for (int16_t position : dcpc_sprite_positions_) out.u32(uint32_t(position));
            for (int16_t offset : dcpc_background_offset_) out.u32(uint32_t(offset));
            out.u32(dcpc_petals_.mode);
            out.u32(dcpc_petals_.density);
            out.u32(uint32_t(dcpc_checkpoint_));
            out.u32(uint32_t(dcpc_history_.size()));
            for (const auto label : dcpc_history_) out.u32(label);
            for (const int slot : kDcpcStorySheets) {
                const auto sheet = sheets_.find(slot);
                out.str(sheet == sheets_.end() ? std::string{} : sheet->second.name);
            }
            out.u32(uint32_t(scene_chips_.size()));
            for (const auto& chip : scene_chips_) {
                out.u32(uint32_t(chip.dst_x)); out.u32(uint32_t(chip.dst_y));
                out.u32(uint32_t(chip.src_x)); out.u32(uint32_t(chip.src_y));
                out.u32(uint32_t(chip.w)); out.u32(uint32_t(chip.h));
                out.u32(uint32_t(chip.sheet)); out.flag(chip.valid);
            }
        }
        const uint32_t version = dcpc ? kDcpcSnapshotVersion : save_ds_camera_lock ? 16 : ds ? 15 :
                                 ty ? 12 : save_motion ? 11 : save_effects ? 9 : save_priority ? 8 :
                                 dc2dm_ending_reference_valid_ ? 6 : 5;
        *bytes = pack_snapshot(version, out.bytes);
        if (capture_error) capture_error->clear();
        return true;
    } catch (const std::exception& error) {
        if (capture_error) *capture_error = error.what();
        return false;
    }
}

void SceneRunner::set_dcpc_story_date(bool use_script_date) {
    auto month = variable(9, 0), day = variable(9, 1);
    if (use_script_date) {
        const auto [script_month, script_day] = dcpc_script_date(script_name_);
        if (!script_month) return;
        month = script_month;
        day = script_day;
        vm_.write_variable(9, 0, month);
        vm_.write_variable(9, 1, day);
    }
    if (dcpc_valid_date(month, day)) vm_.write_variable(9, 2, dcpc_weekday(month, day));
}

void SceneRunner::track_dcpc_checkpoint(const dc4::MesCommand& marker) {
    const auto label = uint16_t(marker.p1 | (marker.p2 << 8));
    dcpc_checkpoint_ = label;
    if (marker.raw_op != 3 || dcpc_history_.size() >= kDcpcHistoryLimit) return;
    dcpc_history_.push_back(label);
}

bool SceneRunner::capture_dcpc_pc_save(std::vector<uint8_t>* destination, std::string* capture_error,
                                       int icon, const dc4::MesCommand* autosave) {
    try {
        if (!destination) throw std::runtime_error("missing native save destination");
        const auto buttons = story_button_wait() ? story_button_layout(mes_, script_name_, vm_.pos()) : std::nullopt;
        const auto stop = autosave || buttons ? DcpcStop::Checkpoint :
            vm_.waiting_for_choice() ? DcpcStop::Choice : DcpcStop::Dialogue;
        if (stop == DcpcStop::Dialogue && current_line_.empty())
            throw std::runtime_error("save at a D.C.P.C. dialogue or choice");
        int label = buttons ? buttons->checkpoint : dcpc_checkpoint_;
        if (label < 0) {
            dc4::MesStream scan(mes_);
            dc4::MesCommand command;
            while (scan.next(&command) && command.pos < vm_.pos())
                if (command.op == 3 || command.op == 4)
                    label = command.p1 | (command.p2 << 8);
        }
        const auto position = dcpc_resume(mes_, label, stop).vm_pc;
        if (buttons ? position > buttons->start : position != vm_.pos())
            throw std::runtime_error("the current position has no D.C.P.C. save checkpoint");
        dc4::MesFile original;
        if (!original.load_file(dc4::resolve_original_asset(data_, "MES/" + script_name_)) ||
            original.dialect != dc4::MesDialect::DCPC)
            throw std::runtime_error("original D.C.P.C. scenario is unavailable");
        const auto resume = dcpc_resume(original, label, stop);
        std::vector<uint8_t> bytes(kDcpcNativeSize);
        dcpc_put_integer(bytes, 0, 1);
        dcpc_put_name(bytes, 4, std::filesystem::path(script_name_).stem().string());
        const auto background = layers_.find(1);
        if (background != layers_.end()) dcpc_put_name(bytes, 0x84, background->second.name);
        for (size_t i = 0; i < 4; ++i)
            dcpc_put_name(bytes, 0x104 + i * kDcpcNameSize, sprites_[i].name);
        for (size_t i = 0; i < std::size(kDcpcStorySheets); ++i) {
            const auto sheet = sheets_.find(kDcpcStorySheets[i]);
            if (sheet != sheets_.end()) dcpc_put_name(bytes, 0x304 + i * kDcpcNameSize, sheet->second.name);
        }
        const auto audio = scene_audio_.capture_snapshot();
        const auto se = std::find_if(audio.looped_se.begin(), audio.looped_se.end(),
                                    [](const auto& track) { return track.channel == 2; });
        dcpc_put_integer(bytes, kDcpcNativeBgm, audio.bgm_id);
        dcpc_put_integer(bytes, kDcpcNativeSe, se == audio.looped_se.end() ? -1 : 0x100 | se->id);
        dcpc_put_integer(bytes, kDcpcNativePc, resume.native_pc);
        dcpc_put_integer(bytes, kDcpcNativeLabel, label);
        dcpc_put_integer(bytes, kDcpcNativeStop, int32_t(stop));
        dcpc_put_integer(bytes, kDcpcNativeHistoryLength, int32_t(dcpc_history_.size()));
        for (size_t i = 0; i < dcpc_history_.size(); ++i) {
            bytes[kDcpcNativeHistory + i * 2] = uint8_t(dcpc_history_[i]);
            bytes[kDcpcNativeHistory + i * 2 + 1] = uint8_t(dcpc_history_[i] >> 8);
        }
        for (uint16_t bank = 0; bank < 10; ++bank)
            for (uint16_t index = 0; index < 100; ++index)
                bytes[kDcpcNativeVariables + bank * 100 + index] = uint8_t(variable(bank, index));
        bytes[kDcpcNativeIcon] = uint8_t(icon >= 0 && icon < kDcpcSaveIconCount ? icon : variable(9, 20));
        for (size_t i = 0; i < dcpc_background_offset_.size(); ++i)
            dcpc_put_integer(bytes, kDcpcNativeBackgroundPosition + i * 4, dcpc_background_offset_[i]);
        for (size_t i = 0; i < dcpc_sprite_positions_.size(); ++i)
            dcpc_put_integer(bytes, kDcpcNativePendingPosition + i * 4, dcpc_sprite_positions_[i]);
        for (size_t i = 0; i < 2; ++i) {
            dcpc_put_integer(bytes, kDcpcNativeSpritePosition + i * 8, sprites_[i].cur_x);
            dcpc_put_integer(bytes, kDcpcNativeSpritePosition + i * 8 + 4, sprites_[i].cur_y);
        }
        size_t chip_count = 0;
        for (const auto& chip : scene_chips_) {
            if (!valid_saved_chip(chip) || chip.sheet >= 9 || chip_count >= kDcpcChipLimit) continue;
            size_t at = kDcpcNativeChips + 32 * chip_count++;
            for (int value : {chip.dst_x, chip.dst_y, chip.sheet, 0, chip.dst_x - chip.src_x,
                              chip.dst_y - chip.src_y, chip.w, chip.h}) {
                dcpc_put_integer(bytes, at, value);
                at += 4;
            }
        }
        dcpc_put_integer(bytes, kDcpcNativeChipCount, int32_t(chip_count));
        dcpc_put_integer(bytes, kDcpcNativePetals, dcpc_petals_.mode);
        dcpc_put_integer(bytes, kDcpcNativePetalDensity, dcpc_petals_.density);
        dcpc_stamp(bytes);
        *destination = std::move(bytes);
        if (capture_error) capture_error->clear();
        return true;
    } catch (const std::exception& error) {
        if (capture_error) *capture_error = error.what();
        return false;
    }
}

bool SceneRunner::capture_dc1_fandisk_pc_save(std::vector<uint8_t>* destination, std::string* capture_error,
                                              int icon, const dc4::MesCommand* autosave) {
    try {
        if (!destination) throw std::runtime_error("missing native save destination");
        if (!dc4::is_dc1_fandisk_dialect(mes_.dialect))
            throw std::runtime_error("not a DCWS or DCSV scenario");
        if (!autosave && !vm_.waiting_for_choice() && current_line_.empty())
            throw std::runtime_error("save at a dialogue or choice");
        if (scene_end_ || !pending_movie_.empty() || script_wait_pending_)
            throw std::runtime_error("save after the current sequence finishes");

        std::vector<dc4::MesCommand> commands;
        dc4::MesStream stream(mes_);
        dc4::MesCommand c;
        size_t target = size_t(-1);
        const bool want_choice_or_auto = autosave != nullptr || vm_.waiting_for_choice();
        while (stream.next(&c)) {
            if (c.pos >= vm_.pos()) break;
            if (c.op == 3 || (want_choice_or_auto && c.op == 4)) target = commands.size();
            commands.push_back(c);
        }
        if (target == size_t(-1)) throw std::runtime_error("no native scenario checkpoint at this position");
        const auto& marker = commands[target];
        const uint16_t id = uint16_t(marker.p1 | (uint16_t(marker.p2) << 8));

        dc4::MesFile original;
        if (!original.load_file(dc4::resolve_original_asset(data_, "MES/" + script_name_)) ||
            original.version != mes_.version)
            throw std::runtime_error("original PC scenario is unavailable");
        dc4::MesStream pc_stream(original);
        uint32_t pc = 0;
        size_t matches = 0;
        while (pc_stream.next(&c)) {
            if (c.op == marker.op && uint16_t(c.p1 | (uint16_t(c.p2) << 8)) == id) {
                pc = c.pos;
                ++matches;
            }
        }
        if (matches != 1) throw std::runtime_error("native checkpoint is missing or ambiguous in the PC scenario");
        const uint32_t table_pc = pc + uint32_t(marker.size);
        if (id >= original.labels.size() || original.labels[id].offset != table_pc)
            throw std::runtime_error("native checkpoint table does not match the scenario");

        pc_stream.seek(table_pc);
        uint32_t resume_pc = table_pc;
        const uint8_t wait_op = autosave ? 0x1A : vm_.waiting_for_choice() ? 0x09 : 0x07;
        bool found_wait = false;
        while (pc_stream.next(&c)) {
            if (c.op == 3 || c.op == 4) break;
            if (c.op == wait_op) {
                resume_pc = c.pos + uint32_t(c.size);
                found_wait = true;
                break;
            }
        }
        if (!found_wait) throw std::runtime_error("native pause instruction is unavailable");

        const size_t native_size = mes_.dialect == dc4::MesDialect::DCAS ? kDcasNativeSize : kDc1FdNativeSize;
        std::vector<uint8_t> out(native_size, 0);
        auto u32 = [&](size_t at, uint32_t value) {
            for (int i = 0; i < 4; ++i) out.at(at + i) = uint8_t(value >> (8 * i));
        };
        auto u16 = [&](size_t at, uint16_t value) {
            out.at(at) = uint8_t(value);
            out.at(at + 1) = uint8_t(value >> 8);
        };
        auto put_name = [&](size_t at, std::string value) {
            if (value.empty()) return;
            if (!resource_name(value) || value.size() >= kDcpcNameSize)
                throw std::runtime_error("resource name cannot fit the native save: " + value);
            std::replace(value.begin(), value.end(), '/', '\\');
            std::copy(value.begin(), value.end(), out.begin() + at);
        };

        std::string script = std::filesystem::path(script_name_).stem().string();
        u32(0, 1);
        put_name(4, script);
        if (layers_.count(1)) put_name(0x84, layers_.at(1).name);
        for (size_t i = 0; i < 5; ++i) {
            const auto& sprite = sprites_[i];
            if (sprite.visible) {
                put_name(0x104 + i * kDcpcNameSize, sprite.image.empty() ? sprite.name : sprite.image);
                if (i < 4) put_name(0x384 + i * kDcpcNameSize, sprite.expression);
            }
            const size_t at = 0x14D0 + i * 52;
            const uint32_t scale = uint32_t(std::lround(sprite.scale * 100));
            u32(at, uint32_t(sprite.cur_x));
            u32(at + 4, uint32_t(sprite.cur_y));
            u32(at + 8, scale);
            u32(at + 12, uint32_t(sprite.cur_x));
            u32(at + 16, uint32_t(sprite.cur_y));
            u32(at + 20, scale);
            u32(at + 24, uint32_t(sprite.x));
            u32(at + 28, uint32_t(sprite.y));
            u32(at + 32, uint32_t(std::lround(sprite.frame_cx - sprite.img.w / 2.f)));
            u32(at + 36, uint32_t(std::lround(sprite.frame_cy - sprite.img.h / 2.f)));
            u32(at + 40, uint32_t(sprite.canvas_w));
            u32(at + 44, uint32_t(sprite.canvas_h));
        }
        for (int slot = 6; slot <= 10; ++slot) {
            if (sheets_.count(slot)) put_name(0x584 + size_t(slot - 6) * kDcpcNameSize, sheets_.at(slot).name);
        }

        const auto audio = scene_audio_.capture_snapshot();
        u32(0x804, audio.bgm_playing ? uint32_t(audio.bgm_id) : uint32_t(-1));
        u32(0x808, uint32_t(audio.bgm_mode));
        if (!audio.looped_se.empty()) {
            const auto& se = audio.looped_se.front();
            if (se.id >= 0 && se.id <= 32767) u32(0x80C, 0x10000u | uint32_t(se.id));
        }
        u32(0x810, resume_pc);
        u32(0x814, id);
        u32(0x81C, autosave ? uint32_t(-1) : vm_.waiting_for_choice() ? 9u : 7u);

        std::vector<uint16_t> history;
        for (const auto& raw : commands) {
            if (raw.op == 3) history.push_back(uint16_t(raw.p1 | (uint16_t(raw.p2) << 8)));
        }
        if (history.size() > 1000) history.erase(history.begin(), history.end() - 1000);
        u32(0x818, uint32_t(history.size()));
        for (size_t i = 0; i < history.size(); ++i) u16(0x820 + i * 2, history[i]);

        for (int bank = 0; bank < 10; ++bank) {
            for (int i = 0; i < 100; ++i) out[0xFF0 + bank * 100 + i] = uint8_t(variable(bank, i));
        }
        if (icon >= 0 && icon < kDcpcSaveIconCount) out[kDc1FdNativeIcon] = uint8_t(icon);
        stamp_native_timestamp(out, kDc1FdNativeTimestamp);

        u32(0x14B8, uint32_t(int32_t(dcpc_background_offset_[0])));
        u32(0x14BC, uint32_t(int32_t(dcpc_background_offset_[1])));

        size_t chip_count = 0;
        for (const auto& chip : scene_chips_) {
            if (!chip.valid || !valid_saved_chip(chip) || chip.sheet > 19 || chip_count >= kDcpcChipLimit) continue;
            const size_t at = 0x1D5C + chip_count++ * 32;
            u32(at, uint32_t(chip.dst_x));
            u32(at + 4, uint32_t(chip.dst_y));
            u32(at + 8, uint32_t(chip.sheet));
            u32(at + 12, uint32_t(-1));
            u32(at + 16, uint32_t(chip.dst_x) - uint32_t(chip.src_x));
            u32(at + 20, uint32_t(chip.dst_y) - uint32_t(chip.src_y));
            u32(at + 24, uint32_t(chip.w));
            u32(at + 28, uint32_t(chip.h));
        }
        u32(0x15D8, uint32_t(chip_count));
        u32(0x2914, uint32_t(dcpc_petals_.mode));
        u32(0x291C, uint32_t(dcpc_petals_.density));

        *destination = std::move(out);
        if (capture_error) capture_error->clear();
        return true;
    } catch (const std::exception& error) {
        if (capture_error) *capture_error = error.what();
        return false;
    }
}

void SceneRunner::stage_dcpc_autosave(const dc4::MesCommand& marker) {
    dcpc_auto_native_.clear();
    dcpc_auto_snapshot_.clear();
    if (!marker.p1 || auto_save_path_.empty() || !save_load_allowed()) return;
    std::vector<uint8_t> native, snapshot;
    std::string error;
    const bool ok = dc4::is_dc1_fandisk_dialect(mes_.dialect)
        ? capture_dc1_fandisk_pc_save(&native, &error, -1, &marker)
        : capture_dcpc_pc_save(&native, &error, -1, &marker);
    if (!ok || !capture_state(&snapshot, &error)) {
        last_error_ = std::move(error);
        return;
    }
    dcpc_auto_native_ = std::move(native);
    dcpc_auto_snapshot_ = std::move(snapshot);
}

void SceneRunner::write_dcpc_autosave() {
    if (dcpc_auto_native_.empty() || auto_save_path_.empty() || !save_load_allowed()) return;
    try {
        if (dc1_fandisk_native_record(dcpc_auto_native_))
            stamp_native_timestamp(dcpc_auto_native_, kDc1FdNativeTimestamp);
        else
            dcpc_stamp(dcpc_auto_native_);
        write_pc_pair(std::filesystem::path(auto_save_path_), dcpc_auto_native_, dcpc_auto_snapshot_);
    } catch (const std::exception& error) {
        last_error_ = error.what();
    }
}

bool SceneRunner::capture_pc_save(std::vector<uint8_t>* destination, std::string* capture_error) {
    if (mes_.dialect == dc4::MesDialect::DCPC) return capture_dcpc_pc_save(destination, capture_error);
    if (dc4::is_dc1_fandisk_dialect(mes_.dialect)) return capture_dc1_fandisk_pc_save(destination, capture_error);
    if (dc4::is_dalsegno_base_version(mes_.version) ||
        dc4::is_dc3wy_version(mes_.version) || dc4::is_dc3dd_version(mes_.version))
        return capture_dalsegno_pc_save(destination, capture_error);
    try {
        if (!destination) throw std::runtime_error("missing native save destination");
        const bool ty = mes_.version == 0x5F69 || mes_.version == 0x9C69 || mes_.version == 0x3B69;
        const bool classic = ty || mes_.version == 0x9969;
        const bool pp = dc4::is_dc3pp_version(mes_.version);
        const bool dm = mes_.version == 0x9D72 || pp;
        if (!classic && !dm && mes_.version != 0xAAB6 && mes_.version != 0xABB6)
            throw std::runtime_error("native saves are not supported for this game format");
        if (scene_end_ || comu_visible_ || !pending_movie_.empty() || script_wait_pending_)
            throw std::runtime_error("save at a dialogue or choice after the current sequence finishes");
        const bool choice = vm_.waiting_for_choice();
        std::vector<dc4::MesCommand> commands;
        dc4::MesStream stream(mes_); dc4::MesCommand c;
        size_t target = size_t(-1);
        while (stream.next(&c)) {
            if (c.pos >= vm_.pos()) break;
            if (c.op == 3 || ((dm || choice) && c.op == 4)) target = commands.size();
            commands.push_back(c);
        }
        const uint8_t auto_op = pp ? 0x1A : 0x19;
        const bool automatic = dm && commands.size() >= 2 && commands[commands.size() - 2].op == auto_op;
        // A map transition can clear the message window before the choice opens.
        if (current_line_.empty() && !choice && !automatic)
            throw std::runtime_error("save at a dialogue or choice");
        if (target == size_t(-1)) throw std::runtime_error("no native scenario checkpoint at this position");
        const auto& marker = commands[target];
        const uint16_t id = uint16_t(marker.p1 | uint16_t(marker.p2) << 8);
        // Read the PC script directly, bypassing the selected translation overlay.
        // Native byte offsets must point into the script used by the PC game.
        dc4::MesFile original;
        std::vector<uint8_t> source;
        std::string original_path = dc4::find_file_ci(data_ + "/MES", script_name_);
        if (original_path.empty()) original_path = data_ + "/MES/" + script_name_;
        else original_path = data_ + "/MES/" + original_path;
        if (!read_bytes(original_path, &source) || !original.load(source.data(), source.size()) || original.version != mes_.version)
            throw std::runtime_error("original PC scenario is unavailable");
        dc4::MesStream pc_stream(original);
        uint32_t pc = 0; size_t matches = 0;
        while (pc_stream.next(&c)) if (c.op == marker.op && uint16_t(c.p1 | uint16_t(c.p2) << 8) == id) { pc = c.pos; ++matches; }
        if (matches != 1) throw std::runtime_error("native checkpoint is missing or ambiguous in the PC scenario");
        const uint32_t table_pc = pc + ((ty || pp) ? uint32_t(marker.size) : 0);
        if ((ty || dm) && (id >= original.labels.size() || original.labels[id].offset != table_pc))
            throw std::runtime_error("native checkpoint table does not match the scenario");
        uint32_t resume_pc = pc;
        if (ty || pp) {
            pc_stream.seek(table_pc);
            bool found_wait = false;
            const uint8_t wait_op = automatic ? auto_op : choice ? 9 : 7;
            while (pc_stream.next(&c)) {
                if (c.op == 3 || c.op == 4) break;
                if (c.op == wait_op) {
                    resume_pc = c.pos + uint32_t(c.size); found_wait = true; break;
                }
            }
            if (!found_wait) throw std::runtime_error("native pause instruction is unavailable");
        }
        std::vector<uint8_t> out(ty ? 0x2944 : classic ? 0x2B20 : dm ? 0x3FE0 : 0x56FE4, 0);
        auto u32 = [&](size_t at, uint32_t value) { for(int i=0;i<4;++i) out.at(at+i)=uint8_t(value>>(8*i)); };
        auto u16 = [&](size_t at, uint16_t value) { out.at(at)=uint8_t(value);out.at(at+1)=uint8_t(value>>8); };
        auto number = [&](size_t at, float value) { uint32_t bits; std::memcpy(&bits,&value,4);u32(at,bits); };
        auto name = [&](size_t at, size_t capacity, std::string value) {
            if (value.empty()) return;
            if (!resource_name(value) || value.size() >= capacity) throw std::runtime_error("resource name cannot fit the native save: " + value);
            std::replace(value.begin(),value.end(),'/','\\');
            std::copy(value.begin(),value.end(),out.begin()+at);
        };
        std::string script = script_name_;
        if (script.size()>4 && script.substr(script.size()-4)==".mes") script.resize(script.size()-4);
        name(classic ? 4 : 8, classic ? 128 : 160, script);
        const auto audio = scene_audio_.capture_snapshot();
        const auto now=std::time(nullptr);
        std::tm local{};
#ifdef _WIN32
        localtime_s(&local,&now);
#else
        localtime_r(&now,&local);
#endif
        if (classic) {
            for(const auto& layer:layers_)if(layer.first!=1)throw std::runtime_error("native DC2PC export does not support this image layer");
            for(size_t i=5;i<sprites_.size();++i)if(sprites_[i].visible)throw std::runtime_error("native DC2PC export does not support this sprite layer");
            if(!ty && !audio.looped_se.empty())throw std::runtime_error("native DC2PC export does not support looped sound effects");
            u32(0,1);u32(0x804,audio.bgm_playing ? uint32_t(audio.bgm_id) : uint32_t(-1));
            u32(0x808,ty ? uint32_t(audio.bgm_mode) : 1);u32(0x810,resume_pc);u32(0x814,id);u32(0x81C,vm_.waiting_for_choice()?9:7);
            if (ty) {
                if (audio.looped_se.size()>1) throw std::runtime_error("too many native DC2TY looping effects");
                if (!audio.looped_se.empty()) {
                    const auto& se=audio.looped_se.front();
                    if (se.id<0 || se.id>32767) throw std::runtime_error("invalid native DC2TY looping effect");
                    u32(0x80C,0x10000u|uint32_t(se.id));
                }
                for (int slot=6;slot<=10;++slot) if (sheets_.count(slot))
                    name(0x584+(slot-6)*128,128,sheets_.at(slot).name);
                if (scene_chips_.size()>60) throw std::runtime_error("too many native DC2TY scene chips");
                // Arisa retains these chips above the sprites, matching native plane 1.
                u32(0x15D8,uint32_t(scene_chips_.size()));
                for (size_t i=0;i<scene_chips_.size();++i) {
                    const auto& chip=scene_chips_[i];const size_t at=0x1D5C+i*32;
                    if (!chip.valid || !valid_saved_chip(chip) || chip.sheet>19)
                        throw std::runtime_error("unsupported native DC2TY scene chip");
                    u32(at,chip.dst_x);u32(at+4,chip.dst_y);u32(at+8,chip.sheet);u32(at+12,uint32_t(-1));
                    u32(at+16,uint32_t(chip.dst_x)-uint32_t(chip.src_x));
                    u32(at+20,uint32_t(chip.dst_y)-uint32_t(chip.src_y));u32(at+24,chip.w);u32(at+28,chip.h);
                }
                const auto title=detail::dc2ty_scenario_title(script);
                if (title.size()>=64) throw std::runtime_error("native DC2TY scenario title is too long");
                std::copy(title.begin(),title.end(),out.begin()+0x28DC);
            }
            // The PC loader redraws the last dialogue from this marker history.
            std::vector<uint16_t> history;
            for (const auto& raw : commands) if(raw.op==3) history.push_back(uint16_t(raw.p1 | uint16_t(raw.p2)<<8));
            if(history.size()>1000) history.erase(history.begin(),history.end()-1000);
            if (history.empty() && !choice) throw std::runtime_error("native dialogue history is unavailable");
            u32(0x818,uint32_t(history.size()));
            for(size_t i=0;i<history.size();++i) u16(0x820+i*2,history[i]);
            if(layers_.count(1)) name(0x84,128,layers_.at(1).name);
            for(size_t i=0;i<5;++i) {
                const auto& sprite=sprites_[i];
                if(sprite.visible) {
                    name(0x104+i*128,128,sprite.image);
                    if (!ty || i < 4) name(0x384+i*128,128,sprite.expression);
                }
                const size_t at=0x14D0+i*52;
                u32(at,uint32_t(sprite.cur_x));u32(at+4,uint32_t(sprite.cur_y));u32(at+8,uint32_t(std::lround(sprite.scale*100)));
                u32(at+12,uint32_t(sprite.cur_x));u32(at+16,uint32_t(sprite.cur_y));u32(at+20,uint32_t(std::lround(sprite.scale*100)));
                u32(at+24,uint32_t(sprite.x));u32(at+28,uint32_t(sprite.y));
                if (mes_.version == 0x3B69) {
                    const int draw_x = int(std::lround(sprite.cur_x + sprite.x * (1.0f - sprite.scale)));
                    const int draw_y = int(std::lround(sprite.cur_y + sprite.y * (1.0f - sprite.scale)));
                    u32(at+32,uint32_t(draw_x));u32(at+36,uint32_t(draw_y));
                    u32(at+40,uint32_t(std::lround(sprite.canvas_w * sprite.scale)));
                    u32(at+44,uint32_t(std::lround(sprite.canvas_h * sprite.scale)));
                } else {
                    u32(at+32,uint32_t(std::lround(sprite.frame_cx-sprite.img.w/2.f)));
                    u32(at+36,uint32_t(std::lround(sprite.frame_cy-sprite.img.h/2.f)));
                    u32(at+40,uint32_t(sprite.canvas_w));u32(at+44,uint32_t(sprite.canvas_h));
                }
            }
            for(int bank=0;bank<10;++bank) for(int i=0;i<100;++i) out[0xFF0+bank*100+i]=uint8_t(variable(bank,i));
            // Native bank 9 fields 21..25 hold the slot date, populated after
            // copying the local variables just as the PC save routine does.
            out[0x1389]=uint8_t(local.tm_mon+1);out[0x138A]=uint8_t(local.tm_mday);
            out[0x138B]=uint8_t(local.tm_hour);out[0x138C]=uint8_t(local.tm_min);out[0x138D]=uint8_t((local.tm_year+1900)%100);
        } else if (dm) {
            u32(0, 0x3FE1); u32(0x5C8, pp ? resume_pc : pc); u32(0x5D0, id);
            u32(0x5D4, automatic ? uint32_t(-1) : vm_.waiting_for_choice() ? (pp ? 9u : 0x1Bu) : (pp ? 7u : 6u));
            // The PC rebuilds the current line from its marker. A sentinel
            // starts a fresh backlog instead of referring to another chapter.
            u16(0x5DC,0xFFFF);
            u32(0x5B8,audio.bgm_playing?uint32_t(audio.bgm_id):uint32_t(-1));
            u32(0x5BC,1);
            if (audio.looped_se.size()>1) throw std::runtime_error("too many native DC2DM looping effects");
            if (!audio.looped_se.empty()) u32(0x5C0,uint32_t(audio.looped_se.front().id));
            for (int bank=0;bank<=10;++bank) for(int i=0;i<100;++i)
                out[0x2540+bank*100+i]=uint8_t(variable(bank,i));
            out[0x28D9]=uint8_t(local.tm_mon+1);out[0x28DA]=uint8_t(local.tm_mday);
            out[0x28DB]=uint8_t(local.tm_hour);out[0x28DC]=uint8_t(local.tm_min);
            out[0x28DD]=uint8_t((local.tm_year+1900)%100);out[0x28DE]=uint8_t(local.tm_sec);
            if (layers_.count(1)) name(0xD8,48,layers_.at(1).name);
            for (int i=0;i<10;++i) {
                const auto& sprite=sprites_[i];
                const int slot=i<8?i+2:i+10;
                if (sprite.visible) name(0xA8+slot*48,48,sprite.name);
                if (i>=4) continue;
                for (size_t base : {size_t(0x2E7C),size_t(0x2F2C)}) {
                    const size_t at=base+i*44;
                    u32(at,uint32_t(sprite.cur_x));u32(at+4,uint32_t(sprite.cur_y));
                    u32(at+8,uint32_t(std::lround(sprite.scale*100)));
                    u32(at+12,uint32_t(sprite.x));u32(at+16,uint32_t(sprite.y));
                }
            }
            u32(0x2E74,uint32_t(sprites_[8].cur_x));u32(0x2E78,uint32_t(sprites_[8].cur_y));
            for (const auto& sheet:sheets_) if(sheet.first>=10 && sheet.first<=25 && sheet.first!=18 && sheet.first!=19)
                name(0xA8+sheet.first*48,48,sheet.second.name);
            if(scene_chips_.size()>30) throw std::runtime_error("too many native DC2DM scene chips");
            u32(0x2FF0,uint32_t(scene_chips_.size()));
            for(size_t i=0;i<scene_chips_.size();++i) {
                const auto& chip=scene_chips_[i];const size_t at=0x2FF8+i*64;
                u32(at+8,chip.dst_x);u32(at+12,chip.dst_y);u32(at+20,chip.sheet);
                u32(at+28,chip.src_x);u32(at+32,chip.src_y);u32(at+36,chip.w);u32(at+40,chip.h);
            }
        } else {
            u32(0xAF4,pc);u32(0xAFC,id);u32(0xB00,pc);
            // Native slot data starts at game-state +0x4B80; ambient controls
            // live at +0x40C84, +0x40C88 and +0x40C90 (DC4 and DC4PH).
            if (sakura_.active) {
                u32(0x3C104, uint32_t(sakura_.type));
                u32(0x3C108, uint32_t(sakura_.parameter));
                name(0xA8 + 28 * 48, 48, sakura_sheet_.name);
            } else if (fairy_lights_.active) {
                u32(0x3C110, uint32_t(fairy_lights_.parameter));
                name(0xA8 + 28 * 48, 48, fairy_light_sheet_.name);
            }
            if(id>=original.labels.size()) throw std::runtime_error("native checkpoint metadata is unavailable");
            u32(0xAF8,original.labels[id].id);
            for(int bank=0;bank<=10;++bank) for(int i=0;i<100;++i) out[0x184EC+bank*100+i]=uint8_t(variable(bank,i));
            out[0x1873A]=uint8_t(local.tm_mon+1);out[0x1873B]=uint8_t(local.tm_mday);
            out[0x1873C]=uint8_t(local.tm_hour);out[0x1873D]=uint8_t(local.tm_min);
            out[0x1873E]=uint8_t((local.tm_year+1900)%100);out[0x1873F]=uint8_t(local.tm_sec);
            // Renderer records are copied verbatim by the PC loader (960 bytes).
            // Scalar offsets below are relative to the serialized record, not
            // the C++ renderer object whose first eight bytes are not saved.
            for(int i=0;i<150;++i) {
                const size_t at=0x18E20+i*960;
                for(int offset : {24,28,32,104,108,112}) number(at+offset,1);
                for(int offset : {120,124}) number(at+offset,100);
                u32(at+80,1280);u32(at+84,720);number(at+152,1280);number(at+156,720);u32(at+176,1);
                u32(at+0x380,i==0?0:50);
            }
            // The background renderer also carries the scene camera when no
            // background asset is visible. Keep it for subsequent sprite moves.
            number(0x18E20+28,camera_scale_);number(0x18E20+32,camera_scale_);
            number(0x18E20+36,camera_x_);number(0x18E20+40,camera_y_);u32(0x18E20+44,1);
            auto renderer = [&](int index, const Image& image, float x, float y, float scale, float alpha, float pivot_x, float pivot_y, bool camera) {
                const size_t at=0x18E20+index*960;
                // Native zero pivots select the image centre. Compensate the
                // stored origin so x/y still describe the scaled top-left.
                if(pivot_x==0) pivot_x=image.w/2.f;
                if(pivot_y==0) pivot_y=image.h/2.f;
                x-=pivot_x*(1-scale);y-=pivot_y*(1-scale);
                number(at,x);number(at+4,y);number(at+48,x);number(at+52,y);
                number(at+64,float(image.w));number(at+68,float(image.h));number(at+96,float(image.w));number(at+100,float(image.h));
                const float native_scale=scale*(scale>=10 ? 10000.f : 100.f);
                number(at+104,alpha);number(at+120,native_scale);number(at+124,native_scale);
                number(at+144,pivot_x);number(at+148,pivot_y);
                if(camera) {number(at+28,camera_scale_);number(at+32,camera_scale_);number(at+36,camera_x_);number(at+40,camera_y_);u32(at+44,1);}
                // Texture handles and animation pointers stay zero on disk.
                u32(at+176,0);
            };
            for(const auto& layer : layers_) {
                if(layer.first<1 || layer.first>3) throw std::runtime_error("native export does not support this image layer");
                name(0xA8+layer.first*48,48,layer.second.name);
                const float scale=std::max(1280.f/layer.second.w,720.f/layer.second.h);
                renderer(layer.first-1,layer.second,(1280-layer.second.w*scale)/2,
                         (720-layer.second.h*scale)/2,scale,1,0,0,true);
            }
            const int priority_indices[]={0,1,2,3,4,12,13};
            const int priority_records[]={10,20,30,40,50,63,65};
            for(int i=0;i<7;++i)
                u32(0x18E20+priority_records[i]*960+0x380,uint32_t(sprites_[priority_indices[i]].priority));
            if (dc4_message_faces()) for (size_t i : {8u, 9u}) {
                const auto& face = sprites_[i];
                const size_t at = 0x18E20 + (75 + i - 8) * 960;
                number(at, float(face.cur_x)); number(at+4, float(face.cur_y));
                number(at+12, float(face.x)); number(at+16, float(face.y));
            }
            for(size_t i=0;i<sprites_.size();++i) if(sprites_[i].visible && sprites_[i].img.valid()) {
                const auto& sprite=sprites_[i];
                int slot=-1,record=-1;
                if(i<5 && sprite.z==0) {slot=4+int(i);record=10+int(i)*10;}
                else if(i==12) {slot=25;record=63;}
                else if(i==13) {slot=26;record=65;}
                else if(dc4_message_faces() && (i==8 || i==9)) {slot=31+int(i)-8;record=75+int(i)-8;}
                else throw std::runtime_error("native export does not support this sprite layer");
                name(0xA8+slot*48,48,sprite.image);
                // The PC reconstructs a full BST registration canvas, including
                // transparent margins around the cropped CRX. Both renderers
                // use 1280x720 screen coordinates; no 1.25 conversion applies.
                Image canvas;
                canvas.w=sprite.canvas_w>0?sprite.canvas_w:sprite.img.w;
                canvas.h=sprite.canvas_h>0?sprite.canvas_h:sprite.img.h;
                if (slot == 31 || slot == 32) {
                    renderer(record, canvas, float(sprite.cur_x), float(sprite.cur_y), 1,
                             sprite.alpha/255.f, 0, 0, false);
                    continue;
                }
                const float left=sprite.cur_x+sprite.x*(1-sprite.scale);
                const float top=sprite.cur_y+sprite.y*(1-sprite.scale);
                renderer(record,canvas,left,top,sprite.scale,sprite.alpha/255.f,float(sprite.x),float(sprite.y),true);
                const size_t at=0x18E20+record*960;
                number(at+36,512+int((camera_x_-512)*80/100));
                number(at+40,288+int((camera_y_-288)*80/100));
            }
            scene_audio_.load_names();
            if(audio.bgm_playing) {
                if(audio.bgm_id<0 || size_t(audio.bgm_id)>=scene_audio_.bgm_names().size()) throw std::runtime_error("native BGM resource is unavailable");
                name(0xA38,40,scene_audio_.bgm_names()[audio.bgm_id]);
            }
            if(audio.looped_se.size()>3)throw std::runtime_error("too many native looping effects");
            for(size_t i=0;i<audio.looped_se.size();++i) {
                const auto& se=audio.looped_se[i];
                if(se.id<0 || size_t(se.id)>=scene_audio_.se_names().size()) throw std::runtime_error("native SE resource is unavailable");
                name(0xA60+i*32,32,scene_audio_.se_names()[se.id]);u32(0xAE0+i*4,1);
            }
        }
        *destination=std::move(out);
        if(capture_error) capture_error->clear();
        return true;
    } catch(const std::exception& error) {if(capture_error)*capture_error=error.what();return false;}
}

bool SceneRunner::DcpcGalleryProgress::merge(const DcpcGalleryProgress& source) {
    bool changed = false;
    const auto merge_flags = [&changed](auto& target, const auto& incoming) {
        for (size_t i = 0; i < target.size(); ++i) {
            changed |= incoming[i] && !target[i];
            target[i] |= incoming[i];
        }
    };
    merge_flags(cg, source.cg);
    merge_flags(replay, source.replay);
    merge_flags(routes, source.routes);
    for (size_t i = 0; i < clears.size(); ++i) {
        changed |= source.clears[i] > clears[i];
        clears[i] = std::max(clears[i], source.clears[i]);
    }
    return changed;
}

SceneRunner::DcpcGalleryProgress SceneRunner::read_dcpc_gallery_system(const std::string& path) const {
    DcpcGalleryProgress progress;
    std::vector<uint8_t> bytes;
    if (!read_bytes(path, &bytes)) return progress;
    const bool is_dcpc = mes_.dialect == dc4::MesDialect::DCPC && bytes.size() == kDcpcSystemDataSize;
    const bool is_fd = (mes_.dialect == dc4::MesDialect::DCWS || mes_.dialect == dc4::MesDialect::DCSV) &&
        bytes.size() == kDc1FdSystemDataSize;
    const bool is_dcas = mes_.dialect == dc4::MesDialect::DCAS && bytes.size() == kDcasSystemDataSize;
    if (!is_dcpc && !is_fd && !is_dcas) return progress;
    const size_t cg_count = is_fd ? kDc1FdSystemCgCount : progress.cg.size();
    const size_t replay_off = is_fd ? kDc1FdSystemReplayOffset : kDcpcSystemReplayOffset;
    const size_t replay_count = std::min(progress.replay.size(), bytes.size() - replay_off);
    if (std::any_of(bytes.begin() + kDcpcSystemCgOffset, bytes.begin() + kDcpcSystemCgOffset + cg_count,
                    [](uint8_t flag) { return flag > 1; }) ||
        std::any_of(bytes.begin() + replay_off, bytes.begin() + replay_off + replay_count,
                    [](uint8_t flag) { return flag > 1; })) {
        return progress;
    }
    std::copy_n(bytes.begin() + kDcpcSystemCgOffset, cg_count, progress.cg.begin());
    std::copy_n(bytes.begin() + replay_off, replay_count, progress.replay.begin());
    for (size_t i = 0; i < kDcpcReplayRouteIndices.size(); ++i)
        progress.routes[i] = bytes[kDcpcSystemRoutesOffset + kDcpcReplayRouteIndices[i]] != 0;
    const size_t clear_count = is_dcpc ? 59 : is_dcas ? kDcasSystemClearCount
        : is_fd && mes_.dialect == dc4::MesDialect::DCSV ? 25 : 0;
    if (clear_count) {
        for (size_t i = 0; i < kDcpcClearIndices.size(); ++i) {
            const auto index = kDcpcClearIndices[i];
            if (index < clear_count && dcpc_tracks_clear(index))
                progress.clears[i] = bytes[kDcpcSystemRoutesOffset + index];
        }
    }
    return progress;
}

void SceneRunner::clear_dcpc_legacy_gallery_flags(dc4::MesVmSnapshot& vm) const {
    const auto clear = [&](uint16_t bank, const auto& flags) {
        for (uint16_t id = 0; id < flags.size(); ++id)
            if (flags[id]) vm.variables.erase({bank, id});
    };
    clear(97, dcpc_legacy_gallery_flags_.cg);
    clear(98, dcpc_legacy_gallery_flags_.replay);
    for (size_t i = 0; i < kDcpcReplayRouteIndices.size(); ++i)
        if (dcpc_legacy_gallery_flags_.routes[i]) vm.variables.erase({100, kDcpcReplayRouteIndices[i]});
}

bool SceneRunner::load_dalsegno_system(const std::string& path, std::string* error) {
    try {
        if (dc4::is_dc3pp_version(mes_.version)) {
            std::vector<uint8_t> bytes;
            if (!read_bytes(path, &bytes) || bytes.size() != 0x3C8C)
                throw std::runtime_error("unsupported D.C. III P.P. system data");
            for (int i = 0; i < 100; ++i) {
                const int value = bytes[0x0088 + i];
                if (value > variable(100, i)) set_variable(100, i, value);
            }
            const auto merge_bits = [&](int bank, size_t offset, int count) {
                for (int i = 0; i < count; ++i) {
                    if ((bytes[offset + size_t(i / 8)] >> (i % 8)) & 1) set_variable(bank, i, 1);
                }
            };
            merge_bits(96, 0x00EC, 210);
            merge_bits(97, 0x0107, 591);
            merge_bits(98, 0x019D, 307);
            ds_system_template_ = std::move(bytes);
            if (error) error->clear();
            return true;
        }
        const auto layout = native_system_layout(mes_.version);
        if (!layout.size) throw std::runtime_error("not a supported PC profile");
        std::vector<uint8_t> bytes;
        if (!read_bytes(path, &bytes) || bytes.size() != layout.size)
            throw std::runtime_error("unsupported native system data");
        std::map<std::pair<int,int>,int> values;
        auto integer=[&](size_t at) { Reader in{bytes,at}; return in.integer(); };
        for (const auto& item:kDalSegnoNativeSettings) {
            const size_t offset = native_setting_offset(layout, item.first, item.second);
            if (!offset) continue;
            int value=integer(offset);
            if (item.first==11) value=99-value;
            if (value<0 || value>1000) throw std::runtime_error("invalid native system setting");
            values[{99,item.first}]=value;
        }
        for (const auto& item: {std::pair<int,size_t>{96,layout.bank96},{97,layout.bank97},{98,layout.bank98},{100,layout.bank100}})
            for (int i=0;i<dalsegno_profile_bank_size(item.first);++i) values[{item.first,i}]=bytes[item.second+i];
        for (int i=0;i<20;++i) values[{93,i}]=integer(layout.bank93+i*4);
        for (int i=0;i<=50;++i) {
            const auto enabled=integer(layout.bank95+i*40), volume=integer(layout.bank95+4+i*40);
            if (enabled<0 || enabled>1 || volume<0 || volume>100) throw std::runtime_error("invalid character volume");
            values[{95,i}]=enabled; values[{94,i}]=volume;
        }
        for (const auto& [key, value] : values) {
            const auto [bank, index] = key;
            const bool unlock_flag = bank == 96 || bank == 97 || bank == 98 ||
                (is_dc3_profile_ && bank == 100 && index < 48);
            if (unlock_flag && variable(bank, index)) continue;
            set_variable(bank, index, value);
        }
        ds_system_template_=std::move(bytes);
        if (is_dc3_profile_) sync_dalsegno_audio();
        if (error) error->clear(); return true;
    } catch (const std::exception& e) { if (error) *error=e.what(); return false; }
}

bool SceneRunner::load_dalsegno_profile(const std::string& path, std::string* error) {
    try {
        if (!dc4::is_dalsegno_version(mes_.version) && !dc4::is_dc3_version(mes_.version))
            throw std::runtime_error("not a Dal Segno or D.C. III profile");
        std::vector<uint8_t> bytes;
        if (!read_bytes(path,&bytes) || bytes.size()<12 || !std::equal(bytes.begin(),bytes.begin()+8,kDalSegnoProfileMagic))
            throw std::runtime_error("unsupported Dal Segno emulator profile");
        Reader in{bytes,8};
        const auto format = in.u32();
        if (format == 2) {
            if (in.u32() != mes_.version) throw std::runtime_error("The profile belongs to a different edition");
        } else if (format != 1 || mes_.version == dc4::kDalSegnoAllAgeMesVersion || dc4::is_dc3_version(mes_.version)) {
            throw std::runtime_error("unsupported profile version");
        }
        const auto family=in.str(19), given=in.str(19);
        dc4::MesVm validator; if (!validator.set_personal_names(family,given)) throw std::runtime_error("invalid Dal Segno profile name");
        std::map<std::pair<int,int>,int> values;
        const auto count=in.count(3000);
        for (uint32_t n=0;n<count;++n) {
            const int bank=int(in.u32()), index=int(in.u32()), value=in.integer();
            const auto size=dalsegno_profile_bank_size(bank);
            const bool setting=bank==99 && std::find(std::begin(kDalSegnoSettings),std::end(kDalSegnoSettings),index)!=std::end(kDalSegnoSettings);
            if ((!setting && (!size || index<0 || index>=size)) || std::abs(int64_t(value))>1000000 ||
                (bank>=96 && bank!=99 && (value<0 || value>255)) || (bank==94 && (value<0 || value>100)) ||
                (bank==95 && (value<0 || value>1)) || !values.emplace(std::pair<int,int>{bank,index},value).second)
                throw std::runtime_error("invalid Dal Segno profile variable");
        }
        const auto track=in.count(41), scroll=in.count(36), repeat=in.count(2); const bool playlist=in.flag();
        std::array<bool,42> checks; for (auto& checked:checks) checked=in.flag();
        if (in.at!=bytes.size()) throw std::runtime_error("unexpected Dal Segno profile data");
        bool ignore_zeroed_dc3pp_sliders = false;
        if (is_dc3pp_profile_) {
            static constexpr int kPpSliders[] = {7, 8, 9, 11, 12, 26, 27, 29};
            bool all_zero = true;
            for (int idx : kPpSliders) {
                const auto it = values.find({99, idx});
                if (it == values.end() || it->second != 0) { all_zero = false; break; }
            }
            const auto has_on = [&](int idx) {
                const auto it = values.find({99, idx});
                return it != values.end() && it->second != 0;
            };
            ignore_zeroed_dc3pp_sliders = all_zero && (has_on(5) || has_on(14) || has_on(15) || has_on(10));
        }
        for (const auto& [key, value] : values) {
            const auto [bank, index] = key;
            if (ignore_zeroed_dc3pp_sliders && bank == 99 &&
                (index == 7 || index == 8 || index == 9 || index == 11 ||
                 index == 12 || index == 26 || index == 27 || index == 29)) continue;
            const bool dc3pp_unlock = is_dc3pp_profile_ &&
                (bank == 96 || (bank == 100 && index < 49));
            if ((bank == 97 || bank == 98 || dc3pp_unlock) && variable(bank, index)) continue;
            set_variable(bank, index, value);
        }
        vm_.set_personal_names(family,given); ds_family_name_=family; ds_given_name_=given;
        ds_music_track_=track; ds_music_scroll_=scroll; ds_music_repeat_=repeat;
        ds_music_checks_.fill(false);
        std::copy_n(checks.begin(), 42, ds_music_checks_.begin());
        set_variable(7,98,track); set_variable(9,60,scroll); set_variable(9,30,repeat); set_variable(3,29,playlist);
        if (is_dc3_profile_) sync_dalsegno_audio();
        if (error) error->clear(); return true;
    } catch (const std::exception& e) { if (error) *error=e.what(); return false; }
}

bool SceneRunner::save_dalsegno_profile(const std::string& directory, std::string* error) {
    try {
        const bool is_dc3 = dc4::is_dc3_version(mes_.version);
        if ((!dc4::is_dalsegno_version(mes_.version) && !is_dc3) || directory.empty())
            throw std::runtime_error("missing profile directory");
        Writer out; out.bytes.insert(out.bytes.end(),kDalSegnoProfileMagic,kDalSegnoProfileMagic+8);
        const bool versioned = is_dc3 || mes_.version == dc4::kDalSegnoAllAgeMesVersion;
        out.u32(versioned ? 2 : 1);
        if (versioned) out.u32(mes_.version);
        if (vm_.family_name().size()>19 || vm_.given_name().size()>19) throw std::runtime_error("Dal Segno names exceed the native save limit");
        out.str(vm_.family_name()); out.str(vm_.given_name());
        std::map<std::pair<int,int>,int> values;
        for (int bank:{93,94,95,96,97,98,100}) for (int i=0;i<dalsegno_profile_bank_size(bank);++i) values[{bank,i}]=variable(bank,i);
        for (int index:kDalSegnoSettings) values[{99,index}]=variable(99,index);
        out.u32(uint32_t(values.size()));
        for (const auto& value:values) { out.u32(value.first.first); out.u32(value.first.second); out.u32(uint32_t(value.second)); }
        out.u32(std::clamp(variable(7,98),0,41)); out.u32(std::clamp(variable(9,60),0,36)); out.u32(std::clamp(variable(9,30),0,2));
        out.flag(variable(3,29)!=0); for (size_t i=0;i<42;++i) out.flag(ds_music_checks_[i]);
        atomic_write(std::filesystem::path(directory)/"system-profile.dat",out.bytes);
        if (dc4::is_dc3pp_version(mes_.version)) {
            auto native = ds_system_template_.size() == 0x3C8C
                ? ds_system_template_
                : std::vector<uint8_t>(0x3C8C, 0);
            for (int i = 0; i < 100; ++i) {
                const uint8_t value = uint8_t(std::clamp(variable(100, i), 0, 255));
                native[0x0088 + i] = i < 49 ? std::max(native[0x0088 + i], value) : value;
            }
            const auto pack_bits = [&](int bank, size_t offset, int count) {
                for (int i = 0; i < count; ++i) {
                    if (variable(bank, i) != 0)
                        native[offset + size_t(i / 8)] |= uint8_t(1u << (i % 8));
                }
            };
            pack_bits(96, 0x00EC, 210);
            pack_bits(97, 0x0107, 591);
            pack_bits(98, 0x019D, 307);
            atomic_write(std::filesystem::path(directory) / "system.dat", native);
        } else {
            const auto layout = native_system_layout(mes_.version);
            const bool write_dc3_sys = (dc4::is_dc3wy_version(mes_.version) || dc4::is_dc3dd_version(mes_.version)) && layout.size > 0;
            if (layout.size > 0 && (ds_system_template_.size() == layout.size || write_dc3_sys)) {
                auto native = ds_system_template_.size() == layout.size
                    ? ds_system_template_ : std::vector<uint8_t>(layout.size, 0);
                auto integer=[&](size_t at,int value) { for (int i=0;i<4;++i) native[at+i]=uint8_t(uint32_t(value)>>(8*i)); };
                for (const auto& item:kDalSegnoNativeSettings) {
                    const size_t offset = native_setting_offset(layout, item.first, item.second);
                    if (!offset) continue;
                    integer(offset,item.first==11?99-variable(99,11):variable(99,item.first));
                }
                for (const auto& item: {std::pair<int,size_t>{96,layout.bank96},{97,layout.bank97},{98,layout.bank98},{100,layout.bank100}})
                    for (int i=0;i<dalsegno_profile_bank_size(item.first);++i) {
                        const uint8_t value = uint8_t(std::clamp(variable(item.first,i), 0, 255));
                        const bool preserve_unlock = item.first != 100 || (is_dc3_profile_ && i < 48);
                        native[item.second+i] = preserve_unlock ? std::max(native[item.second+i], value) : value;
                    }
                for (int i=0;i<20;++i) integer(layout.bank93+i*4,variable(93,i));
                for (int i=0;i<=50;++i) { integer(layout.bank95+i*40,variable(95,i)); integer(layout.bank95+4+i*40,variable(94,i)); }
                atomic_write(std::filesystem::path(directory)/"system.dat",native);
            }
        }
        if (error) error->clear(); return true;
    } catch (const std::exception& e) { if (error) *error=e.what(); return false; }
}

void SceneRunner::recover_dalsegno_progress(const std::set<std::string>& read_lines, const std::string& save_dir) {
    if (!is_dalsegno_profile_ && !is_dc3_profile_) return;
    load_dalsegno_catalogue();
    std::map<std::string, std::set<uint32_t>> positions;
    const auto scenario_key = [](const std::string& name) {
        auto key = dc4::save_lower(name);
        if (key.size() > 4 && key.substr(key.size() - 4) == ".mes") key.resize(key.size() - 4);
        return key;
    };
    for (const auto& line : read_lines) {
        const auto separator = line.rfind(':');
        if (separator == std::string::npos) continue;
        const auto script = scenario_key(line.substr(0, separator));
        if (!ds_scene_ids_.count(script)) continue;
        uint32_t position = 0;
        const auto end = line.data() + line.size();
        const auto result = std::from_chars(line.data() + separator + 1, end, position);
        if (result.ec == std::errc{} && result.ptr == end) positions[script].insert(position);
    }
    const uint32_t expected_version = is_dc3_profile_ ? dc3_game_version_ : dalsegno_game_version_;
    const auto load_scenario = [&](const std::string& script, dc4::MesFile* mes) {
        return mes->load_file(dc4::resolve_asset(data_ + "/MES/" + script + ".mes")) &&
            mes->version == expected_version;
    };
    for (const auto& [script, seen] : positions) {
        dc4::MesFile mes;
        if (!load_scenario(script, &mes)) continue;
        dc4::MesStream scan(mes);
        dc4::MesCommand command;
        std::vector<std::string> backgrounds;
        while (scan.next(&command)) {
            const auto opcode = dc4::mes_engine_command(command).opcode();
            // A recorded line proves the straight-line background commits
            // that lead to it. Branch joins can bypass the preceding commits.
            if (opcode == dc4::Opcode::SCOPE || opcode == dc4::Opcode::LABEL ||
                opcode == dc4::Opcode::TRANSFER || opcode == dc4::Opcode::TRANSFER_ALT ||
                opcode == dc4::Opcode::JUMP || opcode == dc4::Opcode::CHOICE)
                backgrounds.clear();
            if (opcode == dc4::Opcode::BACKGROUND) backgrounds.push_back(command.str);
            if (opcode != dc4::Opcode::DIALOGUE && opcode != dc4::Opcode::TEXT) continue;
            if (seen.count(scan.pos())) {
                award_dalsegno_scene(script);
                for (const auto& name : backgrounds) award_dalsegno_cg(name);
            }
            backgrounds.clear();
        }
    }
    if (is_dc3pp_profile_) {
        static constexpr struct { const char* script; int flag; } kEndings[] = {
            {"dc3pp_4_1500_a1_rcc", 1},
            {"dc3pp_4_1224_f3_srr", 2},
            {"dc3pp_4_1231_f2_hmn", 3},
            {"dc3pp_4_9999_a1_sra", 4},
            {"dc3pp_4_1311_b2_aoi", 5},
        };
        for (const auto& ending : kEndings) {
            const auto it = ds_scene_ids_.find(ending.script);
            if (it != ds_scene_ids_.end() && variable(98, it->second) != 0) {
                if (!variable(100, ending.flag)) set_variable(100, ending.flag, 1);
                if (!variable(100, 0)) set_variable(100, 0, 1);
                if (!variable(100, 28)) set_variable(100, 28, 1);
            }
        }
        return;
    }
    const auto slot_layout = native_slot_layout(expected_version);
    if (save_dir.empty() || !slot_layout.size) return;
    const auto prefix = dc4::save_lower(dc4::native_save_prefix(expected_version));
    std::error_code ec;
    for (std::filesystem::directory_iterator file(save_dir, ec), end; !ec && file != end; file.increment(ec)) {
        const auto filename = dc4::save_lower(file->path().filename().string());
        if (filename.rfind(prefix, 0) != 0) continue;
        if (filename != prefix + "00.dat" && filename != prefix + "01.dat" &&
            dc4::save_slot_number(filename, expected_version) < 0) continue;
        std::vector<uint8_t> bytes;
        if (!read_bytes(file->path().string(), &bytes) || bytes.size() != slot_layout.size ||
            bytes[slot_layout.banks + 9 * 100 + 7])
            continue;
        const auto field = [&](size_t offset, size_t size) {
            const auto* begin = reinterpret_cast<const char*>(bytes.data() + offset);
            const auto* end = std::find(begin, begin + size, '\0');
            return end == begin + size ? std::string{} : std::string(begin, end);
        };
        const auto script = scenario_key(field(8, 160));
        DsCheckpoint checkpoint(bytes, slot_layout.checkpoint);
        dc4::MesFile mes;
        if (!ds_scene_ids_.count(script) || !load_scenario(script, &mes) ||
            !resolve_ds_checkpoint(data_, script + ".mes", mes, &checkpoint, bytes[slot_layout.preview] == 0, nullptr)) continue;
        award_dalsegno_scene(script);
        award_dalsegno_cg(field(0xD8, 48));
    }
}

bool SceneRunner::capture_dalsegno_pc_save(std::vector<uint8_t>* destination, std::string* capture_error) {
    try {
        if (!destination) throw std::runtime_error("missing native save destination");
        const auto layout = native_slot_layout(mes_.version);
        if (!layout.size) throw std::runtime_error("unsupported native PC save edition");
        if (scene_end_ || !pending_movie_.empty() || script_wait_pending_)
            throw std::runtime_error("save at a dialogue after the current sequence finishes");
        dc4::MesCommand marker, c;
        bool found = false;
        dc4::MesStream scan(mes_);
        while (scan.next(&c) && c.pos < vm_.pos()) {
            const auto op = dc4::mes_engine_command(c).opcode();
            if (c.op == 3 || op == dc4::Opcode::CHECKPOINT) { marker = c; found = true; }
        }
        if (!found) throw std::runtime_error("no native checkpoint at this position");
        const bool marker_is_checkpoint = dc4::mes_engine_command(marker).opcode() == dc4::Opcode::CHECKPOINT;
        const bool automatic = current_line_.empty() && marker_is_checkpoint && vm_.pos() == marker.pos + marker.size;
        if (current_line_.empty() && !automatic && !vm_.waiting_for_choice())
            throw std::runtime_error("save at a dialogue or choice");
        const unsigned index = unsigned(marker.p1) | unsigned(marker.p2) << 8;
        dc4::MesFile original;
        if (!load_ds_script(data_, script_name_, mes_.version, &original))
            throw std::runtime_error("original scenario is unavailable");
        const bool dc3_patch_off = (is_dc3wy_profile_ || is_dc3dd_profile_) &&
            index < mes_.labels.size() && mes_.labels[index].offset == marker.pos;
        if (!automatic && (index >= original.labels.size() || index >= mes_.labels.size() ||
            mes_.labels[index].id != original.labels[index].id ||
            (mes_.labels[index].offset != marker.pos + marker.size && !dc3_patch_off)))
            throw std::runtime_error("invalid native checkpoint index");
        uint32_t marker_pc = 0, resume = 0, text_pc = 0;
        if (!map_dalsegno_offset(mes_, original, marker.pos + uint32_t(marker.size), &marker_pc)) {
            if (!automatic && (is_dc3wy_profile_ || is_dc3dd_profile_))
                marker_pc = original.labels[index].offset;
            else
                throw std::runtime_error("native checkpoint does not match the original scenario");
        }
        if (marker_pc < marker.size)
            throw std::runtime_error("native checkpoint does not match the original scenario");
        dc4::MesStream native(original);
        native.seek(marker_pc - uint32_t(marker.size));
        if (!native.next(&c) || c.op != marker.op || c.p1 != marker.p1 || c.p2 != marker.p2 ||
            native.pos() != marker_pc || (!automatic && original.labels[index].offset != marker_pc))
            throw std::runtime_error("native checkpoint does not match the original scenario");
        if (automatic) resume = text_pc = marker_pc;
        std::string native_line, native_speaker;
        while (!automatic && native.next(&c)) {
            const auto op = dc4::mes_engine_command(c).opcode();
            if (c.op == 3 || op == dc4::Opcode::CHECKPOINT) break;
            if (!text_pc && c.kind == dc4::CmdKind::Text) {
                if (op == dc4::Opcode::SPEAKER) native_speaker = dalsegno_text(c.str);
                else { text_pc = c.pos; native_line = dalsegno_text(c.str); }
            }
            if (c.op == 6 || op == dc4::Opcode::CLEAR_CHOICES) { resume = c.pos + uint32_t(c.size); break; }
        }
        if (!resume) throw std::runtime_error("native dialogue pause is unavailable");
        std::vector<uint8_t> out(layout.size, 0);
        auto u32 = [&](size_t at, uint32_t value) { for (int i=0;i<4;++i) out.at(at+i)=uint8_t(value>>(i*8)); };
        auto number = [&](size_t at, float value) { uint32_t bits; std::memcpy(&bits,&value,4); u32(at,bits); };
        auto text = [&](size_t at, size_t capacity, const std::string& value) {
            if (value.size() >= capacity || value.find('\0') != std::string::npos)
                throw std::runtime_error("text cannot fit the native save");
            std::copy(value.begin(), value.end(), out.begin()+at);
        };
        auto name = [&](size_t at, size_t capacity, std::string value) {
            if (!value.empty() && !resource_name(value)) throw std::runtime_error("invalid native resource");
            std::replace(value.begin(),value.end(),'/','\\'); text(at,capacity,value);
        };
        auto script = script_name_;
        if (dc4::save_lower(script).size()>4 && dc4::save_lower(script).substr(script.size()-4)==".mes") script.resize(script.size()-4);
        name(8,160,script);
        u32(layout.checkpoint,resume); u32(layout.checkpoint+4,automatic?0:original.labels[index].id);
        u32(layout.checkpoint+8,automatic?0:index); u32(layout.checkpoint+12,text_pc?text_pc:marker_pc);
        for (int bank=0;bank<=10;++bank) for (int i=0;i<100;++i) out[layout.banks+bank*100+i]=uint8_t(variable(bank,i));
        const auto now=std::time(nullptr); std::tm local{};
#ifdef _WIN32
        localtime_s(&local,&now);
#else
        localtime_r(&now,&local);
#endif
        const int fields[]={local.tm_mon+1,local.tm_mday,local.tm_hour,local.tm_min,(local.tm_year+1900)%100,local.tm_sec};
        for (size_t i=0;i<6;++i) out[layout.date+i]=uint8_t(fields[i]);
        if (layout.given && layout.family) {
            text(layout.given,20,vm_.given_name()); text(layout.family,20,vm_.family_name());
        }
        // PC preview fields are fixed width. The checkpoint retains the full translated line.
        const auto& preview = current_line_.size() < 260 ? current_line_ : native_line;
        text(layout.preview,260,preview);
        text(layout.speaker,128,speaker_.size() < 128 ? speaker_ : native_speaker);
        text(layout.preview2,260,preview);
        for (size_t i=0;i<layout.record_count;++i) {
            const size_t at=layout.records+i*layout.record_stride;
            number(at+0x50,1); number(at+0x54,100); number(at+0x58,100);
            u32(at+0x38,uint32_t(layout.screen_w)); u32(at+0x3C,uint32_t(layout.screen_h));
            number(at+0x68,float(layout.screen_w)); number(at+0x6C,float(layout.screen_h));
            u32(at+0x80,1); u32(at+layout.priority_off,i==0?0:50);
        }
        auto renderer = [&](int record,const Image& image,float x,float y,float scale,int alpha,int priority,float pivot_x,float pivot_y) {
            const size_t at=layout.records+size_t(record)*layout.record_stride;
            if (is_dc3wy_profile_ || is_dc3dd_profile_) {
                number(at-0x14,x); number(at-0x10,y);
            } else {
                number(at,x); number(at+4,y);
            }
            number(at+0x18,x); number(at+0x1C,y);
            int texture=1; while (texture<std::max(image.w,image.h)) texture*=2;
            for (size_t field : {0x20u,0x24u,0x70u,0x74u,0x78u,0x7Cu}) number(at+field,float(texture));
            number(at+0x28,float(image.w)); number(at+0x2C,float(image.h));
            number(at+0x48,float(image.w)); number(at+0x4C,float(image.h));
            number(at+0x50,alpha/255.f); number(at+0x54,scale*100); number(at+0x58,scale*100);
            number(at+0x60,pivot_x); number(at+0x64,pivot_y); u32(at+layout.priority_off,uint32_t(priority));
            number(at+0xB8,x); number(at+0xBC,y); number(at+0xC0,scale*100);
        };
        if (mask_.valid()) name(0xA8 + (is_dc3dd_profile_ ? 21 : 16) * 48, 48, mask_.name);
        if (!ds_petals_.name.empty()) name(0xA8 + 17 * 48, 48, ds_petals_.name);
        for (const auto& item : layers_) {
            const int slot = item.first;
            if (slot != 1 && (slot < 16 || slot > 18)) {
                if (is_dc3_profile_) continue;
                throw std::runtime_error("unsupported background layer");
            }
            const int record = slot == 1 ? 0 : slot - 13;
            const size_t at = layout.records + size_t(record) * layout.record_stride;
            const auto& image=item.second;
            const float scale=image.native_placement?image.native_scale:std::max(float(layout.screen_w)/image.w,float(layout.screen_h)/image.h)*camera_scale_;
            const float x=image.native_placement?image.native_x:-(camera_scale_-1)*camera_x_;
            const float y=image.native_placement?image.native_y:-(camera_scale_-1)*camera_y_;
            // Native zero pivots scale around the image centre.
            const float raw_x=x-image.w/2.f*(1-scale),raw_y=y-image.h/2.f*(1-scale);
            name(0xA8 + size_t(slot) * 48, 48, image.name);
            renderer(record, image, raw_x, raw_y, scale, image.native_alpha, 0, 0, 0);
            u32(at+layout.active_flag_off, 1);
            const auto pan = ds_background_motion_.find(slot);
            if (pan != ds_background_motion_.end()) {
                const auto& motion = pan->second;
                const float target_x = raw_x + motion.to_x - x;
                const float target_y = raw_y + motion.to_y - y;
                const double frames = motion.duration_ms * 60.0 / 1000;
                number(at+0x18, target_x); number(at+0x1C, target_y);
                number(at+0x88, target_x); number(at+0x8C, target_y);
                number(at+0x90, float((motion.to_x - motion.from_x) / frames));
                number(at+0x94, float((motion.to_y - motion.from_y) / frames));
                u32(at+0xC8, x != motion.to_x);
                u32(at+0xCC, y != motion.to_y);
            }
            if (slot != 1) continue;
            const auto camera=ds_camera_layers_.find(-1);
            if(camera!=ds_camera_layers_.end()) {
                const auto& base=camera->second;
                number(layout.records+0xB8,base.base_x-image.w/2.f*(1-base.base_scale));
                number(layout.records+0xBC,base.base_y-image.h/2.f*(1-base.base_scale));
                number(layout.records+0xC0,base.base_scale*100); u32(layout.records+0xC4,1);
            }
        }
        for (size_t i=0;i<sprites_.size();++i) {
            const auto& sprite=sprites_[i];
            int slot=-1,record=-1;
            if (is_dc3dd_profile_) {
                if (i < 6) { slot = int(i) + 4; record = (int(i) + 1) * 10; }
                else if (i == 13) { slot = 30; record = 51; }
                else continue;
            } else if (is_dc3wy_profile_) {
                if (i < 4) { slot = int(i) + 2; record = (int(i) + 1) * 10; }
                else if (i == 13) { slot = 25; record = 51; }
                else continue;
            } else {
                if (i<4) {slot=int(i)+2;record=(int(i)+1)*10;}
                else if (i<8) {slot=int(i)+2;record=(int(i)-3)*10+2;}
                else if (i==12) {slot=19;record=65;}
                else if (i==13) {slot=23;record=51;}
                else if (sprite.visible && sprite.img.valid()) throw std::runtime_error("unsupported Dal Segno sprite layer");
                else continue;
            }
            const auto& transform = (!is_dc3_profile_ && i>=4 && i<8) ? sprites_[i-4] : sprite;
            Image canvas; canvas.w=sprite.canvas_w?sprite.canvas_w:sprite.img.w; canvas.h=sprite.canvas_h?sprite.canvas_h:sprite.img.h;
            renderer(record,canvas,float(transform.position(0)),float(transform.position(1)),transform.scale,transform.alpha,sprite.priority,float(transform.x),float(transform.y));
            const auto camera=ds_camera_layers_.find(int((!is_dc3_profile_ && i>=4 && i<8)?i-4:i));
            if(camera!=ds_camera_layers_.end()) {
                const auto& base=camera->second; const size_t at=layout.records+size_t(record)*layout.record_stride;
                number(at+0xB8,base.base_x); number(at+0xBC,base.base_y);
                number(at+0xC0,base.base_scale*100); u32(at+0xC4,1);
            }
            u32(layout.records+size_t(record)*layout.record_stride+0x80,sprite.visible && transform.visible?1:0);
            if (sprite.img.valid()) name(0xA8+size_t(slot)*48,48,sprite.image);
        }
        scene_audio_.load_names(); const auto audio=scene_audio_.capture_snapshot();
        if (audio.bgm_playing) {
            if (audio.bgm_id<0 || size_t(audio.bgm_id)>=scene_audio_.bgm_names().size()) throw std::runtime_error("invalid native BGM");
            name(layout.bgm,40,scene_audio_.bgm_names()[audio.bgm_id]);
        }
        for (size_t i=0;i<audio.looped_se.size();++i) {
            const auto& se=audio.looped_se[i];
            if (i>=4 || se.id<0 || size_t(se.id)>=scene_audio_.se_names().size()) throw std::runtime_error("invalid native looping SE");
            name(layout.se+i*32,32,scene_audio_.se_names()[se.id]); u32(layout.se_flag+i*4,1);
        }
        if (layout.tail_flag) u32(layout.tail_flag,1);
        *destination=std::move(out); if (capture_error) capture_error->clear(); return true;
    } catch (const std::exception& error) { if (capture_error) *capture_error=error.what(); return false; }
}

bool SceneRunner::restore_dalsegno_pc_save(const std::vector<uint8_t>& bytes, std::string* restore_error) {
    try {
        const uint32_t expected_version = is_dc3_profile_ ? dc3_game_version_ : dalsegno_game_version_;
        const auto layout = native_slot_layout(expected_version);
        if (!layout.size || bytes.size() != layout.size)
            throw std::runtime_error("truncated or unsupported native PC save");
        auto integer=[&](size_t at) { Reader in{bytes,at}; return in.u32(); };
        auto number=[&](size_t at) { auto bits=integer(at); float value; std::memcpy(&value,&bits,4); if (!std::isfinite(value) || std::abs(value)>65535) throw std::runtime_error("invalid native renderer scalar"); return value; };
        auto text=[&](size_t at,size_t capacity) {
            size_t end=at; while (end<at+capacity && bytes[end]) ++end;
            if (end==at+capacity) throw std::runtime_error("unterminated native save text");
            return std::string(reinterpret_cast<const char*>(bytes.data()+at),end-at);
        };
        auto name=[&](size_t at,size_t capacity) { auto value=text(at,capacity); if (!value.empty() && !resource_name(value)) throw std::runtime_error("unsafe native resource"); return value; };
        auto script=name(8,160); if (!resource_name(script,false)) throw std::runtime_error("invalid native scenario");
        if (script.find('.')==std::string::npos) script+=".mes";
        SceneRunner candidate(data_);
        if (!candidate.load_script(data_+"/MES/"+script) || candidate.mes_.version != expected_version)
            throw std::runtime_error("saved native scenario is unavailable");
        DsCheckpoint checkpoint(bytes, layout.checkpoint);
        bool automatic = false;
        if (!resolve_ds_checkpoint(data_, script, candidate.mes_, &checkpoint, text(layout.preview,260).empty(), &automatic))
            throw std::runtime_error("invalid native checkpoint table or resume position");
        dc4::MesVmSnapshot current; std::string error;
        if (vm_.capture_snapshot(&current,&error)) for (const auto& item:current.variables)
            if (item.first.first>10) candidate.set_variable(item.first.first,item.first.second,item.second);
        for (int bank=0;bank<=10;++bank) for (int i=0;i<100;++i) candidate.set_variable(bank,i,bytes[layout.banks+bank*100+i]);
        if (layout.given && layout.family) {
            if (!candidate.vm_.set_personal_names(text(layout.family,20),text(layout.given,20)))
                throw std::runtime_error("invalid saved Dal Segno personal name");
        }
        candidate.current_line_=text(layout.preview,260);
        if (candidate.current_line_.empty() && !automatic) candidate.current_line_=text(layout.preview2,260);
        candidate.speaker_=text(layout.speaker,128);
        if (!automatic && !candidate.current_line_.empty()) {
            dc4::MesStream dialogue(candidate.mes_);
            const auto start = candidate.mes_.labels[checkpoint.index].offset;
            dialogue.seek(start);
            dc4::MesCommand command;
            std::string speaker;
            while (dialogue.pos() < checkpoint.resume && dialogue.next(&command)) {
                const auto op = dc4::mes_engine_command(command).opcode();
                if (command.op == 3 && command.pos > start) break;
                if (op == dc4::Opcode::CHECKPOINT) break;
                if (command.kind != dc4::CmdKind::Text) continue;
                if (op == dc4::Opcode::SPEAKER) speaker = candidate.dalsegno_text(command.str);
                else if (command.pos == checkpoint.pc || checkpoint.pc == start) {
                    candidate.current_line_ = candidate.dalsegno_text(command.str);
                    candidate.speaker_ = speaker;
                    break;
                } else speaker.clear();
            }
        }
        candidate.vm_.seek_to_pc(checkpoint.resume);
        for (const int slot : {1, 16, 17, 18}) {
            const auto background = name(0xA8 + size_t(slot) * 48, 48);
            if (background.empty()) continue;
            const size_t at = layout.records + size_t(slot == 1 ? 0 : slot - 13) * layout.record_stride;
            if (slot != 1 && (!integer(at+layout.active_flag_off) || !integer(at+0x80))) {
                if (slot == 16 || slot == 17) candidate.load_slot(slot, background);
                continue;
            }
            candidate.load_layer(slot, background);
            if (!candidate.layers_.count(slot)) {
                if (is_dc3_profile_) continue;
                throw std::runtime_error("saved background is unavailable");
            }
            auto& image = candidate.layers_[slot];
            if (!is_dc3_profile_) {
                image.native_placement=true; image.native_x=number(at)+number(at+0xC); image.native_y=number(at+4)+number(at+0x10);
                image.native_scale=number(at+0x54)/100; image.native_alpha=int(std::lround(std::clamp(number(at+0x50),0.f,1.f)*255));
                if (image.native_scale<=0 || std::abs(number(at+0x58)/100-image.native_scale)>0.001f || number(at+0x5C)!=0)
                    throw std::runtime_error("unsupported Dal Segno background transform");
                image.native_x+=image.w/2.f*(1-image.native_scale); image.native_y+=image.h/2.f*(1-image.native_scale);
                if (slot == 1 && integer(at+0xC4)) {
                    DsCameraLayer camera; camera.base_scale=number(at+0xC0)/100;
                    camera.base_x=number(at+0xB8)+image.w/2.f*(1-camera.base_scale);
                    camera.base_y=number(at+0xBC)+image.h/2.f*(1-camera.base_scale);
                    if(camera.base_scale<=0 || camera.base_scale>655.35) throw std::runtime_error("invalid Dal Segno original background scale");
                    candidate.ds_camera_layers_.emplace(-1,camera);
                }
                if (!integer(at+0x80)) image.native_alpha=0;
                const float vx = integer(at+0xC8) ? number(at+0x90) : 0;
                const float vy = integer(at+0xCC) ? number(at+0x94) : 0;
                if (vx || vy) {
                    CameraMotion motion;
                    motion.from_x = image.native_x; motion.from_y = image.native_y;
                    motion.to_x = vx ? number(at+0x88) + image.w/2.f*(1-image.native_scale) : motion.from_x;
                    motion.to_y = vy ? number(at+0x8C) + image.h/2.f*(1-image.native_scale) : motion.from_y;
                    const double x_frames = vx ? (motion.to_x - motion.from_x) / vx : 0;
                    const double y_frames = vy ? (motion.to_y - motion.from_y) / vy : 0;
                    motion.duration_ms = std::max(x_frames, y_frames) * 1000.0 / 60;
                    if (motion.duration_ms > 0) candidate.ds_background_motion_.emplace(slot, motion);
                }
            }
        }
        const int sprite_count = is_dc3dd_profile_ ? 7 : is_dc3wy_profile_ ? 5 : 10;
        for (int i=0;i<sprite_count;++i) {
            int index = 0, slot = 0, record = 0;
            if (is_dc3dd_profile_) {
                index = i < 6 ? i : 13;
                slot = i < 6 ? i + 4 : 30;
                record = i < 6 ? (i + 1) * 10 : 51;
            } else if (is_dc3wy_profile_) {
                index = i < 4 ? i : 13;
                slot = i < 4 ? i + 2 : 25;
                record = i < 4 ? (i + 1) * 10 : 51;
            } else {
                index = i<8?i:i==8?12:13;
                slot = i<8?i+2:i==8?19:23;
                record = i<4?(i+1)*10:i<8?(i-3)*10+2:i==8?65:51;
            }
            const auto resource=name(0xA8+size_t(slot)*48,48);
            const size_t at=layout.records+size_t(record)*layout.record_stride;
            auto& sprite=candidate.sprites_[size_t(index)];
            if (!resource.empty()) {
                candidate.load_bst(index,resource,slot);
                if (!sprite.img.valid()) {
                    if (is_dc3_profile_) continue;
                    throw std::runtime_error("saved sprite is unavailable: "+resource);
                }
            }
            const float raw_scale = number(at+0x54)/100.f;
            if (is_dc3wy_profile_ || is_dc3dd_profile_) {
                float sx = number(at+0x18), sy = number(at+0x1C);
                if (sx == 0.f && sy == 0.f && at >= 0x14) {
                    sx = number(at-0x14);
                    sy = number(at-0x10);
                }
                sprite.cur_x = int(std::lround(sx));
                sprite.cur_y = int(std::lround(sy));
            } else {
                sprite.cur_x=int(std::lround(number(at)+number(at+0xC))); sprite.cur_y=int(std::lround(number(at+4)+number(at+0x10)));
            }
            sprite.scale = raw_scale > 0 ? raw_scale : 1.0f;
            sprite.x=int(std::lround(number(at+0x60))); sprite.y=int(std::lround(number(at+0x64)));
            sprite.alpha=int(std::lround(std::clamp(number(at+0x50),0.f,1.f)*255));
            sprite.priority=int(integer(at+layout.priority_off));
            sprite.visible=!resource.empty() && integer(at+0x80)!=0;
            if (!is_dc3_profile_) {
                if (sprite.scale<=0 || sprite.scale>655.35 || sprite.priority>100 || std::abs(number(at+0x58)/100-sprite.scale)>0.001f || number(at+0x5C)!=0)
                    throw std::runtime_error("unsupported Dal Segno sprite transform");
                if(index<4 && integer(at+0xC4)) {
                    DsCameraLayer camera; camera.base_x=number(at+0xB8); camera.base_y=number(at+0xBC); camera.base_scale=number(at+0xC0)/100;
                    if(camera.base_scale<=0 || camera.base_scale>655.35) throw std::runtime_error("invalid Dal Segno original sprite scale");
                    candidate.ds_camera_layers_.emplace(index,camera);
                }
            }
        }
        candidate.ds_camera_locked_ = !candidate.ds_camera_layers_.empty();
        auto audio=candidate.scene_audio_.capture_snapshot(); candidate.scene_audio_.load_names();
        auto normal=[](std::string value) {
            std::replace(value.begin(),value.end(),'\\','/'); value=dc4::save_lower(value);
            if (value.size()>4 && value.substr(value.size()-4)==".pcm") value.resize(value.size()-4);
            return value;
        };
        auto lookup=[&](const std::vector<std::string>& names,const std::string& resource) {
            auto found=std::find_if(names.begin(),names.end(),[&](const std::string& value) { return normal(value)==normal(resource); });
            if (found==names.end()) return -1;
            return int(found-names.begin());
        };
        const auto bgm=name(layout.bgm,40);
        if (!bgm.empty()) {
            const int id = lookup(candidate.scene_audio_.bgm_names(), bgm);
            if (id < 0 && !is_dc3_profile_) throw std::runtime_error("saved Dal Segno audio is unavailable: "+bgm);
            if (id >= 0) { audio.bgm_id = id; audio.bgm_playing = true; audio.bgm_mode = 1; }
        }
        for (int i=0;i<4;++i) {
            const auto se=name(layout.se+size_t(i)*32,32); if (se.empty() || !integer(layout.se_flag+size_t(i)*4)) continue;
            const auto resource=normal(se); const int channel=resource.rfind("se/201",0)==0?7:resource.rfind("se/200",0)==0 || resource.rfind("se/202",0)==0 || resource.rfind("se/473",0)==0?6:2;
            const int id = lookup(candidate.scene_audio_.se_names(), se);
            if (id < 0 && !is_dc3_profile_) throw std::runtime_error("saved Dal Segno audio is unavailable: "+se);
            if (id >= 0) audio.looped_se.push_back({id,channel,0});
        }
        if (!candidate.scene_audio_.restore_snapshot(audio,false,&error)) throw std::runtime_error(error);
        if (is_dc3_profile_) {
            candidate.recover_script_particles(checkpoint.resume);
            if (!candidate.current_line_.empty() && !candidate.dc3_toolbar_buttons_.empty())
                candidate.buttons_ = candidate.dc3_toolbar_buttons_;
        }
        std::vector<uint8_t> state;
        if (!candidate.capture_state(&state,&error) || !restore_state(state,&error)) throw std::runtime_error(error);
        // Resume autosaves on the live scene so authored waits use the host's animation settings.
        if (automatic) advance_to_next_text();
        if (restore_error) restore_error->clear(); return true;
    } catch (const std::exception& error) { if (restore_error) *restore_error=error.what(); return false; }
}

bool SceneRunner::save_load_allowed() const {
    if (ds_replay_active_ || dalsegno_gallery_active() || dcpc_gallery_active_ || minigame_active()) return false;
    if (mes_.dialect == dc4::MesDialect::DCWS) return variable(5, 4) == 0 && variable(9, 7) == 0;
    if (dc4::is_dc1_dialect(mes_.dialect)) return variable(9, 7) == 0;
    if (dc2dm_ui_ || mes_.dialect == dc4::MesDialect::ClassicDM)
        return variable(9, 7) == 0;
    if (dc2pc_ui_ || dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version))
        return variable(9, 7) != 1;
    // DC4 and DC4PH win_size.mes disable persistence for any nonzero replay
    // flag. Other modern games can assign this variable a different meaning.
    return !dc4_replay_profile_ || variable(9, 7) == 0;
}

void SceneRunner::finish_replay() {
    if (mes_.dialect == dc4::MesDialect::ClassicDM && mes_.version == 0x9D72) {
        finish_dc2dm_transition();
        dc2dm_transition_ = {};
        dc2dm_transition_mask_ = {};
        script_wait_pending_ = false;
        script_wait_ms_ = 0;
        script_wait_skippable_ = true;
    }
    if (save_load_allowed()) return;
    if (minigame_) {
        minigame_.reset();
        script_wait_pending_ = false;
        script_wait_ms_ = 0;
        script_wait_skippable_ = true;
    }
    if (dc4::is_dc1_dialect(mes_.dialect)) merge_dcpc_clear_progress();
    set_variable(9, 7, 0);
    if (dc2pc_ui_ || dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version))
        set_variable(3, 30, 0);
}

bool SceneRunner::save_state(const std::string& filename, int dcpc_save_icon) {
    try {
        if (!save_load_allowed()) throw std::runtime_error("Save/Load unavailable during scene replay");
        const std::filesystem::path target(filename);
        if (!dc4::dalsegno_save_name_matches(target.filename().string(), dalsegno_game_version_))
            throw std::runtime_error("The save belongs to a different Dal Segno edition");
        if (!dc4::dc3_save_name_matches(target.filename().string(), dc3_game_version_))
            throw std::runtime_error("The save belongs to a different D.C. III edition");
        std::vector<uint8_t> snapshot;
        std::string error;
        if (!capture_state(&snapshot, &error, dcpc_save_icon)) throw std::runtime_error(error);
        std::string extension=target.extension().string();
        std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return char(std::tolower(c));});
        if (extension == ".dat" && mes_.dialect == dc4::MesDialect::DCPC) {
            std::vector<uint8_t> native;
            if (!capture_dcpc_pc_save(&native, &error, dcpc_save_icon)) throw std::runtime_error(error);
            write_pc_pair(target, native, snapshot);
            if (dc4::save_slot_number(target.filename().string(), mes_.version) > 0) {
                try {
                    write_pc_pair(dc4::save_target(target.parent_path(), mes_.version, 0), native, snapshot);
                } catch (const std::exception& failure) {
                    throw std::runtime_error("slot saved, but latest-copy save failed: " + std::string(failure.what()));
                }
            }
        } else if (extension == ".dat" && dc4::is_dc1_fandisk_dialect(mes_.dialect)) {
            std::vector<uint8_t> native;
            if (!capture_dc1_fandisk_pc_save(&native, &error, dcpc_save_icon)) throw std::runtime_error(error);
            write_pc_pair(target, native, snapshot);
            if (dc4::save_slot_number(target.filename().string(), mes_.version) > 0) {
                try {
                    write_pc_pair(dc4::save_target(target.parent_path(), mes_.version, 0), native, snapshot);
                } catch (const std::exception& failure) {
                    throw std::runtime_error("slot saved, but latest-copy save failed: " + std::string(failure.what()));
                }
            }
        } else if (extension == ".dat" && mes_.dc2pc_story_controls && dc2pc_button_wait_) {
            // The DC2PC native writer only knows dialogue (7) and text choices (9).
            atomic_write(target, snapshot);
        } else if (extension == ".dat" && dc4::is_dalsegno_if_version(mes_.version)) {
            atomic_write(target, snapshot);
            if (dc4::save_slot_number(target.filename().string(), mes_.version) > 0) {
                const std::string latest_name = dc4::native_save_prefix(mes_.version) + "00.dat";
                const std::string latest_lower = dc4::save_lower(latest_name);
                auto latest = target.parent_path() / latest_name;
                std::error_code ec;
                for (std::filesystem::directory_iterator i(target.parent_path().empty() ? "." : target.parent_path(), ec), end;
                     !ec && i != end; i.increment(ec))
                    if (i->is_regular_file(ec) && dc4::save_lower(i->path().filename().string()) == latest_lower) {
                        latest = i->path();
                        break;
                    }
                atomic_write(latest, snapshot);
            }
        } else if(extension==".dat") {
            const bool ds = dc4::is_dalsegno_version(mes_.version);
            const bool pp = dc4::is_dc3pp_version(mes_.version);
            const bool dc3_fd = dc4::is_dc3wy_version(mes_.version) || dc4::is_dc3dd_version(mes_.version);
            std::vector<uint8_t> native;
            if (!capture_pc_save(&native, &error)) {
                if (!dc3_fd) throw std::runtime_error(error);
                atomic_write(target, snapshot);
            } else {
                // A crash between writes leaves an unmatched companion, safely ignored.
                write_pc_pair(target, native, snapshot, ds);
            }
            if ((mes_.version==0x5F69 || mes_.version==0x9C69 || mes_.version==0x3B69 || ds || pp || dc3_fd) &&
                dc4::save_slot_number(target.filename().string(),mes_.version)>0) {
                const std::string latest_name = (ds || dc3_fd) ? dc4::native_save_prefix(mes_.version) + "00.dat" :
                    pp ? "DC3PP03.dat" :
                    mes_.version == 0x3B69 ? "DC2SC01.dat" : mes_.version == 0x9C69 ? "DC2FL01.dat" : "dc2ty01.dat";
                auto latest=target.parent_path()/latest_name;
                std::error_code ec;
                for (std::filesystem::directory_iterator i(target.parent_path().empty()?".":target.parent_path(),ec),end;
                     !ec && i!=end;i.increment(ec))
                    if (i->is_regular_file(ec) && dc4::save_lower(i->path().filename().string())==dc4::save_lower(latest_name)) {
                        latest=i->path();break;
                    }
                try {
                    if (native.empty()) atomic_write(latest, snapshot);
                    else write_pc_pair(latest, native, snapshot, ds);
                } catch (const std::exception& failure) {
                    throw std::runtime_error("slot saved, but latest-copy save failed: "+std::string(failure.what()));
                }
            }
        } else atomic_write(target,snapshot);
        last_error_.clear();
        return true;
    } catch (const std::exception& error) { last_error_ = error.what(); return false; }
}

bool SceneRunner::load_state(const std::string& filename) {
    try {
        const bool dcws_replay_load = mes_.dialect == dc4::MesDialect::DCWS && variable(9, 7) == 0;
        if (!save_load_allowed() && !dcws_replay_load)
            throw std::runtime_error("Save/Load unavailable during scene replay");
        const std::filesystem::path target(filename);
        if (!dc4::dalsegno_save_name_matches(target.filename().string(), dalsegno_game_version_))
            throw std::runtime_error("The save belongs to a different Dal Segno edition");
        if (!dc4::dc3_save_name_matches(target.filename().string(), dc3_game_version_))
            throw std::runtime_error("The save belongs to a different D.C. III edition");
        std::ifstream file(filename, std::ios::binary | std::ios::ate);
        if (!file) throw std::runtime_error("save not found: " + filename);
        const auto size = file.tellg();
        if (size < 24 || size > std::streamoff(kMaxSave + 24)) throw std::runtime_error("invalid save size");
        file.seekg(0);
        std::vector<uint8_t> bytes(size_t(size), 0);
        if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) throw std::runtime_error("cannot read complete save");
        std::string error;
        bool ok = false;
        if (bytes.size() >= 8 && !std::memcmp(bytes.data(), kMagic, 8)) {
            ok = restore_state(bytes, &error);
        } else {
            std::vector<uint8_t> companion;
            const auto ds_companion=target.parent_path()/(target.stem().string()+".arisa.dat");
            const bool found_companion = (dc4::is_dalsegno_base_version(dalsegno_game_version_) &&
                read_bytes(ds_companion.string(),&companion)) || read_bytes(filename+".arisa",&companion);
            std::vector<uint8_t> snapshot;
            if (found_companion && unpack_pc_companion(bytes, companion, &snapshot))
                ok = restore_state(snapshot, &error);
            if(!ok) ok = restore_pc_save(bytes, &error);
        }
        if (!ok) throw std::runtime_error(error);
        last_error_.clear();
        return true;
    } catch (const std::exception& error) { last_error_ = error.what(); return false; }
}

bool SceneRunner::restore_pc_save(const std::vector<uint8_t>& bytes, std::string* restore_error) {
    if (dc4::is_dalsegno_base_version(dalsegno_game_version_) ||
        dc4::is_dc3wy_version(dc3_game_version_) || dc4::is_dc3dd_version(dc3_game_version_))
        return restore_dalsegno_pc_save(bytes, restore_error);
    dc4::MesFile identity;
    const bool loaded_main = identity.load_file(dc4::resolve_asset(data_ + "/MES/main.mes"));
    if (mes_.dialect == dc4::MesDialect::DCPC || (loaded_main && identity.dialect == dc4::MesDialect::DCPC))
        return restore_dcpc_pc_save(bytes, restore_error);
    if (dc4::is_dc1_fandisk_dialect(mes_.dialect) || (loaded_main && dc4::is_dc1_fandisk_dialect(identity.dialect)))
        return restore_dc1_fandisk_pc_save(bytes, restore_error);
    if (mes_.version == 0x9D72 || dc4::is_dc3pp_version(mes_.version) ||
        (loaded_main && (identity.version == 0x9D72 || dc4::is_dc3pp_version(identity.version))))
        return restore_dc2dm_pc_save(bytes, restore_error);
    if (mes_.version == 0x9969 || (loaded_main && identity.version == 0x9969))
        return restore_dc2pc_pc_save(bytes, restore_error);
    if (mes_.version == 0x5F69 || identity.version == 0x5F69)
        return restore_dc2pc_pc_save(bytes, restore_error, true, false);
    if (mes_.version == 0x9C69 || identity.version == 0x9C69)
        return restore_dc2pc_pc_save(bytes, restore_error, false, true, false);
    if (mes_.version == 0x3B69 ||
        (identity.load_file(dc4::resolve_asset(data_ + "/MES/title_01.mes")) && identity.version == 0x3B69))
        return restore_dc2pc_pc_save(bytes, restore_error, false, false, true);
    try {
        if(bytes.size()!=0x56FE4) throw std::runtime_error("truncated or unsupported DC4 PC save");
        auto integer=[&](size_t at){Reader reader{bytes,at};return reader.u32();};
        auto number=[&](size_t at){const auto bits=integer(at);float value;std::memcpy(&value,&bits,4);if(!std::isfinite(value)||std::abs(value)>100000)throw std::runtime_error("invalid native renderer scalar");return value;};
        auto name=[&](size_t at,size_t capacity){
            size_t end=at;while(end<at+capacity && bytes[end])++end;
            if(end==at+capacity)throw std::runtime_error("unterminated PC save resource");
            std::string value(reinterpret_cast<const char*>(bytes.data()+at),end-at);
            if(!value.empty()&&!resource_name(value))throw std::runtime_error("unsafe PC save resource");
            return value;
        };
        std::string script=name(8,160);
        if(!resource_name(script,false))throw std::runtime_error("invalid PC scenario");
        if(script.find('.')==std::string::npos)script+=".mes";
        SceneRunner candidate(data_);
        if(!candidate.load_script(data_+"/MES/"+script))throw std::runtime_error(candidate.last_error_);
        if(candidate.mes_.version!=0xAAB6 && candidate.mes_.version!=0xABB6)throw std::runtime_error("PC save scenario has an unsupported format");
        const auto checkpoint=integer(0xAFC);
        if(checkpoint>65535)throw std::runtime_error("invalid PC save checkpoint");
        std::vector<dc4::MesCommand> commands;
        dc4::MesStream stream(candidate.mes_);dc4::MesCommand c;
        size_t target=size_t(-1);
        while(stream.next(&c)) {
            if((c.op==3 || c.op==4) && (uint32_t(c.p1)|uint32_t(c.p2)<<8)==checkpoint) {
                if(target!=size_t(-1))throw std::runtime_error("ambiguous PC save checkpoint");
                target=commands.size();
            }
            commands.push_back(c);
        }
        if(target==size_t(-1))throw std::runtime_error("saved checkpoint is unavailable in this scenario");
        // Preserve system/route progress. Native slot records contain only the
        // local story banks; importing a slot must never unlock every route.
        for(int bank : {96,97,98,100}) {
            const int count=bank==97?1200:bank==98?650:bank==100?150:400;
            for(int i=0;i<count;++i)candidate.set_variable(bank,i,variable(bank,i));
        }
        for(int bank=0;bank<=10;++bank)for(int i=0;i<100;++i)candidate.set_variable(bank,i,bytes[0x184EC+bank*100+i]);
        // Reconstruct dialogue and placement only, avoiding assignments, flow,
        // audio and achievement side effects from the preceding scenario.
        for(size_t i=0;i<target;++i) {
            if(commands[i].op==3)candidate.speaker_.clear();
            if(commands[i].op==0x8B || commands[i].op==0x99 || commands[i].op==0x9D)
                candidate.dispatch_sprite_command(dc4::mes_engine_command(commands[i]));
            candidate.dispatch_text_command(dc4::mes_engine_command(commands[i]));
        }
        uint32_t resume=commands[target].pos+uint32_t(commands[target].size);
        if(commands[target].op==4) {
            candidate.vm_.seek_to_pc(resume);
            size_t budget=0;
            while(candidate.vm_.next(&c))if(++budget>256 || c.op==0x2E || c.op==0x4C)throw std::runtime_error("invalid native choice block");
            if(!candidate.vm_.waiting_for_choice())throw std::runtime_error("native choice is unavailable");
        } else {
            candidate.speaker_.clear();candidate.current_line_.clear();
            for(size_t i=target+1;i<commands.size();++i) {
                const auto& raw=commands[i];
                if(raw.op==3 || raw.op==4 || raw.op==0)break;
                candidate.dispatch_text_command(dc4::mes_engine_command(raw));
                resume=raw.pos+uint32_t(raw.size);
                if(!candidate.current_line_.empty())break;
            }
            if(candidate.current_line_.empty())throw std::runtime_error("saved native dialogue is unavailable");
            candidate.vm_.seek_to_pc(resume);
        }
        for(int slot=1;slot<=3;++slot) {
            const auto resource=name(0xA8+slot*48,48);if(resource.empty())continue;
            candidate.load_layer(slot,resource);
            if(!candidate.layers_.count(slot))throw std::runtime_error("saved background is unavailable: "+resource);
        }
        const size_t background=0x18E20;
        const float camera=number(background+28);
        if(integer(background+44) && camera>=1 && camera<=655.35f) {
            candidate.camera_scale_=camera;candidate.camera_x_=number(background+36);candidate.camera_y_=number(background+40);
        }
        const float scene_pivot_x=512+int((candidate.camera_x_-512)*80/100);
        const float scene_pivot_y=288+int((candidate.camera_y_-288)*80/100);
        const int slots[]={4,5,6,7,8,25,26};
        const int indices[]={0,1,2,3,4,12,13};
        const int records[]={10,20,30,40,50,63,65};
        for(int i=0;i<7;++i) {
            const size_t at=0x18E20+records[i]*960;
            const auto priority=integer(at+0x380);
            if(priority>100)throw std::runtime_error("invalid saved sprite priority");
            candidate.sprites_[indices[i]].priority=int(priority);
            const auto resource=name(0xA8+slots[i]*48,48);if(resource.empty())continue;
            candidate.load_bst(indices[i],resource,slots[i]);
            auto& sprite=candidate.sprites_[indices[i]];
            if(!sprite.img.valid())throw std::runtime_error("saved sprite is unavailable: "+resource);
            const float raw_scale=number(at+120);
            const float scale=raw_scale/(raw_scale>=1000?10000.f:100.f);
            if(scale<=0 || scale>100)throw std::runtime_error("invalid saved sprite scale");
            // Native origins refer to the full registration canvas, not the
            // cropped CRX's top-left. A zero pivot selects the source centre.
            float pivot_x=number(at+144),pivot_y=number(at+148);
            if(pivot_x==0)pivot_x=(number(at+96)-number(at+88))/2;
            if(pivot_y==0)pivot_y=(number(at+100)-number(at+92))/2;
            const float crop_x=sprite.frame_cx-sprite.img.w/2.f;
            const float crop_y=sprite.frame_cy-sprite.img.h/2.f;
            float native_x=number(at)+number(at+12)+pivot_x*(1-scale)+crop_x*scale;
            float native_y=number(at+4)+number(at+16)+pivot_y*(1-scale)+crop_y*scale;
            const float layer_camera=integer(at+44)?number(at+28):1;
            if(layer_camera<=0 || layer_camera>655.35f)throw std::runtime_error("invalid saved sprite camera");
            if(integer(at+44)) {
                native_x=number(at+36)+(native_x-number(at+36))*layer_camera;
                native_y=number(at+40)+(native_y-number(at+40))*layer_camera;
            }
            sprite.scale=scale*layer_camera/candidate.camera_scale_;
            sprite.x=int(std::lround(pivot_x));sprite.y=int(std::lround(pivot_y));
            const float base_x=scene_pivot_x+(native_x-scene_pivot_x)/candidate.camera_scale_;
            const float base_y=scene_pivot_y+(native_y-scene_pivot_y)/candidate.camera_scale_;
            sprite.cur_x=int(std::lround(base_x-sprite.x*(1-sprite.scale)-crop_x*sprite.scale));
            sprite.cur_y=int(std::lround(base_y-sprite.y*(1-sprite.scale)-crop_y*sprite.scale));
            sprite.alpha=int(std::lround(std::clamp(number(at+104),0.f,1.f)*255));
        }
        if (candidate.dc4_message_faces()) for (int i : {8, 9}) {
            const size_t at = 0x18E20 + (75 + i - 8) * 960;
            const auto resource = name(0xA8 + (31 + i - 8) * 48, 48);
            if (!resource.empty()) {
                candidate.load_slot(31 + i - 8, resource);
                if (!candidate.sprites_[i].img.valid())
                    throw std::runtime_error("saved message face is unavailable: " + resource);
            }
            auto& face = candidate.sprites_[i];
            face.cur_x = int(std::lround(number(at)));
            face.cur_y = int(std::lround(number(at+4)));
            face.x = int(std::lround(number(at+12)));
            face.y = int(std::lround(number(at+16)));
            face.alpha = int(std::lround(std::clamp(number(at+104), 0.f, 1.f) * 255));
        }
        const auto ambient_type = integer(0x3C104), ambient_parameter = integer(0x3C108);
        const auto light_parameter = integer(0x3C110);
        if (ambient_type > 255 || ambient_parameter > 255 || light_parameter > 255)
            throw std::runtime_error("invalid native ambient effect");
        const auto ambient_sheet = name(0xA8 + 28 * 48, 48);
        if (!ambient_sheet.empty()) candidate.load_sheet(28, ambient_sheet);
        dc4::MesCommand effect;
        effect.op = 0x28;
        if (ambient_type == 1 || ambient_type == 9 || ambient_type == 11) {
            effect.p1 = uint8_t(ambient_type); effect.p2 = uint8_t(ambient_parameter);
            candidate.dispatch_dc4_effect_command(effect);
        }
        if (light_parameter) {
            effect.p1 = 13; effect.p2 = uint8_t(light_parameter);
            candidate.dispatch_dc4_effect_command(effect);
        }
        auto audio=candidate.scene_audio_.capture_snapshot();
        auto normal=[](std::string value){std::replace(value.begin(),value.end(),'\\','/');std::transform(value.begin(),value.end(),value.begin(),[](unsigned char ch){return char(std::tolower(ch));});if(value.size()>4&&value.substr(value.size()-4)==".pcm")value.resize(value.size()-4);return value;};
        const auto bgm=name(0xA38,40);
        if(!bgm.empty()) {
            candidate.scene_audio_.load_names();
            const auto& names=candidate.scene_audio_.bgm_names();
            auto found=std::find_if(names.begin(),names.end(),[&](const std::string& item){return normal(item)==normal(bgm);});
            if(found==names.end())throw std::runtime_error("saved BGM is unavailable: "+bgm);
            audio.bgm_id=int(found-names.begin());audio.bgm_playing=true;audio.bgm_mode=1;
        }
        for(int i=0;i<4;++i) {
            const auto se=name(0xA60+i*32,32);
            if(se.empty() || !integer(0xAE0+i*4))continue;
            candidate.scene_audio_.load_names();
            const auto& names=candidate.scene_audio_.se_names();
            auto found=std::find_if(names.begin(),names.end(),[&](const std::string& item){return normal(item)==normal(se);});
            if(found==names.end())throw std::runtime_error("saved SE is unavailable: "+se);
            const auto resource=normal(se);
            const int channel=resource.rfind("se/201",0)==0?7:
                resource.rfind("se/200",0)==0 || resource.rfind("se/202",0)==0 || resource.rfind("se/473",0)==0?6:2;
            audio.looped_se.push_back({int(found-names.begin()),channel,0});
        }
        std::string error;dc4::MesVmSnapshot vm;
        if(!candidate.vm_.capture_snapshot(&vm,&error))throw std::runtime_error(error);
        if(!scene_audio_.restore_snapshot(audio,false,&error))throw std::runtime_error(error);
        mes_=std::move(candidate.mes_);vm_.reset();vm_.bind(mes_);vm_.restore_snapshot(vm);
        layers_.swap(candidate.layers_);sprites_.swap(candidate.sprites_);
        script_name_=script;current_line_=std::move(candidate.current_line_);speaker_=std::move(candidate.speaker_);
        camera_scale_=candidate.camera_scale_;camera_x_=candidate.camera_x_;camera_y_=candidate.camera_y_;camera_motion_.clear();
        transition_type_=0;scene_dirty_=true;scene_end_=false;message_visible_=true;preserve_scene_=false;
        comu_visible_=comu_group_=false;comu_items_.clear();reset_restore_transients();
        sakura_ = std::move(candidate.sakura_); sakura_sheet_ = std::move(candidate.sakura_sheet_);
        fairy_lights_ = std::move(candidate.fairy_lights_); fairy_light_sheet_ = std::move(candidate.fairy_light_sheet_);
        effect_random_state_ = candidate.effect_random_state_;
        if (candidate.sheets_.count(28)) sheets_[28] = std::move(candidate.sheets_[28]);
        load_ui_script(data_+"/MES/win_size.mes");taskbar_visible_=true;
        if(restore_error)restore_error->clear();return true;
    } catch(const std::exception& error){if(restore_error)*restore_error=error.what();return false;}
}

bool SceneRunner::restore_dc2dm_pc_save(const std::vector<uint8_t>& bytes, std::string* restore_error) {
    try {
        if(bytes.size()!=0x3FE0) throw std::runtime_error("truncated or unsupported DC2DM PC save");
        const auto integer=[&](size_t at){Reader in{bytes,at};return in.u32();};
        const auto name=[&](size_t at,size_t capacity){
            size_t end=at;while(end<at+capacity && bytes[end])++end;
            if(end==at+capacity)throw std::runtime_error("unterminated DC2DM save resource");
            std::string value(reinterpret_cast<const char*>(bytes.data()+at),end-at);
            if(!value.empty() && !resource_name(value))throw std::runtime_error("unsafe DC2DM save resource");
            return value;
        };
        if(integer(0)!=0x3FE1)throw std::runtime_error("unsupported DC2DM save version");
        std::string script=name(8,208);
        if(!resource_name(script,false))throw std::runtime_error("invalid DC2DM saved scenario");
        if(script.find('.')==std::string::npos)script+=".mes";
        SceneRunner candidate(data_);
        if(!candidate.load_script(data_+"/MES/"+script))throw std::runtime_error(candidate.last_error_);
        const bool pp = dc4::is_dc3pp_version(candidate.mes_.version);
        if (candidate.mes_.version != 0x9D72 && !pp) throw std::runtime_error("PC save scenario is not DC2DM or DC3PP");
        const uint32_t checkpoint = integer(0x5D0), stop = integer(0x5D4);
        const uint32_t dialogue_stop = pp ? 7u : 6u;
        const uint8_t auto_op = pp ? 0x1A : 0x19;
        const bool is_dialogue = stop == dialogue_stop;
        const bool is_choice = stop == 0x1B || (pp && stop == 9u);
        if (checkpoint > 65535 || (!is_dialogue && !is_choice && stop != uint32_t(-1)))
            throw std::runtime_error("unsupported DC2DM save checkpoint");
        std::vector<dc4::MesCommand> commands;
        dc4::MesStream scan(candidate.mes_); dc4::MesCommand command;
        size_t target = size_t(-1);
        while (scan.next(&command)) {
            const bool marker = (stop != uint32_t(-1) || !pp) && command.op == (is_dialogue ? 3 : 4) &&
                (uint32_t(command.p1) | uint32_t(command.p2) << 8) == checkpoint;
            const bool automatic = stop == uint32_t(-1) && checkpoint < candidate.mes_.labels.size() &&
                command.pos == candidate.mes_.labels[checkpoint].offset && command.op == auto_op;
            if (marker || automatic) {
                if (target != size_t(-1)) throw std::runtime_error("ambiguous DC2DM save checkpoint");
                target = commands.size();
            }
            commands.push_back(command);
        }
        if (target == size_t(-1)) throw std::runtime_error("saved DC2DM checkpoint is unavailable");
        for (int bank : {96, 97, 98, 100}) {
            const int count = bank == 97 ? 1200 : bank == 98 ? 650 : bank == 100 ? 100 : 400;
            for (int i = 0; i < count; ++i) candidate.set_variable(bank, i, variable(bank, i));
        }
        if (pp) {
            for (int index : kDalSegnoSettings) candidate.set_variable(99, index, variable(99, index));
        }
        for (int bank = 0; bank < 10; ++bank) for (int i = 0; i < 100; ++i)
            candidate.set_variable(bank, i, bytes[0x2540 + bank * 100 + i]);
        for (int i = 0; i < 21; ++i) candidate.set_variable(100, i, std::max(variable(100, i), int(bytes[0x2928 + i])));
        uint32_t resume = commands[target].pos + uint32_t(commands[target].size);
        if (commands[target].op == auto_op || (stop == uint32_t(-1) && commands[target].op == 4 &&
            target + 1 < commands.size() && commands[target + 1].op == auto_op)) {
            if (commands[target].op == 4) resume = commands[target + 1].pos + uint32_t(commands[target + 1].size);
            const size_t tag = target + (commands[target].op == 4 ? 2 : 1);
            if (tag < commands.size() && commands[tag].kind == dc4::CmdKind::Str)
                resume = commands[tag].pos + uint32_t(commands[tag].size);
            candidate.vm_.seek_to_pc(resume);
        } else if (commands[target].op == 4) {
            for (size_t i = 0; i < target; ++i) {
                if (commands[i].op == 3) candidate.speaker_.clear();
                candidate.dispatch_text_command(dc4::mes_engine_command(commands[i]));
            }
            candidate.vm_.seek_to_pc(resume);
            size_t budget = 0;
            while (candidate.vm_.next(&command))
                if (++budget > 256 || command.opcode() == dc4::Opcode::TRANSFER)
                    throw std::runtime_error("invalid DC2DM saved choice block");
            if (!candidate.vm_.waiting_for_choice()) throw std::runtime_error("DC2DM saved choice is unavailable");
        } else {
            for (size_t i = target + 1; i < commands.size(); ++i) {
                const auto& raw = commands[i];
                if (raw.op == 3 || raw.op == 4 || raw.op == 0) break;
                candidate.dispatch_text_command(dc4::mes_engine_command(raw));
                resume = raw.pos + uint32_t(raw.size);
                if (raw.op == dialogue_stop) break;
            }
            if (candidate.current_line_.empty()) throw std::runtime_error("DC2DM saved dialogue is unavailable");
            candidate.vm_.seek_to_pc(resume);
        }
        const auto background=name(0xD8,48);
        if(!background.empty()) {
            candidate.load_layer(1,background);
            if(!candidate.layers_.count(1))throw std::runtime_error("saved DC2DM background is unavailable: "+background);
        }
        for(int i=0;i<10;++i) {
            const int slot=i<8?i+2:i+10;
            const auto resource=name(0xA8+slot*48,48);
            if(!resource.empty()) {
                candidate.load_bst(i,resource,slot);
                if(!candidate.sprites_[i].img.valid())throw std::runtime_error("saved DC2DM sprite is unavailable: "+resource);
            }
            auto& sprite=candidate.sprites_[i];
            if(i<4) {
                const size_t at=0x2E7C+i*44;
                const auto scale=integer(at+8);
                if(scale>10000)throw std::runtime_error("invalid DC2DM saved sprite scale");
                sprite.cur_x=int32_t(integer(at));sprite.cur_y=int32_t(integer(at+4));
                sprite.scale=scale?scale/100.f:1;
                sprite.x=int32_t(integer(at+12));sprite.y=int32_t(integer(at+16));
            } else if(i>=8) {
                sprite.cur_x=int32_t(integer(0x2E74));sprite.cur_y=int32_t(integer(0x2E78));
            }
        }
        for(int slot=10;slot<=25;++slot) {
            if(slot==18 || slot==19)continue;
            const auto resource=name(0xA8+slot*48,48);
            if(!resource.empty())candidate.load_sheet(slot,resource);
        }
        const auto count=integer(0x2FF0);
        if(count>30)throw std::runtime_error("invalid DC2DM saved chip count");
        for(uint32_t i=0;i<count;++i) {
            const size_t at=0x2FF8+i*64;
            const int sheet=int(integer(at+20)), w=int(integer(at+36)), h=int(integer(at+40));
            if(sheet<0 || sheet>25 || w<0 || w>16384 || h<0 || h>16384)
                throw std::runtime_error("invalid DC2DM saved chip");
            candidate.scene_chips_.push_back({int32_t(integer(at+8)),int32_t(integer(at+12)),
                int32_t(integer(at+28)),int32_t(integer(at+32)),w,h,sheet,true});
        }
        auto audio=candidate.scene_audio_.capture_snapshot();
        const auto bgm=integer(0x5B8), se=integer(0x5C0);
        if(bgm!=uint32_t(-1) && bgm!=255) {
            if(bgm>=400)throw std::runtime_error("invalid DC2DM saved BGM");
            audio.bgm_id=int(bgm);audio.bgm_playing=true;audio.bgm_mode=1;
        }
        if(se && se!=uint32_t(-1)) {
            if(se>=400)throw std::runtime_error("invalid DC2DM saved looping effect");
            audio.looped_se.push_back({int(se),2,0});
        }
        dc4::MesVmSnapshot vm;std::string error;
        if(!candidate.vm_.capture_snapshot(&vm,&error))throw std::runtime_error(error);
        if(!scene_audio_.restore_snapshot(audio,false,&error))throw std::runtime_error(error);
        mes_=std::move(candidate.mes_);vm_.reset();vm_.bind(mes_);vm_.restore_snapshot(vm);
        if (pp) sync_dalsegno_audio();
        layers_.swap(candidate.layers_);sprites_.swap(candidate.sprites_);
        script_name_=script;current_line_=std::move(candidate.current_line_);speaker_=std::move(candidate.speaker_);
        transition_type_=0;reset_camera();scene_dirty_=true;scene_end_=false;
        message_visible_=true;preserve_scene_=false;comu_visible_=comu_group_=false;comu_items_.clear();
        reset_restore_transients();
        sheets_.swap(candidate.sheets_);scene_chips_.swap(candidate.scene_chips_);
        recover_script_particles(vm_.pos());
        load_ui_script(data_+"/MES/start.mes");taskbar_visible_=true;
        if(restore_error)restore_error->clear();return true;
    } catch(const std::exception& error) {if(restore_error)*restore_error=error.what();return false;}
}

bool SceneRunner::restore_dc2pc_pc_save(const std::vector<uint8_t>& bytes, std::string* restore_error, bool ty, bool fl, bool sc) {
    try {
        const bool compact = ty || fl || sc;
        const std::string game = sc ? "DC2SC" : fl ? "DC2FL" : ty ? "DC2TY" : "DC2PC";
        if (bytes.size() != (compact ? 0x2944 : 0x2B20))
            throw std::runtime_error("truncated or unsupported " + game + " PC save");
        const auto integer = [&](size_t offset) { Reader in{bytes, offset}; return in.u32(); };
        const auto name = [&](size_t offset) {
            size_t end = offset;
            while (end < offset + 128 && bytes[end]) ++end;
            if (end == offset + 128) throw std::runtime_error("unterminated DC2PC save resource");
            std::string value(reinterpret_cast<const char*>(bytes.data()+offset), end-offset);
            for (unsigned char c : value) if (c < 32 || c > 126)
                throw std::runtime_error("invalid DC2PC save resource");
            if (!value.empty() && !resource_name(value)) throw std::runtime_error("unsafe DC2PC save resource");
            return value;
        };
        if (integer(0) != 1) throw std::runtime_error("unsupported DC2PC PC save version");
        std::string script = name(4);
        if (!resource_name(script, false)) throw std::runtime_error("invalid DC2PC saved scenario");
        if (script.find('.') == std::string::npos) script += ".mes";
        SceneRunner candidate(data_);
        candidate.latin_mode_ = latin_mode_;
        candidate.dcpc_native_given_name_ = dcpc_inherited_given_name();
        candidate.dcpc_native_given_name_loaded_ = true;
        candidate.dcpc_given_name_override_ = dcpc_given_name_override_;
        if (!candidate.load_script(data_ + "/MES/" + script)) throw std::runtime_error(candidate.last_error_);
        const uint32_t expected_version = sc ? 0x3B69 : fl ? 0x9C69 : ty ? 0x5F69 : 0x9969;
        if (candidate.mes_.version != expected_version)
            throw std::runtime_error("PC save scenario is not " + game);
        // Native PC offsets differ between translations. The raw03/raw04 line
        // identifiers survive those changes, including saves paused at choice.
        const uint32_t checkpoint = integer(0x814), stop = integer(0x81C);
        if (checkpoint > 65535 || (stop != 7 && stop != 9))
            throw std::runtime_error("unsupported DC2PC save checkpoint");
        std::vector<dc4::MesCommand> commands;
        dc4::MesStream scan(candidate.mes_);
        dc4::MesCommand c;
        size_t target = size_t(-1);
        while (scan.next(&c)) {
            if (c.op == (stop == 9 ? 4 : 3) && (uint32_t(c.p1) | uint32_t(c.p2)<<8) == checkpoint) {
                if (target != size_t(-1)) throw std::runtime_error("ambiguous DC2PC save checkpoint");
                target = commands.size();
            }
            commands.push_back(c);
        }
        if (target == size_t(-1)) throw std::runtime_error("saved DC2PC checkpoint is unavailable in this scenario");
        if (compact && (checkpoint>=candidate.mes_.labels.size() || candidate.mes_.labels[checkpoint].offset!=commands[target].pos+commands[target].size))
            throw std::runtime_error("saved " + game + " checkpoint table does not match the scenario");
        // Only placement operations are reconstructed, never past story flow,
        // assignments or achievement side effects. Saved assets are authoritative.
        for (size_t i = 0; i < target; ++i)
            if (commands[i].op == 0x64 || commands[i].op == 0x65)
                candidate.dispatch_sprite_command(dc4::mes_engine_command(commands[i]));
        for (int bank : {95,96,97,98,100}) {
            const int count = bank == 97 || bank == 98 ? 1500 : bank == 100 ? 100 : 400;
            for (int i = 0; i < count; ++i) candidate.set_variable(uint16_t(bank), uint16_t(i), variable(uint16_t(bank), uint16_t(i)));
        }
        for (int bank = 0; bank < 10; ++bank) for (int i = 0; i < 100; ++i)
            candidate.set_variable(uint16_t(bank), uint16_t(i), bytes[0xFF0+bank*100+i]);
        candidate.set_variable(9, 7, 0);
        candidate.set_variable(3, 30, 0);
        uint32_t resume = commands[target].pos + uint32_t(commands[target].size);
        if (stop == 7) {
            for (size_t i = target+1; i < commands.size(); ++i) {
                const auto& raw = commands[i];
                if (raw.op == 3 || raw.op == 4 || raw.op == 0) break;
                if (raw.op == 0x64 || raw.op == 0x65)
                    candidate.dispatch_sprite_command(dc4::mes_engine_command(raw));
                candidate.dispatch_text_command(dc4::mes_engine_command(raw));
                resume = raw.pos + uint32_t(raw.size);
                if (raw.op == 7) break;
            }
            if (candidate.current_line_.empty()) throw std::runtime_error("DC2PC saved dialogue is unavailable");
            candidate.vm_.seek_to_pc(resume);
        } else {
            // Retain the dialogue behind the choice without running its branch.
            for (size_t i = 0; i < target; ++i) {
                if (commands[i].op == 3) candidate.speaker_.clear();
                candidate.dispatch_text_command(dc4::mes_engine_command(commands[i]));
            }
            candidate.vm_.seek_to_pc(resume);
            size_t budget = 0;
            while (candidate.vm_.next(&c)) {
                if (++budget > 256 || c.op == 0x2E || c.op == 0x4C)
                    throw std::runtime_error("invalid DC2PC saved choice block");
            }
            if (!candidate.vm_.waiting_for_choice()) throw std::runtime_error("DC2PC saved choice is unavailable");
        }
        const std::string bg = name(0x84);
        if (!bg.empty()) {
            candidate.load_layer(1, bg);
            if (!candidate.layers_.count(1)) throw std::runtime_error("saved DC2PC background is unavailable: " + bg);
        }
        for (int i = 0; i < 5; ++i) {
            // Native hide clears the first byte but leaves stale bytes behind.
            // Never recover that stale tail as a visible character.
            const std::string body = name(0x104+i*128);
            if (body.empty()) continue;
            candidate.load_bst(i, body, i+4);
            if (!candidate.sprites_[i].img.valid()) throw std::runtime_error("saved DC2PC sprite is unavailable: " + body);
            const auto expression=(!compact || i < 4) ? name(0x384+i*128) : std::string{};
            if(!expression.empty() && !candidate.load_bst_expression(i,expression))
                throw std::runtime_error("saved DC2PC expression is unavailable: "+expression);
            const size_t at=0x14D0+i*52;
            const auto scale=integer(at+8);
            if(scale) {
                if(scale>10000)throw std::runtime_error("invalid saved DC2PC sprite scale");
                auto& sprite=candidate.sprites_[i];
                sprite.cur_x=int32_t(integer(at));sprite.cur_y=int32_t(integer(at+4));
                sprite.scale=scale/100.f;sprite.x=int32_t(integer(at+24));sprite.y=int32_t(integer(at+28));
            }
        }
        if (compact) {
            if (integer(0x15D4)) throw std::runtime_error("unsupported DC2TY background-plane chips");
            if (integer(0x14B8) || integer(0x14BC) || integer(0x14C0) || integer(0x14C4) || integer(0x14C8) || integer(0x14CC))
                throw std::runtime_error("unsupported DC2TY background offset");
            for (int slot=6;slot<=10;++slot) {
                const auto sheet=name(0x584+(slot-6)*128);
                if (sheet.empty()) continue;
                candidate.load_sheet(slot,sheet);
                if (!candidate.sheets_.count(slot)) throw std::runtime_error("saved DC2TY sheet is unavailable: "+sheet);
            }
            const auto count=integer(0x15D8);
            if (count>60) throw std::runtime_error("invalid DC2TY scene chip count");
            for (uint32_t i=0;i<count;++i) {
                const size_t at=0x1D5C+i*32;
                const auto sheet=integer(at+8), condition=integer(at+12);
                if (sheet>19 || integer(at+24)>16384 || integer(at+28)>16384)
                    throw std::runtime_error("unsupported DC2TY scene chip");
                if (condition!=uint32_t(-1)) throw std::runtime_error("unsupported conditional DC2TY scene chip");
                UiChip chip;
                chip.dst_x=int32_t(integer(at));chip.dst_y=int32_t(integer(at+4));
                chip.src_x=int32_t(integer(at)-integer(at+16));chip.src_y=int32_t(integer(at+4)-integer(at+20));
                chip.w=int(integer(at+24));chip.h=int(integer(at+28));chip.sheet=int(sheet);chip.valid=true;
                if (!valid_saved_chip(chip)) throw std::runtime_error("invalid DC2TY scene chip position");
                candidate.scene_chips_.push_back(chip);
            }
            const auto loop=integer(0x80C);
            if (loop&0x10000) {
                if ((loop&0xFFFF)>32767) throw std::runtime_error("invalid DC2TY saved looping effect");
                dc4::MesCommand effect;
                effect.dc2ty=true;effect.kind=dc4::CmdKind::Words4;effect.op=uint8_t(dc4::Opcode::PLAY_SE);
                effect.words[0]=uint16_t(loop);effect.words[1]=1;
                candidate.scene_audio_.dispatch(effect);
                if (!candidate.scene_audio_.last_error().empty())
                    throw std::runtime_error("saved DC2TY looping effect is unavailable");
            }
        }
        auto audio = candidate.scene_audio_.capture_snapshot();
        const uint32_t bgm = integer(0x804);
        if (bgm != uint32_t(-1) && bgm != 255) {
            if (bgm > 254) throw std::runtime_error("invalid DC2PC saved BGM");
            audio.bgm_id = int(bgm); audio.bgm_playing = true;
            audio.bgm_mode = ty ? int(integer(0x808)) : 1;
        }
        std::string error;
        dc4::MesVmSnapshot vm;
        if (!candidate.vm_.capture_snapshot(&vm, &error)) throw std::runtime_error(error);
        // All assets and the checkpoint are validated in the detached runner.
        // Commit them directly: serializing then restoring a second runner used
        // to decode every background, sprite and music track twice on PC import.
        if (!scene_audio_.restore_snapshot(audio, false, &error)) throw std::runtime_error(error);
        mes_ = std::move(candidate.mes_);
        vm_.reset(); vm_.bind(mes_); vm_.restore_snapshot(vm);
        layers_.swap(candidate.layers_); sprites_.swap(candidate.sprites_);
        script_name_ = script; current_line_ = std::move(candidate.current_line_);
        speaker_ = std::move(candidate.speaker_);
        transition_type_ = 0;
        reset_camera();
        scene_dirty_ = true; scene_end_ = false; message_visible_ = true; preserve_scene_ = false;
        comu_visible_ = comu_group_ = false; comu_items_.clear();
        reset_restore_transients();
        if (compact) {
            for (int slot=6;slot<=10;++slot) {
                sheets_.erase(slot);
                if (candidate.sheets_.count(slot)) sheets_[slot]=std::move(candidate.sheets_[slot]);
            }
            scene_chips_=std::move(candidate.scene_chips_);
        }
        recover_script_particles(vm_.pos());
        if (restore_error) restore_error->clear();
        return true;
    } catch (const std::exception& error) {
        if (restore_error) *restore_error = error.what();
        return false;
    }
}

struct StateRestore {
    struct Header {
        uint32_t version = 0;
        std::string script;
        dc4::MesVmSnapshot vm;
        std::string line;
        std::string speaker;
        bool ended = false;
        bool message_visible = true;
        bool preserve_scene = false;
        int transition = 0;
        double camera_scale = 1.0;
        double camera_x = 0.0;
        double camera_y = 0.0;
    };

    static void validate_envelope(const std::vector<uint8_t>& bytes, uint32_t& version, std::vector<uint8_t>& payload) {
        if (bytes.size() < 24 || bytes.size() > kMaxSave + 24) throw std::runtime_error("invalid save size");
        if (std::memcmp(bytes.data(), kMagic, 8)) throw std::runtime_error("not a dc4engine save");
        Reader header{bytes, 8};
        version = header.u32();
        if (version < 1 || version > kDcpcSnapshotVersion) throw std::runtime_error("unsupported save version");
        if (header.u32() != bytes.size() - 24) throw std::runtime_error("invalid save payload length");
        const uint64_t expected_checksum = header.u64();
        payload.assign(bytes.begin() + 24, bytes.end());
        if (checksum(payload) != expected_checksum) throw std::runtime_error("save checksum mismatch");
    }

    static Header read_header(Reader& in, uint32_t version) {
        Header h;
        h.version = version;
        h.script = in.str(255);
        if (!resource_name(h.script, false)) throw std::runtime_error("invalid saved scenario path");
        h.vm = read_vm(in);
        h.line = in.str();
        h.speaker = in.str(1024);
        h.ended = in.flag();
        h.message_visible = in.flag();
        h.preserve_scene = in.flag();
        h.transition = in.integer();
        h.camera_scale = in.number();
        h.camera_x = version == 1 ? in.integer() : in.number();
        h.camera_y = version == 1 ? in.integer() : in.number();
        return h;
    }

    static void validate_camera_and_vm(const Header& h, SceneRunner& candidate) {
        auto bounds = candidate.camera_bounds();
        if (candidate.is_dc4_or_dc4ph_) {
            bounds.max_x = kScreenW - 1;
            bounds.max_y = kScreenH - 1;
        }
        if (h.transition < 0 || h.transition > 255 || h.camera_scale < 1 || h.camera_scale > 655.35 ||
            !bounds.contains(h.camera_x, h.camera_y))
            throw std::runtime_error("invalid saved camera or transition");
        std::string error;
        if (!candidate.vm_.restore_snapshot(h.vm, &error)) throw std::runtime_error(error);
    }

    static void read_layers(Reader& in, SceneRunner& candidate) {
        const auto layers = in.count(64);
        for (uint32_t i = 0; i < layers; ++i) {
            const int index = in.integer();
            const std::string name = in.str(255);
            if (index < 0 || index > 255 || !resource_name(name) || candidate.layers_.count(index))
                throw std::runtime_error("invalid saved image layer");
            candidate.load_layer(index, name);
            if (!candidate.layers_.count(index)) throw std::runtime_error("saved image is unavailable: " + name);
        }
    }

    static void recover_legacy_dc2pc_transforms(uint32_t version, uint32_t pc, SceneRunner& candidate) {
        if (version > 4 || candidate.mes_.version != 0x9969) return;
        // Early DC2PC snapshots stored default placement even for hidden
        // layers. Later body loads rely on that placement remaining intact.
        // Recover transforms only; never replay story or progress changes.
        dc4::MesStream scan(candidate.mes_);
        dc4::MesCommand command;
        while (scan.next(&command) && command.pos < pc) {
            if (command.op == 0x64 || command.op == 0x65)
                candidate.dispatch_sprite_command(dc4::mes_engine_command(command));
        }
    }

    static int sprite_slot_for(const SceneRunner& candidate, size_t i, int z) {
        if (dc4::is_dalsegno_base_version(candidate.mes_.version)) return i < 8 ? int(i) + 2 : i == 12 ? 19 : 23;
        if (dc4::is_dalsegno_if_version(candidate.mes_.version)) return i < 8 ? int(i) + 3 : i == 12 ? 20 : 26;
        if (dc4::is_dc3pp_version(candidate.mes_.version)) return i == 13 ? 18 : i < 8 ? int(i) + 2 : 10;
        if (dc4::is_dc3wy_version(candidate.mes_.version)) return i == 13 ? 25 : i < 4 ? int(i) + 2 : 14;
        if (dc4::is_dc3dd_version(candidate.mes_.version)) return i == 13 ? 30 : i < 6 ? int(i) + 4 : 19;
        if (candidate.dc4_message_faces() && (i == 8 || i == 9)) return 31 + int(i) - 8;
        return z == 2 ? 25 : z == 1 ? 19 : 4;
    }

    static void read_sprites(Reader& in, uint32_t version, SceneRunner& candidate) {
        if (in.count(16) != 16) throw std::runtime_error("invalid saved sprite count");
        for (size_t i = 0; i < 16; ++i) {
            const std::string name = in.str(255), image = in.str(255);
            const double scale = in.number();
            const int x = in.integer(), y = in.integer(), alpha = in.integer(), z = in.integer();
            const bool visible = in.flag();
            const int cur_x = version >= 3 ? in.integer() : 0;
            const int cur_y = version >= 3 ? in.integer() : 0;
            if ((!name.empty() && !resource_name(name)) || (!image.empty() && !resource_name(image)) ||
                scale <= 0 || scale > 655.35 || x < -32768 || x > 65535 || y < -32768 || y > 65535 ||
                alpha < 0 || alpha > 255 || z < 0 || z > 2)
                throw std::runtime_error("invalid saved sprite");
            if (!image.empty()) {
                candidate.load_bst(int(i), image, sprite_slot_for(candidate, i, z));
                if (!candidate.sprites_[i].img.valid()) throw std::runtime_error("saved sprite is unavailable: " + image);
            }
            auto& sprite = candidate.sprites_[i];
            sprite.name = name; sprite.image = image; sprite.scale = float(scale);
            sprite.x = x; sprite.y = y; sprite.alpha = alpha; sprite.z = z; sprite.visible = visible;
            if (version > 4 || candidate.mes_.version != 0x9969) {
                sprite.cur_x = cur_x; sprite.cur_y = cur_y;
            }
        }
    }

    static void read_dcpc_scene(Reader& in, SceneRunner& candidate) {
        const int label = in.integer();
        if (label < -1 || label > UINT16_MAX)
            throw std::runtime_error("invalid saved D.C.P.C. checkpoint");
        candidate.dcpc_checkpoint_ = label;
        const auto history_count = in.count(kDcpcHistoryLimit);
        for (uint32_t i = 0; i < history_count; ++i)
            candidate.dcpc_history_.push_back(uint16_t(in.count(UINT16_MAX)));
        for (const int slot : kDcpcStorySheets) {
            const auto name = in.str(255);
            if (name.empty()) continue;
            if (!resource_name(name)) throw std::runtime_error("invalid saved D.C.P.C. image sheet");
            candidate.load_sheet(slot, name);
            if (!candidate.sheets_.count(slot)) throw std::runtime_error("saved image sheet is unavailable: " + name);
        }
        const auto chip_count = in.count(8192);
        for (uint32_t i = 0; i < chip_count; ++i) {
            UiChip chip;
            chip.dst_x = in.integer(); chip.dst_y = in.integer();
            chip.src_x = in.integer(); chip.src_y = in.integer();
            chip.w = in.integer(); chip.h = in.integer();
            chip.sheet = in.integer(); chip.valid = in.flag();
            if (chip.valid && !valid_saved_chip(chip)) throw std::runtime_error("invalid saved D.C.P.C. scene chip");
            candidate.scene_chips_.push_back(chip);
        }
    }

    static void read_dcpc_state(Reader& in, Header& h, SceneRunner& candidate) {
        if (h.version >= kDcpcSpriteSnapshotVersion) {
            if (candidate.mes_.dialect != dc4::MesDialect::DCPC)
                throw std::runtime_error("invalid D.C.P.C. snapshot profile");
            const auto read_coordinate = [&]() {
                const auto value = in.integer();
                if (value < INT16_MIN || value > INT16_MAX)
                    throw std::runtime_error("invalid D.C.P.C. scene position");
                return int16_t(value);
            };
            for (auto& position : candidate.dcpc_sprite_positions_) position = read_coordinate();
            if (h.version >= kDcpcPanSnapshotVersion)
                for (auto& offset : candidate.dcpc_background_offset_) offset = read_coordinate();
            if (h.version >= kDcpcPetalSnapshotVersion) {
                const int mode = in.integer();
                const int density = in.integer();
                if ((mode != 0 && mode != 1 && mode != 4) || density < 0 || density > 5 ||
                    (mode == 0 && density != 0))
                    throw std::runtime_error("invalid D.C.P.C. petal emitter");
                candidate.set_dcpc_petals(mode, density);
            }
            if (h.version >= kDcpcStorySnapshotVersion) read_dcpc_scene(in, candidate);
            return;
        }
        if (candidate.mes_.dialect != dc4::MesDialect::DCPC) return;

        // Older builds omitted the sprite commands. Reconstruct the visual
        // state only if the script can reach the saved dialogue and backdrop.
        const auto saved_bg = candidate.layers_.find(1);
        const bool sprites_missing = std::all_of(candidate.sprites_.begin(), candidate.sprites_.begin() + 4,
            [](const BstSprite& sprite) { return sprite.name.empty(); });
        dc4::MesVm replay(candidate.mes_);
        auto start = h.vm;
        start.pc = replay.pos();
        start.ended = start.waiting_for_choice = start.transferring = false;
        start.entry_label.clear();
        start.choices.clear();
        if (!replay.restore_snapshot(start)) return;
        std::string background, speaker;
        std::vector<dc4::MesCommand> visual;
        dc4::MesCommand cmd;
        for (size_t steps = 0; steps < 20000 && replay.next(&cmd); ++steps) {
            switch (cmd.op) {
            case 0x2E: background = dc4::save_lower(cmd.str); break;
            case 0x33: case 0x34: case 0x60: visual.push_back(cmd); break;
            case 0x4B: speaker = cmd.str; break;
            case 0x4C:
                if (replay.pos() == h.vm.pc) {
                    if (h.speaker == "n" && speaker == "$n" && cmd.str == h.line) h.speaker = speaker;
                    if (!sprites_missing ||
                        (saved_bg == candidate.layers_.end() ? !background.empty() :
                         background != dc4::save_lower(saved_bg->second.name))) return;
                    for (const auto& c : visual)
                        candidate.apply_dcpc_sprite_command(dc4::mes_engine_command(c), false);
                    for (int i = 0; i < 4; ++i) {
                        const auto ref = candidate.sprites_[i].name;
                        if (!ref.empty()) candidate.load_bst(i, ref, i + 4);
                    }
                    return;
                }
                speaker.clear();
                break;
            }
        }
    }

    static bool face_slots_empty(const SceneRunner& candidate) {
        return std::all_of(candidate.sprites_.begin() + 8, candidate.sprites_.begin() + 10,
            [](const BstSprite& face) {
                return face.name.empty() && face.image.empty() && !face.visible &&
                       face.cur_x == 0 && face.cur_y == 0;
            });
    }

    static void recover_legacy_dc2dm_faces(const std::string& data_dir, uint32_t pc, SceneRunner& candidate) {
        if (candidate.mes_.dialect != dc4::MesDialect::ClassicDM || !face_slots_empty(candidate)) return;
        // Saves written before FACE support left these records empty.
        // Recover placement without replaying script flow, audio or variables.
        std::string error;
        dc4::MesFile layout;
        if (layout.load_file(dc4::resolve_asset(data_dir + "/MES/start.mes"), &error)) {
            dc4::MesStream scan(layout);
            dc4::MesCommand command;
            while (scan.next(&command))
                if (command.op == 0x6C) candidate.dispatch_dc2dm_message_face(dc4::mes_engine_command(command));
        }
        dc4::MesStream scan(candidate.mes_);
        dc4::MesCommand command;
        while (scan.next(&command) && command.pos < pc)
            if (command.op == 0x6C) candidate.dispatch_dc2dm_message_face(dc4::mes_engine_command(command));
    }

    static bool is_dc4_face_reset_command(const dc4::MesCommand& c) {
        if (c.op == 0x64 && c.str == "-") return true;
        switch (c.op) {
        case 0x4B: case 0x54: case 0x4F: case 0x50: case 0x2E:
        case 0x20: case 0x86: case 0x0B: case 0x0C: case 0x1D:
            return true;
        default:
            return false;
        }
    }

    static void recover_legacy_dc4_faces(const std::string& data_dir, uint32_t version, uint32_t pc, SceneRunner& candidate) {
        if (version >= 10 || !candidate.dc4_message_faces() || !face_slots_empty(candidate)) return;
        // Older snapshots omitted message faces. Recover only visual commands;
        // discard a pending reference at flow boundaries rather than guessing a branch.
        dc4::MesFile start;
        if (start.load_file(dc4::resolve_asset(data_dir + "/MES/start.mes"))) {
            dc4::MesStream scan(start);
            dc4::MesCommand command;
            while (scan.next(&command))
                if (command.op == 0x8D) candidate.dispatch_dc4_message_face(dc4::mes_engine_command(command));
        }
        std::string refs[2];
        bool after_line = false;
        dc4::MesStream scan(candidate.mes_);
        dc4::MesCommand command;
        while (scan.next(&command) && command.pos < pc) {
            if (after_line) refs[0].clear();
            after_line = command.kind == dc4::CmdKind::Text && command.op != 0x6A;
            if (command.op == 0x8D) {
                candidate.dispatch_dc4_message_face(dc4::mes_engine_command(command));
            } else if (command.op == 0x3C && (command.p1 == 31 || command.p1 == 32)) {
                if (command.str != "--") refs[command.p1 - 31] = command.str == "-" ? "" : command.str;
            } else if (is_dc4_face_reset_command(command)) {
                refs[0].clear(); refs[1].clear();
            }
        }
        for (int i = 0; i < 2; ++i)
            if (!refs[i].empty()) candidate.load_slot(31 + i, refs[i]);
    }

    static void read_camera_motion(Reader& in, uint32_t version, SceneRunner::CameraBounds bounds, uint16_t& camera_duration,
                                   std::vector<SceneRunner::CameraMotion>& camera_motion) {
        if (version < 2) return;
        const auto duration = in.u32();
        if (duration > 65535) throw std::runtime_error("invalid saved camera duration");
        camera_duration = uint16_t(duration);
        const auto count = in.count(10); // native queue limit
        auto valid_scale = [](float scale) { return scale >= 1 && scale <= 655.35f; };
        for (uint32_t i = 0; i < count; ++i) {
            SceneRunner::CameraMotion motion;
            motion.from_scale = float(in.number()); motion.to_scale = float(in.number());
            motion.from_x = float(in.number()); motion.from_y = float(in.number());
            motion.to_x = float(in.number()); motion.to_y = float(in.number());
            motion.elapsed_ms = in.number(); motion.duration_ms = in.number();
            if (!valid_scale(motion.from_scale) || !valid_scale(motion.to_scale) ||
                !bounds.contains(motion.from_x, motion.from_y) || !bounds.contains(motion.to_x, motion.to_y) ||
                motion.duration_ms <= 0 || motion.duration_ms > 65535.0 * 200 ||
                motion.elapsed_ms < 0 || motion.elapsed_ms >= motion.duration_ms ||
                (i && motion.elapsed_ms != 0))
                throw std::runtime_error("invalid saved camera animation");
            camera_motion.push_back(motion);
        }
    }

    static void read_classic_expressions(Reader& in, uint32_t version, SceneRunner& candidate) {
        if (version < 5) return;
        for (size_t i = 0; i < candidate.sprites_.size(); ++i) {
            const auto expression = in.str(255);
            if (expression.empty()) continue;
            if (!resource_name(expression) ||
                !dc4::mes_uses_classic_dc2(candidate.mes_.dialect, candidate.mes_.version) ||
                !candidate.load_bst_expression(int(i), expression))
                throw std::runtime_error("saved expression is unavailable: " + expression);
        }
    }

    static void read_comu_items(Reader& in, uint32_t version, bool& restored_visible,
                                std::vector<ComuItem>& restored_items) {
        if (version < 4) return;
        const bool comu_visible = in.flag();
        const auto items = in.count(200);
        std::vector<ComuItem> restored;
        restored.reserve(items);
        for (uint32_t i = 0; i < items; ++i) {
            ComuItem item;
            item.contact = in.integer();
            item.stamp = in.integer();
            item.text = in.str(255);
            if (item.contact < -1 || item.contact > 10 || item.stamp < -1 || item.stamp > 63)
                throw std::runtime_error("invalid saved chat entry");
            restored.push_back(std::move(item));
        }
        restored_visible = comu_visible;
        restored_items = std::move(restored);
    }

    static void read_sakura_emitter(Reader& in, SceneRunner& candidate) {
        constexpr int counts[] = {0, 1, 3, 6, 9, 12, 20};
        constexpr int frames[] = {7, 7, 6, 8, 5, 8};
        auto& sakura = candidate.sakura_;
        sakura.active = in.flag(); sakura.type = in.integer(); sakura.parameter = in.integer();
        sakura.tick_remainder = in.number();
        const auto count = in.count(100);
        if (sakura.active && sakura.type == 2 && count == 0) {
            candidate.rain_.active = true;
            candidate.rain_.classic_viewport = dc4::mes_uses_classic_dc2(candidate.mes_.dialect, candidate.mes_.version);
            candidate.rain_.density = std::clamp(sakura.parameter, 1, 6);
            candidate.rain_.initialize(candidate.effect_random_state_);
            sakura = {};
            return;
        }
        const bool is_classic_dc2 = dc4::mes_uses_classic_dc2(candidate.mes_.dialect, candidate.mes_.version);
        sakura.classic_viewport = is_classic_dc2;
        sakura.vivid = is_classic_dc2 || candidate.mes_.dialect == dc4::MesDialect::ClassicDM ||
            dc4::is_dc3_version(candidate.mes_.version);
        const bool valid_type = sakura.type == 1 || sakura.type == 3 || sakura.type == 4 ||
            sakura.type == 9 || sakura.type == 11 || sakura.type == 12;
        if (sakura.parameter < 0 || sakura.parameter > 255 ||
            sakura.tick_remainder < 0 || sakura.tick_remainder >= 1000 ||
            (sakura.active && (!valid_type || !candidate.sakura_sheet_.valid() ||
                count != 5 * counts[std::min(sakura.parameter % 10, 6)])) ||
            (!sakura.active && count != 0))
            throw std::runtime_error("invalid saved sakura emitter");
        for (uint32_t i = 0; i < count; ++i) {
            SceneRunner::SakuraParticle p;
            p.x = float(in.number()); p.y = float(in.number()); p.vy = float(in.number()); p.scale = float(in.number());
            p.phase = float(in.number()); p.amplitude = float(in.number());
            p.row = in.integer(); p.cell = in.integer(); p.cell_ticks = in.integer();
            p.alpha = uint8_t(in.count(255));
            if (p.x < -40000 || p.x > 40000 || p.y < -720 || p.y >= 720 ||
                p.vy < 0.5f || p.vy > 12.f || p.scale < .4f || p.scale > 2.f ||
                p.phase < 0 || p.phase > 10000 || p.amplitude < 10 || p.amplitude > 80 ||
                p.row < 0 || p.row > 5 || p.cell < 0 || p.cell >= frames[p.row] ||
                p.cell_ticks < 0 || p.cell_ticks > 18)
                throw std::runtime_error("invalid saved sakura particle");
            sakura.particles.push_back(p);
        }
    }

    static void read_fairy_lights(Reader& in, SceneRunner& candidate) {
        constexpr int counts[] = {0, 1, 3, 6, 9, 12, 20};
        constexpr int frames[] = {7, 7, 6, 8, 5, 8};
        std::string error;
        const auto name = in.str(255);
        if (!name.empty() && (!resource_name(name) || !candidate.load_grp_crx(name, &candidate.fairy_light_sheet_, &error)))
            throw std::runtime_error("saved fairy-light asset is unavailable: " + name);
        auto& lights = candidate.fairy_lights_;
        lights.active = in.flag(); lights.parameter = in.integer(); lights.tick_remainder = in.number();
        const auto count = in.count(100);
        if (lights.parameter < 0 || lights.parameter > 255 || lights.tick_remainder < 0 || lights.tick_remainder >= 1000 ||
            (lights.active && (!candidate.fairy_light_sheet_.valid() || lights.parameter % 10 == 0 ||
                count != 5 * counts[std::min(lights.parameter % 10, 6)])) || (!lights.active && count != 0))
            throw std::runtime_error("invalid saved fairy-light emitter");
        for (uint32_t i = 0; i < count; ++i) {
            FairyLightSystem::Particle p;
            p.x = float(in.number()); p.y = float(in.number()); p.vy = float(in.number());
            p.phase = float(in.number()); p.amplitude = float(in.number()); p.alpha = float(in.number());
            p.drift = in.integer(); p.row = in.integer(); p.cell = in.integer(); p.cell_ticks = in.integer();
            p.brightening = in.flag();
            if (p.x < 0 || p.x >= 1280 || p.y < -28 || p.y > 748 || std::abs(p.vy) > .81f ||
                std::abs(p.vy) < .19f || p.phase < 0 || p.phase > 360 || p.amplitude < 28 || p.amplitude > 59 ||
                p.alpha < 0 || p.alpha > .81f || p.drift < -2 || p.drift > 2 ||
                p.row < 0 || p.row > 5 || p.cell < 0 || p.cell >= frames[p.row] || p.cell_ticks < 0 || p.cell_ticks > 30)
                throw std::runtime_error("invalid saved fairy-light particle");
            lights.particles.push_back(p);
        }
    }

    static void read_effects(Reader& in, uint32_t version, const SceneRunner& owner, SceneRunner& candidate) {
        const bool ds = owner.is_dalsegno_profile_ && dc4::is_dalsegno_version(candidate.mes_.version);
        const bool dc3 = owner.is_dc3_profile_ && dc4::is_dc3_version(candidate.mes_.version);
        const bool dc2 = candidate.mes_.dialect == dc4::MesDialect::ClassicDM ||
            dc4::mes_uses_classic_dc2(candidate.mes_.dialect, candidate.mes_.version);
        const bool dc4 = owner.is_dc4_or_dc4ph_ && (candidate.mes_.version == 0xAAB6 || candidate.mes_.version == 0xABB6);
        if (!ds && !dc3 && !dc2 && !dc4) throw std::runtime_error("saved particle effects do not match the game profile");
        std::string error;
        for (auto* image : {&candidate.mask_, &candidate.screen_effect_atlas_, &candidate.sakura_sheet_}) {
            const auto name = in.str(255);
            if (name.empty()) continue;
            if (!resource_name(name) || !candidate.load_grp_crx(name, image, &error))
                throw std::runtime_error("saved effect asset is unavailable: " + name);
            if (ds && image == &candidate.screen_effect_atlas_) {
                if (!candidate.ds_petals_.load(*image)) throw std::runtime_error("invalid saved petal atlas");
                candidate.ds_petals_.name = name;
                *image = {};
                continue;
            }
            image->name = name;
        }
        const auto pending = in.str(255);
        if (!pending.empty()) {
            Image sheet;
            if (!resource_name(pending) || !candidate.load_grp_crx(pending, &sheet, &error))
                throw std::runtime_error("saved effect sheet is unavailable: " + pending);
            sheet.name = pending; candidate.sheets_[28] = std::move(sheet);
        }
        candidate.effect_random_state_ = in.u32();
        read_sakura_emitter(in, candidate);
        if (version >= 9) read_fairy_lights(in, candidate);
    }

    static void read_dialogue_animations(Reader& in, uint32_t version, SceneRunner& candidate) {
        if (version < 11) return;
        candidate.dialogue_action_ms_ = in.number();
        candidate.sprite_wave_frames_ = in.count(65535);
        candidate.sprite_wave_axis_ = int(in.count(1));
        if (candidate.dialogue_action_ms_ < 0 || !candidate.sprite_wave_frames_)
            throw std::runtime_error("invalid saved animation clock");
        auto coordinate = [&]() {
            const int value = in.integer();
            if (std::abs(double(value)) > 10000000) throw std::runtime_error("invalid saved motion coordinate");
            return value;
        };
        for (auto& s : candidate.sprites_) {
            s.fade.start_alpha = int(in.count(255)); s.fade.end_alpha = int(in.count(255));
            s.fade.rate_per_frame = in.number(); s.fade.elapsed_frames = in.number(); s.fade.duration_frames = in.number();
            if (s.fade.elapsed_frames < 0 || s.fade.duration_frames < 0 || s.fade.duration_frames > 65535 * 12 ||
                s.fade.elapsed_frames > s.fade.duration_frames || std::abs(s.fade.rate_per_frame) > 510)
                throw std::runtime_error("invalid saved sprite fade");
            s.motion_remainder = in.number(); s.relative_origin_valid = in.flag();
            s.relative_x = coordinate(); s.relative_y = coordinate();
            if (s.motion_remainder < 0 || s.motion_remainder >= 1000)
                throw std::runtime_error("invalid saved motion remainder");
            const auto moves = in.count(100);
            for (uint32_t i = 0; i < moves; ++i) {
                BstSprite::Move m;
                m.from_x = coordinate(); m.from_y = coordinate(); m.to_x = coordinate(); m.to_y = coordinate();
                m.frames = in.count(65535 * 6); m.ticks = in.count(m.frames);
                if (!m.frames) throw std::runtime_error("invalid saved motion duration");
                s.moves.push_back(m);
            }
            for (auto& waves : s.waves) {
                const auto count = in.count(100);
                for (uint32_t i = 0; i < count; ++i) {
                    BstSprite::Wave w;
                    w.amplitude = coordinate(); w.start = coordinate(); w.end = coordinate();
                    w.frames = in.count(65535); w.ticks = in.count(w.frames); w.origin = in.number();
                    if (!w.frames || std::abs(w.origin) > 10000000)
                        throw std::runtime_error("invalid saved wave");
                    waves.push_back(w);
                }
            }
        }
        std::vector<uint32_t> command_positions;
        dc4::MesStream boundaries(candidate.mes_);
        dc4::MesCommand boundary;
        while (boundaries.next(&boundary)) command_positions.push_back(boundary.pos);
        dc4::MesStream stream(candidate.mes_);
        for (auto& batch : candidate.dialogue_batches_) {
            const auto count = in.count(10);
            for (uint32_t i = 0; i < count; ++i) {
                const auto pos = in.u32();
                dc4::MesCommand command;
                if (!std::binary_search(command_positions.begin(), command_positions.end(), pos))
                    throw std::runtime_error("invalid saved dialogue command boundary");
                stream.seek(pos);
                if (!stream.next(&command) || command.op == 0xB0 || command.kind == dc4::CmdKind::Text)
                    throw std::runtime_error("invalid saved dialogue command");
                batch.push_back(dc4::mes_engine_command(command));
            }
        }
        const auto count = in.count(4096);
        double last_due = candidate.dialogue_action_ms_;
        for (uint32_t i = 0; i < count; ++i) {
            SceneRunner::DialogueAction a;
            a.kind = int(in.count(2)); a.index = int(in.count(a.kind == 2 ? 9 : 3)); a.due_ms = in.number();
            if (a.due_ms < last_due || a.due_ms > 10000000)
                throw std::runtime_error("invalid saved dialogue action");
            last_due = a.due_ms;
            candidate.dialogue_actions_.push_back(a);
        }
    }

    static void read_dc2ty_state(Reader& in, uint32_t version, SceneRunner& candidate) {
        if (version != 12) return;
        if (candidate.mes_.version != 0x5F69) throw std::runtime_error("invalid DC2TY snapshot profile");
        for (int slot = 6; slot <= 10; ++slot) {
            const auto name = in.str(127);
            if (name.empty()) continue;
            if (!resource_name(name)) throw std::runtime_error("invalid saved DC2TY sheet");
            candidate.load_sheet(slot, name);
            if (!candidate.sheets_.count(slot)) throw std::runtime_error("saved DC2TY sheet is unavailable: " + name);
        }
        const auto count = in.count(128);
        for (uint32_t i = 0; i < count; ++i) {
            UiChip chip;
            chip.dst_x = in.integer(); chip.dst_y = in.integer();
            chip.src_x = in.integer(); chip.src_y = in.integer();
            chip.w = int(in.count(16384)); chip.h = int(in.count(16384));
            chip.sheet = int(in.count(255)); chip.valid = in.flag();
            if (!valid_saved_chip(chip)) throw std::runtime_error("invalid saved DC2TY scene chip");
            candidate.scene_chips_.push_back(chip);
        }
    }

    static void read_dalsegno_placements(Reader& in, uint32_t version, SceneRunner& candidate) {
        if (version < 13) return;
        if (!dc4::is_dalsegno_version(candidate.mes_.version)) throw std::runtime_error("invalid Dal Segno snapshot profile");
        const auto count = in.count(64);
        if (count != candidate.layers_.size()) throw std::runtime_error("invalid Dal Segno layer placement count");
        std::vector<int> seen;
        for (uint32_t i = 0; i < count; ++i) {
            const int slot = in.integer();
            if (!candidate.layers_.count(slot) || std::find(seen.begin(), seen.end(), slot) != seen.end())
                throw std::runtime_error("invalid Dal Segno layer placement");
            seen.push_back(slot);
            auto& image = candidate.layers_[slot];
            image.native_placement = in.flag();
            image.native_x = float(in.number()); image.native_y = float(in.number());
            image.native_scale = float(in.number()); image.native_alpha = int(in.count(255));
            if (std::abs(image.native_x) > 65535 || std::abs(image.native_y) > 65535 || image.native_scale <= 0 || image.native_scale > 655.35f)
                throw std::runtime_error("invalid Dal Segno layer coordinates");
        }
    }

    static void read_dalsegno_motions(Reader& in, uint32_t version, SceneRunner& candidate) {
        if (version < 14) return;
        const auto count = in.count(version >= 15 ? 4 : 1);
        for (uint32_t i = 0; i < count; ++i) {
            const int slot = version >= 15 ? in.integer() : 1;
            if ((slot != 1 && (slot < 16 || slot > 18)) || !candidate.layers_.count(slot) ||
                candidate.ds_background_motion_.count(slot))
                throw std::runtime_error("invalid Dal Segno background animation layer");
            SceneRunner::CameraMotion motion;
            motion.from_x = float(in.number()); motion.from_y = float(in.number());
            motion.to_x = float(in.number()); motion.to_y = float(in.number());
            motion.elapsed_ms = in.number(); motion.duration_ms = in.number();
            if (std::abs(motion.from_x) > 65535 || std::abs(motion.from_y) > 65535 ||
                std::abs(motion.to_x) > 65535 || std::abs(motion.to_y) > 65535 ||
                motion.duration_ms <= 0 || motion.duration_ms > 65539.0 * 250 ||
                motion.elapsed_ms < 0 || motion.elapsed_ms >= motion.duration_ms)
                throw std::runtime_error("invalid Dal Segno background animation");
            candidate.ds_background_motion_.emplace(slot, motion);
        }
        const auto cameras = in.count(5);
        for (uint32_t i = 0; i < cameras; ++i) {
            const int index = in.integer();
            if (index < -1 || index > 3 || candidate.ds_camera_layers_.count(index) ||
                (index == -1 && !candidate.layers_.count(1)))
                throw std::runtime_error("invalid Dal Segno camera layer");
            SceneRunner::DsCameraLayer layer;
            layer.base_x = float(in.number()); layer.base_y = float(in.number()); layer.base_scale = float(in.number());
            auto& motion = layer.motion;
            motion.from_x = float(in.number()); motion.from_y = float(in.number()); motion.from_scale = float(in.number());
            motion.to_x = float(in.number()); motion.to_y = float(in.number()); motion.to_scale = float(in.number());
            motion.elapsed_ms = in.number(); motion.duration_ms = in.number();
            for (float coordinate : {layer.base_x, layer.base_y, motion.from_x, motion.from_y, motion.to_x, motion.to_y})
                if (std::abs(coordinate) > 65535) throw std::runtime_error("invalid Dal Segno camera coordinate");
            for (float scale : {layer.base_scale, motion.from_scale, motion.to_scale})
                if (scale <= 0 || scale > 655.35f) throw std::runtime_error("invalid Dal Segno camera scale");
            if (motion.duration_ms < 0 || motion.duration_ms > 65535.0 * 200 || motion.elapsed_ms < 0 ||
                (motion.duration_ms ? motion.elapsed_ms >= motion.duration_ms : motion.elapsed_ms != 0))
                throw std::runtime_error("invalid Dal Segno camera animation");
            candidate.ds_camera_layers_.emplace(index, layer);
        }
        candidate.ds_camera_locked_ = version >= 16 ? in.flag() : !candidate.ds_camera_layers_.empty();
    }

    static void merge_dalsegno_profile_vars(const SceneRunner& owner, const SceneRunner& candidate,
                                            dc4::MesVmSnapshot& vm) {
        if (!dc4::is_dalsegno_version(candidate.mes_.version) &&
            !dc4::is_dc3_version(candidate.mes_.version)) return;
        if (dc4::is_dalsegno_version(owner.mes_.version) ||
            dc4::is_dc3_version(owner.mes_.version)) {
            for (int index : kDalSegnoSettings) vm.variables[{99, index}] = owner.variable(99, index);
            for (uint16_t bank : {94, 95})
                for (uint16_t index = 0; index <= 50; ++index)
                    vm.variables[{bank, index}] = owner.variable(bank, index);
            vm.variables[{100, 49}] = owner.variable(100, 49);
            if (dc4::is_dc3pp_version(owner.mes_.version)) {
                vm.variables[{100, 56}] = owner.variable(100, 56);
                for (uint16_t index = 60; index <= 68; ++index)
                    vm.variables[{100, index}] = owner.variable(100, index);
            } else if (dc4::is_dc3wy_version(owner.mes_.version) ||
                       dc4::is_dc3dd_version(owner.mes_.version)) {
                for (uint16_t index : {48, 54, 55, 56})
                    vm.variables[{100, index}] = owner.variable(100, index);
            }
        }
        for (uint16_t bank : {97, 98})
            for (uint16_t index = 0; index < dalsegno_profile_bank_size(bank); ++index) {
                const int unlocked = owner.variable(bank, index);
                if (unlocked) vm.variables[{bank, index}] = unlocked;
            }
        if (dc4::is_dc3pp_version(owner.mes_.version)) {
            for (uint16_t index = 0; index < dalsegno_profile_bank_size(96); ++index) {
                const int unlocked = owner.variable(96, index);
                if (unlocked) vm.variables[{96, index}] = unlocked;
            }
            for (uint16_t index = 0; index < 49; ++index) {
                const int unlocked = owner.variable(100, index);
                if (unlocked) vm.variables[{100, index}] = unlocked;
            }
        }
    }

    static void restore_story_buttons(SceneRunner& candidate, Header& h, int native_checkpoint = -1) {
        if (h.ended || h.vm.waiting_for_choice || !h.line.empty()) return;
        const auto layout = story_button_layout(candidate.mes_, h.script, h.vm.pc, native_checkpoint);
        if (!layout) return;
        for (size_t i = 0; i < layout->sheets.size(); ++i) {
            const auto& name = layout->sheets[i];
            if (name.empty()) continue;
            const int slot = 6 + int(i);
            candidate.load_sheet(slot, name);
            if (!candidate.sheets_.count(slot)) throw std::runtime_error("missing story button sheet: " + name);
        }

        // Evaluate conditional buttons in the temporary VM. Commit uses the saved
        // variables, so rebuilding a map cannot increment a route counter twice.
        const bool dcpc = candidate.mes_.dialect == dc4::MesDialect::DCPC;
        auto saved_chips = std::move(candidate.scene_chips_);
        candidate.vm_.seek_to_pc(layout->start);
        dc4::MesCommand raw;
        for (size_t i = 0; i < 4096 && candidate.vm_.next(&raw); ++i) {
            if (raw.pos < layout->start || candidate.vm_.pos() > layout->resume) break;
            if (raw.op == 0x0A) {
                if (candidate.vm_.pos() != layout->resume || candidate.dc2pc_scene_buttons_.empty()) break;
                if (dcpc) candidate.scene_chips_ = std::move(saved_chips);
                candidate.dc2pc_button_wait_ = true;
                h.vm.pc = layout->resume;
                return;
            }
            if (raw.op == (dcpc ? 0x3C : 0x3B)) candidate.dc2pc_back_label_ = raw.str;
            else if (dcpc && raw.op == 0x3E) candidate.dispatch_dcpc_command(dc4::mes_engine_command(raw));
            else candidate.dispatch_ui_chip_command(dc4::mes_engine_command(raw));
        }
        throw std::runtime_error("saved story buttons are unavailable");
    }

    static void commit_dcpc_scene(SceneRunner& owner, SceneRunner& candidate, Header& h) {
        owner.dcpc_settings_initialized_ = true;
        if (h.version < kDcpcStorySnapshotVersion) return;
        owner.dcpc_checkpoint_ = candidate.dcpc_checkpoint_;
        owner.dcpc_history_ = std::move(candidate.dcpc_history_);
        for (const int slot : kDcpcStorySheets) {
            owner.sheets_.erase(slot);
            if (candidate.sheets_.count(slot)) owner.sheets_[slot] = std::move(candidate.sheets_[slot]);
        }
        owner.scene_chips_ = std::move(candidate.scene_chips_);
        auto& history = owner.dialogue_history_;
        history.clear();
        uint32_t last_pc = 0;
        for (const auto label : owner.dcpc_history_) {
            try {
                auto line = dcpc_resume(owner.mes_, label & 0x7FFF, DcpcStop::Dialogue);
                history.push_back({owner.expand_dcpc_given_name(std::move(line.line)),
                                   owner.expand_dcpc_given_name(std::move(line.speaker))});
                last_pc = line.vm_pc;
            } catch (const std::runtime_error&) {
            }
        }
        if (owner.current_line_.empty()) return;
        if (!history.empty() && (last_pc == h.vm.pc ||
            (h.vm.waiting_for_choice && history.back().text == owner.current_line_ &&
             history.back().name == owner.speaker_))) {
            history.pop_back();
        }
        history.push_back({owner.current_line_, owner.speaker_});
    }

    static void restore_dcpc_dialogue_name(SceneRunner& owner, const SceneRunner& candidate, Header& h) {
        if (h.version < kDcpcSpriteSnapshotVersion) {
            h.line = owner.expand_dcpc_given_name(std::move(h.line));
            h.speaker = owner.expand_dcpc_given_name(std::move(h.speaker));
        }
        if (h.line.empty()) return;
        const auto dialogue = h.vm.waiting_for_choice
            ? dcpc_dialogue_before_choice(candidate.mes_, candidate.dcpc_history_)
            : dcpc_dialogue_at_position(candidate.mes_, h.vm.pc, candidate.dcpc_checkpoint_);
        if (!dialogue) return;
        if (dialogue->line.find(SceneRunner::kDcpcGivenNameMarker) != std::string::npos)
            h.line = owner.expand_dcpc_given_name(dialogue->line);
        if (dialogue->speaker.find(SceneRunner::kDcpcGivenNameMarker) != std::string::npos)
            h.speaker = owner.expand_dcpc_given_name(dialogue->speaker);
    }

    static void commit(SceneRunner& owner, SceneRunner& candidate, Header& h,
                       bool restored_comu_visible, std::vector<ComuItem>& restored_comu,
                       uint16_t camera_duration, std::vector<SceneRunner::CameraMotion>& camera_motion,
                       bool has_ending_reference, double ending_reference_elapsed) {
        owner.comu_visible_ = restored_comu_visible;
        owner.comu_group_ = false;
        owner.comu_items_ = std::move(restored_comu);
        if (dc4::is_dc1_dialect(owner.mes_.dialect)) owner.merge_dcpc_gallery_progress();
        if (candidate.mes_.dialect == dc4::MesDialect::DCPC && h.version < kDcpcSnapshotVersion)
            owner.clear_dcpc_legacy_gallery_flags(h.vm);
        if (dc4::is_dc1_dialect(candidate.mes_.dialect) && candidate.mes_.dialect == owner.mes_.dialect) {
            const auto index = owner.dcpc_system_voice_index();
            h.vm.variables[{100, index}] = owner.variable(100, index);
        }
        if (candidate.mes_.dialect == dc4::MesDialect::DCPC)
            restore_dcpc_dialogue_name(owner, candidate, h);
        owner.mes_ = std::move(candidate.mes_);
        owner.vm_.reset(); owner.vm_.bind(owner.mes_); owner.vm_.restore_snapshot(h.vm);
        owner.sync_dalsegno_audio();
        owner.layers_.swap(candidate.layers_); owner.sprites_.swap(candidate.sprites_);
        owner.scene_dirty_ = true;
        owner.script_name_ = h.script;
        owner.dcpc_sprite_positions_ = candidate.dcpc_sprite_positions_;
        owner.current_line_ = std::move(h.line);
        owner.speaker_ = std::move(h.speaker);
        owner.transition_type_ = h.transition;
        owner.camera_scale_ = float(h.camera_scale); owner.camera_x_ = float(h.camera_x); owner.camera_y_ = float(h.camera_y);
        owner.camera_duration_ = camera_duration; owner.camera_motion_ = std::move(camera_motion);
        owner.ds_background_motion_ = std::move(candidate.ds_background_motion_);
        owner.ds_camera_layers_ = std::move(candidate.ds_camera_layers_);
        owner.ds_camera_locked_ = candidate.ds_camera_locked_;
        owner.ds_pending_camera_ = {};
        owner.ds_pending_camera_duration_ = 0;
        owner.scene_end_ = h.ended; owner.message_visible_ = h.message_visible; owner.preserve_scene_ = h.preserve_scene;
        owner.reset_restore_transients();
        if (owner.mes_.dialect == dc4::MesDialect::DCPC) {
            commit_dcpc_scene(owner, candidate, h);
        }
        if (candidate.dc2pc_button_wait_) {
            owner.dc2pc_scene_buttons_ = std::move(candidate.dc2pc_scene_buttons_);
            owner.dc2pc_back_label_ = std::move(candidate.dc2pc_back_label_);
            owner.dc2pc_button_wait_ = owner.script_wait_pending_ = true;
            owner.script_wait_skippable_ = false;
            owner.script_wait_ms_ = -1;
        }
        if (dc4::is_dc1_dialect(owner.mes_.dialect)) {
            owner.merge_dcpc_gallery_progress();
            const auto background = owner.layers_.find(1);
            if (background != owner.layers_.end()) owner.award_dcpc_cg(background->second.name);
        }
        owner.dcpc_background_offset_ = candidate.dcpc_background_offset_;
        owner.dcpc_petals_ = std::move(candidate.dcpc_petals_);
        owner.dialogue_actions_ = std::move(candidate.dialogue_actions_);
        owner.dialogue_batches_ = std::move(candidate.dialogue_batches_);
        owner.dialogue_action_ms_ = candidate.dialogue_action_ms_;
        owner.sprite_wave_frames_ = candidate.sprite_wave_frames_; owner.sprite_wave_axis_ = candidate.sprite_wave_axis_;
        if (!owner.animation_enabled_ || !owner.effects_enabled_) owner.finish_animations();
        owner.mask_ = std::move(candidate.mask_); owner.screen_effect_atlas_ = std::move(candidate.screen_effect_atlas_);
        owner.ds_petals_ = std::move(candidate.ds_petals_);
        owner.sakura_ = std::move(candidate.sakura_); owner.sakura_sheet_ = std::move(candidate.sakura_sheet_);
        owner.rain_ = std::move(candidate.rain_);
        owner.fairy_lights_ = std::move(candidate.fairy_lights_); owner.fairy_light_sheet_ = std::move(candidate.fairy_light_sheet_);
        owner.effect_random_state_ = candidate.effect_random_state_;
        if (candidate.sheets_.count(28)) owner.sheets_[28] = std::move(candidate.sheets_[28]);
        if (h.version == 12 || (candidate.dc2pc_button_wait_ && owner.mes_.dc2pc_story_controls)) {
            for (int slot = 6; slot <= 10; ++slot) {
                owner.sheets_.erase(slot);
                if (candidate.sheets_.count(slot)) owner.sheets_[slot] = std::move(candidate.sheets_[slot]);
            }
            owner.scene_chips_ = std::move(candidate.scene_chips_);
        }
        owner.dc2dm_ending_reference_valid_ = has_ending_reference;
        owner.dc2dm_ending_reference_elapsed_ms_ = ending_reference_elapsed;
        if (dc4::is_dalsegno_version(owner.mes_.version)) {
            owner.award_dalsegno_scene(dc4::save_lower(std::filesystem::path(owner.script_name_).stem().string()));
            const auto background = owner.layers_.find(1);
            if (background != owner.layers_.end()) owner.award_dalsegno_cg(background->second.name);
        }
    }
};

bool SceneRunner::restore_dcpc_pc_save(const std::vector<uint8_t>& bytes, std::string* restore_error) {
    try {
        if (!dcpc_native_record(bytes)) throw std::runtime_error("invalid D.C.P.C. slot record");
        const auto integer = [&](size_t at) { return Reader{bytes, at}.integer(); };
        const auto coordinate = [&](size_t at) {
            const auto value = integer(at);
            if (value < INT16_MIN || value > INT16_MAX)
                throw std::runtime_error("invalid D.C.P.C. scene position");
            return int16_t(value);
        };
        StateRestore::Header h;
        h.version = kDcpcSnapshotVersion;
        h.script = dcpc_read_name(bytes, 4);
        if (!resource_name(h.script, false)) throw std::runtime_error("invalid D.C.P.C. scenario");
        if (dc4::save_lower(std::filesystem::path(h.script).extension().string()) != ".mes") h.script += ".mes";
        SceneRunner candidate(data_);
        if (!candidate.load_script(data_ + "/MES/" + h.script)) throw std::runtime_error(candidate.last_error_);
        if (candidate.mes_.dialect != dc4::MesDialect::DCPC)
            throw std::runtime_error("invalid D.C.P.C. scenario format");
        candidate.dcpc_checkpoint_ = integer(kDcpcNativeLabel);
        const auto stop = DcpcStop(integer(kDcpcNativeStop));
        auto resume = dcpc_resume(candidate.mes_, candidate.dcpc_checkpoint_, stop);
        const auto history_count = Reader{bytes, kDcpcNativeHistoryLength}.count(kDcpcHistoryLimit);
        for (uint32_t i = 0; i < history_count; ++i) {
            const auto at = kDcpcNativeHistory + i * 2;
            candidate.dcpc_history_.push_back(uint16_t(bytes[at] | (bytes[at + 1] << 8)));
        }
        if (stop == DcpcStop::Choice) {
            if (auto previous = dcpc_dialogue_before_choice(candidate.mes_, candidate.dcpc_history_)) {
                resume.line = std::move(previous->line);
                resume.speaker = std::move(previous->speaker);
            }
        }
        std::string error;
        if (!candidate.vm_.capture_snapshot(&h.vm, &error)) throw std::runtime_error(error);
        dc4::MesVmSnapshot current;
        if (mes_.dialect == dc4::MesDialect::DCPC && vm_.capture_snapshot(&current)) {
            for (const auto& variable : current.variables)
                if (variable.first.first == 99) h.vm.variables[variable.first] = variable.second;
        }
        for (uint16_t bank = 0; bank < 10; ++bank) {
            for (uint16_t index = 0; index < 100; ++index) {
                const auto value = bytes[kDcpcNativeVariables + bank * 100 + index];
                if (value) h.vm.variables[{bank, index}] = value;
            }
        }
        h.vm.variables[{9, 20}] = bytes[kDcpcNativeIcon];
        h.vm.pc = resume.vm_pc;
        h.vm.waiting_for_choice = stop == DcpcStop::Choice;
        h.vm.choices = std::move(resume.choices);
        h.line = expand_dcpc_given_name(std::move(resume.line));
        h.speaker = expand_dcpc_given_name(std::move(resume.speaker));
        StateRestore::validate_camera_and_vm(h, candidate);

        const auto background = dcpc_read_name(bytes, 0x84);
        if (!background.empty()) {
            candidate.load_layer(1, background);
            if (!candidate.layers_.count(1))
                throw std::runtime_error("saved background is unavailable: " + background);
        }
        for (size_t i = 0; i < 4; ++i) {
            const auto name = dcpc_read_name(bytes, 0x104 + i * kDcpcNameSize);
            if (name.empty() || name == "-") continue;
            candidate.load_bst(int(i), name, int(i + 4));
            if (!candidate.sprites_[i].img.valid())
                throw std::runtime_error("saved sprite is unavailable: " + name);
        }
        for (size_t i = 0; i < std::size(kDcpcStorySheets); ++i) {
            const auto name = dcpc_read_name(bytes, 0x304 + i * kDcpcNameSize);
            if (name.empty() || name == "-") continue;
            const int slot = kDcpcStorySheets[i];
            candidate.load_sheet(slot, name);
            if (!candidate.sheets_.count(slot)) throw std::runtime_error("saved image sheet is unavailable: " + name);
        }
        for (size_t i = 0; i < candidate.dcpc_background_offset_.size(); ++i)
            candidate.dcpc_background_offset_[i] = coordinate(kDcpcNativeBackgroundPosition + i * 4);
        for (size_t i = 0; i < candidate.dcpc_sprite_positions_.size(); ++i)
            candidate.dcpc_sprite_positions_[i] = coordinate(kDcpcNativePendingPosition + i * 4);
        for (size_t i = 0; i < 2; ++i) {
            candidate.sprites_[i].cur_x = coordinate(kDcpcNativeSpritePosition + i * 8);
            candidate.sprites_[i].cur_y = coordinate(kDcpcNativeSpritePosition + i * 8 + 4);
        }
        const auto chip_count = Reader{bytes, kDcpcNativeChipCount}.count(kDcpcChipLimit);
        for (uint32_t i = 0; i < chip_count; ++i) {
            Reader chip_data{bytes, kDcpcNativeChips + 32 * i};
            UiChip chip;
            chip.dst_x = chip_data.integer();
            chip.dst_y = chip_data.integer();
            const int sheet = chip_data.integer();
            const int gated = chip_data.integer();
            if (sheet < 0 || sheet > 255 || (sheet & 0x7F) >= 9 || gated) continue;
            chip.sheet = sheet & 0x7F;
            const auto src_x = int64_t(chip.dst_x) - chip_data.integer();
            const auto src_y = int64_t(chip.dst_y) - chip_data.integer();
            chip.w = chip_data.integer();
            chip.h = chip_data.integer();
            if (src_x < INT16_MIN || src_x > INT16_MAX || src_y < INT16_MIN || src_y > INT16_MAX) continue;
            chip.src_x = int(src_x);
            chip.src_y = int(src_y);
            chip.valid = true;
            if (valid_saved_chip(chip)) candidate.scene_chips_.push_back(chip);
        }
        candidate.set_dcpc_petals(integer(kDcpcNativePetals), integer(kDcpcNativePetalDensity));
        if (stop == DcpcStop::Checkpoint && candidate.sheets_.count(1))
            StateRestore::restore_story_buttons(candidate, h, candidate.dcpc_checkpoint_);
        auto audio = scene_audio_.capture_snapshot();
        audio.bgm_id = integer(kDcpcNativeBgm);
        audio.bgm_mode = 1;
        audio.bgm_alternate = false;
        audio.bgm_playing = audio.bgm_id >= 0;
        audio.bgm_position_frames = 0;
        audio.last_voice_name.clear();
        audio.looped_se.clear();
        const int se = integer(kDcpcNativeSe);
        if (se >= 0x100 && se <= 0x1FF) audio.looped_se.push_back({se & 0xFF, 2, 0});
        if (!scene_audio_.restore_snapshot(audio, false, &error)) throw std::runtime_error(error);

        std::vector<ComuItem> comu;
        std::vector<CameraMotion> camera;
        StateRestore::commit(*this, candidate, h, false, comu, 5, camera, false, 0);
        if (restore_error) restore_error->clear();
        return true;
    } catch (const std::exception& error) {
        if (restore_error) *restore_error = error.what();
        return false;
    }
}

bool SceneRunner::restore_dc1_fandisk_pc_save(const std::vector<uint8_t>& bytes, std::string* restore_error) {
    try {
        if (!dc1_fandisk_native_record(bytes))
            throw std::runtime_error("truncated or unsupported DCWS/DCSV PC save");
        const auto integer = [&](size_t at) { return Reader{bytes, at}.u32(); };
        const auto read_name = [&](size_t at) {
            size_t end = at;
            while (end < at + kDcpcNameSize && bytes[end]) ++end;
            if (end == at + kDcpcNameSize) throw std::runtime_error("unterminated DCWS/DCSV save resource");
            std::string value(reinterpret_cast<const char*>(bytes.data() + at), end - at);
            if (!value.empty() && !resource_name(value)) throw std::runtime_error("unsafe DCWS/DCSV save resource");
            return value;
        };

        std::string script = read_name(4);
        if (!resource_name(script, false)) throw std::runtime_error("invalid DCWS/DCSV saved scenario");
        if (dc4::save_lower(std::filesystem::path(script).extension().string()) != ".mes") script += ".mes";
        SceneRunner candidate(data_);
        candidate.latin_mode_ = latin_mode_;
        candidate.dcpc_native_given_name_ = dcpc_inherited_given_name();
        candidate.dcpc_native_given_name_loaded_ = true;
        candidate.dcpc_given_name_override_ = dcpc_given_name_override_;
        if (!candidate.load_script(data_ + "/MES/" + script)) throw std::runtime_error(candidate.last_error_);
        if (!dc4::is_dc1_fandisk_dialect(candidate.mes_.dialect))
            throw std::runtime_error("PC save scenario is not DCWS, DCSV, or DCAS");
        const size_t expected_size = candidate.mes_.dialect == dc4::MesDialect::DCAS
            ? kDcasNativeSize : kDc1FdNativeSize;
        if (bytes.size() != expected_size)
            throw std::runtime_error("PC save size does not match scenario dialect");

        const uint32_t checkpoint = integer(0x814);
        const uint32_t stop = integer(0x81C);
        if (checkpoint >= candidate.mes_.labels.size())
            throw std::runtime_error("unsupported DCWS/DCSV save checkpoint");

        const uint32_t label_offset = candidate.mes_.labels[checkpoint].offset;
        std::vector<dc4::MesCommand> commands;
        dc4::MesStream scan(candidate.mes_);
        dc4::MesCommand c;
        size_t target = size_t(-1);
        while (scan.next(&c)) {
            if ((c.op == 3 || c.op == 4) &&
                (uint32_t(c.p1) | (uint32_t(c.p2) << 8)) == checkpoint &&
                c.pos + c.size == label_offset) {
                target = commands.size();
            }
            commands.push_back(c);
        }
        if (target == size_t(-1)) throw std::runtime_error("saved DCWS/DCSV checkpoint is unavailable");

        dc4::MesVmSnapshot current;
        if (dc4::is_dc1_dialect(mes_.dialect) && vm_.capture_snapshot(&current)) {
            for (const auto& [key, val] : current.variables) {
                if (key.first >= 95) candidate.set_variable(key.first, key.second, val);
            }
        }
        for (int bank = 0; bank < 10; ++bank) {
            for (int i = 0; i < 100; ++i)
                candidate.set_variable(uint16_t(bank), uint16_t(i), bytes[0xFF0 + bank * 100 + i]);
        }
        candidate.set_variable(9, 7, 0);
        candidate.dcpc_checkpoint_ = int(checkpoint);
        const auto history_count = Reader{bytes, 0x818}.count(1000);
        for (uint32_t i = 0; i < history_count; ++i) {
            const size_t at = 0x820 + i * 2;
            candidate.dcpc_history_.push_back(uint16_t(bytes[at] | (bytes[at + 1] << 8)));
        }

        const bool has_next = target + 1 < commands.size();
        const uint8_t first_op = has_next ? commands[target + 1].op : 0;
        const bool is_auto = first_op == 0x1A;
        const bool is_choice = !is_auto && (first_op == 0x08 || stop == 9);
        uint32_t resume = label_offset;
        if (is_auto) {
            resume = commands[target + 1].pos + uint32_t(commands[target + 1].size);
            const uint8_t jump_op = candidate.mes_.dialect == dc4::MesDialect::DCAS ? 0x3A : 0x3D;
            if (target + 2 < commands.size() && commands[target + 2].op == jump_op)
                resume = commands[target + 2].pos + uint32_t(commands[target + 2].size);
            candidate.vm_.seek_to_pc(resume);
        } else if (is_choice) {
            for (size_t i = 0; i < target; ++i) {
                if (commands[i].op == 3) candidate.speaker_.clear();
                candidate.dispatch_text_command(dc4::mes_engine_command(commands[i]));
            }
            candidate.vm_.seek_to_pc(resume);
            size_t budget = 0;
            while (candidate.vm_.next(&c)) {
                const auto eng = dc4::mes_engine_command(c);
                if (++budget > 256 || eng.opcode() == dc4::Opcode::TRANSFER || eng.opcode() == dc4::Opcode::DIALOGUE)
                    throw std::runtime_error("invalid DCWS/DCSV/DCAS saved choice block");
            }
            if (!candidate.vm_.waiting_for_choice())
                throw std::runtime_error("DCWS/DCSV saved choice is unavailable");
        } else {
            for (size_t i = target + 1; i < commands.size(); ++i) {
                const auto& raw = commands[i];
                if (raw.op == 3 || raw.op == 4 || raw.op == 0) break;
                candidate.dispatch_text_command(dc4::mes_engine_command(raw));
                resume = raw.pos + uint32_t(raw.size);
                if (raw.op == 7) break;
            }
            if (candidate.current_line_.empty())
                throw std::runtime_error("DCWS/DCSV saved dialogue is unavailable");
            candidate.vm_.seek_to_pc(resume);
        }

        const std::string bg = read_name(0x84);
        if (!bg.empty()) {
            candidate.load_layer(1, bg);
            if (!candidate.layers_.count(1))
                throw std::runtime_error("saved DCWS/DCSV background is unavailable: " + bg);
        }
        for (int i = 0; i < 5; ++i) {
            const std::string body = read_name(0x104 + size_t(i) * kDcpcNameSize);
            if (body.empty() || body == "-") continue;
            candidate.load_bst(i, body, i + 4);
            if (!candidate.sprites_[i].img.valid())
                throw std::runtime_error("saved DCWS/DCSV sprite is unavailable: " + body);
            if (i < 4) {
                const auto expr = read_name(0x384 + size_t(i) * kDcpcNameSize);
                if (!expr.empty() && expr != "-" && !candidate.load_bst_expression(i, expr))
                    throw std::runtime_error("saved DCWS/DCSV expression is unavailable: " + expr);
            }
            const size_t at = 0x14D0 + size_t(i) * 52;
            const uint32_t scale = integer(at + 8);
            auto& sprite = candidate.sprites_[i];
            sprite.cur_x = int32_t(integer(at));
            sprite.cur_y = int32_t(integer(at + 4));
            sprite.scale = (scale > 0 && scale <= 10000) ? scale / 100.f : 1.0f;
            sprite.x = int32_t(integer(at + 24));
            sprite.y = int32_t(integer(at + 28));
        }
        for (int slot = 6; slot <= 10; ++slot) {
            const auto sheet = read_name(0x584 + size_t(slot - 6) * kDcpcNameSize);
            if (sheet.empty() || sheet == "-") continue;
            candidate.load_sheet(slot, sheet);
        }

        candidate.dcpc_background_offset_[0] = int16_t(int32_t(integer(0x14B8)));
        candidate.dcpc_background_offset_[1] = int16_t(int32_t(integer(0x14BC)));

        const uint32_t chip_count = std::min<uint32_t>(integer(0x15D8), uint32_t(kDcpcChipLimit));
        for (uint32_t i = 0; i < chip_count; ++i) {
            const size_t at = 0x1D5C + i * 32;
            const uint32_t sheet = integer(at + 8);
            const uint32_t condition = integer(at + 12);
            if (sheet > 19 || condition != uint32_t(-1)) continue;
            UiChip chip;
            chip.dst_x = int32_t(integer(at));
            chip.dst_y = int32_t(integer(at + 4));
            chip.src_x = int32_t(integer(at) - integer(at + 16));
            chip.src_y = int32_t(integer(at + 4) - integer(at + 20));
            chip.w = int(integer(at + 24));
            chip.h = int(integer(at + 28));
            chip.sheet = int(sheet);
            chip.valid = true;
            if (valid_saved_chip(chip)) candidate.scene_chips_.push_back(chip);
        }
        candidate.set_dcpc_petals(int32_t(integer(0x2914)), int32_t(integer(0x291C)));

        auto audio = candidate.scene_audio_.capture_snapshot();
        const uint32_t bgm = integer(0x804);
        if (bgm != uint32_t(-1) && bgm != 255 && bgm < 400) {
            audio.bgm_id = int(bgm);
            audio.bgm_playing = true;
            audio.bgm_mode = int(integer(0x808));
        }
        const uint32_t loop_se = integer(0x80C);
        if ((loop_se & 0x10000u) && (loop_se & 0xFFFFu) <= 32767u) {
            audio.looped_se.push_back({int(loop_se & 0xFFFFu), 2, 0});
        }

        std::string error;
        dc4::MesVmSnapshot vm;
        if (!candidate.vm_.capture_snapshot(&vm, &error)) throw std::runtime_error(error);
        dc4::MesVm validator;
        if (!validator.bind(candidate.mes_) || !validator.restore_snapshot(vm, &error))
            throw std::runtime_error(error);
        if (!scene_audio_.restore_snapshot(audio, false, &error)) throw std::runtime_error(error);

        mes_ = std::move(candidate.mes_);
        vm_.reset();
        vm_.bind(mes_);
        if (!vm_.restore_snapshot(vm, &error)) throw std::runtime_error(error);
        layers_.swap(candidate.layers_);
        sprites_.swap(candidate.sprites_);
        script_name_ = script;
        current_line_ = expand_dcpc_given_name(std::move(candidate.current_line_));
        speaker_ = expand_dcpc_speaker(std::move(candidate.speaker_));
        transition_type_ = 0;
        reset_camera();
        scene_dirty_ = true;
        scene_end_ = false;
        message_visible_ = true;
        preserve_scene_ = false;
        comu_visible_ = comu_group_ = false;
        comu_items_.clear();
        reset_restore_transients();
        dcpc_settings_initialized_ = true;
        dcpc_checkpoint_ = candidate.dcpc_checkpoint_;
        dcpc_history_ = std::move(candidate.dcpc_history_);
        dcpc_background_offset_ = candidate.dcpc_background_offset_;
        dcpc_petals_ = std::move(candidate.dcpc_petals_);
        for (int slot = 6; slot <= 10; ++slot) {
            sheets_.erase(slot);
            if (candidate.sheets_.count(slot)) sheets_[slot] = std::move(candidate.sheets_[slot]);
        }
        scene_chips_ = std::move(candidate.scene_chips_);
        if (is_auto) advance_to_next_text();
        if (restore_error) restore_error->clear();
        return true;
    } catch (const std::exception& error) {
        if (restore_error) *restore_error = error.what();
        return false;
    }
}

bool SceneRunner::update_dcpc_clear_save(const std::filesystem::path& path) {
    std::vector<uint8_t> record, snapshot;
    if (!read_bytes(path.u8string(), &record)) return false;
    std::filesystem::path companion_path;
    const bool fandisk = dc1_fandisk_native_record(record);
    if (dcpc_native_record(record) || fandisk) {
        const size_t variables = fandisk ? 0xFF0 : kDcpcNativeVariables;
        if (record[variables + 9 * 100 + 7] != 0) return false;
        companion_path = dc4::save_named_target(path.parent_path(), path.filename().u8string() + ".arisa");
        std::vector<uint8_t> companion;
        if (!read_bytes(companion_path.u8string(), &companion) || !unpack_pc_companion(record, companion, &snapshot)) {
            SceneRunner checkpoint(data_);
            checkpoint.latin_mode_ = latin_mode_;
            checkpoint.dcpc_native_given_name_ = dcpc_inherited_given_name();
            checkpoint.dcpc_native_given_name_loaded_ = true;
            checkpoint.dcpc_given_name_override_ = dcpc_given_name_override_;
            const bool restored = fandisk ? checkpoint.restore_dc1_fandisk_pc_save(record, nullptr)
                : checkpoint.restore_dcpc_pc_save(record, nullptr);
            if (!restored || !checkpoint.capture_state(&snapshot, nullptr)) return false;
        }
    } else {
        snapshot = std::move(record);
    }

    uint32_t version = 0;
    std::vector<uint8_t> payload;
    Writer updated;
    try {
        StateRestore::validate_envelope(snapshot, version, payload);
        Reader in{payload};
        if (!resource_name(in.str(255), false)) return false;
        const auto vm_start = in.at;
        auto vm = read_vm(in);
        const auto replay = vm.variables.find({9, 7});
        if (replay != vm.variables.end() && replay->second != 0) return false;

        bool changed = false;
        for (size_t i = 0; i < kDcpcClearIndices.size(); ++i) {
            if (!dcpc_tracks_clear(kDcpcClearIndices[i])) continue;
            const int earned = dcpc_gallery_progress_.clears[i];
            if (earned == 0) continue;
            auto& saved = vm.variables[{100, kDcpcClearIndices[i]}];
            changed |= earned > saved;
            saved = std::max(saved, earned);
        }
        if (!changed) return true;
        updated.bytes.insert(updated.bytes.end(), payload.begin(), payload.begin() + vm_start);
        write_vm(updated, vm);
        updated.bytes.insert(updated.bytes.end(), payload.begin() + in.at, payload.end());
    } catch (const std::runtime_error&) {
        return false;
    }

    snapshot = pack_snapshot(version, updated.bytes);
    if (companion_path.empty()) atomic_write(path, snapshot);
    else write_pc_companion(companion_path, record, snapshot);
    return true;
}

bool SceneRunner::persist_dcpc_clear_progress() {
    if (auto_save_path_.empty()) return false;
    try {
        const auto directory = std::filesystem::u8path(auto_save_path_).parent_path();
        if (update_dcpc_clear_save(dc4::auto_save(directory, mes_.version))) return true;
        const auto latest = dc4::latest_save(directory, mes_.version);
        return !latest.empty() && update_dcpc_clear_save(latest);
    } catch (const std::exception& error) {
        fprintf(stderr, "D.C.P.C. clear progress: %s\n", error.what());
        return false;
    }
}

static std::filesystem::path dcpc_game_root(const std::string& data) {
    auto root = std::filesystem::u8path(data).lexically_normal();
    if (root.filename().empty()) root = root.parent_path();
    const auto name = dc4::save_lower(root.filename().u8string());
    return name == "advdata" || name == "id_data" || name == "eng_data" ? root.parent_path() : root;
}

static bool valid_dcpc_given_name(std::string_view name, size_t character_limit) {
    if (name.empty() || name.size() > character_limit * 2) return false;
    bool has_text = false;
    size_t characters = 0;
    for (size_t i = 0; i < name.size(); ++i) {
        if (++characters > character_limit) return false;
        const unsigned char lead = name[i];
        if (lead < ' ' || lead == 0x7F || lead == '$' || lead == '&' || lead == '#') return false;
        if (lead <= 0x7E || (lead >= 0xA1 && lead <= 0xDF)) {
            has_text |= lead != ' ';
            continue;
        }
        if (!((lead >= 0x81 && lead <= 0x9F) || (lead >= 0xE0 && lead <= 0xFC)) ||
                ++i == name.size()) return false;
        const unsigned char trail = name[i];
        if (trail < 0x40 || trail > 0xFC || trail == 0x7F) return false;
        has_text |= lead != 0x81 || trail != 0x40;
    }
    return has_text;
}

static std::string read_dcpc_native_given_name(const std::filesystem::path& directory) {
    if (directory.empty()) return {};
    for (const auto& candidate : {std::pair<const char*, size_t>{"system.dat", kDcpcSystemDataSize},
                                  std::pair<const char*, size_t>{"system.dat", kDcasSystemDataSize},
                                  std::pair<const char*, size_t>{"system01.dat", kDc1FdSystemDataSize}}) {
        const auto path = std::filesystem::u8path(dc4::resolve_original_asset(directory.u8string(), candidate.first));
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (file.tellg() != std::streamoff(candidate.second)) continue;
        std::array<char, kDcpcSystemGivenNameFieldSize> field{};
        file.seekg(kDcpcSystemGivenNameOffset);
        if (!file.read(field.data(), field.size())) continue;
        const auto end = std::find(field.begin(), field.end(), '\0');
        if (end == field.end()) continue;
        std::string name(field.begin(), end);
        if (valid_dcpc_given_name(name, field.size() - 1)) return name;
    }
    return {};
}

void SceneRunner::load_dcpc_given_name(const std::string& directory) {
    if (!dc4::is_dc1_dialect(mes_.dialect)) return;
    dcpc_given_name_path_.clear();
    dcpc_given_name_override_.clear();
    dcpc_native_given_name_.clear();
    dcpc_native_given_name_loaded_ = false;
    if (directory.empty()) return;

    const auto folder = std::filesystem::u8path(directory);
    dcpc_native_given_name_ = read_dcpc_native_given_name(folder);
    dcpc_native_given_name_loaded_ = !dcpc_native_given_name_.empty();
    const char* name_file = mes_.dialect == dc4::MesDialect::DCWS ? "dcws-name.dat"
        : mes_.dialect == dc4::MesDialect::DCSV ? "dcsv-name.dat"
        : mes_.dialect == dc4::MesDialect::DCAS ? "dcas-name.dat" : "dcpc-name.dat";
    dcpc_given_name_path_ = dc4::save_named_target(folder, name_file);
    std::ifstream preference(dcpc_given_name_path_, std::ios::binary);
    std::array<char, kDcpcMaxGivenNameBytes + 1> bytes{};
    preference.read(bytes.data(), bytes.size());
    if (!preference.eof() || preference.bad()) return;
    std::string name(bytes.data(), size_t(preference.gcount()));
    if (valid_dcpc_given_name(name, kDcpcMaxGivenNameCharacters)) dcpc_given_name_override_ = std::move(name);
}

std::string SceneRunner::dcpc_default_given_name() const {
    return std::string(kDcpcJapaneseGivenName);
}

std::string SceneRunner::dcpc_inherited_given_name() {
    if (!dcpc_native_given_name_loaded_) {
        auto folder = std::filesystem::u8path(data_).lexically_normal();
        if (folder.filename().empty()) folder = folder.parent_path();
        dcpc_native_given_name_ = read_dcpc_native_given_name(folder);
        if (dcpc_native_given_name_.empty())
            dcpc_native_given_name_ = read_dcpc_native_given_name(folder.parent_path());
        dcpc_native_given_name_loaded_ = true;
    }
    return dcpc_native_given_name_.empty() ? dcpc_default_given_name() : dcpc_native_given_name_;
}

std::string SceneRunner::dcpc_given_name() {
    return dcpc_given_name_override_.empty() ? dcpc_inherited_given_name() : dcpc_given_name_override_;
}

bool SceneRunner::set_dcpc_given_name(const std::string& name) {
    if (!dc4::is_dc1_dialect(mes_.dialect) || dcpc_given_name_path_.empty() ||
            !valid_dcpc_given_name(name, kDcpcMaxGivenNameCharacters)) return false;
    const std::string preference = name == dcpc_inherited_given_name() ? std::string{} : name;
    if (preference == dcpc_given_name_override_) return true;
    try {
        if (preference.empty()) std::filesystem::remove(dcpc_given_name_path_);
        else atomic_write(dcpc_given_name_path_, {preference.begin(), preference.end()});
        dcpc_given_name_override_ = preference;
        return true;
    } catch (const std::exception& error) {
        fprintf(stderr, "D.C.P.C. name: %s\n", error.what());
        return false;
    }
}

void SceneRunner::load_dcpc_system_voice(const std::string& directory) {
    if (!dc4::is_dc1_dialect(mes_.dialect)) return;
    dcpc_system_voice_path_.clear();
    const int last_voice = dcpc_last_system_voice();
    int speaker = -1;
    if (!directory.empty()) {
        const char* voice_file = mes_.dialect == dc4::MesDialect::DCWS ? "dcws-system-voice.dat"
            : mes_.dialect == dc4::MesDialect::DCSV ? "dcsv-system-voice.dat"
            : mes_.dialect == dc4::MesDialect::DCAS ? "dcas-system-voice.dat" : "dcpc-system-voice.dat";
        dcpc_system_voice_path_ = dc4::save_named_target(std::filesystem::u8path(directory), voice_file);
        std::ifstream preference(dcpc_system_voice_path_, std::ios::binary);
        const int value = preference.get();
        if (value >= 0 && value <= last_voice && preference.peek() == EOF && !preference.bad())
            speaker = value;
    }
    const bool is_dcas = mes_.dialect == dc4::MesDialect::DCAS;
    const bool is_ws_sv = mes_.dialect == dc4::MesDialect::DCWS || mes_.dialect == dc4::MesDialect::DCSV;
    const char* native_sys = is_ws_sv ? "system01.dat" : "system.dat";
    const size_t native_sys_size = is_dcas ? kDcasSystemDataSize
        : is_ws_sv ? kDc1FdSystemDataSize : kDcpcSystemDataSize;
    const size_t native_voice_offset = kDcpcSystemRoutesOffset + dcpc_system_voice_index();
    for (const auto& source : {directory, data_, dcpc_game_root(data_).u8string()}) {
        if (speaker >= 0) break;
        if (source.empty()) continue;
        const auto path = std::filesystem::u8path(dc4::resolve_original_asset(source, native_sys));
        std::ifstream native(path, std::ios::binary | std::ios::ate);
        if (native.tellg() != std::streamoff(native_sys_size)) continue;
        native.seekg(std::streamoff(native_voice_offset));
        const int value = native.get();
        if (value >= 0 && value <= last_voice) speaker = value;
    }
    dcpc_saved_system_voice_ = std::max(speaker, 0);
    vm_.write_variable(100, dcpc_system_voice_index(), dcpc_saved_system_voice_);
}

void SceneRunner::persist_dcpc_system_voice() {
    const int speaker = variable(100, dcpc_system_voice_index());
    if (dcpc_system_voice_path_.empty() || speaker == dcpc_saved_system_voice_ ||
            speaker < 0 || speaker > dcpc_last_system_voice()) return;
    try {
        atomic_write(dcpc_system_voice_path_, {uint8_t(speaker)});
        dcpc_saved_system_voice_ = speaker;
    } catch (const std::exception& error) {
        fprintf(stderr, "D.C.P.C. System Voice: %s\n", error.what());
    }
}

bool SceneRunner::load_dcpc_gallery_progress(const std::string& directory, std::string* error) {
    if (!dc4::is_dc1_dialect(mes_.dialect)) {
        if (error) *error = "not a D.C. 1-series profile";
        return false;
    }
    if (error) error->clear();
    if (directory.empty()) return true;

    const auto root = dcpc_game_root(data_);
    const bool is_fd = dc4::is_dc1_fandisk_dialect(mes_.dialect);
    const bool is_ws_sv = mes_.dialect == dc4::MesDialect::DCWS || mes_.dialect == dc4::MesDialect::DCSV;
    const char* native_sys = is_ws_sv ? "system01.dat" : "system.dat";
    const char* auto_slot = mes_.dialect == dc4::MesDialect::DCWS ? "dcws00.dat"
        : mes_.dialect == dc4::MesDialect::DCSV ? "dcsv00.dat"
        : mes_.dialect == dc4::MesDialect::DCAS ? "dcas00.dat" : "dcpc00.dat";
    const auto native_flags = [&](const std::string& dir, bool active_saves) {
        auto progress = read_dcpc_gallery_system(dc4::resolve_original_asset(dir, native_sys));
        if (is_fd || active_saves) dcpc_gallery_progress_.merge(progress);
        else dcpc_legacy_gallery_flags_.merge(progress);
    };
    dcpc_legacy_gallery_flags_ = {};
    native_flags(root.u8string(), false);
    native_flags(data_, false);
    native_flags(directory, true);

    std::error_code ec;
    const auto saves = std::filesystem::u8path(directory);
    for (std::filesystem::directory_iterator file(saves, ec), end; !ec && file != end; file.increment(ec)) {
        const auto slot = dc4::save_lower(file->path().filename().u8string());
        if (slot != auto_slot && slot != "autosave.dc4sav" && dc4::save_slot_number(slot, mes_.version) < 0)
            continue;
        if (!file->is_regular_file(ec)) continue;
        std::vector<uint8_t> record;
        if (!read_bytes(file->path().u8string(), &record)) continue;

        try {
            if (dcpc_native_record(record) || dc1_fandisk_native_record(record)) {
                const size_t var_base = dc1_fandisk_native_record(record) ? 0xFF0 : kDcpcNativeVariables;
                if (record[var_base + 9 * 100 + 7] != 0) continue;
                award_dcpc_cg(dcpc_read_name(record, 0x84));
                award_dcpc_replay(dcpc_read_name(record, 4));
                const auto sidecar = dc4::save_named_target(saves, file->path().filename().u8string() + ".arisa");
                std::vector<uint8_t> companion, snapshot;
                if (!read_bytes(sidecar.u8string(), &companion) || !unpack_pc_companion(record, companion, &snapshot))
                    continue;
                record = std::move(snapshot);
            }

            uint32_t version = 0;
            std::vector<uint8_t> payload;
            StateRestore::validate_envelope(record, version, payload);
            Reader in{payload};
            auto header = StateRestore::read_header(in, version);
            const auto replay = header.vm.variables.find({9, 7});
            if (replay != header.vm.variables.end() && replay->second != 0) continue;
            if (version < kDcpcSnapshotVersion) clear_dcpc_legacy_gallery_flags(header.vm);
            for (const auto& [key, value] : header.vm.variables) {
                const auto [bank, index] = key;
                if (value == 1 && (bank == 97 || bank == 98)) vm_.write_variable(bank, index, 1);
                if (bank != 100 || value <= 0 || value > 255) continue;
                if (dcpc_tracks_clear(index))
                    vm_.write_variable(bank, index, std::max(value, vm_.read_variable(bank, index)));
                if (std::find(kDcpcReplayRouteIndices.begin(), kDcpcReplayRouteIndices.end(), index) != kDcpcReplayRouteIndices.end())
                    vm_.write_variable(bank, index, 1);
            }
        } catch (const std::runtime_error&) {
            continue;
        }
    }
    merge_dcpc_gallery_progress();
    if (ec && ec != std::errc::no_such_file_or_directory) {
        if (error) *error = "cannot read D.C.P.C. saves: " + ec.message();
        return false;
    }
    return true;
}

dc4scene::DcpcSaveMetadata read_dcpc_save_metadata(const std::string& path) {
    std::vector<uint8_t> bytes;
    if (!read_bytes(path, &bytes)) return {};
    try {
        if (dcpc_native_record(bytes)) {
            DcpcSaveMetadata metadata;
            const int icon = bytes[kDcpcNativeIcon];
            if (icon < kDcpcSaveIconCount) metadata.character_icon = icon;
            metadata.story_date = dcpc_story_date(bytes[kDcpcStoryDate], bytes[kDcpcStoryDate + 1],
                                                  bytes[kDcpcStoryDate + 2]);
            metadata.timestamp = dcpc_save_timestamp(bytes);
            return metadata;
        }
        if (dc1_fandisk_native_record(bytes)) {
            DcpcSaveMetadata metadata;
            const auto script = dcpc_read_name(bytes, 4);
            const bool is_dcsv_story = bytes.size() == kDcasNativeSize ||
                bytes[kDc1FdNativeStoryDate] != 0 ||
                (script.size() >= 3 && (script[0] == 'm' || script[0] == 'M') &&
                 (script[1] == 's' || script[1] == 'S') && script[2] == '_');
            const int icon = is_dcsv_story ? bytes[kDc1FdNativeIcon] : bytes[kDc1FdNativeDcwsBadge];
            if (icon < kDcpcSaveIconCount) metadata.character_icon = icon;
            const int dcsv_month = bytes[kDc1FdNativeStoryDate];
            const int dcsv_day = bytes[kDc1FdNativeStoryDate + 1];
            const int dcsv_weekday = bytes[kDc1FdNativeStoryDate + 2];
            metadata.story_date = dcpc_story_date(dcsv_month, dcsv_day,
                                                  dcsv_weekday < 7 ? dcsv_weekday : dcpc_weekday(dcsv_month, dcsv_day));
            if (metadata.story_date.empty()) {
                const int dcws_month = bytes[kDc1FdNativeDcwsDate];
                const int dcws_day = bytes[kDc1FdNativeDcwsDate + 1];
                if (dcpc_valid_date(dcws_month, dcws_day))
                    metadata.story_date = dcws_story_date(dcws_month, dcws_day);
            }
            if (metadata.story_date.empty()) {
                const auto [month, day] = dcpc_script_date(script);
                if (month) {
                    metadata.story_date = is_dcsv_story
                        ? dcpc_story_date(month, day, dcpc_weekday(month, day))
                        : dcws_story_date(month, day);
                }
            }
            if (metadata.story_date.empty() && bytes.size() >= 0x28C4 + 60 && bytes[0x28C4] != 0) {
                const auto begin = bytes.begin() + 0x28C4;
                const auto end = std::find(begin, begin + 60, 0);
                metadata.story_date = sjis_to_utf16(std::string(begin, end));
            }
            metadata.timestamp = format_native_timestamp(bytes, kDc1FdNativeTimestamp);
            return metadata;
        }
        uint32_t version = 0;
        std::vector<uint8_t> payload;
        StateRestore::validate_envelope(bytes, version, payload);
        Reader in{payload};
        const auto header = StateRestore::read_header(in, version);
        const auto variable = [&](uint16_t index) {
            const auto it = header.vm.variables.find({9, index});
            return it == header.vm.variables.end() ? -1 : it->second;
        };
        DcpcSaveMetadata metadata;
        const int icon = variable(20);
        if (icon >= 0 && icon < kDcpcSaveIconCount) metadata.character_icon = icon;
        const auto [month, day] = dcpc_script_date(header.script);
        metadata.story_date = month ? dcpc_story_date(month, day, dcpc_weekday(month, day))
                                    : dcpc_story_date(variable(0), variable(1), variable(2));
        return metadata;
    } catch (const std::runtime_error&) {
        return {};
    }
}

bool SceneRunner::restore_state(const std::vector<uint8_t>& bytes, std::string* restore_error) {
    try {
        uint32_t version = 0;
        std::vector<uint8_t> payload;
        StateRestore::validate_envelope(bytes, version, payload);
        Reader in{payload};
        auto h = StateRestore::read_header(in, version);
        if (version >= kDcpcSpriteSnapshotVersion) version = 8;

        // Rehydrate and validate in an independent runner. A broken save never
        // destroys the currently running scene, its VM, or its resource state.
        SceneRunner candidate(data_);
        if (!candidate.load_script(data_ + "/MES/" + h.script)) throw std::runtime_error(candidate.last_error_);
        StateRestore::validate_camera_and_vm(h, candidate);
        StateRestore::read_layers(in, candidate);
        StateRestore::recover_legacy_dc2pc_transforms(version, h.vm.pc, candidate);
        StateRestore::read_sprites(in, version, candidate);
        StateRestore::recover_legacy_dc2dm_faces(data_, h.vm.pc, candidate);
        StateRestore::recover_legacy_dc4_faces(data_, version, h.vm.pc, candidate);

        const auto audio = read_audio(in);
        uint16_t camera_duration = 5;
        std::vector<CameraMotion> camera_motion;
        StateRestore::read_camera_motion(in, version, candidate.camera_bounds(), camera_duration, camera_motion);
        StateRestore::read_classic_expressions(in, version, candidate);

        bool restored_comu_visible = false;
        std::vector<ComuItem> restored_comu;
        StateRestore::read_comu_items(in, version, restored_comu_visible, restored_comu);

        const bool has_ending_reference = version >= 8 ? in.flag() : version == 6;
        const bool has_effects = version >= 8 ? in.flag() : version == 7;
        if (version >= 8)
            for (auto& sprite : candidate.sprites_) sprite.priority = int(in.count(100));
        const double ending_reference_elapsed = has_ending_reference ? in.number() : 0;
        if (has_ending_reference && (candidate.mes_.dialect != dc4::MesDialect::ClassicDM ||
            ending_reference_elapsed < 0 || ending_reference_elapsed > 500000))
            throw std::runtime_error("invalid saved ending timer");
        if (has_effects) StateRestore::read_effects(in, version, *this, candidate);

        StateRestore::read_dialogue_animations(in, version, candidate);
        StateRestore::read_dc2ty_state(in, version, candidate);
        StateRestore::read_dalsegno_placements(in, version, candidate);
        StateRestore::read_dalsegno_motions(in, version, candidate);
        StateRestore::read_dcpc_state(in, h, candidate);
        if (in.at != payload.size()) throw std::runtime_error("unexpected trailing save data");
        StateRestore::restore_story_buttons(candidate, h);

        std::string error;
        if (!scene_audio_.restore_snapshot(audio, false, &error)) throw std::runtime_error(error);
        StateRestore::merge_dalsegno_profile_vars(*this, candidate, h.vm);
        StateRestore::commit(*this, candidate, h, restored_comu_visible, restored_comu,
                             camera_duration, camera_motion, has_ending_reference, ending_reference_elapsed);
        if (restore_error) restore_error->clear();
        return true;
    } catch (const std::exception& error) {
        if (restore_error) *restore_error = error.what();
        return false;
    }
}

void SceneRunner::reset_restore_transients() {
    reset_dcpc_gallery();
    dc2pc_scene_buttons_.clear();
    dcpc_checkpoint_ = -1;
    dcpc_history_.clear();
    dcpc_auto_native_.clear();
    dcpc_auto_snapshot_.clear();
    dcpc_title_hold_ = false;
    dcpc_sheet_slot_ = -1;
    dcpc_pan_ = {};
    dcpc_background_offset_ = {};
    dcpc_petals_ = {};
    dc2pc_back_label_.clear();
    dc2pc_button_wait_ = dc2pc_advmenu_call_ = false;
    minigame_.reset();
    dialogue_actions_.clear(); dialogue_batches_ = {}; dialogue_action_ms_ = 0;
    collecting_dialogue_batch_ = false; dialogue_batch_index_ = 0;
    next_script_.clear(); last_error_.clear(); pointer_x_ = pointer_y_ = -1; pointer_down_ = false;
    pending_movie_.clear(); pending_movie_is_effect_ = false; input_skip_label_.clear();
    script_wait_pending_ = false; script_wait_ms_ = 0;
    script_wait_skippable_ = true;
    dc2pc_clock_ms_ = dc2pc_wait_reference_ms_ = 0; dc2pc_wait_reference_valid_ = false;
    credits_active_ = false; credits_elapsed_ms_ = credits_duration_ms_ = 0;
    credits_archive_.clear(); credits_entries_.clear(); credits_pages_.clear();
    dc2dm_ending_ = {};
    ending_ = {};
    dc2dm_ending_reference_valid_ = false; dc2dm_ending_reference_elapsed_ms_ = 0;
    effect_pck_.clear();
    sakura_ = {}; sakura_sheet_ = {}; rain_ = {}; sheets_.erase(28);
    fairy_lights_ = {}; fairy_light_sheet_ = {};
    ds_lens_ = {}; ds_lens_parameters_ = {};
    screen_effect_.clear(); screen_effect_atlas_ = {}; mask_ = {};
    ds_petals_ = {};
    transition_active_ = transition_pending_ = false; transition_snap_.clear();
    ds_screen_black_ = false;
    ds_break_ = {};
    dc2pc_transition_active_ = dc2pc_present_pending_ = dc2pc_black_ = false;
    dcpc_menu_exit_ = false;
    dc2ty_draw_pending_ = false;
    dc2pc_displayed_frame_.clear(); dc2pc_transition_target_.clear();
    dc2pc_transition_elapsed_ms_ = dc2pc_transition_duration_ms_ = 0;
    dc2ty_transition_ = {};
    dc2dm_transition_ = {};
    dc2dm_transition_mask_ = {};
    scene_chips_.clear(); pending_scene_blit_ = false;
    scene_chip_origin_x_ = scene_chip_origin_y_ = 0;
    scene_chip_source_x_ = scene_chip_source_y_ = 0;
    sidebar_visible_ = false;
    if (dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version)) {
        // Interview/other menu controls are ephemeral and never belong to a
        // story save. Reload the authored story toolbar even if sheet37 exists.
        load_ui_script(data_ + "/MES/start.mes");
        show_message_window((mes_.version == 0x5F69 || mes_.version == 0x9C69 || mes_.version == 0x3B69) ? "SYSTEM/MESSWIN.CRX" : "SYSTEM/MESWIN.CRX");
        taskbar_visible_ = true;
    } else if (mes_.dialect == dc4::MesDialect::ClassicDM || dc4::is_dalsegno_version(mes_.version) ||
               dc4::is_dc3_version(mes_.version)) {
        load_ui_script(data_ + "/MES/start.mes");
        taskbar_visible_ = true;
    }
    if (is_dc3pp_profile_) vm_.write_variable(99, 21, quick_save_available_ ? 1 : 0);
    reset_dalsegno_ui();
    ds_replay_active_ = false;
    reset_dialogue_history();
}
} // namespace dc4scene
