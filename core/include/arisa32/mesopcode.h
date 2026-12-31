#pragma once
#include "arisa32/mesfile.h"
#include <array>

namespace dc4 {

enum class CmdKind { Nop, Param2, ParamStr, Str, Text, Words4 };
enum class MesProfileId { Modern, ClassicDC2, ClassicDM, DC2PC, DC2TY, DC2FL, DC2SC, DalSegno, DalSegnoInFuture, DCPC, DCWS, DCSV, DCAS, DalSegnoAllAge, DC3PP, DC3WY, DC3DD };
enum class OperandTransform { None, ButtonSource, StaticState, ByteAudio };

// Values are shared engine service IDs. Operand kind still matters for legacy
// dialects, where the same byte can name a different service.
enum class Opcode : uint8_t {
    END = 0x00,
    SCOPE_MARKER = 0x02,
    BGM_VOLUME = 0x05,
    CLEAR_CHOICES = 0x09,
    WAIT_INPUT = 0x0A,
    RETURN = 0x0B,
    EXIT = 0x0C,
    WAIT_INPUT_ALT = 0x0D,
    TRANSITION = 0x0F,
    STOP_BGM = 0x13,
    WAIT = 0x15,
    END_CONTROL = 0x1A,
    CHECKPOINT = 0x1C,
    RESTORE_CHECKPOINT = 0x1D,
    SYSTEM_SERVICE = 0x1E,
    SCOPE = 0x20,
    CLEAR_LAYOUT = 0x24,
    EFFECT_SETUP = 0x28,
    LEGACY_LOAD_SHEET = 0x2A,
    LEGACY_LOAD_SLOT = 0x2B,
    TRANSFER_WITH_PARAM = 0x2E,

    LEGACY_BACKGROUND = 0x30,
    LEGACY_SHEET_1 = 0x31,
    LEGACY_SHEET_2 = 0x32,
    LEGACY_SHEET_3 = 0x33,
    LEGACY_LABEL_DM = 0x34,
    LEGACY_LABEL_OR_VOICE = 0x35,
    COMMIT_TRANSITION = 0x36,
    RESET_TRANSITION = 0x37,
    SCREEN_EFFECT = 0x38,
    LEGACY_JUMP = 0x3A,
    LEGACY_ENTRY = 0x3B,
    LOAD_SLOT = 0x3C,
    LOAD_SHEET = 0x3D,
    CHARACTER_LAYER = 0x3F,
    EFFECT_LAYER = 0x40,
    FACE_LAYER = 0x41,
    INPUT_SKIP_TARGET = 0x43,
    LEGACY_BUTTON_TARGET = 0x48,
    BACKGROUND = 0x49,
    LEGACY_SPEAKER = 0x4A,
    LABEL = 0x4B,
    VOICE = 0x4C,
    VOICE_ALT = 0x4D,
    VOICE_EXTRA = 0x4E,
    TRANSFER = 0x4F,
    TRANSFER_ALT = 0x50,
    ENTRY = 0x51,
    MOVIE = 0x52,
    LEGACY_CHIP_POSITION = 0x53,
    JUMP = 0x54,
    LEGACY_CHIP_POSITION_ALT = 0x55,
    LEGACY_CHIP = 0x57,
    CHOICE = 0x5C,
    STRING_COMPANION = 0x5F,
    LEGACY_ASSIGN = 0x62,
    LEGACY_COMPARE = 0x66,

    TEXT = 0x69,
    SPEAKER = 0x6A,
    DIALOGUE = 0x6B,
    TEXT_ALT = 0x6C,
    CHAT_TEXT = 0x6D,
    PLAY_BGM = 0x6F,
    PLAY_BGM_ONCE = 0x70,
    PLAY_SE = 0x71,
    CONTROL = 0x72,
    BUTTON_POSITION = 0x73,
    LIST_BACKGROUND_POSITION = 0x74,
    LIST_TITLE_POSITION = 0x75,
    CONTROL_CAPTION = 0x76,
    CHIP = 0x77,
    CHIP_POSITION = 0x7A,
    LIST_RECT = 0x7E,
    LIST_ID = 0x7F,
    LEGACY_LIST_ITEM = 0x80,
    LIST_TAG = 0x81,

    ASSIGN = 0x82,
    COPY = 0x83,
    SUM = 0x84,
    ADD = 0x85,
    COMPARE = 0x86,
    CAPTION = 0x87,
    CHIP_ORIGIN = 0x88,
    SPRITE_TRANSFORM = 0x8B,
    SPRITE_EFFECT = 0x8C,
    SPRITE_SLIDE = 0x8E,
    LENS_PARAMETERS = 0x93,
    PLAY_EFFECT = 0x95,
    CAMERA_DURATION = 0x99,
    CAMERA = 0x9D,
    PHONE_CHAT = 0xAB,
    AUDIO_PAN = 0xAF,
    SPRITE_BATCH = 0xB0,
    COMMIT_LAYERS = 0xB4,
    DCPC_IMAGE = 0xB5,
    UNKNOWN = 0xFF
};

constexpr uint8_t opcode_byte(Opcode opcode) { return static_cast<uint8_t>(opcode); }

struct OpcodeLayout {
    CmdKind kind = CmdKind::Nop;
    Opcode operation = Opcode::END;
    CmdKind engine_kind = CmdKind::Nop;
    OperandTransform transform = OperandTransform::None;
};

struct MesOpcodeProfile {
    MesProfileId id;
    const char* name;
    size_t header_size;
    std::array<OpcodeLayout, 256> opcodes;
};

const MesOpcodeProfile& mes_opcode_profile(MesDialect dialect, uint32_t version = 0);
constexpr uint32_t kDcpcMesVersion = 0x2163;
constexpr uint32_t kDcwsMesVersion = 0x656C;
constexpr uint32_t kDcwsXmasMesVersion = 0x005C;
constexpr uint32_t kDcsvMesVersion = 0x636C;
constexpr uint32_t kDcasMesVersion = 0x4E69;
inline bool is_dcws_version(uint32_t version) {
    return version == kDcwsMesVersion || (version & 0xFFu) == kDcwsXmasMesVersion;
}
inline bool is_dcsv_version(uint32_t version) {
    return version == kDcsvMesVersion;
}
inline bool is_dcas_version(uint32_t version) {
    return version == kDcasMesVersion;
}
inline bool is_dc1_fandisk_version(uint32_t version) {
    return is_dcws_version(version) || is_dcsv_version(version) || is_dcas_version(version);
}
inline bool is_dc1_version(uint32_t version) {
    return version == kDcpcMesVersion || is_dc1_fandisk_version(version);
}
inline bool is_dc1_fandisk_dialect(MesDialect dialect) {
    return dialect == MesDialect::DCWS || dialect == MesDialect::DCSV || dialect == MesDialect::DCAS;
}
inline bool is_dc1_dialect(MesDialect dialect) {
    return dialect == MesDialect::DCPC || is_dc1_fandisk_dialect(dialect);
}
constexpr uint32_t kDalSegnoMesVersion = 0x9F9A;
constexpr uint32_t kDalSegnoAllAgeMesVersion = 0xA29A;
constexpr uint32_t kDalSegnoInFutureMesVersion = 0xA1A1;
constexpr uint32_t kDc3PpMesVersion = 0x9872;
constexpr uint32_t kDc3WyMesVersion = 0xA09F;
constexpr uint32_t kDc3DdMesVersion = 0xA5A8;
inline bool mes_uses_classic_dc2(MesDialect dialect, uint32_t version) {
    const auto id = mes_opcode_profile(dialect, version).id;
    return id == MesProfileId::DC2PC || id == MesProfileId::DC2TY ||
           id == MesProfileId::DC2FL || id == MesProfileId::DC2SC;
}
inline bool is_dalsegno_if_version(uint32_t version) {
    return (version & 0xFFFF) == kDalSegnoInFutureMesVersion;
}
inline bool is_dalsegno_base_version(uint32_t version) {
    const auto marker = version & 0xFFFF;
    return marker == kDalSegnoMesVersion || marker == kDalSegnoAllAgeMesVersion;
}
inline bool is_dalsegno_version(uint32_t version) {
    return is_dalsegno_base_version(version) || is_dalsegno_if_version(version);
}
inline bool is_dc3pp_version(uint32_t version) {
    return (version & 0xFFFF) == kDc3PpMesVersion;
}
inline bool is_dc3wy_version(uint32_t version) {
    return (version & 0xFFFF) == kDc3WyMesVersion;
}
inline bool is_dc3dd_version(uint32_t version) {
    return (version & 0xFFFF) == kDc3DdMesVersion;
}
inline bool is_dc3_version(uint32_t version) {
    return is_dc3pp_version(version) || is_dc3wy_version(version) || is_dc3dd_version(version);
}
inline bool dalsegno_script_matches(uint32_t game_version, uint32_t script_version) {
    if (game_version) return game_version == script_version;
    return !is_dalsegno_version(script_version);
}
inline bool dc3_script_matches(uint32_t game_version, uint32_t script_version) {
    if (game_version) return game_version == script_version;
    return !is_dc3_version(script_version);
}
// Returns zero for an incomplete command; used by loading and decoding.
size_t mes_command_size(const uint8_t* code, size_t size, size_t pos, CmdKind kind);

} // namespace dc4
