#include "arisa32/mesopcode.h"
#include <cstring>

namespace dc4 {
namespace {
MesOpcodeProfile make_profile(MesProfileId id, const char* name, size_t header, uint8_t param_str,
                              uint8_t str, uint8_t text, uint8_t words) {
    MesOpcodeProfile profile{id, name, header, {}};
    const struct {
        unsigned first, end;
        CmdKind kind;
    } ranges[] = {{0, 1, CmdKind::Nop},
                  {1, param_str, CmdKind::Param2},
                  {param_str, str, CmdKind::ParamStr},
                  {str, text, CmdKind::Str},
                  {text, words, CmdKind::Text},
                  {words, 256, CmdKind::Words4}};
    for (const auto& range : ranges)
        for (unsigned op = range.first; op < range.end; ++op)
            profile.opcodes[op] = {range.kind, static_cast<Opcode>(op), range.kind};
    return profile;
}

const auto modern = [] {
    auto p = make_profile(MesProfileId::Modern, "modern", 3, 0x3B, 0x48, 0x69, 0x6E);
    // Modern 0x2E carries a string despite lying in the two-byte parameter range.
    p.opcodes[0x2E] = {CmdKind::ParamStr, Opcode::TRANSFER_WITH_PARAM, CmdKind::ParamStr};
    return p;
}();
const auto classic =
    make_profile(MesProfileId::ClassicDC2, "classic-dc2", 2, 0x29, 0x2F, 0x4A, 0x4E);
const auto dcpc = [] {
    auto p = make_profile(MesProfileId::DCPC, "dcpc", 2, 0x2D, 0x2D, 0x4A, 0x4E);
    for (auto& op : p.opcodes)
        op.operation = Opcode::UNKNOWN;
    const struct { uint8_t raw; Opcode operation; } aliases[] = {
        {0x00, Opcode::END},
        {0x02, Opcode::SCOPE_MARKER},
        {0x05, Opcode::PLAY_SE},
        {0x06, Opcode::PLAY_BGM_ONCE},
        {0x08, Opcode::CLEAR_CHOICES},
        {0x09, Opcode::WAIT_INPUT},
        {0x0D, Opcode::TRANSITION},
        {0x11, Opcode::STOP_BGM},
        {0x12, Opcode::WAIT},
        {0x17, Opcode::CLEAR_LAYOUT},
        {0x1B, Opcode::CHECKPOINT},
        {0x1F, Opcode::SCOPE},
        {0x25, Opcode::DCPC_IMAGE},
        {0x26, Opcode::DCPC_IMAGE},
        {0x2E, Opcode::BACKGROUND},
        {0x2F, Opcode::LEGACY_SHEET_1},
        {0x30, Opcode::LEGACY_SHEET_2},
        {0x32, Opcode::LABEL},
        {0x33, Opcode::CHARACTER_LAYER},
        {0x34, Opcode::EFFECT_LAYER},
        {0x35, Opcode::VOICE},
        {0x36, Opcode::TRANSFER},
        {0x38, Opcode::ENTRY},
        {0x39, Opcode::MOVIE},
        {0x3B, Opcode::JUMP},
        {0x3D, Opcode::INPUT_SKIP_TARGET},
        {0x45, Opcode::CHOICE},
        {0x4B, Opcode::SPEAKER},
        {0x4C, Opcode::DIALOGUE},
        {0x4F, Opcode::CONTROL},
        {0x50, Opcode::BUTTON_POSITION},
        {0x52, Opcode::CHIP},
        {0x53, Opcode::CHIP_POSITION},
        {0x58, Opcode::ASSIGN},
        {0x59, Opcode::COPY},
        {0x5A, Opcode::SUM},
        {0x5B, Opcode::COMPARE},
    };
    for (const auto& alias : aliases)
        p.opcodes[alias.raw].operation = alias.operation;
    for (const uint8_t op : {0x05, 0x06}) {
        p.opcodes[op].engine_kind = CmdKind::Words4;
        p.opcodes[op].transform = OperandTransform::ByteAudio;
    }
    p.opcodes[0x33].engine_kind = CmdKind::ParamStr;
    p.opcodes[0x34].engine_kind = CmdKind::ParamStr;
    p.opcodes[0x50].transform = OperandTransform::ButtonSource;
    return p;
}();
const auto dcws = [] {
    auto p = make_profile(MesProfileId::DCWS, "dcws", 2, 0x2C, 0x32, 0x4D, 0x51);
    for (auto& op : p.opcodes)
        op.operation = Opcode::UNKNOWN;
    p.opcodes[0x00].kind = CmdKind::Param2;
    p.opcodes[0x00].engine_kind = CmdKind::Param2;
    const struct { uint8_t raw; Opcode operation; } aliases[] = {
        {0x00, Opcode::END},
        {0x02, Opcode::SCOPE_MARKER},
        {0x05, Opcode::PLAY_BGM_ONCE},
        {0x08, Opcode::CLEAR_CHOICES},
        {0x09, Opcode::WAIT_INPUT},
        {0x0A, Opcode::WAIT_INPUT},
        {0x0B, Opcode::WAIT_INPUT},
        {0x0D, Opcode::TRANSITION},
        {0x0E, Opcode::EXIT},
        {0x11, Opcode::STOP_BGM},
        {0x12, Opcode::WAIT},
        {0x17, Opcode::END_CONTROL},
        {0x1A, Opcode::CHECKPOINT},
        {0x1C, Opcode::SYSTEM_SERVICE},
        {0x1E, Opcode::SCOPE},
        {0x21, Opcode::CLEAR_LAYOUT},
        {0x26, Opcode::EFFECT_SETUP},
        {0x2D, Opcode::LOAD_SHEET},
        {0x2E, Opcode::CHARACTER_LAYER},
        {0x2F, Opcode::FACE_LAYER},
        {0x31, Opcode::TRANSFER},
        {0x33, Opcode::BACKGROUND},
        {0x34, Opcode::LEGACY_SHEET_1},
        {0x35, Opcode::LEGACY_SHEET_2},
        {0x36, Opcode::LEGACY_SHEET_3},
        {0x38, Opcode::LABEL},
        {0x39, Opcode::VOICE},
        {0x3A, Opcode::ENTRY},
        {0x3B, Opcode::MOVIE},
        {0x3D, Opcode::JUMP},
        {0x3F, Opcode::INPUT_SKIP_TARGET},
        {0x47, Opcode::CHOICE},
        {0x49, Opcode::VOICE},
        {0x4E, Opcode::SPEAKER},
        {0x4F, Opcode::DIALOGUE},
        {0x50, Opcode::TEXT},
        {0x52, Opcode::CONTROL},
        {0x53, Opcode::BUTTON_POSITION},
        {0x54, Opcode::CONTROL_CAPTION},
        {0x55, Opcode::CHIP},
        {0x56, Opcode::CHIP_POSITION},
        {0x58, Opcode::LIST_RECT},
        {0x59, Opcode::CONTROL},
        {0x5E, Opcode::PLAY_SE},
        {0x5F, Opcode::ASSIGN},
        {0x60, Opcode::COPY},
        {0x61, Opcode::ADD},
        {0x62, Opcode::COMPARE},
        {0x63, Opcode::CAPTION},
        {0x67, Opcode::SPRITE_TRANSFORM},
    };
    for (const auto& alias : aliases)
        p.opcodes[alias.raw].operation = alias.operation;
    p.opcodes[0x05].engine_kind = CmdKind::Words4;
    p.opcodes[0x05].transform = OperandTransform::ByteAudio;
    p.opcodes[0x31].engine_kind = CmdKind::Str;
    p.opcodes[0x53].transform = OperandTransform::ButtonSource;
    p.opcodes[0x54].transform = OperandTransform::StaticState;
    p.opcodes[0x55].transform = OperandTransform::StaticState;
    return p;
}();
const auto dcws_xmas = [] {
    auto p = make_profile(MesProfileId::DCWS, "dcws0", 2, 0x2C, 0x2C, 0x46, 0x4A);
    for (auto& op : p.opcodes)
        op.operation = Opcode::UNKNOWN;
    p.opcodes[0x00].kind = CmdKind::Param2;
    p.opcodes[0x00].engine_kind = CmdKind::Param2;
    const struct { uint8_t raw; Opcode operation; } aliases[] = {
        {0x00, Opcode::END},
        {0x02, Opcode::SCOPE_MARKER},
        {0x05, Opcode::PLAY_BGM_ONCE},
        {0x08, Opcode::CLEAR_CHOICES},
        {0x09, Opcode::WAIT_INPUT},
        {0x0A, Opcode::WAIT_INPUT},
        {0x0D, Opcode::TRANSITION},
        {0x0E, Opcode::EXIT},
        {0x11, Opcode::STOP_BGM},
        {0x12, Opcode::WAIT},
        {0x17, Opcode::END_CONTROL},
        {0x1A, Opcode::CHECKPOINT},
        {0x1C, Opcode::SYSTEM_SERVICE},
        {0x1E, Opcode::SCOPE},
        {0x21, Opcode::CLEAR_LAYOUT},
        {0x47, Opcode::SPEAKER},
        {0x48, Opcode::DIALOGUE},
        {0x49, Opcode::TEXT},
    };
    for (const auto& alias : aliases)
        p.opcodes[alias.raw].operation = alias.operation;
    p.opcodes[0x05].engine_kind = CmdKind::Words4;
    p.opcodes[0x05].transform = OperandTransform::ByteAudio;
    return p;
}();
const auto dcsv = [] {
    auto p = dcws;
    p.id = MesProfileId::DCSV;
    p.name = "dcsv";
    return p;
}();
const auto dcas = [] {
    auto p = make_profile(MesProfileId::DCAS, "dcas", 2, 0x29, 0x2F, 0x4A, 0x4E);
    for (auto& op : p.opcodes)
        op.operation = Opcode::UNKNOWN;
    p.opcodes[0x00].kind = CmdKind::Param2;
    p.opcodes[0x00].engine_kind = CmdKind::Param2;
    const struct { uint8_t raw; Opcode operation; } aliases[] = {
        {0x00, Opcode::END},
        {0x02, Opcode::SCOPE_MARKER},
        {0x05, Opcode::PLAY_BGM_ONCE},
        {0x08, Opcode::CLEAR_CHOICES},
        {0x09, Opcode::WAIT_INPUT},
        {0x0A, Opcode::WAIT_INPUT},
        {0x0B, Opcode::WAIT_INPUT},
        {0x0D, Opcode::TRANSITION},
        {0x0E, Opcode::EXIT},
        {0x11, Opcode::STOP_BGM},
        {0x12, Opcode::WAIT},
        {0x17, Opcode::END_CONTROL},
        {0x1A, Opcode::CHECKPOINT},
        {0x1C, Opcode::SYSTEM_SERVICE},
        {0x1E, Opcode::SCOPE},
        {0x21, Opcode::CLEAR_LAYOUT},
        {0x26, Opcode::EFFECT_SETUP},
        {0x2A, Opcode::LOAD_SHEET},
        {0x2B, Opcode::CHARACTER_LAYER},
        {0x2C, Opcode::FACE_LAYER},
        {0x2E, Opcode::TRANSFER},
        {0x30, Opcode::BACKGROUND},
        {0x31, Opcode::LEGACY_SHEET_1},
        {0x32, Opcode::LEGACY_SHEET_2},
        {0x33, Opcode::LEGACY_SHEET_3},
        {0x35, Opcode::LABEL},
        {0x36, Opcode::VOICE},
        {0x37, Opcode::ENTRY},
        {0x38, Opcode::MOVIE},
        {0x3A, Opcode::JUMP},
        {0x3C, Opcode::INPUT_SKIP_TARGET},
        {0x44, Opcode::CHOICE},
        {0x46, Opcode::VOICE},
        {0x4B, Opcode::SPEAKER},
        {0x4C, Opcode::DIALOGUE},
        {0x4D, Opcode::TEXT},
        {0x4F, Opcode::CONTROL},
        {0x50, Opcode::BUTTON_POSITION},
        {0x51, Opcode::CONTROL_CAPTION},
        {0x52, Opcode::CHIP},
        {0x53, Opcode::CHIP_POSITION},
        {0x55, Opcode::LIST_RECT},
        {0x56, Opcode::CONTROL},
        {0x5B, Opcode::PLAY_SE},
        {0x5C, Opcode::ASSIGN},
        {0x5D, Opcode::COPY},
        {0x5E, Opcode::ADD},
        {0x5F, Opcode::COMPARE},
        {0x60, Opcode::CAPTION},
        {0x64, Opcode::SPRITE_TRANSFORM},
    };
    for (const auto& alias : aliases)
        p.opcodes[alias.raw].operation = alias.operation;
    p.opcodes[0x05].engine_kind = CmdKind::Words4;
    p.opcodes[0x05].transform = OperandTransform::ByteAudio;
    p.opcodes[0x2E].engine_kind = CmdKind::Str;
    p.opcodes[0x50].transform = OperandTransform::ButtonSource;
    p.opcodes[0x51].transform = OperandTransform::StaticState;
    p.opcodes[0x52].transform = OperandTransform::StaticState;
    return p;
}();
const auto marriage = [] {
    auto p = make_profile(MesProfileId::ClassicDM, "classic-dm", 3, 0x2A, 0x32, 0x4D, 0x51);
    for (auto& op : p.opcodes)
        op.operation = Opcode::UNKNOWN;
    // DC2DM main/start/scenario scripts use different service bytes from DC4.
    const struct {
        uint8_t raw;
        Opcode operation;
    } aliases[] = {{0x00, Opcode::END},
                   {0x02, Opcode::SCOPE_MARKER},
                   {0x07, Opcode::CLEAR_CHOICES},
                   {0x08, Opcode::WAIT_INPUT},
                   {0x09, Opcode::WAIT_INPUT},
                   {0x0A, Opcode::WAIT_INPUT_ALT},
                   {0x0D, Opcode::TRANSITION},
                   {0x12, Opcode::WAIT},
                   {0x17, Opcode::END_CONTROL},
                   {0x19, Opcode::CHECKPOINT},
                   {0x1B, Opcode::SYSTEM_SERVICE},
                   {0x1D, Opcode::SCOPE},
                   {0x21, Opcode::CLEAR_LAYOUT},
                   {0x26, Opcode::EFFECT_SETUP},
                   {0x2B, Opcode::LOAD_SLOT},
                   {0x2C, Opcode::LOAD_SHEET},
                   {0x2E, Opcode::CHARACTER_LAYER},
                   {0x2F, Opcode::FACE_LAYER},
                   {0x33, Opcode::BACKGROUND},
                   {0x34, Opcode::LABEL},
                   {0x35, Opcode::VOICE},
                   {0x36, Opcode::VOICE},
                   {0x37, Opcode::VOICE},
                   {0x38, Opcode::TRANSFER},
                   {0x39, Opcode::TRANSFER_ALT},
                   {0x3A, Opcode::ENTRY},
                   {0x3B, Opcode::MOVIE},
                   {0x3D, Opcode::JUMP},
                   {0x43, Opcode::CHOICE},
                   {0x4E, Opcode::SPEAKER},
                   {0x4F, Opcode::DIALOGUE},
                   {0x52, Opcode::PLAY_BGM_ONCE},
                   {0x53, Opcode::PLAY_SE},
                   {0x54, Opcode::CONTROL},
                   {0x55, Opcode::BUTTON_POSITION},
                   {0x56, Opcode::CONTROL_CAPTION},
                   {0x57, Opcode::CHIP},
                   {0x5A, Opcode::CHIP_POSITION},
                   {0x62, Opcode::ASSIGN},
                   {0x63, Opcode::COPY},
                   {0x64, Opcode::SUM},
                   {0x66, Opcode::COMPARE},
                   {0x67, Opcode::CAPTION},
                   {0x68, Opcode::CHIP_ORIGIN},
                   {0x6B, Opcode::SPRITE_TRANSFORM}};
    for (const auto& alias : aliases)
        p.opcodes[alias.raw].operation = alias.operation;
    return p;
}();
const auto dc2pc = [] {
    auto p = classic;
    p.id = MesProfileId::DC2PC;
    p.name = "dc2pc";
    // Only recovered DC2PC services may enter the shared engine vocabulary.
    for (auto& op : p.opcodes)
        op.operation = Opcode::UNKNOWN;
    const struct {
        uint8_t raw;
        Opcode operation;
    } aliases[] = {{0x00, Opcode::END},
                   {0x05, Opcode::PLAY_BGM_ONCE},
                   {0x02, Opcode::SCOPE_MARKER},
                   {0x08, Opcode::CLEAR_CHOICES},
                   {0x09, Opcode::WAIT_INPUT},
                   {0x0A, Opcode::WAIT_INPUT},
                   {0x0B, Opcode::WAIT_INPUT},
                   {0x0D, Opcode::TRANSITION},
                   {0x12, Opcode::WAIT},
                   {0x1E, Opcode::SCOPE},
                   {0x21, Opcode::CLEAR_LAYOUT},
                   {0x26, Opcode::EFFECT_SETUP},
                   {0x17, Opcode::END_CONTROL},
                   {0x1C, Opcode::SYSTEM_SERVICE},
                   {0x2E, Opcode::TRANSFER},
                   {0x2A, Opcode::LOAD_SHEET},
                   {0x2B, Opcode::CHARACTER_LAYER},
                   {0x2C, Opcode::FACE_LAYER},
                   {0x30, Opcode::BACKGROUND},
                   {0x31, Opcode::LEGACY_SHEET_1},
                   {0x32, Opcode::LEGACY_SHEET_2},
                   {0x33, Opcode::LEGACY_SHEET_3},
                   {0x35, Opcode::LABEL},
                   {0x36, Opcode::VOICE},
                   {0x38, Opcode::MOVIE},
                   {0x3D, Opcode::VOICE},
                   {0x3A, Opcode::JUMP},
                   {0x3B, Opcode::ENTRY},
                   {0x3C, Opcode::INPUT_SKIP_TARGET},
                   {0x37, Opcode::ENTRY},
                   {0x42, Opcode::LIST_TAG},
                   {0x44, Opcode::CHOICE},
                   {0x4A, Opcode::SPEAKER},
                   {0x4B, Opcode::SPEAKER},
                   {0x4C, Opcode::DIALOGUE},
                   {0x4F, Opcode::CONTROL},
                   {0x50, Opcode::BUTTON_POSITION},
                   {0x53, Opcode::CHIP_POSITION},
                   {0x52, Opcode::CHIP},
                   {0x55, Opcode::LIST_RECT},
                   {0x56, Opcode::CONTROL},
                   {0x57, Opcode::LEGACY_LIST_ITEM},
                   {0x58, Opcode::CONTROL_CAPTION},
                   {0x60, Opcode::CAPTION},
                   {0x64, Opcode::SPRITE_TRANSFORM},
                   {0x65, Opcode::SPRITE_TRANSFORM},
                   {0x5C, Opcode::ASSIGN},
                   {0x5D, Opcode::COPY},
                   {0x5E, Opcode::ADD},
                   {0x5F, Opcode::COMPARE}};
    for (const auto& alias : aliases)
        p.opcodes[alias.raw].operation = alias.operation;
    p.opcodes[0x2E].engine_kind = CmdKind::Str;
    p.opcodes[0x05].engine_kind = CmdKind::Words4;
    p.opcodes[0x05].transform = OperandTransform::ByteAudio;
    p.opcodes[0x50].transform = OperandTransform::ButtonSource;
    p.opcodes[0x52].transform = OperandTransform::StaticState;
    return p;
}();
const auto dc2ty = [] {
    auto p = dc2pc;
    p.id = MesProfileId::DC2TY;
    p.name = "dc2ty";
    return p;
}();
const auto dc2fl = [] {
    auto p = dc2pc;
    p.id = MesProfileId::DC2FL;
    p.name = "dc2fl";
    p.opcodes[0x11].operation = Opcode::STOP_BGM;
    p.opcodes[0x5B].operation = Opcode::PLAY_SE;
    return p;
}();
const auto dc2sc = [] {
    auto p = dc2pc;
    p.id = MesProfileId::DC2SC;
    p.name = "dc2sc";
    p.opcodes[0x11].operation = Opcode::STOP_BGM;
    p.opcodes[0x51].operation = Opcode::CONTROL_CAPTION;
    p.opcodes[0x51].transform = OperandTransform::StaticState;
    p.opcodes[0x5B].operation = Opcode::PLAY_SE;
    return p;
}();
const auto dalsegno = [] {
    auto p = make_profile(MesProfileId::DalSegno, "dal-segno", 3, 0x39, 0x41, 0x5F, 0x63);
    for (auto& op : p.opcodes)
        op.operation = Opcode::UNKNOWN;
    const struct {
        uint8_t raw;
        Opcode operation;
    } aliases[] = {
        {0x00, Opcode::END},
        {0x02, Opcode::SCOPE_MARKER},
        {0x05, Opcode::BGM_VOLUME},
        {0x08, Opcode::CLEAR_CHOICES},
        {0x09, Opcode::WAIT_INPUT},
        {0x0A, Opcode::WAIT_INPUT},
        {0x0B, Opcode::WAIT_INPUT},
        {0x0E, Opcode::TRANSITION},
        {0x12, Opcode::STOP_BGM},
        {0x13, Opcode::WAIT},
        {0x18, Opcode::END_CONTROL},
        {0x1A, Opcode::CHECKPOINT},
        {0x1C, Opcode::SYSTEM_SERVICE},
        {0x1E, Opcode::SCOPE},
        {0x22, Opcode::CLEAR_LAYOUT},
        {0x27, Opcode::EFFECT_SETUP},
        {0x37, Opcode::SCREEN_EFFECT},

        {0x3A, Opcode::LOAD_SLOT},
        {0x3B, Opcode::LOAD_SHEET},
        {0x3D, Opcode::CHARACTER_LAYER},
        {0x3E, Opcode::FACE_LAYER},

        {0x42, Opcode::BACKGROUND},
        {0x43, Opcode::LABEL},
        {0x44, Opcode::VOICE},
        {0x45, Opcode::VOICE_ALT},
        {0x46, Opcode::VOICE_EXTRA},
        {0x47, Opcode::TRANSFER},
        {0x48, Opcode::TRANSFER_ALT},
        {0x49, Opcode::ENTRY},
        {0x4A, Opcode::MOVIE},
        {0x4C, Opcode::JUMP},
        {0x51, Opcode::ENTRY},
        {0x53, Opcode::CHOICE},
        {0x54, Opcode::CAPTION},
        {0x56, Opcode::SPEAKER},

        {0x5F, Opcode::TEXT},
        {0x60, Opcode::SPEAKER},
        {0x61, Opcode::DIALOGUE},
        {0x62, Opcode::TEXT},

        {0x64, Opcode::PLAY_BGM},
        {0x65, Opcode::PLAY_SE},
        {0x66, Opcode::CONTROL},
        {0x67, Opcode::BUTTON_POSITION},
        {0x69, Opcode::CONTROL_CAPTION},
        {0x6A, Opcode::CHIP},
        {0x6D, Opcode::CHIP_POSITION},
        {0x75, Opcode::ASSIGN},
        {0x76, Opcode::COPY},
        {0x77, Opcode::SUM},
        {0x78, Opcode::ADD},
        {0x79, Opcode::COMPARE},
        {0x7A, Opcode::CONTROL_CAPTION},
        {0x7B, Opcode::CHIP_ORIGIN},
        {0x7C, Opcode::SPRITE_TRANSFORM},
        {0x7E, Opcode::SPRITE_EFFECT},
        {0x80, Opcode::SPRITE_SLIDE},
        {0x8A, Opcode::CAMERA_DURATION},
        {0x8E, Opcode::SPRITE_SLIDE},
        {0x90, Opcode::SPRITE_TRANSFORM},
        {0x91, Opcode::SPRITE_TRANSFORM},
        {0x93, Opcode::LENS_PARAMETERS},
        {0x95, Opcode::PLAY_EFFECT},
        {0x96, Opcode::CAMERA_DURATION},
    };
    for (const auto& alias : aliases)
        p.opcodes[alias.raw].operation = alias.operation;
    return p;
}();
const auto dalsegno_all_age = [] {
    auto profile = dalsegno;
    profile.id = MesProfileId::DalSegnoAllAge;
    profile.name = "dal-segno-all-age";
    return profile;
}();

const auto dalsegno_if = [] {
    auto p = make_profile(MesProfileId::DalSegnoInFuture, "dal-segno-if", 3, 0x3A, 0x43, 0x61, 0x66);
    for (auto& op : p.opcodes)
        op.operation = Opcode::UNKNOWN;
    const struct {
        uint8_t raw;
        Opcode operation;
    } aliases[] = {
        {0x00, Opcode::END},
        {0x02, Opcode::SCOPE_MARKER},
        {0x05, Opcode::BGM_VOLUME},
        {0x09, Opcode::CLEAR_CHOICES},
        {0x0A, Opcode::WAIT_INPUT},
        {0x0B, Opcode::WAIT_INPUT},
        {0x0C, Opcode::WAIT_INPUT},
        {0x0F, Opcode::TRANSITION},
        {0x13, Opcode::STOP_BGM},
        {0x14, Opcode::WAIT},
        {0x19, Opcode::END_CONTROL},
        {0x1B, Opcode::CHECKPOINT},
        {0x1D, Opcode::SYSTEM_SERVICE},
        {0x1F, Opcode::SCOPE},
        {0x23, Opcode::CLEAR_LAYOUT},
        {0x28, Opcode::EFFECT_SETUP},
        {0x38, Opcode::SCREEN_EFFECT},

        {0x3B, Opcode::LOAD_SLOT},
        {0x3C, Opcode::LOAD_SHEET},
        {0x3E, Opcode::CHARACTER_LAYER},
        {0x3F, Opcode::EFFECT_LAYER},
        {0x40, Opcode::FACE_LAYER},

        {0x44, Opcode::BACKGROUND},
        {0x45, Opcode::LABEL},
        {0x46, Opcode::VOICE},
        {0x47, Opcode::VOICE_ALT},
        {0x48, Opcode::VOICE_EXTRA},
        {0x49, Opcode::TRANSFER},
        {0x4A, Opcode::TRANSFER_ALT},
        {0x4B, Opcode::ENTRY},
        {0x4C, Opcode::MOVIE},
        {0x4E, Opcode::JUMP},
        {0x53, Opcode::ENTRY},
        {0x55, Opcode::CHOICE},
        {0x56, Opcode::CAPTION},
        {0x58, Opcode::SPEAKER},

        {0x61, Opcode::TEXT},
        {0x62, Opcode::SPEAKER},
        {0x63, Opcode::DIALOGUE},
        {0x64, Opcode::TEXT},

        {0x67, Opcode::PLAY_BGM},
        {0x68, Opcode::PLAY_SE},
        {0x69, Opcode::CONTROL},
        {0x6A, Opcode::BUTTON_POSITION},
        {0x6C, Opcode::CONTROL_CAPTION},
        {0x6D, Opcode::CHIP},
        {0x70, Opcode::CHIP_POSITION},
        {0x78, Opcode::ASSIGN},
        {0x79, Opcode::COPY},
        {0x7A, Opcode::SUM},
        {0x7B, Opcode::ADD},
        {0x7C, Opcode::COMPARE},
        {0x7D, Opcode::CONTROL_CAPTION},
        {0x7E, Opcode::CHIP_ORIGIN},
        {0x7F, Opcode::SPRITE_TRANSFORM},
        {0x81, Opcode::SPRITE_EFFECT},
        {0x82, Opcode::SPRITE_EFFECT},
        {0x84, Opcode::SPRITE_SLIDE},
        {0x8B, Opcode::PLAY_EFFECT},
        {0x8F, Opcode::CAMERA_DURATION},
        {0x93, Opcode::CAMERA},
        {0x95, Opcode::SPRITE_TRANSFORM},
        {0x96, Opcode::SPRITE_TRANSFORM},
        {0x98, Opcode::LENS_PARAMETERS},
    };
    for (const auto& alias : aliases)
        p.opcodes[alias.raw].operation = alias.operation;
    return p;
}();

const auto dc3wy = [] {
    auto p = make_profile(MesProfileId::DC3WY, "dc3wy", 3, 0x39, 0x42, 0x60, 0x64);
    for (auto& op : p.opcodes)
        op.operation = Opcode::UNKNOWN;
    const struct {
        uint8_t raw;
        Opcode operation;
    } aliases[] = {
        {0x00, Opcode::END},
        {0x02, Opcode::SCOPE_MARKER},
        {0x05, Opcode::BGM_VOLUME},
        {0x08, Opcode::CLEAR_CHOICES},
        {0x09, Opcode::WAIT_INPUT},
        {0x0A, Opcode::WAIT_INPUT},
        {0x0B, Opcode::WAIT_INPUT},
        {0x0E, Opcode::TRANSITION},
        {0x12, Opcode::STOP_BGM},
        {0x13, Opcode::WAIT},
        {0x18, Opcode::END_CONTROL},
        {0x1A, Opcode::CHECKPOINT},
        {0x1C, Opcode::SYSTEM_SERVICE},
        {0x1E, Opcode::SCOPE},
        {0x22, Opcode::CLEAR_LAYOUT},
        {0x27, Opcode::EFFECT_SETUP},
        {0x36, Opcode::RESET_TRANSITION},

        {0x3A, Opcode::LOAD_SLOT},
        {0x3B, Opcode::LOAD_SHEET},
        {0x3D, Opcode::CHARACTER_LAYER},
        {0x3F, Opcode::FACE_LAYER},

        {0x43, Opcode::BACKGROUND},
        {0x44, Opcode::LABEL},
        {0x45, Opcode::VOICE},
        {0x46, Opcode::VOICE_ALT},
        {0x47, Opcode::VOICE_EXTRA},
        {0x48, Opcode::TRANSFER},
        {0x49, Opcode::TRANSFER_ALT},
        {0x4A, Opcode::ENTRY},
        {0x4B, Opcode::MOVIE},
        {0x4D, Opcode::JUMP},
        {0x51, Opcode::ENTRY},
        {0x54, Opcode::CHOICE},
        {0x55, Opcode::CAPTION},

        {0x61, Opcode::SPEAKER},
        {0x62, Opcode::DIALOGUE},
        {0x63, Opcode::TEXT},

        {0x67, Opcode::PLAY_BGM},
        {0x68, Opcode::PLAY_SE},
        {0x69, Opcode::CONTROL},
        {0x6A, Opcode::BUTTON_POSITION},
        {0x6C, Opcode::CONTROL_CAPTION},
        {0x6D, Opcode::CHIP},
        {0x70, Opcode::CHIP_POSITION},
        {0x74, Opcode::LIST_RECT},
        {0x75, Opcode::LIST_ID},
        {0x76, Opcode::LIST_TAG},
        {0x78, Opcode::ASSIGN},
        {0x79, Opcode::COPY},
        {0x7A, Opcode::SUM},
        {0x7B, Opcode::ADD},
        {0x7C, Opcode::COMPARE},
        {0x7D, Opcode::CONTROL_CAPTION},
        {0x7E, Opcode::CHIP_ORIGIN},
        {0x81, Opcode::SPRITE_TRANSFORM},
        {0x83, Opcode::SPRITE_EFFECT},
        {0x84, Opcode::SPRITE_SLIDE},
        {0x93, Opcode::CAMERA},
        {0x94, Opcode::CAMERA_DURATION},
    };
    for (const auto& alias : aliases)
        p.opcodes[alias.raw].operation = alias.operation;
    return p;
}();

const auto dc3dd = [] {
    auto p = make_profile(MesProfileId::DC3DD, "dc3dd", 3, 0x39, 0x44, 0x63, 0x68);
    for (auto& op : p.opcodes)
        op.operation = Opcode::UNKNOWN;
    const struct {
        uint8_t raw;
        Opcode operation;
    } aliases[] = {
        {0x00, Opcode::END},
        {0x02, Opcode::SCOPE_MARKER},
        {0x05, Opcode::BGM_VOLUME},
        {0x09, Opcode::CLEAR_CHOICES},
        {0x0A, Opcode::WAIT_INPUT},
        {0x0B, Opcode::WAIT_INPUT},
        {0x0C, Opcode::WAIT_INPUT},
        {0x0F, Opcode::TRANSITION},
        {0x13, Opcode::STOP_BGM},
        {0x14, Opcode::WAIT},
        {0x19, Opcode::END_CONTROL},
        {0x1B, Opcode::CHECKPOINT},
        {0x1D, Opcode::SYSTEM_SERVICE},
        {0x1F, Opcode::SCOPE},
        {0x23, Opcode::CLEAR_LAYOUT},
        {0x27, Opcode::EFFECT_SETUP},
        {0x36, Opcode::RESET_TRANSITION},

        {0x3A, Opcode::LOAD_SLOT},
        {0x3B, Opcode::LOAD_SHEET},
        {0x3D, Opcode::CHARACTER_LAYER},
        {0x3F, Opcode::FACE_LAYER},

        {0x45, Opcode::BACKGROUND},
        {0x47, Opcode::LABEL},
        {0x48, Opcode::VOICE},
        {0x49, Opcode::VOICE_ALT},
        {0x4A, Opcode::VOICE_EXTRA},
        {0x4B, Opcode::TRANSFER},
        {0x4C, Opcode::TRANSFER_ALT},
        {0x4D, Opcode::ENTRY},
        {0x4E, Opcode::MOVIE},
        {0x50, Opcode::JUMP},
        {0x54, Opcode::ENTRY},
        {0x57, Opcode::CHOICE},
        {0x58, Opcode::CAPTION},

        {0x64, Opcode::SPEAKER},
        {0x65, Opcode::DIALOGUE},
        {0x66, Opcode::TEXT},

        {0x6A, Opcode::PLAY_BGM},
        {0x6B, Opcode::PLAY_SE},
        {0x6C, Opcode::CONTROL},
        {0x6D, Opcode::BUTTON_POSITION},
        {0x70, Opcode::CONTROL_CAPTION},
        {0x71, Opcode::CHIP},
        {0x74, Opcode::CHIP_POSITION},
        {0x78, Opcode::LIST_RECT},
        {0x79, Opcode::LIST_ID},
        {0x7A, Opcode::LIST_TAG},
        {0x7C, Opcode::ASSIGN},
        {0x7D, Opcode::COPY},
        {0x7E, Opcode::SUM},
        {0x7F, Opcode::ADD},
        {0x80, Opcode::COMPARE},
        {0x81, Opcode::CONTROL_CAPTION},
        {0x82, Opcode::CHIP_ORIGIN},
        {0x85, Opcode::SPRITE_TRANSFORM},
        {0x87, Opcode::SPRITE_EFFECT},
        {0x88, Opcode::SPRITE_SLIDE},
        {0x97, Opcode::CAMERA},
        {0x98, Opcode::CAMERA_DURATION},
    };
    for (const auto& alias : aliases)
        p.opcodes[alias.raw].operation = alias.operation;
    return p;
}();
const auto dc3pp = [] {
    auto p = make_profile(MesProfileId::DC3PP, "dc3pp", 3, 0x2C, 0x34, 0x4E, 0x52);
    for (auto& op : p.opcodes)
        op.operation = Opcode::UNKNOWN;
    const struct {
        uint8_t raw;
        Opcode operation;
    } aliases[] = {
        {0x00, Opcode::END},
        {0x02, Opcode::SCOPE_MARKER},
        {0x05, Opcode::PLAY_BGM_ONCE},
        {0x08, Opcode::CLEAR_CHOICES},
        {0x09, Opcode::WAIT_INPUT},
        {0x0A, Opcode::WAIT_INPUT},
        {0x0B, Opcode::WAIT_INPUT_ALT},
        {0x0E, Opcode::TRANSITION},
        {0x12, Opcode::STOP_BGM},
        {0x13, Opcode::WAIT},
        {0x18, Opcode::END_CONTROL},
        {0x1A, Opcode::CHECKPOINT},
        {0x1C, Opcode::SYSTEM_SERVICE},
        {0x1E, Opcode::SCOPE},
        {0x22, Opcode::CLEAR_LAYOUT},
        {0x27, Opcode::EFFECT_SETUP},

        {0x2C, Opcode::LOAD_SLOT},
        {0x2D, Opcode::LOAD_SHEET},
        {0x2F, Opcode::CHARACTER_LAYER},
        {0x30, Opcode::FACE_LAYER},
        {0x32, Opcode::INPUT_SKIP_TARGET},

        {0x34, Opcode::BACKGROUND},
        {0x35, Opcode::LABEL},
        {0x36, Opcode::VOICE},
        {0x37, Opcode::VOICE},
        {0x39, Opcode::TRANSFER},
        {0x3A, Opcode::TRANSFER_ALT},
        {0x3B, Opcode::ENTRY},
        {0x3C, Opcode::MOVIE},
        {0x3E, Opcode::JUMP},
        {0x3F, Opcode::VOICE_EXTRA},
        {0x42, Opcode::ENTRY},
        {0x44, Opcode::CHOICE},
        {0x45, Opcode::CAPTION},

        {0x4F, Opcode::SPEAKER},
        {0x50, Opcode::DIALOGUE},
        {0x51, Opcode::TEXT},

        {0x53, Opcode::PLAY_SE},
        {0x54, Opcode::CONTROL},
        {0x55, Opcode::BUTTON_POSITION},
        {0x56, Opcode::CONTROL_CAPTION},
        {0x57, Opcode::CHIP},
        {0x5A, Opcode::CHIP_POSITION},
        {0x5E, Opcode::LIST_RECT},
        {0x5F, Opcode::LIST_ID},
        {0x60, Opcode::LIST_TAG},
        {0x62, Opcode::ASSIGN},
        {0x63, Opcode::COPY},
        {0x64, Opcode::SUM},
        {0x65, Opcode::ADD},
        {0x66, Opcode::COMPARE},
        {0x67, Opcode::CAPTION},
        {0x68, Opcode::CHIP_ORIGIN},
        {0x6B, Opcode::SPRITE_TRANSFORM},
        {0x6D, Opcode::SPRITE_SLIDE},
    };
    for (const auto& alias : aliases)
        p.opcodes[alias.raw].operation = alias.operation;
    p.opcodes[0x05].engine_kind = CmdKind::Words4;
    p.opcodes[0x05].transform = OperandTransform::ByteAudio;
    return p;
}();
} // namespace

const MesOpcodeProfile& mes_opcode_profile(MesDialect dialect, uint32_t version) {
    switch (dialect) {
    case MesDialect::DCPC:
        return dcpc;
    case MesDialect::DCWS:
        return (version & 0xFFu) == kDcwsXmasMesVersion ? dcws_xmas : dcws;
    case MesDialect::DCSV:
        return dcsv;
    case MesDialect::DCAS:
        return dcas;
    case MesDialect::ClassicDC2: {
        const uint16_t ver16 = uint16_t(version & 0xFFFF);
        if (ver16 == 0x5F69) return dc2ty;
        if (ver16 == 0x9C69 || ver16 == 0x6C69) return dc2fl;
        if (ver16 == 0x3B69) return dc2sc;
        return ver16 == 0x9969 ? dc2pc : classic;
    }
    case MesDialect::ClassicDM:
        return marriage;
    default:
        if ((version & 0xFFFF) == kDalSegnoMesVersion) return dalsegno;
        if ((version & 0xFFFF) == kDalSegnoAllAgeMesVersion) return dalsegno_all_age;
        if (is_dalsegno_if_version(version)) return dalsegno_if;
        if (is_dc3pp_version(version)) return dc3pp;
        if (is_dc3wy_version(version)) return dc3wy;
        if (is_dc3dd_version(version)) return dc3dd;
        return modern;
    }
}

size_t mes_command_size(const uint8_t* code, size_t size, size_t pos, CmdKind kind) {
    if (!code || pos >= size)
        return 0;
    switch (kind) {
    case CmdKind::Nop:
        return 1;
    case CmdKind::Param2:
        return size - pos >= 3 ? 3 : 0;
    case CmdKind::Words4:
        return size - pos >= 9 ? 9 : 0;
    default: {
        const size_t prefix = kind == CmdKind::ParamStr ? 2 : 1;
        if (size - pos <= prefix)
            return 0;
        const auto* start = code + pos + prefix;
        const auto* end = static_cast<const uint8_t*>(std::memchr(start, 0, size - pos - prefix));
        return end ? size_t(end - (code + pos)) + 1 : 0;
    }
    }
}
} // namespace dc4
