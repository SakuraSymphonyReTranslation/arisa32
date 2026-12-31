#include "arisa32/messtream.h"
#include <iostream>
#include <tuple>

namespace {
int failures = 0;
void check(bool value, int line) {
    if (!value) {
        std::cerr << "line " << line << '\n';
        ++failures;
    }
}
#define CHECK(x) check(bool(x), __LINE__)
dc4::CmdKind expected(dc4::MesDialect dialect, uint32_t version, unsigned op) {
    using K = dc4::CmdKind;
    if (dc4::is_dc1_fandisk_dialect(dialect)) {
        if (dialect == dc4::MesDialect::DCAS) {
            return op <= 0x28   ? K::Param2
                   : op <= 0x2E ? K::ParamStr
                   : op <= 0x49 ? K::Str
                   : op <= 0x4D ? K::Text
                                : K::Words4;
        }
        if ((version & 0xFFu) == dc4::kDcwsXmasMesVersion) {
            return op < 0x2C   ? K::Param2
                   : op < 0x46 ? K::Str
                   : op < 0x4A ? K::Text
                               : K::Words4;
        }
        return op <= 0x2B   ? K::Param2
               : op <= 0x31 ? K::ParamStr
               : op <= 0x4C ? K::Str
               : op <= 0x50 ? K::Text
                            : K::Words4;
    }
    if (!op)
        return K::Nop;
    switch (dialect) {
    case dc4::MesDialect::ClassicDC2:
        return op < 0x29   ? K::Param2
               : op < 0x2F ? K::ParamStr
               : op < 0x4A ? K::Str
               : op < 0x4E ? K::Text
                           : K::Words4;
    case dc4::MesDialect::ClassicDM:
        return op < 0x2A   ? K::Param2
               : op < 0x32 ? K::ParamStr
               : op < 0x4D ? K::Str
               : op < 0x51 ? K::Text
                           : K::Words4;
    default:
        if (dc4::is_dc3pp_version(version)) {
            return op < 0x2C   ? K::Param2
                   : op < 0x34 ? K::ParamStr
                   : op < 0x4E ? K::Str
                   : op < 0x52 ? K::Text
                               : K::Words4;
        }
        if (dc4::is_dc3wy_version(version)) {
            return op < 0x39   ? K::Param2
                   : op < 0x42 ? K::ParamStr
                   : op < 0x60 ? K::Str
                   : op < 0x64 ? K::Text
                               : K::Words4;
        }
        if (dc4::is_dc3dd_version(version)) {
            return op < 0x39   ? K::Param2
                   : op < 0x44 ? K::ParamStr
                   : op < 0x63 ? K::Str
                   : op < 0x68 ? K::Text
                               : K::Words4;
        }
        if (op == 0x2E)
            return K::ParamStr;
        return op < 0x3B   ? K::Param2
               : op < 0x48 ? K::ParamStr
               : op < 0x69 ? K::Str
               : op < 0x6E ? K::Text
                           : K::Words4;
    }
}
void decode_all(dc4::MesDialect dialect, uint32_t version) {
    using K = dc4::CmdKind;
    const size_t header = dc4::mes_opcode_profile(dialect, version).header_size;
    for (unsigned op = 0; op < 256; ++op) {
        dc4::MesFile file;
        file.dialect = dialect;
        file.version = version;
        file.code.resize(header, 0);
        file.code.push_back(uint8_t(op));
        const auto kind = expected(dialect, version, op);
        switch (kind) {
        case K::Nop:
            break;
        case K::Param2:
            file.code.insert(file.code.end(), {7, 8});
            break;
        case K::Words4:
            file.code.insert(file.code.end(), {1, 2, 3, 4, 5, 6, 7, 8});
            break;
        case K::ParamStr:
            file.code.push_back(7);
            [[fallthrough]];
        default:
            file.code.insert(file.code.end(), {'A', 'B', 0});
            break;
        }
        dc4::MesStream stream(file);
        dc4::MesCommand c;
        CHECK(stream.next(&c));
        CHECK(c.op == op);
        CHECK(c.kind == kind);
        CHECK(c.dc2pc == (dialect == dc4::MesDialect::ClassicDC2 && version == 0x9969));
        CHECK(c.dc2ty == (dialect == dc4::MesDialect::ClassicDC2 && version == 0x5F69));
        CHECK(c.dc2dm == (dialect == dc4::MesDialect::ClassicDM));
        CHECK(c.pos == header);
        CHECK(stream.pos() == file.code.size());
        CHECK(c.size == file.code.size() - header);
        CHECK(!stream.next(&c));
        for (size_t end = header; end < file.code.size(); ++end) {
            auto truncated = file;
            truncated.code.resize(end);
            dc4::MesStream short_stream(truncated);
            CHECK(!short_stream.next(&c));
            CHECK(short_stream.pos() == header);
        }
    }
}

void dc2ty_header_and_services() {
    const std::vector<uint8_t> bytes{2,0,0,0,2,0,0,0,5,0,0,0,
        0x69,0x5F,0x05,0,0,0x01,0,0,0x01,0,0,0};
    dc4::MesFile file;
    CHECK(file.load(bytes.data(), bytes.size()));
    CHECK(file.version == 0x5F69 && file.dialect == dc4::MesDialect::ClassicDC2);
    CHECK(file.code_base == 12 && file.labels.size() == 2);
    CHECK(dc4::mes_opcode_profile(file.dialect, file.version).id == dc4::MesProfileId::DC2TY);
    CHECK(dc4::mes_uses_classic_dc2(file.dialect, file.version));
    CHECK(!dc4::mes_uses_classic_dc2(file.dialect, 0x5E69));
    dc4::MesCommand raw;
    raw.dc2ty = true;
    raw.kind = dc4::CmdKind::Str;
    for (const auto pair : {std::pair{0x30, dc4::Opcode::BACKGROUND},
                            std::pair{0x38, dc4::Opcode::MOVIE},
                            std::pair{0x3D, dc4::Opcode::VOICE}}) {
        raw.op = uint8_t(pair.first);
        const auto translated = dc4::mes_engine_command(raw);
        CHECK(translated.opcode() == pair.second);
        CHECK(translated.dc2ty && !translated.dc2pc && !translated.dc2dm);
        CHECK(translated.raw_op == raw.op);
    }
    raw.kind = dc4::CmdKind::Words4;
    raw.op = 0x5F;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::COMPARE);
    raw.op = 0x82;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::UNKNOWN);
}

void dc2dm_menu_and_story() {
    using O = dc4::Opcode;
    dc4::MesFile file;
    file.dialect = dc4::MesDialect::ClassicDM;
    file.version = 0x9D72;
    file.code = {0x72, 0x9D, 0x00};
    auto string = [&](uint8_t op, const char* value, uint8_t param = 0) {
        file.code.push_back(op);
        if (op >= 0x2A && op < 0x32)
            file.code.push_back(param);
        for (; *value; ++value)
            file.code.push_back(uint8_t(*value) - (op >= 0x4D && op < 0x51 ? 0x20 : 0));
        file.code.push_back(0);
    };
    auto words = [&](uint8_t op, uint16_t a, uint16_t b, uint16_t c, uint16_t d) {
        file.code.push_back(op);
        for (uint16_t value : {a, b, c, d}) {
            file.code.push_back(uint8_t(value));
            file.code.push_back(uint8_t(value >> 8));
        }
    };
    // The title uses direct atlas coordinates and three distinct button states.
    string(0x2B, "SYSTEM\\TITLE_BACK03", 1);
    string(0x33, "SYSTEM\\TITLE_BACK03");
    string(0x2B, "SYSTEM\\TITLE_CHIP", 10);
    words(0x54, 440, 216, 584, 264);
    string(0x3D, "sce_start");
    for (uint16_t state : {99, 1, 2}) {
        words(0x55, 340, 216, 0, uint16_t((state == 99 ? 0 : state) * 48));
        words(0x57, 344, 48, 10, state);
    }
    file.code.insert(file.code.end(), {0x17, 0, 0, 0x09, 0, 0});
    string(0x34, "sce_start");
    string(0x38, "SCESELECT");
    string(0x2C, "SYSTEM\\MESWIN", 0);
    words(0x52, 55, 0, 0, 0);
    string(0x33, "BG\\BG_SORA004");
    string(0x36, "VOICE_01");
    string(0x4E, "Speaker");
    string(0x4F, "Dialogue");
    words(0x53, 223, 0, 0, 0);
    string(0x3B, "DC2DM_OP01.MPG");
    words(0x52, 255, 0, 0, 0);
    file.code.push_back(0);

    dc4::MesStream stream(file);
    auto next = [&](O expected, uint8_t raw_op) {
        dc4::MesCommand raw;
        CHECK(stream.next(&raw));
        auto c = dc4::mes_engine_command(raw);
        CHECK(c.opcode() == expected);
        CHECK(c.raw_op == raw_op);
        CHECK(c.dc2dm && !c.dc2pc);
        return c;
    };
    auto c = next(O::LOAD_SLOT, 0x2B);
    CHECK(c.p1 == 1 && c.str == "SYSTEM\\TITLE_BACK03");
    CHECK(next(O::BACKGROUND, 0x33).str == "SYSTEM\\TITLE_BACK03");
    CHECK(next(O::LOAD_SLOT, 0x2B).p1 == 10);
    c = next(O::CONTROL, 0x54);
    CHECK(c.words[0] == 440 && c.words[1] == 216 && c.words[2] == 584 && c.words[3] == 264);
    CHECK(next(O::JUMP, 0x3D).str == "sce_start");
    for (uint16_t state : {99, 1, 2}) {
        c = next(O::BUTTON_POSITION, 0x55);
        CHECK(c.words[0] == 340 && c.words[1] == 216 && c.words[2] == 0);
        CHECK(c.words[3] == (state == 99 ? 0 : state) * 48);
        c = next(O::CHIP, 0x57);
        CHECK(c.words[0] == 344 && c.words[1] == 48 && c.words[2] == 10 && c.words[3] == state);
    }
    next(O::END_CONTROL, 0x17);
    next(O::WAIT_INPUT, 0x09);
    CHECK(next(O::LABEL, 0x34).str == "sce_start");
    CHECK(next(O::TRANSFER, 0x38).str == "SCESELECT");
    CHECK(next(O::LOAD_SHEET, 0x2C).str == "SYSTEM\\MESWIN");
    CHECK(next(O::PLAY_BGM_ONCE, 0x52).words[0] == 55);
    CHECK(next(O::BACKGROUND, 0x33).str == "BG\\BG_SORA004");
    CHECK(next(O::VOICE, 0x36).str == "VOICE_01");
    CHECK(next(O::SPEAKER, 0x4E).str == "Speaker");
    CHECK(next(O::DIALOGUE, 0x4F).str == "Dialogue");
    CHECK(next(O::PLAY_SE, 0x53).words[0] == 223);
    CHECK(next(O::MOVIE, 0x3B).str == "DC2DM_OP01.MPG");
    CHECK(next(O::PLAY_BGM_ONCE, 0x52).words[0] == 255);
    next(O::END, 0x00);
    CHECK(stream.pos() == file.code.size());

    dc4::MesCommand raw;
    raw.dc2dm = true;
    raw.op = 0x08;
    raw.kind = dc4::CmdKind::Param2;
    CHECK(dc4::mes_engine_command(raw).opcode() == O::WAIT_INPUT);
    raw.op = 0x33;
    raw.kind = dc4::CmdKind::Words4;
    CHECK(dc4::mes_engine_command(raw).opcode() == O::UNKNOWN);
    raw.op = 0x32;
    raw.kind = dc4::CmdKind::Str;
    CHECK(dc4::mes_engine_command(raw).opcode() == O::UNKNOWN);
    raw.op = 0x37;
    CHECK(dc4::mes_engine_command(raw).opcode() == O::VOICE);
    raw.op = 0x6B;
    raw.kind = dc4::CmdKind::Words4;
    raw.words[0] = 100; raw.words[1] = 512; raw.words[2] = 322; raw.words[3] = 16;
    auto transform = dc4::mes_engine_command(raw);
    CHECK(transform.opcode() == O::SPRITE_TRANSFORM);
    for (size_t i = 0; i < 4; ++i) CHECK(transform.words[i] == raw.words[i]);
    raw.op = 0x50;
    raw.kind = dc4::CmdKind::Text;
    CHECK(dc4::mes_engine_command(raw).opcode() == O::UNKNOWN);
    raw.op = 0x15;
    raw.kind = dc4::CmdKind::Param2;
    CHECK(dc4::mes_engine_command(raw).opcode() == O::UNKNOWN);
    raw.op = 0x57;
    raw.kind = dc4::CmdKind::Words4;
    raw.words[3] = 9;
    CHECK(dc4::mes_engine_command(raw).words[3] == 9);
    raw.dc2dm = false;
    CHECK(dc4::mes_engine_command(raw).op == 0x57);
}
} // namespace
void dal_segno_profile() {
    const auto& profile = dc4::mes_opcode_profile(dc4::MesDialect::Modern, 0x009F9A);
    CHECK(profile.id == dc4::MesProfileId::DalSegno);
    CHECK(profile.header_size == 3);
    CHECK(profile.opcodes[0].kind == dc4::CmdKind::Nop);
    CHECK(profile.opcodes[0x01].kind == dc4::CmdKind::Param2);
    CHECK(profile.opcodes[0x38].kind == dc4::CmdKind::Param2);
    CHECK(profile.opcodes[0x39].kind == dc4::CmdKind::ParamStr);
    CHECK(profile.opcodes[0x40].kind == dc4::CmdKind::ParamStr);
    CHECK(profile.opcodes[0x41].kind == dc4::CmdKind::Str);
    CHECK(profile.opcodes[0x5E].kind == dc4::CmdKind::Str);
    CHECK(profile.opcodes[0x5F].kind == dc4::CmdKind::Text);
    CHECK(profile.opcodes[0x60].kind == dc4::CmdKind::Text);
    CHECK(profile.opcodes[0x61].kind == dc4::CmdKind::Text);
    CHECK(profile.opcodes[0x62].kind == dc4::CmdKind::Text);
    CHECK(profile.opcodes[0x63].kind == dc4::CmdKind::Words4);

    dc4::MesCommand raw;
    raw.ds = true;
    raw.kind = dc4::CmdKind::Text;
    raw.op = 0x60;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::SPEAKER);
    raw.op = 0x61;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::DIALOGUE);
    raw.op = 0x62;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::TEXT);
    raw.kind = dc4::CmdKind::Str;
    raw.op = 0x56;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::SPEAKER);
    raw.op = 0x42;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::BACKGROUND);
    raw.op = 0x43;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::LABEL);
    raw.op = 0x44;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::VOICE);
    raw.op = 0x47;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::TRANSFER);
    raw.op = 0x4C;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::JUMP);

    raw.kind = dc4::CmdKind::ParamStr;
    raw.op = 0x3A;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::LOAD_SLOT);

    raw.kind = dc4::CmdKind::Param2;
    raw.op = 0x0B;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::WAIT_INPUT);
    raw.op = 0x10;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::UNKNOWN);
    raw.op = 0x12;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::STOP_BGM);
    raw.op = 0x13;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::WAIT);

    raw.kind = dc4::CmdKind::Words4;
    raw.op = 0x64;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::PLAY_BGM);
    raw.op = 0x65;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::PLAY_SE);
    raw.op = 0x66;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::CONTROL);
    raw.op = 0x67;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::BUTTON_POSITION);
    raw.op = 0x6D;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::CHIP_POSITION);
    raw.op = 0x6A;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::CHIP);
    raw.op = 0x75;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::ASSIGN);
    raw.op = 0x79;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::COMPARE);
}

void dal_segno_in_future_profile() {
    const auto& profile = dc4::mes_opcode_profile(dc4::MesDialect::Modern, 0x00A1A1);
    CHECK(profile.id == dc4::MesProfileId::DalSegnoInFuture);
    CHECK(profile.header_size == 3);
    CHECK(profile.opcodes[0].kind == dc4::CmdKind::Nop);
    CHECK(profile.opcodes[0x01].kind == dc4::CmdKind::Param2);
    CHECK(profile.opcodes[0x39].kind == dc4::CmdKind::Param2);
    CHECK(profile.opcodes[0x3A].kind == dc4::CmdKind::ParamStr);
    CHECK(profile.opcodes[0x42].kind == dc4::CmdKind::ParamStr);
    CHECK(profile.opcodes[0x43].kind == dc4::CmdKind::Str);
    CHECK(profile.opcodes[0x60].kind == dc4::CmdKind::Str);
    CHECK(profile.opcodes[0x61].kind == dc4::CmdKind::Text);
    CHECK(profile.opcodes[0x62].kind == dc4::CmdKind::Text);
    CHECK(profile.opcodes[0x63].kind == dc4::CmdKind::Text);
    CHECK(profile.opcodes[0x64].kind == dc4::CmdKind::Text);
    CHECK(profile.opcodes[0x65].kind == dc4::CmdKind::Text);
    CHECK(profile.opcodes[0x66].kind == dc4::CmdKind::Words4);

    dc4::MesCommand raw;
    raw.ds = true;
    raw.dsif = true;
    raw.kind = dc4::CmdKind::Text;
    raw.op = 0x62;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::SPEAKER);
    raw.op = 0x63;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::DIALOGUE);
    raw.op = 0x64;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::TEXT);
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x62);

    raw.kind = dc4::CmdKind::ParamStr;
    raw.op = 0x3B;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::LOAD_SLOT);
    raw.op = 0x3C;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::LOAD_SHEET);
    raw.op = 0x3E;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::CHARACTER_LAYER);
    raw.op = 0x3F;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::EFFECT_LAYER);
    raw.op = 0x40;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::FACE_LAYER);
    raw.op = 0x42;
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x40);

    raw.kind = dc4::CmdKind::Str;
    raw.op = 0x44;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::BACKGROUND);
    raw.op = 0x45;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::LABEL);
    raw.op = 0x46;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::VOICE);
    raw.op = 0x49;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::TRANSFER);
    raw.op = 0x4E;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::JUMP);
    raw.op = 0x56;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::CAPTION);
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x54);
    raw.op = 0x5E;
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x5C);

    raw.kind = dc4::CmdKind::Param2;
    raw.op = 0x0C;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::WAIT_INPUT);
    raw.op = 0x0F;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::TRANSITION);
    CHECK(dc4::mes_engine_command(raw).raw_op == 0xFF);
    raw.op = 0x10;
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x0F);
    raw.op = 0x13;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::STOP_BGM);
    raw.op = 0x14;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::WAIT);
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x13);
    raw.op = 0x1D;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::SYSTEM_SERVICE);
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x1C);

    raw.kind = dc4::CmdKind::Words4;
    raw.op = 0x67;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::PLAY_BGM);
    raw.op = 0x69;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::CONTROL);
    raw.op = 0x6D;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::CHIP);
    raw.op = 0x70;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::CHIP_POSITION);
    raw.op = 0x78;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::ASSIGN);
    raw.op = 0x7C;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::COMPARE);
    raw.op = 0x81;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::SPRITE_EFFECT);
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x7E);
    raw.op = 0x82;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::SPRITE_EFFECT);
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x82);
    raw.op = 0x83;
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x7F);
    raw.op = 0x84;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::SPRITE_SLIDE);
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x80);
    raw.op = 0x8B;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::PLAY_EFFECT);
    raw.op = 0x8F;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::CAMERA_DURATION);
    raw.op = 0x93;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::CAMERA);
    raw.op = 0x98;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::LENS_PARAMETERS);
}

void dc3_profiles() {
    const auto& wy = dc4::mes_opcode_profile(dc4::MesDialect::Modern, dc4::kDc3WyMesVersion);
    CHECK(wy.id == dc4::MesProfileId::DC3WY);
    CHECK(wy.header_size == 3);
    CHECK(wy.opcodes[0x00].kind == dc4::CmdKind::Nop);
    CHECK(wy.opcodes[0x38].kind == dc4::CmdKind::Param2);
    CHECK(wy.opcodes[0x39].kind == dc4::CmdKind::ParamStr);
    CHECK(wy.opcodes[0x41].kind == dc4::CmdKind::ParamStr);
    CHECK(wy.opcodes[0x42].kind == dc4::CmdKind::Str);
    CHECK(wy.opcodes[0x5F].kind == dc4::CmdKind::Str);
    CHECK(wy.opcodes[0x60].kind == dc4::CmdKind::Text);
    CHECK(wy.opcodes[0x63].kind == dc4::CmdKind::Text);
    CHECK(wy.opcodes[0x64].kind == dc4::CmdKind::Words4);

    dc4::MesCommand raw;
    raw.dc3wy = true;
    raw.kind = dc4::CmdKind::Text;
    raw.op = 0x61; CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::SPEAKER);
    raw.op = 0x62; CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::DIALOGUE);
    raw.kind = dc4::CmdKind::Str;
    raw.op = 0x43; CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::BACKGROUND);
    raw.op = 0x4B; CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::MOVIE);
    raw.kind = dc4::CmdKind::Param2;
    raw.op = 0x0E;
    auto wy_trans = dc4::mes_engine_command(raw);
    CHECK(wy_trans.opcode() == dc4::Opcode::TRANSITION);
    CHECK(wy_trans.raw_op == 0xFF);
    raw.op = 0x0F;
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x0F);

    const auto& dd = dc4::mes_opcode_profile(dc4::MesDialect::Modern, dc4::kDc3DdMesVersion);
    CHECK(dd.id == dc4::MesProfileId::DC3DD);
    CHECK(dd.header_size == 3);
    CHECK(dd.opcodes[0x38].kind == dc4::CmdKind::Param2);
    CHECK(dd.opcodes[0x39].kind == dc4::CmdKind::ParamStr);
    CHECK(dd.opcodes[0x43].kind == dc4::CmdKind::ParamStr);
    CHECK(dd.opcodes[0x44].kind == dc4::CmdKind::Str);
    CHECK(dd.opcodes[0x62].kind == dc4::CmdKind::Str);
    CHECK(dd.opcodes[0x63].kind == dc4::CmdKind::Text);
    CHECK(dd.opcodes[0x67].kind == dc4::CmdKind::Text);
    CHECK(dd.opcodes[0x68].kind == dc4::CmdKind::Words4);

    dc4::MesCommand ddraw;
    ddraw.dc3dd = true;
    ddraw.kind = dc4::CmdKind::Text;
    ddraw.op = 0x64; CHECK(dc4::mes_engine_command(ddraw).opcode() == dc4::Opcode::SPEAKER);
    ddraw.op = 0x65; CHECK(dc4::mes_engine_command(ddraw).opcode() == dc4::Opcode::DIALOGUE);
    ddraw.kind = dc4::CmdKind::Str;
    ddraw.op = 0x45; CHECK(dc4::mes_engine_command(ddraw).opcode() == dc4::Opcode::BACKGROUND);
    ddraw.op = 0x4E; CHECK(dc4::mes_engine_command(ddraw).opcode() == dc4::Opcode::MOVIE);
    ddraw.kind = dc4::CmdKind::Param2;
    ddraw.op = 0x0F;
    auto dd_trans = dc4::mes_engine_command(ddraw);
    CHECK(dd_trans.opcode() == dc4::Opcode::TRANSITION);
    CHECK(dd_trans.raw_op == 0xFF);
    ddraw.op = 0x10;
    CHECK(dc4::mes_engine_command(ddraw).raw_op == 0x0F);

    const auto& pp = dc4::mes_opcode_profile(dc4::MesDialect::Modern, dc4::kDc3PpMesVersion);
    CHECK(pp.id == dc4::MesProfileId::DC3PP && pp.header_size == 3);
    CHECK(pp.opcodes[0x2C].operation == dc4::Opcode::LOAD_SLOT);
    CHECK(pp.opcodes[0x2D].operation == dc4::Opcode::LOAD_SHEET);
    CHECK(pp.opcodes[0x05].operation == dc4::Opcode::PLAY_BGM_ONCE);
    CHECK(pp.opcodes[0x53].operation == dc4::Opcode::PLAY_SE);
    CHECK(pp.opcodes[0x4F].operation == dc4::Opcode::SPEAKER);
    CHECK(pp.opcodes[0x50].operation == dc4::Opcode::DIALOGUE);
    CHECK(pp.opcodes[0x51].kind == dc4::CmdKind::Text);
    CHECK(pp.opcodes[0x36].operation == dc4::Opcode::VOICE);
    CHECK(pp.opcodes[0x37].operation == dc4::Opcode::VOICE);
    CHECK(pp.opcodes[0x3F].operation == dc4::Opcode::VOICE_EXTRA);
    CHECK(pp.opcodes[0x66].operation == dc4::Opcode::COMPARE);
    dc4::MesCommand ppraw;
    ppraw.dc3pp = true;
    ppraw.kind = dc4::CmdKind::Param2;
    ppraw.op = 0x05;
    ppraw.p1 = 7; ppraw.p2 = 1;
    const auto ppbgm = dc4::mes_engine_command(ppraw);
    CHECK(ppbgm.opcode() == dc4::Opcode::PLAY_BGM_ONCE && ppbgm.kind == dc4::CmdKind::Words4 && ppbgm.words[0] == 7);
    ppraw.op = 0x0F;
    CHECK(dc4::mes_engine_command(ppraw).raw_op == 0x0F);

    CHECK(dc4::dc3_script_matches(dc4::kDc3PpMesVersion, dc4::kDc3PpMesVersion));
    CHECK(!dc4::dc3_script_matches(dc4::kDc3PpMesVersion, dc4::kDc3WyMesVersion));
    CHECK(!dc4::dc3_script_matches(dc4::kDc3PpMesVersion, dc4::kDc3DdMesVersion));
    CHECK(!dc4::dc3_script_matches(0, dc4::kDc3PpMesVersion));
    CHECK(dc4::dc3_script_matches(dc4::kDc3WyMesVersion, dc4::kDc3WyMesVersion));
    CHECK(!dc4::dc3_script_matches(dc4::kDc3WyMesVersion, dc4::kDc3DdMesVersion));
    CHECK(!dc4::dc3_script_matches(dc4::kDc3DdMesVersion, dc4::kDc3WyMesVersion));
    CHECK(!dc4::dc3_script_matches(0, dc4::kDc3WyMesVersion));
    CHECK(!dc4::dc3_script_matches(0, dc4::kDc3DdMesVersion));
    CHECK(dc4::dc3_script_matches(0, 0xAAB6));
}

void dc1_fandisk_profiles() {
    for (auto [dialect, version, expected_id] : {
            std::tuple{dc4::MesDialect::DCWS, dc4::kDcwsMesVersion, dc4::MesProfileId::DCWS},
            std::tuple{dc4::MesDialect::DCSV, dc4::kDcsvMesVersion, dc4::MesProfileId::DCSV}}) {
        const auto& profile = dc4::mes_opcode_profile(dialect, version);
        CHECK(profile.id == expected_id);
        CHECK(profile.header_size == 2);
        CHECK(profile.opcodes[0x00].kind == dc4::CmdKind::Param2);
        CHECK(profile.opcodes[0x2B].kind == dc4::CmdKind::Param2);
        CHECK(profile.opcodes[0x2C].kind == dc4::CmdKind::ParamStr);
        CHECK(profile.opcodes[0x31].kind == dc4::CmdKind::ParamStr);
        CHECK(profile.opcodes[0x32].kind == dc4::CmdKind::Str);
        CHECK(profile.opcodes[0x4C].kind == dc4::CmdKind::Str);
        CHECK(profile.opcodes[0x4D].kind == dc4::CmdKind::Text);
        CHECK(profile.opcodes[0x50].kind == dc4::CmdKind::Text);
        CHECK(profile.opcodes[0x51].kind == dc4::CmdKind::Words4);
        CHECK(profile.opcodes[0x1A].operation == dc4::Opcode::CHECKPOINT);
        CHECK(profile.opcodes[0x1B].operation == dc4::Opcode::UNKNOWN);
        CHECK(profile.opcodes[0x30].operation == dc4::Opcode::UNKNOWN);
        CHECK(profile.opcodes[0x31].operation == dc4::Opcode::TRANSFER);
        CHECK(profile.opcodes[0x3F].operation == dc4::Opcode::INPUT_SKIP_TARGET);
        CHECK(profile.opcodes[0x5E].operation == dc4::Opcode::PLAY_SE);
        decode_all(dialect, version);
    }
    decode_all(dc4::MesDialect::DCWS, dc4::kDcwsXmasMesVersion);
    dc4::MesCommand raw;
    raw.dcws = true;
    raw.kind = dc4::CmdKind::Param2;
    raw.op = 0x05;
    raw.p1 = 15;
    raw.p2 = 1;
    auto bgm = dc4::mes_engine_command(raw);
    CHECK(bgm.opcode() == dc4::Opcode::PLAY_BGM_ONCE && bgm.kind == dc4::CmdKind::Words4);
    CHECK(bgm.words[0] == 15 && bgm.words[1] == 1);
    raw.kind = dc4::CmdKind::Words4;
    raw.op = 0x53;
    raw.words[0] = 720; raw.words[1] = 440; raw.words[2] = 624; raw.words[3] = 144;
    auto btn = dc4::mes_engine_command(raw);
    CHECK(btn.opcode() == dc4::Opcode::BUTTON_POSITION && btn.words[2] == 96 && btn.words[3] == 296);
    raw.op = 0x55;
    raw.words[3] = 9;
    CHECK(dc4::mes_engine_command(raw).words[3] == 99);
    raw.dcws = false;
    raw.dcsv = true;
    raw.kind = dc4::CmdKind::Str;
    raw.op = 0x3B;
    raw.str = "advdata\\dcsvop.mpg";
    CHECK(dc4::mes_engine_command(raw).str == "dcsvop.mpg");
    raw.op = 0x39;
    raw.str = "VOICE\\SYSTEM\\sy_a_01.wav";
    CHECK(dc4::mes_engine_command(raw).str == "VOICE\\SYSTEM\\sy_a_01.pcm");
}

int main() {
    decode_all(dc4::MesDialect::Modern, 0xAAB6);
    decode_all(dc4::MesDialect::Modern, dc4::kDc3PpMesVersion);
    decode_all(dc4::MesDialect::Modern, dc4::kDc3WyMesVersion);
    decode_all(dc4::MesDialect::Modern, dc4::kDc3DdMesVersion);
    decode_all(dc4::MesDialect::ClassicDC2, 0x9869);
    decode_all(dc4::MesDialect::ClassicDC2, 0x9969);
    decode_all(dc4::MesDialect::ClassicDC2, 0x5F69);
    decode_all(dc4::MesDialect::ClassicDM, 0x9D72);
    dc2ty_header_and_services();
    dc2dm_menu_and_story();
    dal_segno_profile();
    dal_segno_in_future_profile();
    dc3_profiles();
    dc1_fandisk_profiles();
    decode_all(dc4::MesDialect::DCAS, dc4::kDcasMesVersion);
    {
        dc4::MesCommand raw;
        raw.dcas = true;
        raw.kind = dc4::CmdKind::Str;
        raw.op = 0x36;
        raw.str = "VOICE\\SYS\\sysn_nem02";
        auto eng = dc4::mes_engine_command(raw);
        CHECK(eng.opcode() == dc4::Opcode::VOICE);
        CHECK(eng.raw_op == 0x39);
        raw.op = 0x44;
        raw.str = "01";
        eng = dc4::mes_engine_command(raw);
        CHECK(eng.opcode() == dc4::Opcode::CHOICE);
        CHECK(eng.raw_op == 0x47);
        raw.kind = dc4::CmdKind::Text;
        raw.op = 0x4D;
        raw.str = "choice";
        eng = dc4::mes_engine_command(raw);
        CHECK(eng.opcode() == dc4::Opcode::TEXT);
        CHECK(eng.raw_op == 0x50);
        raw.kind = dc4::CmdKind::Words4;
        raw.op = 0x5B;
        eng = dc4::mes_engine_command(raw);
        CHECK(eng.opcode() == dc4::Opcode::PLAY_SE);
        CHECK(eng.raw_op == 0x5E);
        raw.op = 0x62;
        eng = dc4::mes_engine_command(raw);
        CHECK(eng.raw_op == 0x65);
    }
    dc4::MesCommand raw;
    raw.dc2pc = true;
    raw.kind = dc4::CmdKind::Text;
    raw.op = 0x4B;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::SPEAKER);
    raw.op = 0x4C;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::DIALOGUE);
    raw.op = 0x4D;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::UNKNOWN);
    raw.kind = dc4::CmdKind::Str;
    raw.op = 0x44;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::CHOICE);
    raw.op = 0x42;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::LIST_TAG);
    raw.kind = dc4::CmdKind::Param2;
    raw.op = 0x08;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::CLEAR_CHOICES);
    raw.op = 0x09;
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::WAIT_INPUT);
    raw.kind = dc4::CmdKind::Words4;
    raw.op = 0x50;
    raw.words[0] = 743;
    raw.words[1] = 420;
    raw.words[2] = 65535;
    raw.words[3] = 288;
    auto translated = dc4::mes_engine_command(raw);
    CHECK(translated.op == 0x73);
    CHECK(translated.words[2] == 744);
    CHECK(translated.words[3] == 132);
    raw.op = 0x52;
    raw.words[3] = 9;
    CHECK(dc4::mes_engine_command(raw).words[3] == 99);
    raw.op = 0x64;
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x64);
    CHECK(dc4::mes_engine_command(raw).opcode() == dc4::Opcode::SPRITE_TRANSFORM);
    raw.op = 0x65;
    CHECK(dc4::mes_engine_command(raw).raw_op == 0x65);
    raw.op = 0x82;
    CHECK(dc4::mes_engine_command(raw).op == 0xFF);
    raw.dc2pc = false;
    CHECK(dc4::mes_engine_command(raw).op == 0x82);
    std::cout << "Decoded all 256 opcodes in five profiles, including every truncated prefix.\n";
    return failures ? 1 : 0;
}
