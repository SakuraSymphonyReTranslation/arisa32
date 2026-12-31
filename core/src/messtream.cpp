#include "arisa32/messtream.h"

#include <algorithm>
#include <cctype>

namespace dc4 {
std::string mes_decode_text(const uint8_t* data, size_t len) {
    std::string out;
    out.reserve(len);
    for (size_t i = 0; i < len; ++i) out.push_back(char(data[i] + 0x20));
    return out;
}

bool MesStream::next(MesCommand* out) {
    if (!out) return false;
    *out = MesCommand{};
    if (pos_ >= code_.size()) return false;
    out->dc2pc = profile_.id == MesProfileId::DC2PC;
    out->dc2ty = profile_.id == MesProfileId::DC2TY;
    out->dc2fl = profile_.id == MesProfileId::DC2FL;
    out->dc2sc = profile_.id == MesProfileId::DC2SC;
    out->dc2dm = profile_.id == MesProfileId::ClassicDM;
    out->dcpc = profile_.id == MesProfileId::DCPC;
    out->dcws = profile_.id == MesProfileId::DCWS;
    out->dcsv = profile_.id == MesProfileId::DCSV;
    out->dcas = profile_.id == MesProfileId::DCAS;
    out->dsif = profile_.id == MesProfileId::DalSegnoInFuture;
    out->ds = profile_.id == MesProfileId::DalSegno ||
              profile_.id == MesProfileId::DalSegnoAllAge || out->dsif;
    out->dc3pp = profile_.id == MesProfileId::DC3PP;
    out->dc3wy = profile_.id == MesProfileId::DC3WY;
    out->dc3dd = profile_.id == MesProfileId::DC3DD;
    out->pos = uint32_t(pos_);
    out->op = code_[pos_];
    out->kind = profile_.opcodes[out->op].kind;
    out->size = mes_command_size(code_.data(), code_.size(), pos_, out->kind);
    if (!out->size) return false;
    const auto* operands = code_.data() + pos_ + 1;
    switch (out->kind) {
    case CmdKind::Param2:
        out->p1 = operands[0]; out->p2 = operands[1]; break;
    case CmdKind::ParamStr:
        out->p1 = operands[0];
        out->str.assign(reinterpret_cast<const char*>(operands + 1), out->size - 3);
        break;
    case CmdKind::Str:
        out->str.assign(reinterpret_cast<const char*>(operands), out->size - 2);
        break;
    case CmdKind::Text:
        if (out->dcpc) {
            out->str.resize(out->size - 2);
            for (size_t i = 0; i < out->str.size(); ++i) out->str[i] = char(operands[i] ^ 0xFF);
        } else {
            out->str = mes_decode_text(operands, out->size - 2);
        }
        break;
    case CmdKind::Words4:
        for (int i = 0; i < 4; ++i)
            out->words[i] = uint16_t(operands[2*i] | (operands[2*i+1] << 8));
        break;
    default: break;
    }
    pos_ += out->size;
    return true;
}

static uint8_t canonical_ds_raw_op(uint8_t op) {
    switch (op) {
    case 0x04: return 0x04;
    case 0x06: return 0x06;
    case 0x10: return 0x0F;
    case 0x14: return 0x13;
    case 0x15: return 0x14;
    case 0x17: return 0x16;
    case 0x1B: return 0x1A;
    case 0x1D: return 0x1C;
    case 0x42: return 0x40;
    case 0x48: return 0x46;
    case 0x4E: return 0x4C;
    case 0x56: return 0x54;
    case 0x5E: return 0x5C;
    case 0x64: return 0x62;
    case 0x67: return 0x64;
    case 0x6C: return 0x69;
    case 0x6F: return 0x6C;
    case 0x71: return 0x6E;
    case 0x73: return 0x70;
    case 0x75: return 0x72;
    case 0x7D: return 0x7A;
    case 0x7F: return 0x7C;
    case 0x81: return 0x7E;
    case 0x82: return 0x82;
    case 0x83: return 0x7F;
    case 0x84: return 0x80;
    case 0x93: return 0x8E;
    case 0x95: return 0x90;
    case 0x96: return 0x91;
    default: return 0xFF;
    }
}

static uint8_t canonical_dc3wy_raw_op(uint8_t op) {
    switch (op) {
    case 0x04: return 0x04;
    case 0x06: return 0x06;
    case 0x0F: return 0x0F;
    case 0x13: return 0x13;
    case 0x14: return 0x14;
    case 0x16: return 0x16;
    case 0x1A: return 0x1A;
    case 0x1C: return 0x1C;
    case 0x41: return 0x40;
    case 0x55: return 0x54;
    case 0x5D: return 0x5C;
    case 0x63: return 0x62;
    case 0x67: return 0x64;
    case 0x6C: return 0x69;
    case 0x6F: return 0x6C;
    case 0x70: return 0x70;
    case 0x7D: return 0x7A;
    case 0x7F: return 0x79;
    case 0x81: return 0x7C;
    case 0x83: return 0x7E;
    case 0x84: return 0x80;
    default: return 0xFF;
    }
}

static uint8_t canonical_dc3dd_raw_op(uint8_t op) {
    switch (op) {
    case 0x04: return 0x04;
    case 0x06: return 0x06;
    case 0x10: return 0x0F;
    case 0x14: return 0x13;
    case 0x15: return 0x14;
    case 0x17: return 0x16;
    case 0x1B: return 0x1A;
    case 0x1D: return 0x1C;
    case 0x41: return 0x40;
    case 0x54: return 0x51;
    case 0x58: return 0x54;
    case 0x5F: return 0x5C;
    case 0x66: return 0x62;
    case 0x6A: return 0x64;
    case 0x6E: return 0x6E;
    case 0x6F: return 0x6F;
    case 0x70: return 0x69;
    case 0x73: return 0x6C;
    case 0x74: return 0x70;
    case 0x77: return 0x77;
    case 0x81: return 0x7A;
    case 0x83: return 0x79;
    case 0x85: return 0x7C;
    case 0x87: return 0x7E;
    case 0x88: return 0x80;
    case 0xA7: return 0xA7;
    default: return 0xFF;
    }
}

static uint8_t canonical_dc3pp_raw_op(uint8_t op) {
    switch (op) {
    case 0x04: return 0x04;
    case 0x06: return 0x06;
    case 0x07: return 0x06;
    case 0x0F: return 0x0F;
    case 0x13: return 0x13;
    case 0x14: return 0x14;
    case 0x16: return 0x16;
    case 0x1A: return 0x1A;
    case 0x1C: return 0x1C;
    case 0x32: return 0x40;
    case 0x45: return 0x54;
    case 0x4A: return 0x4A;
    case 0x4C: return 0x5C;
    case 0x4D: return 0x4C;
    case 0x51: return 0x62;
    case 0x56: return 0x69;
    case 0x59: return 0x6C;
    case 0x5A: return 0x70;
    case 0x5E: return 0x5E;
    case 0x5F: return 0x5F;
    case 0x60: return 0x60;
    case 0x67: return 0x7A;
    case 0x69: return 0x79;
    case 0x6B: return 0x7C;
    case 0x6C: return 0x8F;
    case 0x6D: return 0x7E;
    default: return 0xFF;
    }
}

MesCommand mes_engine_command(const MesCommand& raw) {
    if (!raw.classic_dc2() && !raw.dc2dm && !raw.dc1() && !raw.ds && !raw.dc3()) return raw;
    MesCommand c = raw;
    c.raw_op = raw.dsif ? canonical_ds_raw_op(raw.op)
             : raw.dc3pp ? canonical_dc3pp_raw_op(raw.op)
             : raw.dc3wy ? canonical_dc3wy_raw_op(raw.op)
             : raw.dc3dd ? canonical_dc3dd_raw_op(raw.op)
             : raw.dcas ? (raw.op >= 0x29 ? uint8_t(raw.op + 3) : raw.op)
             : raw.op;
    const uint32_t classic_ver = raw.dc2sc ? 0x3B69 : raw.dc2fl ? 0x9C69 : raw.dc2ty ? 0x5F69 : 0x9969;
    const auto& profile = raw.dsif ? mes_opcode_profile(MesDialect::Modern, kDalSegnoInFutureMesVersion)
                                   : raw.dc3pp ? mes_opcode_profile(MesDialect::Modern, kDc3PpMesVersion)
                                   : raw.dc3wy ? mes_opcode_profile(MesDialect::Modern, kDc3WyMesVersion)
                                   : raw.dc3dd ? mes_opcode_profile(MesDialect::Modern, kDc3DdMesVersion)
                                   : raw.ds ? mes_opcode_profile(MesDialect::Modern, kDalSegnoMesVersion)
                                   : raw.dc2dm ? mes_opcode_profile(MesDialect::ClassicDM, 0x9D72)
                                   : raw.dcpc ? mes_opcode_profile(MesDialect::DCPC, kDcpcMesVersion)
                                   : raw.dcws ? mes_opcode_profile(MesDialect::DCWS, kDcwsMesVersion)
                                   : raw.dcsv ? mes_opcode_profile(MesDialect::DCSV, kDcsvMesVersion)
                                   : raw.dcas ? mes_opcode_profile(MesDialect::DCAS, kDcasMesVersion)
                                   : mes_opcode_profile(MesDialect::ClassicDC2, classic_ver);
    const auto& opcode = profile.opcodes[raw.op];
    c.op = opcode_byte(Opcode::UNKNOWN);
    if (raw.kind != opcode.kind) return c;
    c.op = opcode_byte(opcode.operation);
    c.kind = opcode.engine_kind;
    switch (opcode.transform) {
    case OperandTransform::ByteAudio:
        c.words[0] = raw.p1;
        c.words[1] = raw.p2;
        if ((raw.dcpc || raw.dc3pp) && raw.op == 0x05) {
            if (raw.p1 == 255) c.words[0] = 0xFFFF;
            if (raw.dcpc) c.words[1] = uint16_t(raw.p2 != 0);
        }
        break;
    case OperandTransform::ButtonSource:
        c.words[2] = uint16_t(raw.words[0] - raw.words[2]);
        c.words[3] = uint16_t(raw.words[1] - raw.words[3]);
        break;
    case OperandTransform::StaticState:
        if (c.words[3] == 9) c.words[3] = 99;
        break;
    default: break;
    }
    if (c.dc1() && c.opcode() == Opcode::MOVIE && c.str.compare(0, 8, "advdata\\") == 0)
        c.str.erase(0, 8);
    if (c.dc1() && (c.opcode() == Opcode::VOICE || (c.dcpc && raw.op == 0x3E) || (c.dc1_fandisk() && c.raw_op == 0x40))) {
        if (c.str == "--") c.str = "-";
        if (c.str.size() >= 4 && std::equal(c.str.end() - 4, c.str.end(), ".wav",
                [](unsigned char left, char right) { return std::tolower(left) == right; }))
            c.str.replace(c.str.size() - 4, 4, ".pcm");
    }
    return c;
}
}
