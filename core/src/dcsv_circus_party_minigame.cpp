#include "arisa32/dcsv_circus_party_minigame.h"

#include "arisa32/dc1_minigame_help.h"
#include "arisa32/asset_input.h"
#include "arisa32/scene.h"
#include "dcsv_forest_fruits.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dc4scene {

namespace {

constexpr int kPlayX = 160; // Centered 4:3 (960x720) inside 1280x720
constexpr int kPlayW = 960;
constexpr int kPlayH = 720;

constexpr uint32_t kSaveMagic = 0x31504344u; // "DCP1"

struct Sprite {
    int w = 0;
    int h = 0;
    std::vector<uint8_t> rgba;
    bool valid() const { return w > 0 && h > 0 && !rgba.empty(); }
};

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(int px, int py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

uint16_t read_u16(const uint8_t* p) {
    return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}

uint32_t read_u32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) |
           (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

static constexpr uint8_t kSpd8PredDelta[256] = {
     16,  15,  14,  13,  12,  11,  10,   9, 247, 246, 245, 244, 243, 242, 241, 240,
      8,   8,   7,   7,   6,   6,   5,   5, 251, 251, 250, 250, 249, 249, 248, 248,
      4,   4,   4,   4,   4,   4,   4,   4,   3,   3,   3,   3,   3,   3,   3,   3,
    253, 253, 253, 253, 253, 253, 253, 253, 252, 252, 252, 252, 252, 252, 252, 252,
      0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
      2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,
      2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,   2,
      1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
      1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254,
    254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254, 254,
};

static constexpr uint8_t kSpd8PredBits[256] = {
     8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,  8,
     7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,
     5,  5,  5,  5,  5,  5,  5,  5,  5,  5,  5,  5,  5,  5,  5,  5,
     5,  5,  5,  5,  5,  5,  5,  5,  5,  5,  5,  5,  5,  5,  5,  5,
     2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,
     2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,
     2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,
     2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,  2,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
     3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,  3,
};

static constexpr uint8_t kSpd8PredMode[28] = {
    4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5,
    6, 6, 6, 6, 7, 7, 7, 7, 10, 11, 10, 11,
};

uint32_t read_be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
           (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

uint32_t rotl32(uint32_t v, uint32_t shift) {
    shift &= 31u;
    if (shift == 0) return v;
    return (v << shift) | (v >> (32u - shift));
}

void decode_spd8_pred24(const uint8_t* src, size_t src_sz, uint32_t w, uint32_t h,
                        std::vector<uint8_t>* bgr_out) {
    const size_t total_px = size_t(w) * size_t(h);
    bgr_out->assign(total_px * 3 + 8, 0);
    if (src_sz < 3 || total_px == 0) return;

    std::vector<uint8_t> padded(src_sz + 16, 0);
    std::memcpy(padded.data(), src, src_sz);

    int pred[28];
    const int row_bytes = int(w) * 3;
    for (int i = 0; i < 16; ++i) pred[i] = -3;
    for (int i = 16; i < 24; ++i) pred[i] = -row_bytes;
    pred[24] = -row_bytes - 3;
    pred[25] = -row_bytes - 3;
    pred[26] = -row_bytes + 3;
    pred[27] = -row_bytes + 3;

    uint8_t* out = bgr_out->data();
    out[0] = padded[0];
    out[1] = padded[1];
    out[2] = padded[2];

    size_t di = 3;
    size_t bitpos = 24;
    for (size_t rem = total_px - 1; rem > 0; --rem, di += 3) {
        const size_t bpos = bitpos >> 3;
        if (bpos + 5 > padded.size()) break;
        const uint32_t sh = uint32_t(bitpos & 7u);
        uint32_t edx = read_be32(padded.data() + bpos);
        const uint32_t esi = read_u32(padded.data() + bpos + 1);
        if (sh != 0) edx = (edx << sh) | (esi >> (32u - sh));

        const uint32_t sym = (edx >> 27) & 0x1Fu;
        if (sym > 0x1Bu) {
            const uint32_t val = edx >> 5;
            out[di + 0] = uint8_t(val & 0xFFu);
            out[di + 1] = uint8_t((val >> 8) & 0xFFu);
            out[di + 2] = uint8_t((val >> 16) & 0xFFu);
            bitpos += 27;
            continue;
        }

        const int p_off = int(di) + pred[sym];
        if (p_off >= 0) {
            out[di + 0] = out[p_off + 0];
            out[di + 1] = out[p_off + 1];
            out[di + 2] = out[p_off + 2];
        }
        const uint32_t mode = kSpd8PredMode[sym];
        const uint32_t bits = mode >> 1;
        bitpos += bits;
        if ((mode & 1u) == 0) continue;

        edx = rotl32(edx, bits + 8u);
        const uint8_t b0 = uint8_t(edx & 0xFFu);
        const uint32_t c0 = kSpd8PredBits[b0];
        uint8_t al = kSpd8PredDelta[b0];
        edx = rotl32(edx, c0);
        bitpos += c0;
        out[di + 0] = uint8_t(out[di + 0] + al);
        uint8_t ah = al;

        const uint8_t b1 = uint8_t(edx & 0xFFu);
        const uint32_t c1 = kSpd8PredBits[b1];
        al = uint8_t(al + kSpd8PredDelta[b1]);
        edx = rotl32(edx, c1);
        bitpos += c1;
        out[di + 1] = uint8_t(out[di + 1] + al);

        const uint8_t b2 = uint8_t(edx & 0xFFu);
        const uint32_t c2 = kSpd8PredBits[b2];
        ah = uint8_t(ah + kSpd8PredDelta[b2]);
        bitpos += c2;
        out[di + 2] = uint8_t(out[di + 2] + ah);
    }
    bgr_out->resize(total_px * 3);
}

void unpack_spd8_mode0(const std::vector<uint8_t>& dec, uint32_t w, uint32_t h,
                       std::vector<uint8_t>* rgba) {
    const size_t total = size_t(w) * size_t(h);
    rgba->assign(total * 4, 0);
    if (dec.size() < 16) return;
    const uint32_t pix_off = read_u32(dec.data());
    if (pix_off < 12 || pix_off > dec.size()) return;

    bool opaque = (read_u32(dec.data() + 8) != 0);
    size_t cp = 12;
    size_t pp = pix_off;
    size_t di = 0;
    while (di < total && cp + 4 <= pix_off) {
        const uint32_t run = read_u32(dec.data() + cp);
        cp += 4;
        const size_t n = std::min<size_t>(run, total - di);
        if (opaque) {
            for (size_t k = 0; k < n && pp + 3 <= dec.size(); ++k, pp += 3, ++di) {
                (*rgba)[di * 4 + 0] = dec[pp + 2];
                (*rgba)[di * 4 + 1] = dec[pp + 1];
                (*rgba)[di * 4 + 2] = dec[pp + 0];
                (*rgba)[di * 4 + 3] = 255;
            }
        } else {
            di += n;
        }
        opaque = !opaque;
    }
}

void unpack_spd8_mode2(const std::vector<uint8_t>& dec, uint32_t w, uint32_t h,
                       std::vector<uint8_t>* rgba) {
    const size_t total = size_t(w) * size_t(h);
    rgba->assign(total * 4, 0);
    if (dec.size() < 12) return;
    const uint32_t pix_off = read_u32(dec.data());
    if (pix_off < 8 || pix_off > dec.size()) return;

    size_t cp = 8;
    size_t pp = pix_off;
    size_t di = 0;
    while (di < total && cp < pix_off) {
        const uint8_t op = dec[cp++];
        if (op == 0) {
            if (cp >= pix_off) break;
            const size_t cnt = size_t(dec[cp++]) + 1;
            di = std::min(total, di + cnt);
        } else if (op == 1) {
            if (cp >= pix_off) break;
            const size_t cnt = size_t(dec[cp++]) + 1;
            for (size_t k = 0; k < cnt && di < total && pp + 3 <= dec.size(); ++k, pp += 3, ++di) {
                (*rgba)[di * 4 + 0] = dec[pp + 2];
                (*rgba)[di * 4 + 1] = dec[pp + 1];
                (*rgba)[di * 4 + 2] = dec[pp + 0];
                (*rgba)[di * 4 + 3] = 255;
            }
        } else {
            if (pp + 3 > dec.size()) break;
            (*rgba)[di * 4 + 0] = dec[pp + 2];
            (*rgba)[di * 4 + 1] = dec[pp + 1];
            (*rgba)[di * 4 + 2] = dec[pp + 0];
            (*rgba)[di * 4 + 3] = uint8_t(256u - op);
            pp += 3;
            ++di;
        }
    }
}

// ---------------------------------------------------------------------------
// TCD2 archive & SPD8 image / PCM audio decoder
// ---------------------------------------------------------------------------
class Tcd2Archive {
public:
    struct Entry {
        uint32_t offset = 0;
        uint32_t size = 0;
    };

    bool open(const std::string& path, std::string* error) {
        entries_.clear();
        path_ = path;
        dc4::AssetInput f(path, std::ios::binary);
        if (!f) {
            if (error) *error = "Failed to open DATA.TCD: " + path;
            return false;
        }
        std::error_code ec;
        length_ = dc4::asset_length(path, ec);
        if (ec) return false;
        uint8_t hdr[168] = {};
        f.read(reinterpret_cast<char*>(hdr), sizeof(hdr));
        if (!f || std::memcmp(hdr, "TCD2", 4) != 0) {
            if (error) *error = "Invalid TCD2 header: " + path;
            return false;
        }
        for (int s = 0; s < 5; ++s) {
            const uint8_t* sh = hdr + 8 + s * 32;
            const uint32_t fcnt = read_u32(sh + 4);
            const uint32_t dcnt = read_u32(sh + 8);
            const uint32_t name_off = read_u32(sh + 12);
            const uint32_t dlen = read_u32(sh + 16);
            const uint32_t flen = read_u32(sh + 20);
            if (fcnt == 0 || dcnt == 0 || dlen == 0 || flen == 0) continue;
            parse_slot(f, fcnt, dcnt, name_off, dlen, flen);
        }
        return !entries_.empty();
    }

    bool read_raw(const std::string& key, std::vector<uint8_t>* out) const {
        auto it = entries_.find(key);
        if (it == entries_.end() || it->second.size == 0) return false;
        dc4::AssetInput f(path_, std::ios::binary);
        if (!f) return false;
        f.seekg(it->second.offset);
        out->resize(it->second.size);
        f.read(reinterpret_cast<char*>(out->data()), it->second.size);
        return bool(f);
    }

    std::string rail_table() const {
        std::vector<uint8_t> src;
        if (!read_raw("SYSTEM/RAIL_TBL", &src) || src.size() < 5) return {};
        const auto size = read_u32(src.data());
        if (!size || size > 256 * 1024) return {};
        std::string table(size, '\0');
        auto* bytes = reinterpret_cast<uint8_t*>(table.data());
        if (!lzss_decompress(src.data() + 4, src.size() - 4, bytes, size)) return {};
        for (size_t i = 0; i < size; ++i) bytes[i] = uint8_t((bytes[i] >> 1) | (bytes[i] << 7));
        return table;
    }

    bool decode_spd8(const std::string& name, Sprite* out, bool /*key_transparent*/ = false) const {
        std::vector<uint8_t> raw;
        if (!read_raw("GD/" + name, &raw) || raw.size() < 20) return false;

        const uint32_t f4 = read_u32(raw.data() + 4);
        const uint32_t f8 = read_u32(raw.data() + 8);
        const uint32_t fC = read_u32(raw.data() + 12);
        const uint32_t f10 = read_u32(raw.data() + 16);

        const uint32_t df4 = f4 - ((f10 << 4) & 0xFFFFu);
        const uint32_t w = f8 - ((f10 & 0x4DFu) << 2);
        const uint32_t h = fC - ((f10 >> 2) & 0xF731u);
        const uint32_t bpp = df4 >> 16;
        if (w == 0 || h == 0 || w > 2048 || h > 2048 || (bpp != 24 && bpp != 32)) return false;

        out->w = int(w);
        out->h = int(h);

        const uint32_t ah = (df4 >> 8) & 0xFFu;
        const uint32_t mode = df4 & 0x3Fu;
        if (ah != 0) {
            std::vector<uint8_t> bgr;
            decode_spd8_pred24(raw.data() + 20, raw.size() - 20, w, h, &bgr);
            const size_t count = size_t(w) * size_t(h);
            out->rgba.resize(count * 4);
            for (size_t i = 0; i < count; ++i) {
                out->rgba[i * 4 + 0] = bgr[i * 3 + 2];
                out->rgba[i * 4 + 1] = bgr[i * 3 + 1];
                out->rgba[i * 4 + 2] = bgr[i * 3 + 0];
                out->rgba[i * 4 + 3] = 255;
            }
            return true;
        }

        const size_t raw_sz = (f10 > 0 && f10 <= 16u * 1024u * 1024u)
            ? size_t(f10)
            : size_t(w) * size_t(h) * (bpp / 8);
        std::vector<uint8_t> dec(raw_sz, 0);
        lzss_decompress(raw.data() + 20, raw.size() - 20, dec.data(), raw_sz);

        if (mode == 2) {
            unpack_spd8_mode2(dec, w, h, &out->rgba);
            return true;
        }
        if (mode == 0 && dec.size() >= 16) {
            const uint32_t pix_off = read_u32(dec.data());
            if (pix_off >= 12 && pix_off < dec.size()) {
                unpack_spd8_mode0(dec, w, h, &out->rgba);
                return true;
            }
        }

        const size_t bytes_per_px = bpp / 8;
        const size_t count = size_t(w) * size_t(h);
        out->rgba.assign(count * 4, 0);
        for (size_t i = 0; i < count && (i + 1) * bytes_per_px <= dec.size(); ++i) {
            out->rgba[i * 4 + 0] = dec[i * bytes_per_px + 2];
            out->rgba[i * 4 + 1] = dec[i * bytes_per_px + 1];
            out->rgba[i * 4 + 2] = dec[i * bytes_per_px + 0];
            out->rgba[i * 4 + 3] = (bytes_per_px == 4) ? dec[i * bytes_per_px + 3] : 255;
        }
        return true;
    }

    bool decode_se(const std::string& name, DcsvCircusPartyMinigame::PcmRequest* out,
                   bool loop, bool is_bgm) const {
        std::vector<uint8_t> raw;
        if (!read_raw("SE/" + name, &raw) || raw.size() <= 12) return false;
        const uint32_t pcm_bytes = read_u32(raw.data() + 0);
        const uint32_t rate = read_u32(raw.data() + 4);
        const uint16_t ch = read_u16(raw.data() + 8);
        const uint16_t bits = read_u16(raw.data() + 10);
        if (bits != 16 || ch == 0 || ch > 2 || rate < 8000 || rate > 96000) return false;
        const size_t avail = std::min<size_t>(pcm_bytes, raw.size() - 12);
        const size_t samples = avail / 2;
        if (samples == 0) return false;
        out->pcm.resize(samples);
        std::memcpy(out->pcm.data(), raw.data() + 12, samples * 2);
        out->rate = rate;
        out->channels = ch;
        out->loop = loop;
        out->is_bgm = is_bgm;
        return true;
    }

private:
    static bool lzss_decompress(const uint8_t* src, size_t src_sz, uint8_t* dst, size_t dst_sz) {
        size_t si = 0, di = 0;
        while (di < dst_sz && si < src_sz) {
            uint8_t flags = src[si++];
            for (int bit = 0; bit < 8 && di < dst_sz && si < src_sz; ++bit) {
                if (flags & 1u) {
                    dst[di++] = src[si++];
                } else {
                    if (si + 1 >= src_sz) return false;
                    const uint16_t pair = uint16_t(src[si]) | (uint16_t(src[si + 1]) << 8);
                    si += 2;
                    const size_t dist = pair >> 4;
                    const size_t len = (pair & 0xFu) + 3;
                    for (size_t k = 0; k < len && di < dst_sz; ++k) {
                        dst[di] = (dist > 0 && dist <= di) ? dst[di - dist] : 0;
                        ++di;
                    }
                }
                flags >>= 1;
            }
        }
        return di == dst_sz;
    }

    bool parse_slot(std::istream& f, uint32_t fcnt, uint32_t dcnt,
                    uint32_t name_off, uint32_t dlen, uint32_t flen) {
        if (fcnt > 65536 || dcnt > 65536 || dlen > 1024 || flen > 8 * 1024 * 1024) return false;
        const uint64_t end = uint64_t(name_off) + uint64_t(dcnt) * (dlen + 16) + flen + (fcnt + 1) * 4;
        if (end > length_ || end > UINT32_MAX) return false;
        const size_t dbytes = size_t(dcnt) * size_t(dlen);
        std::vector<uint8_t> dbuf(dbytes);
        f.seekg(name_off);
        f.read(reinterpret_cast<char*>(dbuf.data()), dbytes);
        if (!f) return false;

        const uint8_t dkey = dbuf[dlen - 1];
        for (uint8_t& b : dbuf) b = uint8_t(b - dkey);
        std::string dir_name;
        for (size_t i = 0; i < dlen && dbuf[i] != 0; ++i) dir_name.push_back(char(dbuf[i]));

        const size_t fnames_off = size_t(name_off) + dbytes + size_t(dcnt) * 16;
        std::vector<uint8_t> fbuf(flen);
        f.seekg(fnames_off);
        f.read(reinterpret_cast<char*>(fbuf.data()), flen);
        if (!f) return false;

        const uint8_t fkey = fbuf[flen - 1];
        for (uint8_t& b : fbuf) b = uint8_t(b - fkey);

        std::vector<std::string> names;
        names.reserve(fcnt);
        std::string cur;
        for (uint8_t b : fbuf) {
            if (b == 0) {
                if (!cur.empty()) {
                    names.push_back(cur);
                    cur.clear();
                }
            } else {
                cur.push_back(char(b));
            }
        }
        if (names.size() < fcnt) return false;

        std::vector<uint8_t> obuf((fcnt + 1) * 4);
        f.read(reinterpret_cast<char*>(obuf.data()), obuf.size());
        if (!f) return false;

        for (uint32_t i = 0; i < fcnt; ++i) {
            const uint32_t o0 = read_u32(obuf.data() + i * 4);
            const uint32_t o1 = read_u32(obuf.data() + (i + 1) * 4);
            if (o1 > o0 && o1 <= length_ && o1 - o0 <= 64 * 1024 * 1024)
                entries_[dir_name + "/" + names[i]] = Entry{o0, o1 - o0};
        }
        return true;
    }

    uint64_t length_ = 0;
    std::string path_;
    std::unordered_map<std::string, Entry> entries_;
};

// ---------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------
std::u16string to_u16(const std::string& s) {
    return dc1_utf8_to_u16(s);
}

struct JetPoint {
    int x, y;
    JetPoint operator+(JetPoint p) const { return {x + p.x, y + p.y}; }
    JetPoint operator-(JetPoint p) const { return {x - p.x, y - p.y}; }
};

constexpr int kJetLength = 63;
constexpr int kJetStart = 5;
constexpr int kJetBonus = 120;
constexpr int kJetTickMs = 10;
constexpr int kIntroFadeMs = 300;
constexpr int kReadyEndMs = kIntroFadeMs + 1480;
constexpr int kGoStartMs = kReadyEndMs + 500;
constexpr int kIntroMs = kGoStartMs + 1390;
constexpr int kJetNiceMs = 700;
constexpr int kJetMissMs = 190;
constexpr int kJetFireworksMs = 4000;
constexpr Rect kJetView{144, 152, 512, 384};

// The camera follows the rail centerline. The artwork uses a separate origin per angle.
constexpr JetPoint kJetStep[] = {
    {63,0}, {55,-32}, {32,-55}, {0,-63}, {-32,-55}, {-55,-32},
    {-63,0}, {-55,32}, {-32,55}, {0,63}, {32,55}, {55,32}
};
constexpr JetPoint kJetPivot[] = {
    {0,0}, {12,-20}, {12,-43}, {0,-63}, {-20,-75}, {-43,-75},
    {-63,-63}, {-75,-43}, {-75,-20}, {-63,0}, {-43,12}, {-20,12}
};
constexpr JetPoint kJetCarBase[] = {{368,300}, {304,300}};
constexpr JetPoint kJetZoomOffset[] = {
    {2,-132}, {-67,-104}, {-120,-58}, {-147,2}, {-121,60}, {-74,105},
    {1,136}, {74,105}, {118,60}, {145,0}, {122,-59}, {70,-102}
};
constexpr Rect kJetVisible128{16, 24, 640, 512}; // 128 px sprites can enter from the left or top.
constexpr JetPoint kJetRide[12][2] = {
    {{0,0},{0,0}}, {{-4,-16},{4,16}}, {{-16,-27},{16,27}}, {{-33,-31},{32,30}},
    {{-49,-27},{48,26}}, {{-60,-15},{59,14}}, {{-64,2},{62,-2}}, {{-60,18},{58,-18}},
    {{-48,29},{46,-29}}, {{-31,33},{30,-32}}, {{-15,29},{14,-28}}, {{-4,17},{3,-16}}
};

struct JetRail {
    int direction = 0;
    int kind = 0;
    int speed = 3000;
    bool foreground = false;
    JetPoint origin{}, tile{};

    JetPoint along(int pixels) const {
        const auto step = kJetStep[direction];
        return {step.x * pixels / kJetLength, step.y * pixels / kJetLength};
    }
};

bool jet_number(std::string_view text, int& value) {
    if (text.empty()) return false;
    if (text.front() == '+') text.remove_prefix(1);
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

bool parse_jet_rail(std::string_view line, JetRail& rail) {
    const auto first = line.find(',');
    if (first == line.npos || !jet_number(line.substr(0, first), rail.direction)) return false;
    line.remove_prefix(first + 1);
    const auto second = line.find(',');
    int delta = 0;
    if (!jet_number(line.substr(0, second), rail.kind)) return false;
    if (second != line.npos && !jet_number(line.substr(second + 1), delta)) return false;
    if (rail.direction < 0 || rail.direction >= 24 || rail.kind < 0 || rail.kind > 2 ||
        delta < -32768 || delta > 32767) return false;
    rail.foreground = rail.direction >= 12;
    rail.direction %= 12;
    rail.speed += delta;
    return rail.speed >= 1000 && rail.speed <= 63000;
}

struct JetMotion {
    int segment = kJetStart;
    int offset = 0;
    int fraction = 0;
    JetPoint cars[2] = {kJetCarBase[0], kJetCarBase[1]};
    int pose_ms[2] = {};

    // The two cars straddle the camera by half a rail. An exact endpoint still
    // belongs to the old segment until the next pixel of travel.
    int front() const { return segment + (offset + 32 > kJetLength); }

    JetPoint camera(const std::vector<JetRail>& rails) const {
        return rails[segment].origin + rails[segment].along(offset);
    }

    JetPoint scroll(const std::vector<JetRail>& rails) const {
        return JetPoint{368, 333} - camera(rails);
    }

    JetPoint car_center(const std::vector<JetRail>& rails, int car) const {
        const JetRail& rail = rails[front() - car];
        const int px = offset + 32 - (front() - segment) * kJetLength;
        return rail.origin + rail.along(px);
    }

    int travel(int speed) {
        fraction += speed;
        const int pixels = fraction / 1000;
        fraction %= 1000;
        return pixels;
    }

    void advance(const std::vector<JetRail>& rails) {
        offset += travel(rails[segment].speed);
        if (offset <= kJetLength) return;
        offset -= kJetLength;
        ++segment;
    }

    void tick(const std::vector<JetRail>& rails) {
        const JetMotion prev = *this;
        advance(rails);
        const JetPoint pan = camera(rails) - prev.camera(rails);
        for (int i = 0; i < 2; ++i) {
            const int dir = rails[front() - i].direction;
            // Each rider restarts the two poses when its own car turns.
            pose_ms[i] = dir == rails[prev.front() - i].direction ? pose_ms[i] + kJetTickMs : 0;
            if (dir == rails[segment].direction) {
                cars[i] = kJetCarBase[i] + kJetRide[dir][i];
                continue;
            }
            // On a bend the car and camera follow different segments for half a tile.
            cars[i] = cars[i] + (car_center(rails, i) - prev.car_center(rails, i)) - pan;
        }
    }
};

std::string format_number(int value) {
    const bool neg = value < 0;
    std::string digits = std::to_string(neg ? -value : value);
    std::string out;
    int count = 0;
    for (int i = int(digits.size()) - 1; i >= 0; --i) {
        if (count > 0 && count % 3 == 0) out.push_back(',');
        out.push_back(digits[i]);
        ++count;
    }
    if (neg) out.push_back('-');
    std::reverse(out.begin(), out.end());
    return out;
}

void fill_rect(std::vector<uint8_t>* frame, int x, int y, int w, int h,
               uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!frame || a == 0 || w <= 0 || h <= 0) return;
    const int x0 = std::max(0, x);
    const int y0 = std::max(0, y);
    const int x1 = std::min(kScreenW, x + w);
    const int y1 = std::min(kScreenH, y + h);
    for (int py = y0; py < y1; ++py) {
        uint8_t* row = frame->data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px < x1; ++px) {
            uint8_t* p = row + size_t(px) * 4;
            if (a == 255) {
                p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
            } else {
                const int inv = 255 - a;
                p[0] = uint8_t((r * a + p[0] * inv) / 255);
                p[1] = uint8_t((g * a + p[1] * inv) / 255);
                p[2] = uint8_t((b * a + p[2] * inv) / 255);
                p[3] = 255;
            }
        }
    }
}

void stroke_rect(std::vector<uint8_t>* frame, int x, int y, int w, int h, int t,
                 uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    fill_rect(frame, x, y, w, t, r, g, b, a);
    fill_rect(frame, x, y + h - t, w, t, r, g, b, a);
    fill_rect(frame, x, y + t, t, h - 2 * t, r, g, b, a);
    fill_rect(frame, x + w - t, y + t, t, h - 2 * t, r, g, b, a);
}

void fill_circle(std::vector<uint8_t>* frame, int cx, int cy, int rad,
                 uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (!frame || rad <= 0 || a == 0) return;
    const int x0 = std::max(0, cx - rad);
    const int y0 = std::max(0, cy - rad);
    const int x1 = std::min(kScreenW - 1, cx + rad);
    const int y1 = std::min(kScreenH - 1, cy + rad);
    const int r2 = rad * rad;
    for (int py = y0; py <= y1; ++py) {
        const int dy = py - cy;
        uint8_t* row = frame->data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px <= x1; ++px) {
            const int dx = px - cx;
            if (dx * dx + dy * dy > r2) continue;
            uint8_t* p = row + size_t(px) * 4;
            const int inv = 255 - a;
            p[0] = uint8_t((r * a + p[0] * inv) / 255);
            p[1] = uint8_t((g * a + p[1] * inv) / 255);
            p[2] = uint8_t((b * a + p[2] * inv) / 255);
            p[3] = 255;
        }
    }
}

void blit_sprite_scaled(std::vector<uint8_t>* frame, const Sprite& sp,
                        int dx, int dy, int dw, int dh, uint8_t alpha = 255,
                        bool flip_x = false, Rect clip = {0, 0, kScreenW, kScreenH}) {
    if (!frame || !sp.valid() || dw <= 0 || dh <= 0 || alpha == 0) return;
    const int x0 = std::max(clip.x, dx);
    const int y0 = std::max(clip.y, dy);
    const int x1 = std::min(clip.x + clip.w, dx + dw);
    const int y1 = std::min(clip.y + clip.h, dy + dh);
    if (x1 <= x0 || y1 <= y0) return;
    for (int py = y0; py < y1; ++py) {
        const int sy = std::min(sp.h - 1, ((py - dy) * sp.h) / dh);
        const uint8_t* srow = sp.rgba.data() + size_t(sy) * sp.w * 4;
        uint8_t* drow = frame->data() + size_t(py) * kScreenW * 4;
        for (int px = x0; px < x1; ++px) {
            int sx = std::min(sp.w - 1, ((px - dx) * sp.w) / dw);
            if (flip_x) sx = sp.w - 1 - sx;
            const uint8_t* s = srow + size_t(sx) * 4;
            const int a = (int(s[3]) * alpha) / 255;
            if (a == 0) continue;
            uint8_t* d = drow + size_t(px) * 4;
            if (a == 255) {
                d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
            } else {
                const int inv = 255 - a;
                d[0] = uint8_t((s[0] * a + d[0] * inv) / 255);
                d[1] = uint8_t((s[1] * a + d[1] * inv) / 255);
                d[2] = uint8_t((s[2] * a + d[2] * inv) / 255);
                d[3] = 255;
            }
        }
    }
}

void draw_text_centered(const FontRenderer* font, std::vector<uint8_t>* frame,
                        const std::string& text, int cx, int baseline,
                        float size, uint32_t rgb, uint32_t outline = 0x101828) {
    if (!font || !frame || text.empty()) return;
    const std::u16string u = to_u16(text);
    const int w = font->text_width(u, size, false, false, 0);
    font->rasterize_line(u, cx - w / 2, baseline, frame, kScreenW, kScreenH,
                         size, rgb, false, outline, false, 0);
}

void draw_text_left(const FontRenderer* font, std::vector<uint8_t>* frame,
                    const std::string& text, int x, int baseline,
                    float size, uint32_t rgb, uint32_t outline = 0x101828) {
    if (!font || !frame || text.empty()) return;
    const std::u16string u = to_u16(text);
    font->rasterize_line(u, x, baseline, frame, kScreenW, kScreenH,
                         size, rgb, false, outline, false, 0);
}

// Convert PC 800x600 coordinate into centered 960x720 (exact 1.2x scale).
constexpr int pc_to_screen_x(int px) { return kPlayX + (px * 6) / 5; }
constexpr int pc_to_screen_y(int py) { return (py * 6) / 5; }
inline int pc_to_screen_len(int len) { return (len * 6) / 5; }
inline int screen_to_pc_x(int sx) { return ((sx - kPlayX) * 5) / 6; }
inline int screen_to_pc_y(int sy) { return (sy * 5) / 6; }

// Use the same rounded edges for clipping and input at 1.2x scale.
constexpr Rect kJetScreenView{
    pc_to_screen_x(kJetView.x), pc_to_screen_y(kJetView.y),
    pc_to_screen_x(kJetView.x + kJetView.w) - pc_to_screen_x(kJetView.x),
    pc_to_screen_y(kJetView.y + kJetView.h) - pc_to_screen_y(kJetView.y)
};

void blit_sprite_pc(std::vector<uint8_t>* frame, const Sprite& sp,
                    int px, int py, uint8_t alpha = 255) {
    if (!sp.valid()) return;
    blit_sprite_scaled(frame, sp, pc_to_screen_x(px), pc_to_screen_y(py),
                       pc_to_screen_len(sp.w), pc_to_screen_len(sp.h), alpha);
}

void draw_button(const FontRenderer* font, std::vector<uint8_t>* frame,
                 const Rect& r, const std::string& label, bool active,
                 uint8_t bg_r, uint8_t bg_g, uint8_t bg_b, float font_sz = 20.0f) {
    const uint8_t ar = active ? uint8_t(std::min(255, bg_r + 36)) : bg_r;
    const uint8_t ag = active ? uint8_t(std::min(255, bg_g + 36)) : bg_g;
    const uint8_t ab = active ? uint8_t(std::min(255, bg_b + 36)) : bg_b;
    fill_rect(frame, r.x, r.y, r.w, r.h, ar, ag, ab, 232);
    stroke_rect(frame, r.x, r.y, r.w, r.h, 2,
                active ? 255 : 210, active ? 245 : 225, active ? 180 : 245, 255);
    draw_text_centered(font, frame, label, r.x + r.w / 2,
                       r.y + r.h / 2 + int(font_sz * 0.36f), font_sz, 0xFFFFFF);
}

int game_index(DcsvCircusPartyMinigame::Game g) {
    switch (g) {
    case DcsvCircusPartyMinigame::Game::JetCoaster: return 0;
    case DcsvCircusPartyMinigame::Game::ForestRun: return 1;
    case DcsvCircusPartyMinigame::Game::HorrorDoor: return 2;
    }
    return 0;
}

const char* game_title(DcsvCircusPartyMinigame::Game g) {
    switch (g) {
    case DcsvCircusPartyMinigame::Game::JetCoaster: return "JET COASTER";
    case DcsvCircusPartyMinigame::Game::ForestRun: return "FOREST FRUITS";
    case DcsvCircusPartyMinigame::Game::HorrorDoor: return "THE LOCKED DOOR";
    }
    return "CIRCUS PARTY";
}

constexpr int kJetQualify = 60;

// Exact PC (800x600) layout constants for Game 3 (/3: Akazu no Tobira / The Locked Door)
constexpr int kDoorTimeLimitMs = 300000; // 5 minutes (0x45ACB8 stage 0 = 300,000 ms)
constexpr int kDoorPedestalX[4] = {168, 248, 328, 408};
constexpr int kDoorPedestalY = 168;
constexpr int kDoorFloorX[4] = {152, 232, 312, 392};
constexpr int kDoorFloorY = 392;
constexpr Rect kDoorBtnConfirmPc{504, 168, 64, 64};
constexpr Rect kDoorBtnHistoryPc{532, 234, 88, 34};
constexpr Rect kDoorBtnHourglassPc{584, 168, 64, 64};
constexpr Rect kTitleBtnPc[3] = {
    {260, 336, 284, 46}, // GAME START
    {260, 403, 284, 46}, // HOW TO PLAY
    {260, 472, 284, 46}, // EXIT
};

const char* door_color_name(int id) {
    switch (id) {
    case 1: return "WHITE";
    case 2: return "RED";
    case 3: return "BLUE";
    case 4: return "GREEN";
    default: return "?";
    }
}

uint32_t door_color_rgb(int id) {
    switch (id) {
    case 1: return 0xF8FAFC;
    case 2: return 0xFF6B6B;
    case 3: return 0x60A5FA;
    case 4: return 0x4ADE80;
    default: return 0xCBD5E1;
    }
}

} // namespace

struct DcsvCircusPartyMinigame::Impl {
    enum class Phase {
        Idle,
        Title,
        HowToPlay,
        Ready,
        Playing,
        Result,
    };

    Tcd2Archive tcd;
    bool tcd_loaded = false;
    std::string save_path;
    PersistentState persist;

    Game cur_game = Game::JetCoaster;
    Phase phase = Phase::Idle;
    bool paused = false;
    bool finished = false;
    bool cleared_run = false;

    uint32_t rng = 0xC12C05u;
    uint32_t phase_ms = 0;
    uint32_t total_ms = 0;
    int time_left_ms = 0;
    int score = 0;
    int hits = 0;
    int misses = 0;

    // Audio queue
    std::vector<PcmRequest> audio_queue;
    bool stop_bgm_pending = false;

    // Loaded sprites
    Sprite sp_title;
    Sprite sp_h2p[2];
    int h2p_page = 0;
    Dc1HelpLang help_lang = Dc1HelpLang::En;
    Phase h2p_return = Phase::Title;
    Sprite sp_bg[2];

    // Shared title / overlay sprites from DATA.TCD
    std::array<Sprite, 3> sp_title_trg1;  // T_TRG01_1..3 (GAME START)
    std::array<Sprite, 2> sp_title_trg2;  // T_TRG02_1..2 (HOW TO PLAY)
    std::array<Sprite, 2> sp_title_trg3;  // T_TRG03_1..2 (EXIT)
    std::array<Sprite, 17> sp_ready_l;    // READY001..017
    std::array<Sprite, 17> sp_ready_r;    // READY001R..017R
    std::array<Sprite, 14> sp_go_l;       // GO_001A..014A
    std::array<Sprite, 14> sp_go_r;       // GO_001B..014B
    std::array<Sprite, 6> sp_over;        // OVER001..006 (TIME OVER)
    std::array<Sprite, 5> sp_clear;       // CLEAR_001..005
    std::array<Sprite, 6> sp_miss;        // MISS_001..006

    // Game 1 (/1 Jet Coaster) sprites
    std::array<Sprite, 12> jet_course;    // JET_COURSE000..330
    std::array<std::array<std::array<Sprite, 12>, 2>, 2> jet_riders;
    std::array<std::array<Sprite, 12>, 2> jet_ride;
    std::array<std::array<Sprite, 6>, 2> jet_fine;
    std::array<Sprite, 7> jet_zoom;
    std::array<Sprite, 6> jet_nice;
    std::array<Sprite, 4> jet_miss;
    std::array<std::array<Sprite, 8>, 4> jet_fireworks;
    std::array<Sprite, 10> jet_digits;

    // Game 2 (/2 Forest Fruits)
    std::array<Sprite, 20> ara_player, ara_miharu;
    std::array<std::array<Sprite, 7>, forest::KindCount> ara_objects;
    std::array<Sprite, forest::KindCount> ara_cursor;
    std::array<Sprite, 10> ara_food, ara_points, ara_digits, ara_seconds, ara_fraction;
    std::array<Sprite, 2> ara_jama;
    std::array<Sprite, 6> ara_time_over;
    std::vector<Sprite> ara_result;
    Sprite ara_minus, ara_dot;
    std::unique_ptr<forest::Round> forest_round;
    int forest_hover = -1;
    static constexpr uint32_t kForestOverMs = 3000;

    // Game 3 (/3 Akazu no Tobira — Mastermind / Hit & Blow) sprites
    Sprite door_flame_stage1;             // DOOR_FLAME01 (4 pedestals + 4 sealed boxes)
    Sprite door_flame_history;            // DOOR_FLAME02 (30-attempt full history screen)
    Sprite door_btn_enter;                // DOOR_ENTER01 (決定)
    Sprite door_btn_back;                 // DOOR_BACK01 (戻る)
    Sprite door_btn_recode;               // DOOR_RECODE01 (履歴)
    Sprite door_btn_give;                 // DOOR_GIVE01 (Give up?)
    std::array<Sprite, 8> door_uta_a;     // DOOR_UTA01..08 (64x64 statues)
    std::array<Sprite, 8> door_uta_b;     // DOOR_UTAB01..08 (32x32 sidebar icons)
    std::array<Sprite, 8> door_uta_c;     // DOOR_UTAC01..08 (16x16 full-history icons)
    std::array<Sprite, 10> door_num;      // FONT_NUMA00..09 (16x16 digits)
    Sprite door_time_full;                // DOOR_TIME000
    Sprite door_time_empty;               // DOOR_TIME011
    std::array<Sprite, 10> door_time_a;   // DOOR_TIME001A..010A
    std::array<Sprite, 10> door_time_b;   // DOOR_TIME001B..010B
    std::array<Sprite, 8> door_hurry;     // DOOR_FONTB00..07 ("Hurry up!")

    // --- Game 1: Jet Coaster Rail Photo Shoot (/1) ---
    std::vector<JetRail> jet_rail;
    JetMotion jet_motion;
    int jet_finish_segment = 0;
    int jet_duration_ms = 0;
    int jet_tick_ms = 0;
    int jet_target_taken = -1;
    int jet_miss_ms = 0;
    int jet_exit_px = 0;
    int jet_clear_ms = 0;
    struct JetZoom { JetPoint pos; bool foreground; int age_ms = -1; };
    std::vector<JetZoom> jet_zooms;
    struct JetPhoto { int points, age_ms; };
    std::vector<JetPhoto> jet_photos;
    struct JetBurst { JetPoint pos; int color, frame_ms, age_ms; };
    std::vector<JetBurst> jet_bursts;
    int jet_next_burst_ms = 0;
    std::array<PcmRequest, 3> jet_wheels;
    PcmRequest jet_rail_joint;
    int jet_wheel_band = -1;
    bool jet_joint_pending = false;

    // --- Game 3: Akazu no Tobira — Utamaru Hit & Blow Logic Puzzle (/3) ---
    struct DoorAttempt {
        std::array<int, 4> guess = {0, 0, 0, 0}; // statue IDs 1..4
        int hit = 0;
        int blow = 0;
    };
    enum class DoorOutcome { None, TimeOver, Miss, Clear };

    int title_selection = 0;                  // 0=START, 1=HOW TO PLAY, 2=EXIT
    bool title_focus_visible = true;
    int modal_selection = 0;
    bool help_language_focus = false;
    std::array<int, 4> door_secret = {1, 2, 3, 4};
    std::array<int, 4> door_pedestal = {0, 0, 0, 0}; // 0=empty, 1..4=statue ID
    std::array<int, 4> door_floor = {1, 2, 3, 4};    // floor home slots
    int door_held = 0;                       // 0=none, 1..4=currently held statue ID
    bool door_drag_moved = false;            // true if user dragged after picking up
    int door_pick_px = 0;                    // PC x/y where statue was picked up
    int door_pick_py = 0;
    int door_cursor_px = 400;                // live pointer in PC 800x600 space
    int door_cursor_py = 300;
    int door_kbd_slot = 0;                   // keyboard/D-pad slot focus 0..3
    int door_elapsed_ms = 0;                 // 0..kDoorTimeLimitMs
    int door_last_step = -1;                 // 0..9 hourglass step tracker
    int door_hurry_ms = 0;                   // >0 while "Hurry up!" animates
    bool door_history_open = false;          // true when viewing 30-attempt DOOR_FLAME02
    int door_giveup_arm_ms = 0;              // >0 when Give Up? confirmation is armed
    DoorOutcome door_outcome = DoorOutcome::None;
    int door_outcome_ms = 0;
    std::vector<DoorAttempt> door_history;

    // Touch button rects (top-left x<160, y<230 stays clear of Android pills!)
    Rect rc_pause{1136, 20, 124, 52};
    Rect rc_title_exit{1136, 20, 124, 52};
    Rect rc_h2p_next{540, 628, 200, 56};
    Rect rc_door_help_margin{14, 634, 132, 56};
    Rect rc_door_menu_up{1144, 290, 112, 72};
    Rect rc_door_menu_down{1144, 376, 112, 72};
    Rect rc_door_menu_ok{1144, 472, 112, 84};
    Rect rc_door_clear_margin{1134, 558, 132, 56};
    Rect rc_door_confirm_margin{1134, 634, 132, 56};

    // How-to-Play overlay controls for Game 3 (inside play window + bottom margin)
    Rect rc_h2p_lang{342, 194, 140, 42};
    Rect rc_h2p_nav{780, 194, 152, 42};
    Rect rc_h2p_close{546, 654, 188, 46};
    Rect rc_h2p_lang_full{kPlayX + 42, 40, 152, 46};

    Rect rc_modal_primary{470, 412, 340, 58};
    Rect rc_modal_secondary{470, 486, 340, 58};
    Rect rc_modal_tertiary{470, 560, 340, 50};

    Rect rc_act_primary{1130, 468, 136, 112};
    Rect rc_jet_zoom{(kPlayX - rc_act_primary.w) / 2, rc_act_primary.y, rc_act_primary.w, rc_act_primary.h};

    uint32_t next_rand() {
        rng = rng * 1664525u + 1013904223u;
        return rng;
    }

    int rand_range(int lo, int hi) {
        if (hi <= lo) return lo;
        return lo + int(next_rand() % uint32_t(hi - lo + 1));
    }

    void queue_se(const std::string& name, bool loop = false, bool is_bgm = false,
                  PcmRequest::Effect effect = PcmRequest::Effect::Auto) {
        if (!tcd_loaded) return;
        PcmRequest req;
        if (tcd.decode_se(name, &req, loop, is_bgm)) {
            req.effect = effect;
            audio_queue.push_back(std::move(req));
        }
    }

    void queue_game_bgm() {
        switch (cur_game) {
        case Game::JetCoaster: queue_se("0X_BGM_COURSE", true, true); break;
        case Game::ForestRun:  queue_se("0X_BGM_FOREST", true, true); break;
        case Game::HorrorDoor: queue_se("0X_BGM_HORROR", true, true); break;
        }
    }

    void enter_title() {
        phase = Phase::Title;
        phase_ms = 0;
        title_selection = 0;
        title_focus_visible = cur_game == Game::HorrorDoor;
        queue_game_bgm();
    }

    static std::string fmt2(const char* prefix, int n) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%s%02d", prefix, n);
        return std::string(buf);
    }

    static std::string fmt3(const char* prefix, int n, const char* suffix = "") {
        char buf[40];
        std::snprintf(buf, sizeof(buf), "%s%03d%s", prefix, n, suffix);
        return std::string(buf);
    }

    void load_door_assets() {
        tcd.decode_spd8("TITLE03", &sp_title);
        tcd.decode_spd8("H2P03", &sp_h2p[0]);
        tcd.decode_spd8("H2P04", &sp_h2p[1]);
        tcd.decode_spd8("DOOR_FLAME", &sp_bg[0]);
        tcd.decode_spd8("DOOR_FLAME01", &door_flame_stage1);
        tcd.decode_spd8("DOOR_FLAME02", &door_flame_history);
        tcd.decode_spd8("DOOR_ENTER01", &door_btn_enter);
        tcd.decode_spd8("DOOR_BACK01", &door_btn_back);
        tcd.decode_spd8("DOOR_RECODE01", &door_btn_recode);
        tcd.decode_spd8("DOOR_GIVE01", &door_btn_give);
        tcd.decode_spd8("DOOR_TIME000", &door_time_full);
        tcd.decode_spd8("DOOR_TIME011", &door_time_empty);
        for (int i = 0; i < 10; ++i) {
            tcd.decode_spd8(fmt3("DOOR_TIME", i + 1, "A"), &door_time_a[i]);
            tcd.decode_spd8(fmt3("DOOR_TIME", i + 1, "B"), &door_time_b[i]);
            tcd.decode_spd8(fmt2("FONT_NUMA", i), &door_num[i]);
        }
        for (int i = 0; i < 8; ++i) {
            tcd.decode_spd8(fmt2("DOOR_UTA", i + 1), &door_uta_a[i]);
            tcd.decode_spd8(fmt2("DOOR_UTAB", i + 1), &door_uta_b[i]);
            tcd.decode_spd8(fmt2("DOOR_UTAC", i + 1), &door_uta_c[i]);
            tcd.decode_spd8(fmt2("DOOR_FONTB", i), &door_hurry[i]);
        }
    }

    void load_title_animations() {
        for (int i = 0; i < 3; ++i) {
            tcd.decode_spd8("T_TRG01_" + std::to_string(i + 1), &sp_title_trg1[i]);
        }
        for (int i = 0; i < 2; ++i) {
            tcd.decode_spd8("T_TRG02_" + std::to_string(i + 1), &sp_title_trg2[i]);
            tcd.decode_spd8("T_TRG03_" + std::to_string(i + 1), &sp_title_trg3[i]);
        }
        for (int i = 0; i < 17; ++i) {
            tcd.decode_spd8(fmt3("READY", i + 1), &sp_ready_l[i]);
            tcd.decode_spd8(fmt3("READY", i + 1, "R"), &sp_ready_r[i]);
        }
        for (int i = 0; i < 14; ++i) {
            tcd.decode_spd8(fmt3("GO_", i + 1, "A"), &sp_go_l[i]);
            tcd.decode_spd8(fmt3("GO_", i + 1, "B"), &sp_go_r[i]);
        }
        for (int i = 0; i < 6; ++i) {
            tcd.decode_spd8(fmt3("OVER", i + 1), &sp_over[i]);
            tcd.decode_spd8(fmt3("MISS_", i + 1), &sp_miss[i]);
        }
        for (int i = 0; i < 5; ++i) {
            tcd.decode_spd8(fmt3("CLEAR_", i + 1), &sp_clear[i]);
        }
    }

    void load_jet_assets() {
        constexpr const char* wheels[] = {"02_LOW_SPEED", "03_MID_SPEED", "04_HIGH_SPEED"};
        for (int i = 0; i < 3; ++i) {
            tcd.decode_se(wheels[i], &jet_wheels[i], true, false);
            jet_wheels[i].effect = PcmRequest::Effect::Wheels;
        }
        tcd.decode_se("05_METAL", &jet_rail_joint, false, false);
        jet_rail_joint.effect = PcmRequest::Effect::RailJoint;
        tcd.decode_spd8("TITLE01", &sp_title);
        tcd.decode_spd8("H2P01", &sp_h2p[0]);
        tcd.decode_spd8("JET_FLAME", &sp_bg[0]);
        tcd.decode_spd8("JET_BG", &sp_bg[1]);
        for (int i = 0; i < 12; ++i) {
            tcd.decode_spd8(fmt3("JET_COURSE", i * 30), &jet_course[i]);
            tcd.decode_spd8(fmt2("JET_RIDE01_", i), &jet_ride[0][i]);
            tcd.decode_spd8(fmt2("JET_RIDE02_", i), &jet_ride[1][i]);
            tcd.decode_spd8(fmt2("JET_CHRE00_", i), &jet_riders[0][0][i]);
            tcd.decode_spd8(fmt2("JET_CHRE01_", i), &jet_riders[0][1][i]);
            tcd.decode_spd8(fmt2("JET_CHRA00_", i), &jet_riders[1][0][i]);
            tcd.decode_spd8(fmt2("JET_CHRA01_", i), &jet_riders[1][1][i]);
        }
        constexpr const char* angle[] = {"00", "150", "120", "90", "60", "30"};
        for (int i = 0; i < 6; ++i) {
            tcd.decode_spd8(std::string("JET_FINE_N") + angle[i], &jet_fine[0][i]);
            tcd.decode_spd8(std::string("JET_FINE_Z") + angle[i], &jet_fine[1][i]);
            tcd.decode_spd8(fmt2("JET_FONT_N", i + 1), &jet_nice[i]);
        }
        for (int i = 0; i < 4; ++i) {
            tcd.decode_spd8(fmt2("JET_FONT_M", i + 1), &jet_miss[i]);
        }
        constexpr const char* colors[] = {"JET_HANAB", "JET_HANAG", "JET_HANAP", "JET_HANAY"};
        for (int color = 0; color < 4; ++color) {
            for (int i = 0; i < 8; ++i)
                tcd.decode_spd8(fmt2(colors[color], i + 1), &jet_fireworks[color][i]);
        }
        for (int i = 0; i < 10; ++i) tcd.decode_spd8(fmt2("MAIN_SCORE", i), &jet_digits[i]);
        for (int i = 0; i < 7; ++i) tcd.decode_spd8(fmt2("JET_ZOOM", i), &jet_zoom[i]);
    }

    void load_forest_assets() {
        tcd.decode_spd8("TITLE02", &sp_title);
        tcd.decode_spd8("H2P02", &sp_h2p[0]);
        tcd.decode_spd8("ARA_FLAME2", &sp_bg[0]);
        tcd.decode_spd8("ARA_FLAME", &sp_bg[1]);
        const std::string prefix = "ARA_CHR";
        for (int i = 0; i < 20; ++i) {
            tcd.decode_spd8(fmt2((prefix + char('A' + i / 5)).c_str(), i % 5 + 1), &ara_player[i]);
            tcd.decode_spd8(fmt2((prefix + char('I' + i / 5)).c_str(), i % 5 + 1), &ara_miharu[i]);
        }
        constexpr const char* names[] = {"ARA_TREE02", "ARA_TREE01", "ARA_GRASS02", "ARA_GRASS01",
                                         "ARA_RIVER01", "ARA_LAKE01"};
        constexpr const char* suffix[] = {"", "B", "C", "R1", "R2", "R3", "Z"};
        constexpr int cursors[] = {2, 1, 4, 3, 6, 5};
        for (int i = 0; i < forest::KindCount; ++i) {
            for (int j = 0; j < 7; ++j) {
                if (i >= forest::River && (j == 1 || j == 2)) continue;
                tcd.decode_spd8(std::string(names[i]) + suffix[j], &ara_objects[i][j]);
            }
            tcd.decode_spd8(fmt2("ARA_CURSOR", cursors[i]), &ara_cursor[i]);
            tcd.decode_spd8(fmt2("DOOR_FONTC", i + 1), &ara_time_over[i]);
        }
        for (int i = 0; i < 10; ++i) {
            tcd.decode_spd8(fmt2("ARA_FOODB", forest::kFood[i]), &ara_food[i]);
            const int pts = forest::kPoints[i];
            tcd.decode_spd8(std::string(pts < 0 ? "ARE_SCO_" : "ARE_SCO") + std::to_string(std::abs(pts)),
                            &ara_points[i]);
            tcd.decode_spd8(fmt2("MAIN_SCOB", i), &ara_digits[i]);
            tcd.decode_spd8(fmt2("MAIN_TIME", i), &ara_seconds[i]);
            tcd.decode_spd8(fmt2("MAIN_TIMEB", i), &ara_fraction[i]);
        }
        tcd.decode_spd8("MAIN_SCOB_", &ara_minus);
        tcd.decode_spd8("MAIN_TIME_", &ara_dot);
        for (int i = 0; i < 2; ++i) tcd.decode_spd8(fmt2("ARA_JAMA", i + 1), &ara_jama[i]);
    }

    int forest_result_frames() const {
        const int other = forest_round->rival_score;
        return score > other ? 12 : score == other ? 9 : 10;
    }

    uint32_t forest_title_ms() const {
        return kForestOverMs + (forest_result_frames() - 1) * 100 + 3000 + 300;
    }

    void load_forest_result() {
        const int other = forest_round->rival_score;
        const char* prefix = score > other ? "MAIN_WIN" : score == other ? "MAIN_DRAW" : "MAIN_LOSE";
        ara_result.resize(forest_result_frames());
        for (int i = 0; i < int(ara_result.size()); ++i)
            tcd.decode_spd8(fmt3(prefix, i + 1), &ara_result[i]);
    }

    void load_game_assets() {
        sp_title = {};
        sp_h2p[0] = {};
        sp_h2p[1] = {};
        sp_bg[0] = {};
        sp_bg[1] = {};
        if (!tcd_loaded) return;

        load_title_animations();
        switch (cur_game) {
        case Game::JetCoaster:
            load_jet_assets();
            break;

        case Game::ForestRun:
            load_forest_assets();
            break;

        case Game::HorrorDoor:
            load_door_assets();
            break;
        }
    }

    bool load_jet_rail(std::string_view table) {
        jet_rail.assign(kJetStart + 1, {});
        for (int i = 0; i <= kJetStart; ++i) {
            jet_rail[i].origin.x = (i - kJetStart) * kJetLength;
            jet_rail[i].tile.x = (i - kJetStart) * 64;
        }
        JetPoint origin{kJetLength, 0};
        while (!table.empty()) {
            const auto end = table.find('\n');
            auto line = table.substr(0, end);
            table.remove_prefix(end == table.npos ? table.size() : end + 1);
            if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
            if (line.empty() || line.front() == '/') continue;
            JetRail rail;
            rail.speed = jet_rail.back().speed;
            if (!parse_jet_rail(line, rail)) return false;
            rail.origin = origin;
            // The first data tile starts 64 pixels after tile 5. Travel uses 63.
            rail.tile = origin + kJetPivot[rail.direction] + JetPoint{1, 0};
            jet_rail.push_back(rail);
            if (rail.kind == 2) jet_zooms.push_back({rail.tile + kJetZoomOffset[rail.direction], rail.foreground});
            origin = origin + kJetStep[rail.direction];
        }
        // The last row is the exit marker. Keep five extra tiles visible on the right.
        jet_finish_segment = int(jet_rail.size()) - 1;
        if (jet_finish_segment <= kJetStart) return false;
        for (int i = 0; i < 5; ++i) {
            const JetPoint tile = jet_rail.back().tile + JetPoint{64, 0};
            jet_rail.push_back({0, 0, jet_rail.back().speed, false, origin, tile});
            origin.x += kJetLength;
        }
        jet_duration_ms = 0;
        for (JetMotion m; m.front() < jet_finish_segment; m.advance(jet_rail))
            jet_duration_ms += kJetTickMs;
        return true;
    }

    void begin_gameplay() {
        // Keep the READY cue clear and start the round's loop at GO.
        if (phase == Phase::Title && cur_game != Game::HorrorDoor) stop_bgm_pending = true;
        phase = Phase::Ready;
        phase_ms = 0;
        paused = false;
        score = 0;
        hits = 0;
        misses = 0;
        cleared_run = false;

        switch (cur_game) {
        case Game::JetCoaster:
            time_left_ms = jet_duration_ms;
            total_ms = 0;
            jet_motion = {};
            jet_tick_ms = 0;
            jet_target_taken = -1;
            for (auto& zoom : jet_zooms) zoom.age_ms = -1;
            jet_photos.clear();
            jet_bursts.clear();
            jet_next_burst_ms = 0;
            jet_miss_ms = jet_exit_px = jet_clear_ms = 0;
            jet_joint_pending = false;
            break;

        case Game::ForestRun:
            time_left_ms = forest::kTicks * forest::kTickMs;
            forest_round = std::make_unique<forest::Round>(rng);
            next_rand();
            forest_hover = -1;
            break;

        case Game::HorrorDoor:
            time_left_ms = kDoorTimeLimitMs;
            setup_door_game();
            queue_game_bgm();
            break;
        }
        if (cur_game == Game::HorrorDoor) queue_se("0X_GAMESTART");
    }

    void finish_gameplay() {
        phase = Phase::Result;
        modal_selection = 0;
        phase_ms = 0;
        paused = false;
        stop_bgm_pending = true;

        switch (cur_game) {
        case Game::HorrorDoor: cleared_run = door_outcome == DoorOutcome::Clear; break;
        case Game::ForestRun: cleared_run = score > forest_round->rival_score; break;
        case Game::JetCoaster: cleared_run = score >= kJetQualify; break;
        }

        const int idx = game_index(cur_game);
        if (cleared_run) persist.cleared[idx] = true;
        if (cur_game == Game::JetCoaster) queue_se(cleared_run ? "17_GAMECLEAR" : "0X_GAMEOVER");
        if (score > persist.high_score[idx]) {
            persist.high_score[idx] = score;
        }
        save_persistent_state(save_path, persist);
    }

    // -----------------------------------------------------------------------
    // Game 1 (/1): Jet Coaster Rail Photo Shoot
    // -----------------------------------------------------------------------
    bool jet_accepts_photos() const {
        return phase == Phase::Playing && !paused && jet_motion.front() < jet_finish_segment;
    }

    int jet_wheel_sound() const {
        if (!jet_accepts_photos()) return -1;
        const int speed = jet_rail[jet_motion.segment].speed;
        const int band = speed <= 4000 ? 0 : (speed <= 6000 ? 1 : 2);
        return jet_wheels[band].pcm.empty() ? -1 : band;
    }

    bool take_jet_track_audio(PcmRequest& out) {
        const int band = jet_wheel_sound();
        if (band != jet_wheel_band) {
            jet_wheel_band = band;
            if (band >= 0) out = jet_wheels[band];
            else {
                out = {};
                out.effect = PcmRequest::Effect::StopWheels;
            }
            return true;
        }
        if (!jet_joint_pending) return false;
        jet_joint_pending = false;
        if (!jet_accepts_photos() || jet_rail_joint.pcm.empty()) return false;
        out = jet_rail_joint;
        return true;
    }

    void photograph_jet_target(int button) {
        if (!jet_accepts_photos()) return;
        const int front = jet_motion.front();
        if (front == jet_target_taken || jet_rail[front].kind != button) {
            ++misses;
            score = std::max(0, score - 1);
            jet_miss_ms = kJetMissMs;
            queue_se("08_MISS", false, false, PcmRequest::Effect::Photo);
            return;
        }
        jet_target_taken = front;
        ++hits;
        jet_photos.push_back({button, 0});
        queue_se("07_SUCCESS", false, false, PcmRequest::Effect::Photo);
    }

    void update_jet_feedback(int ms) {
        jet_miss_ms = std::max(0, jet_miss_ms - ms);
        for (auto& photo : jet_photos) photo.age_ms += ms;
        while (!jet_photos.empty() && jet_photos.front().age_ms >= kJetNiceMs) {
            score += jet_photos.front().points;
            jet_photos.erase(jet_photos.begin());
        }
    }

    void tick_jet_zooms() {
        const JetPoint scroll = jet_motion.scroll(jet_rail);
        for (auto& zoom : jet_zooms) {
            const JetPoint p = zoom.pos + scroll;
            if (!kJetVisible128.contains(p.x, p.y)) zoom.age_ms = -1;
            else zoom.age_ms = zoom.age_ms < 0 ? 0 : zoom.age_ms + kJetTickMs;
        }
    }

    void tick_jet_fireworks() {
        jet_clear_ms += kJetTickMs;
        if (jet_clear_ms >= kJetFireworksMs) {
            jet_bursts.clear();
            finish_gameplay();
            return;
        }
        for (auto& b : jet_bursts) b.age_ms += kJetTickMs;
        jet_bursts.erase(std::remove_if(jet_bursts.begin(), jet_bursts.end(),
            [](const JetBurst& b) { return b.age_ms >= 8 * b.frame_ms; }), jet_bursts.end());
        if (jet_clear_ms < jet_next_burst_ms) return;
        const int count = jet_next_burst_ms == 0 ? rand_range(3, 6) : rand_range(1, 3);
        constexpr int frame_ms[] = {120, 100, 150};
        for (int i = 0; i < count && jet_bursts.size() < 16; ++i) {
            const JetPoint p{rand_range(144, 528), rand_range(152, 312)};
            jet_bursts.push_back({p, int(next_rand() >> 30), frame_ms[rand_range(0, 2)], 0});
        }
        jet_next_burst_ms = jet_clear_ms + rand_range(100, 300);
        queue_se("0X_FIREWORKS");
    }

    void tick_jet_finish() {
        if (jet_motion.cars[1].x + jet_exit_px < kJetView.x + kJetView.w - 1) {
            jet_exit_px += jet_motion.travel(jet_rail[jet_motion.segment].speed);
            for (int& age : jet_motion.pose_ms) age += kJetTickMs;
            return;
        }
        if (!jet_photos.empty()) return;
        if (score < kJetBonus) {
            finish_gameplay();
            return;
        }
        tick_jet_fireworks();
    }

    void update_jet(int dt_ms) {
        while (dt_ms > 0 && phase == Phase::Playing) {
            const int step = std::min(dt_ms, kJetTickMs - jet_tick_ms);
            update_jet_feedback(step);
            dt_ms -= step;
            jet_tick_ms += step;
            if (jet_tick_ms < kJetTickMs) return;
            jet_tick_ms = 0;
            if (jet_motion.front() >= jet_finish_segment) {
                tick_jet_finish();
                continue;
            }
            const int previous = jet_motion.segment;
            jet_motion.tick(jet_rail);
            // Multiple crossings in one host update would restart the same channel.
            if (jet_motion.segment != previous) jet_joint_pending = true;
            if (jet_motion.front() >= jet_finish_segment) stop_bgm_pending = true;
            tick_jet_zooms();
            time_left_ms -= kJetTickMs;
        }
    }

    void click_forest(int id) {
        auto& f = *forest_round;
        forest_hover = id;
        if (id < 0 || f.player.walking()) return;
        f.click(id);
        if (f.player.walking()) return queue_se("09_RUN");
        if (f.score == score) return;
        constexpr const char* sound[] = {"10_WOOD_ATTACK_01", "10_WOOD_ATTACK_02", "11_GRASS_ATTACK_01",
                                         "11_GRASS_ATTACK_01", "12_WATER", "12_WATER"};
        queue_se(sound[f.spots[id].kind]);
        queue_se(f.score > score ? "14_GET" : "0X_BAD");
        score = f.score;
    }

    void handle_forest_key(Dc2dmMinigame::Key key) {
        using K = Dc2dmMinigame::Key;
        auto& f = *forest_round;
        if (key == K::Accept) {
            if (forest_hover < 0) forest_hover = f.player.current < 0 ? 0 : f.player.current;
            return click_forest(forest_hover);
        }
        const int dx = (key == K::Right || key == K::Next) - (key == K::Left || key == K::Previous);
        const int dy = (key == K::Down) - (key == K::Up);
        if (!dx && !dy) return;
        const int cell = forest_hover < 0 ? 5 : f.spots[forest_hover].cell;
        for (int i = 1; i <= forest::kCells; ++i) {
            const int next = (cell + i * (dx + dy * 4) + forest::kCells * 4) % forest::kCells;
            if (f.cells[next] < 0) continue;
            forest_hover = f.cells[next];
            return;
        }
    }

    void update_forest() {
        auto& f = *forest_round;
        const int elapsed = std::min(forest::kTicks, int(phase_ms) / forest::kTickMs);
        while (f.ticks < elapsed) {
            f.tick();
            if (f.jam == 30) queue_se("0X_JAM");
        }
        time_left_ms = (forest::kTicks - f.ticks) * forest::kTickMs;
        if (time_left_ms > 0) return;
        const int excess = int(phase_ms) - forest::kTicks * forest::kTickMs;
        finish_gameplay();
        phase_ms = excess;
        if (tcd_loaded) load_forest_result();
    }

    void return_to_forest_title() {
        ara_result.clear();
        forest_round.reset();
        enter_title();
    }

    void update_forest_result(uint32_t dt) {
        if (phase_ms >= kForestOverMs && phase_ms - dt < kForestOverMs)
            queue_se(cleared_run ? "17_GAMECLEAR" : "0X_GAMEOVER");
        if (phase_ms >= forest_title_ms()) return_to_forest_title();
    }

    // -----------------------------------------------------------------------
    // Game 3 (/3): Akazu no Tobira (The Locked Door) — Utamaru Hit & Blow!
    // Matches CIRCUS.exe /3 (0x4130E0..0x4150EB) & dc1svminigame.mp4:
    // - 4 colored Utamaru statues (1=White, 2=Red, 3=Blue, 4=Green)
    // - Secret = unique random permutation of {1,2,3,4}
    // - Drag & drop (or tap) statues onto the 4 top pedestals, press 決定
    // - HIT = right color & right slot; BLOW = right color, wrong slot
    // - 3-row live sidebar history + 30-attempt full history screen (履歴 / 戻る)
    // - 10-step hourglass timer (300s), "Hurry up!" at 80% (60s left),
    //   Give Up? over hourglass -> TIME OVER -> ミス！, 4 HIT -> CLEAR!
    // -----------------------------------------------------------------------
    void setup_door_game() {
        door_history.clear();
        door_held = 0;
        door_drag_moved = false;
        door_kbd_slot = 0;
        door_elapsed_ms = 0;
        door_last_step = -1;
        door_hurry_ms = 0;
        door_history_open = false;
        door_giveup_arm_ms = 0;
        door_outcome = DoorOutcome::None;
        door_outcome_ms = 0;
        door_reset_board_to_floor();

        // Fisher-Yates shuffle for unique permutation of {1, 2, 3, 4} (matches 0x4135B0)
        door_secret = {1, 2, 3, 4};
        for (int i = 3; i > 0; --i) {
            const int j = rand_range(0, i);
            std::swap(door_secret[i], door_secret[j]);
        }
    }

    void door_reset_board_to_floor() {
        door_pedestal = {0, 0, 0, 0};
        door_floor = {1, 2, 3, 4};
        door_held = 0;
        door_drag_moved = false;
    }

    bool door_all_placed() const {
        for (int i = 0; i < 4; ++i) {
            if (door_pedestal[i] == 0) return false;
        }
        return true;
    }

    void door_return_held() {
        if (door_held < 1 || door_held > 4) return;
        door_floor[door_held - 1] = door_held;
        door_held = 0;
        door_drag_moved = false;
    }

    int door_hit_pedestal(int px, int py) const {
        for (int i = 0; i < 4; ++i) {
            if (px >= kDoorPedestalX[i] && px < kDoorPedestalX[i] + 64 &&
                py >= kDoorPedestalY && py < kDoorPedestalY + 64) {
                return i;
            }
        }
        return -1;
    }

    int door_hit_floor(int px, int py) const {
        for (int i = 0; i < 4; ++i) {
            if (px >= kDoorFloorX[i] && px < kDoorFloorX[i] + 64 &&
                py >= kDoorFloorY && py < kDoorFloorY + 64) {
                return i;
            }
        }
        return -1;
    }

    void door_place_or_swap_pedestal(int slot, bool from_drag_release) {
        if (slot < 0 || slot >= 4 || door_held == 0) return;
        const int prev = door_pedestal[slot];
        door_pedestal[slot] = door_held;
        queue_se("16_DOWN_01");
        if (prev != 0) {
            if (from_drag_release) {
                door_floor[prev - 1] = prev;
                door_held = 0;
            } else {
                door_held = prev;
            }
        } else {
            door_held = 0;
        }
        door_drag_moved = false;
    }

    void door_submit_guess() {
        if (door_outcome != DoorOutcome::None || door_held != 0 || !door_all_placed()) return;
        int hit = 0;
        int blow = 0;
        for (int i = 0; i < 4; ++i) {
            if (door_pedestal[i] == door_secret[i]) {
                ++hit;
                continue;
            }
            for (int j = 0; j < 4; ++j) {
                if (door_pedestal[i] == door_secret[j]) {
                    ++blow;
                    break;
                }
            }
        }

        if (door_history.size() >= 99) {
            door_history.back() = DoorAttempt{door_pedestal, hit, blow};
        } else {
            door_history.push_back(DoorAttempt{door_pedestal, hit, blow});
        }
        hits = hit;

        if (hit == 4) {
            const int tries = int(door_history.size());
            const int rem_s = std::max(0, (kDoorTimeLimitMs - door_elapsed_ms) / 1000);
            score = std::max(1000, 10000 - (tries - 1) * 450 + rem_s * 12);
            door_outcome = DoorOutcome::Clear;
            door_outcome_ms = 0;
            door_history_open = false;
            door_giveup_arm_ms = 0;
            stop_bgm_pending = true;
            queue_se("17_GAMECLEAR");
            return;
        }

        // Wrong guess: reset statues back to floor (matches CIRCUS.exe 0x413832..0x4138F2)
        door_reset_board_to_floor();
        queue_se(hit > 0 ? "16_DOWN_01" : "08_MISS_02");
    }

    void door_trigger_timeout() {
        if (door_outcome != DoorOutcome::None) return;
        door_elapsed_ms = kDoorTimeLimitMs;
        time_left_ms = 0;
        door_held = 0;
        door_history_open = false;
        door_giveup_arm_ms = 0;
        door_outcome = DoorOutcome::TimeOver;
        door_outcome_ms = 0;
        stop_bgm_pending = true;
    }

    void update_door(uint32_t dt_ms) {
        if (door_outcome != DoorOutcome::None) {
            door_outcome_ms += int(dt_ms);
            if (door_outcome == DoorOutcome::TimeOver && door_outcome_ms >= 1100) {
                door_outcome = DoorOutcome::Miss;
                door_outcome_ms = 0;
                queue_se("08_MISS");
            } else if (door_outcome == DoorOutcome::Miss && door_outcome_ms >= 1400) {
                finish_gameplay();
            } else if (door_outcome == DoorOutcome::Clear && door_outcome_ms >= 1600) {
                finish_gameplay();
            }
            return;
        }

        if (door_hurry_ms > 0) door_hurry_ms = std::max(0, door_hurry_ms - int(dt_ms));
        if (door_giveup_arm_ms > 0) door_giveup_arm_ms = std::max(0, door_giveup_arm_ms - int(dt_ms));

        door_elapsed_ms = std::min(kDoorTimeLimitMs, door_elapsed_ms + int(dt_ms));
        time_left_ms = std::max(0, kDoorTimeLimitMs - door_elapsed_ms);

        // 10 hourglass steps (matches 0x413130..0x413255)
        const int step_ms = kDoorTimeLimitMs / 10;
        int step = -1;
        for (int s = 9; s >= 0; --s) {
            if (door_elapsed_ms >= (s + 1) * step_ms) {
                step = s;
                break;
            }
        }
        if (step >= 0 && step != door_last_step) {
            door_last_step = step;
            if (step == 7) {
                door_hurry_ms = 2400;
                queue_se("0X_HARRYUP");
            } else if (step == 9) {
                door_trigger_timeout();
            }
        }
    }

    void open_help() {
        h2p_page = 0;
        help_language_focus = false;
        h2p_return = phase;
        help_lang = dc1_help_initial_lang(sp_h2p[0].valid());
        phase = Phase::HowToPlay;
    }

    void move_title_selection(int step) {
        title_selection = (title_selection + step + 3) % 3;
        title_focus_visible = true;
    }

    void hover_title(int x, int y) {
        const int px = screen_to_pc_x(x), py = screen_to_pc_y(y);
        for (int i = 0; i < 3; ++i) {
            if (!kTitleBtnPc[i].contains(px, py)) continue;
            title_selection = i;
            title_focus_visible = true;
            return;
        }
        if (cur_game != Game::HorrorDoor && x >= kPlayX && x < kPlayX + kPlayW) {
            title_selection = 0;
            title_focus_visible = false;
        }
    }

    void confirm_title_selection() {
        if (title_selection == 0) {
            begin_gameplay();
        } else if (title_selection == 1) {
            open_help();
            queue_se("15_PIC_02");
        } else {
            stop_bgm_pending = true;
            finished = true;
            phase = Phase::Idle;
        }
    }

    void handle_title_down(int x, int y) {
        if (rc_title_exit.contains(x, y)) {
            stop_bgm_pending = true;
            finished = true;
            phase = Phase::Idle;
            return;
        }
        if (rc_door_menu_up.contains(x, y)) {
            move_title_selection(-1);
            queue_se("15_PIC_02");
            return;
        }
        if (rc_door_menu_down.contains(x, y)) {
            move_title_selection(1);
            queue_se("15_PIC_02");
            return;
        }
        if (rc_door_menu_ok.contains(x, y)) {
            confirm_title_selection();
            return;
        }
        const int px = screen_to_pc_x(x);
        const int py = screen_to_pc_y(y);
        for (int i = 0; i < 3; ++i) {
            if (!kTitleBtnPc[i].contains(px, py)) continue;
            title_selection = i;
            title_focus_visible = true;
            confirm_title_selection();
            return;
        }
        if (rc_door_help_margin.contains(x, y)) {
            open_help();
            queue_se("15_PIC_02");
        }
    }

    void handle_door_h2p_down(int x, int y) {
        const bool has_toggle = dc1_help_has_toggle(sp_h2p[0].valid());
        if (has_toggle && rc_h2p_lang.contains(x, y)) {
            help_lang = dc1_help_toggle_lang(help_lang, sp_h2p[0].valid());
            queue_se("15_PIC_02");
            return;
        }
        if (rc_h2p_nav.contains(x, y)) {
            h2p_page = (h2p_page == 0) ? 1 : 0;
            queue_se("15_PIC_02");
            return;
        }
        if (rc_h2p_close.contains(x, y) || rc_h2p_next.contains(x, y)) {
            phase = h2p_return;
            queue_se("15_PIC_02");
            return;
        }
        if (x >= kScreenW / 2 && h2p_page == 0) {
            h2p_page = 1;
            queue_se("15_PIC_02");
        } else if (x < kScreenW / 2 && h2p_page == 1) {
            h2p_page = 0;
            queue_se("15_PIC_02");
        }
    }

    void handle_door_play_down(int x, int y) {
        if (door_outcome != DoorOutcome::None) return;

        if (rc_door_help_margin.contains(x, y)) {
            door_return_held();
            open_help();
            queue_se("15_PIC_02");
            return;
        }
        if (!door_history_open && rc_door_clear_margin.contains(x, y)) {
            door_reset_board_to_floor();
            queue_se("15_PIC_02");
            return;
        }
        if (!door_history_open && rc_door_confirm_margin.contains(x, y)) {
            door_submit_guess();
            return;
        }

        const int px = screen_to_pc_x(x);
        const int py = screen_to_pc_y(y);
        door_cursor_px = px;
        door_cursor_py = py;

        // Full History view (DOOR_FLAME02): only Back (戻る) and Hourglass work
        if (door_history_open) {
            if (kDoorBtnConfirmPc.contains(px, py)) {
                door_history_open = false;
                door_giveup_arm_ms = 0;
                queue_se("15_PIC_02");
            }
            return;
        }

        // Hourglass / Give Up button (2-tap confirm on touch)
        if (kDoorBtnHourglassPc.contains(px, py) && door_held == 0) {
            if (door_giveup_arm_ms > 0) {
                door_trigger_timeout();
            } else {
                door_giveup_arm_ms = 3500;
                queue_se("15_PIC_02");
            }
            return;
        }
        door_giveup_arm_ms = 0;

        // Confirm (決定) button
        if (kDoorBtnConfirmPc.contains(px, py) && door_held == 0) {
            door_submit_guess();
            return;
        }

        // History (履歴) button (enabled after >= 1 attempt)
        if (kDoorBtnHistoryPc.contains(px, py) && door_held == 0 && !door_history.empty()) {
            door_history_open = true;
            queue_se("15_PIC_02");
            return;
        }

        // Pedestal interaction (0..3)
        const int ped = door_hit_pedestal(px, py);
        if (ped >= 0) {
            if (door_held != 0) {
                door_place_or_swap_pedestal(ped, false);
            } else if (door_pedestal[ped] != 0) {
                door_held = door_pedestal[ped];
                door_pedestal[ped] = 0;
                door_pick_px = px;
                door_pick_py = py;
                door_drag_moved = false;
                queue_se("15_PIC_02");
            }
            return;
        }

        // Floor home slot interaction (0..3)
        const int fl = door_hit_floor(px, py);
        if (fl >= 0) {
            if (door_held != 0) {
                door_return_held();
                queue_se("16_DOWN_01");
            } else if (door_floor[fl] != 0) {
                door_held = door_floor[fl];
                door_floor[fl] = 0;
                door_pick_px = px;
                door_pick_py = py;
                door_drag_moved = false;
                queue_se("15_PIC_02");
            }
            return;
        }

        // Tap anywhere else while holding returns statue to floor
        if (door_held != 0) {
            door_return_held();
            queue_se("16_DOWN_01");
        }
    }

    void handle_door_play_move(int x, int y) {
        if (door_outcome != DoorOutcome::None || door_history_open) return;
        const int px = screen_to_pc_x(x);
        const int py = screen_to_pc_y(y);
        door_cursor_px = px;
        door_cursor_py = py;
        if (door_held != 0) {
            const int dx = px - door_pick_px;
            const int dy = py - door_pick_py;
            if (dx * dx + dy * dy > 14 * 14) {
                door_drag_moved = true;
            }
        }
    }

    void handle_door_play_up(int x, int y) {
        if (door_outcome != DoorOutcome::None || door_history_open || door_held == 0) return;
        if (!door_drag_moved) return; // Keep statue held for tap-to-place mode
        const int px = screen_to_pc_x(x);
        const int py = screen_to_pc_y(y);
        const int ped = door_hit_pedestal(px, py);
        if (ped >= 0) {
            door_place_or_swap_pedestal(ped, true);
            return;
        }
        door_return_held();
        queue_se("16_DOWN_01");
    }

    void handle_door_key(Dc2dmMinigame::Key key) {
        using K = Dc2dmMinigame::Key;
        if (door_outcome != DoorOutcome::None) return;
        if (door_history_open) {
            if (key == K::Accept) door_history_open = false;
            return;
        }
        if (key == K::Left) {
            door_kbd_slot = (door_kbd_slot + 3) % 4;
            return;
        }
        if (key == K::Right) {
            door_kbd_slot = (door_kbd_slot + 1) % 4;
            return;
        }
        if (key == K::Up) {
            if (door_held == 0) {
                for (int i = 0; i < 4; ++i) {
                    if (door_floor[i] != 0) {
                        door_held = door_floor[i];
                        door_floor[i] = 0;
                        queue_se("15_PIC_02");
                        break;
                    }
                }
            } else {
                door_place_or_swap_pedestal(door_kbd_slot, false);
            }
            return;
        }
        if (key == K::Down) {
            if (door_held != 0) door_return_held();
            else if (door_pedestal[door_kbd_slot] != 0) {
                const int id = door_pedestal[door_kbd_slot];
                door_pedestal[door_kbd_slot] = 0;
                door_floor[id - 1] = id;
            }
            return;
        }
        if (key == K::Accept) {
            if (door_held != 0) {
                door_place_or_swap_pedestal(door_kbd_slot, false);
            } else if (door_all_placed()) {
                door_submit_guess();
            } else {
                for (int i = 0; i < 4; ++i) {
                    if (door_floor[i] != 0) {
                        door_held = door_floor[i];
                        door_floor[i] = 0;
                        door_place_or_swap_pedestal(door_kbd_slot, true);
                        door_kbd_slot = (door_kbd_slot + 1) % 4;
                        break;
                    }
                }
            }
        }
    }

    // -----------------------------------------------------------------------
    // Pointer / Key routing
    // -----------------------------------------------------------------------
    void activate_modal(int choice) {
        if (choice == 0 && phase == Phase::Result) {
            begin_gameplay();
        } else if (choice == 1) {
            stop_bgm_pending = true;
            finished = true;
            phase = Phase::Idle;
        } else {
            paused = false;
            if (choice == 2) open_help();
        }
    }

    void handle_pointer_down(int x, int y) {
        if (phase == Phase::Result && cur_game == Game::ForestRun) {
            if (phase_ms >= kForestOverMs) return_to_forest_title();
            return;
        }
        if (paused || phase == Phase::Result) {
            if (rc_modal_primary.contains(x, y)) activate_modal(0);
            else if (rc_modal_secondary.contains(x, y)) activate_modal(1);
            else if (paused && rc_modal_tertiary.contains(x, y)) activate_modal(2);
            return;
        }
        if (phase == Phase::Title) {
            handle_title_down(x, y);
            return;
        }

        if (phase == Phase::HowToPlay) {
            if (cur_game == Game::HorrorDoor) {
                handle_door_h2p_down(x, y);
                return;
            }
            const bool has_toggle = dc1_help_has_toggle(sp_h2p[0].valid());
            if (has_toggle && rc_h2p_lang_full.contains(x, y)) {
                help_lang = dc1_help_toggle_lang(help_lang, sp_h2p[0].valid());
                queue_se("14_GET");
                return;
            }
            if (rc_h2p_close.contains(x, y) || rc_h2p_next.contains(x, y)) {
                phase = h2p_return;
                queue_se("14_GET");
                return;
            }
            if (sp_h2p[1].valid() && h2p_page == 0) {
                h2p_page = 1;
                queue_se("14_GET");
            } else {
                phase = h2p_return;
                queue_se("14_GET");
            }
            return;
        }

        if (phase == Phase::Playing || phase == Phase::Ready) {
            if (rc_pause.contains(x, y)) {
                modal_selection = 0;
                paused = true;
                return;
            }
            if (cur_game == Game::JetCoaster) {
                handle_jet_click(x, y);
                return;
            }
            if (cur_game == Game::ForestRun && rc_door_help_margin.contains(x, y)) return open_help();
            if (phase != Phase::Playing) return;

            if (cur_game == Game::HorrorDoor) {
                handle_door_play_down(x, y);
                return;
            }

            click_forest(forest_round->hit(screen_to_pc_x(x), screen_to_pc_y(y)));
        }
    }

    void handle_jet_click(int x, int y) {
        if (rc_door_help_margin.contains(x, y)) {
            open_help();
        } else if (rc_jet_zoom.contains(x, y)) {
            photograph_jet_target(2);
        } else if (rc_act_primary.contains(x, y) || kJetScreenView.contains(x, y)) {
            photograph_jet_target(1);
        }
    }

    void handle_help_key(Dc2dmMinigame::Key key) {
        using K = Dc2dmMinigame::Key;
        if (key == K::Accept && !help_language_focus) {
            phase = h2p_return;
            return;
        }
        if (!dc1_help_has_toggle(sp_h2p[0].valid())) return;
        if (key == K::Next || key == K::Previous || key == K::Up || key == K::Down) {
            help_language_focus = !help_language_focus;
        } else if (key == K::Left || key == K::Right || key == K::Accept) {
            help_lang = dc1_help_toggle_lang(help_lang, sp_h2p[0].valid());
            queue_se("14_GET");
        }
    }

    // -----------------------------------------------------------------------
    // Drawing
    // -----------------------------------------------------------------------
    void draw_side_margins(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        fill_rect(frame, 0, 0, kPlayX, kScreenH, 16, 22, 36, 255);
        fill_rect(frame, kPlayX + kPlayW, 0, kScreenW - (kPlayX + kPlayW), kScreenH, 16, 22, 36, 255);
        stroke_rect(frame, kPlayX - 2, 0, kPlayW + 4, kScreenH, 2, 90, 120, 165, 255);

        if (cur_game == Game::HorrorDoor || phase == Phase::Title) {
            draw_door_side_margins(font, frame);
            return;
        }
        if (phase != Phase::Playing && phase != Phase::Ready) return;

        draw_button(font, frame, rc_pause, dc1_ui_pause_btn(), paused, 42, 62, 102, 18.0f);
        draw_button(font, frame, rc_door_help_margin, dc1_help_margin_label(), false, 48, 86, 152, 17.0f);
        if (cur_game == Game::JetCoaster) {
            if (!jet_accepts_photos()) return;
            draw_button(font, frame, rc_jet_zoom, "ZOOM +2", false, 165, 39, 50, 21.0f);
            draw_button(font, frame, rc_act_primary, dc1_tr("撮影 +1", "PHOTO +1", "FOTO +1"),
                        false, 54, 74, 110, 21.0f);
        }
    }

    void draw_door_side_margins(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        const int rx = kPlayX + kPlayW + 80;
        if (phase == Phase::Title) {
            draw_button(font, frame, rc_title_exit, dc1_tr("終了", "EXIT", "KELUAR"), false, 146, 52, 64, 18.0f);
            draw_button(font, frame, rc_door_help_margin, dc1_help_margin_label(),
                        false, 48, 86, 152, 17.0f);
            const int idx = game_index(cur_game);
            if (persist.cleared[idx]) {
                draw_text_centered(font, frame, dc1_tr("クリア", "CLEARED", "LULUS"), rx, 136, 18.0f, 0x7CFFB2);
            }
            if (persist.high_score[idx] > 0) {
                draw_text_centered(font, frame, dc1_tr("ベスト", "BEST", "TERBAIK"), rx, 176, 15.0f, 0x94A3B8);
                draw_text_centered(font, frame, format_number(persist.high_score[idx]), rx, 204, 20.0f, 0xFFE66D);
            }
            draw_button(font, frame, rc_door_menu_up, dc1_tr("上", "UP", "ATAS"), false, 38, 48, 84, 19.0f);
            draw_button(font, frame, rc_door_menu_down, dc1_tr("下", "DOWN", "BAWAH"), false, 38, 48, 84, 19.0f);
            draw_button(font, frame, rc_door_menu_ok, "OK", cur_game == Game::HorrorDoor, 54, 126, 84, 21.0f);
            return;
        }
        if (phase != Phase::Playing && phase != Phase::Ready) return;

        draw_button(font, frame, rc_pause, dc1_ui_pause_btn(), paused, 42, 62, 102, 18.0f);
        draw_button(font, frame, rc_door_help_margin, dc1_help_margin_label(),
                    false, 48, 86, 152, 17.0f);

        const int secs = std::max(0, (time_left_ms + 999) / 1000);
        char tbuf[16];
        std::snprintf(tbuf, sizeof(tbuf), "%d:%02d", secs / 60, secs % 60);
        draw_text_centered(font, frame, "TIME", rx, 114, 15.0f, 0x94A3B8);
        draw_text_centered(font, frame, tbuf, rx, 144, 24.0f, secs <= 60 ? 0xFF7B7B : 0xFFFFFF);

        draw_text_centered(font, frame, "TRIES", rx, 192, 15.0f, 0x94A3B8);
        draw_text_centered(font, frame, std::to_string(door_history.size()) + " / 30", rx, 222, 21.0f, 0xFFE66D);

        if (!door_history.empty()) {
            const auto& last = door_history.back();
            draw_text_centered(font, frame, "LAST", rx, 272, 15.0f, 0x94A3B8);
            draw_text_centered(font, frame, std::to_string(last.hit) + " HIT", rx, 302, 20.0f, 0x7CFFB2);
            draw_text_centered(font, frame, std::to_string(last.blow) + " BLOW", rx, 330, 20.0f, 0xFBBF24);
        }

        if (door_giveup_arm_ms > 0) {
            draw_text_centered(font, frame, "TAP TIMER", rx, 404, 14.0f, 0xFF8A8A);
            draw_text_centered(font, frame, "TO GIVE UP", rx, 426, 14.0f, 0xFF8A8A);
        }

        if (!door_history_open && phase == Phase::Playing && door_outcome == DoorOutcome::None) {
            draw_button(font, frame, rc_door_clear_margin, "CLEAR", false, 88, 62, 92, 18.0f);
            const bool ready_confirm = door_all_placed() && door_held == 0;
            draw_button(font, frame, rc_door_confirm_margin, "CONFIRM", ready_confirm,
                        ready_confirm ? 46 : 44, ready_confirm ? 138 : 52, ready_confirm ? 86 : 68, 18.0f);
        }
    }

    void draw_title(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (sp_bg[0].valid()) {
            blit_sprite_pc(frame, sp_bg[0], 0, 0);
        } else {
            fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 24, 24, 42, 255);
        }
        if (cur_game == Game::ForestRun) draw_forest_scores(frame, 0, 0);
        if (sp_title.valid()) {
            blit_sprite_pc(frame, sp_title, 144, 152);
            if (!title_focus_visible) return;
            // Highlight selected button using authentic T_TRG* sprites (0x45AA38 + (144, 152))
            if (title_selection == 0) {
                blit_sprite_pc(frame, sp_title_trg1[0], 260, 336);
                blit_sprite_pc(frame, sp_title_trg1[1], 388, 336);
                blit_sprite_pc(frame, sp_title_trg1[2], 516, 336);
            } else if (title_selection == 1) {
                blit_sprite_pc(frame, sp_title_trg2[0], 274, 403);
                blit_sprite_pc(frame, sp_title_trg2[1], 402, 403);
            } else if (title_selection == 2) {
                blit_sprite_pc(frame, sp_title_trg3[0], 274, 472);
                blit_sprite_pc(frame, sp_title_trg3[1], 402, 472);
            }
            return;
        }
        // Fallback when DATA.TCD is absent (desktop unit tests)
        fill_rect(frame, kPlayX + 172, 182, 616, 462, 14, 18, 32, 230);
        stroke_rect(frame, kPlayX + 172, 182, 616, 462, 3, 220, 180, 255, 245);
        draw_text_centered(font, frame, game_title(cur_game), kScreenW / 2, 286, 34.0f, 0xFFE66D);
        draw_text_centered(font, frame, "GAME START", kScreenW / 2, 434, 26.0f,
                           title_selection == 0 ? 0xFF6B6B : 0xCBD5E1);
        draw_text_centered(font, frame, "HOW TO PLAY", kScreenW / 2, 514, 24.0f,
                           title_selection == 1 ? 0xFF6B6B : 0xCBD5E1);
        draw_text_centered(font, frame, "EXIT", kScreenW / 2, 594, 24.0f,
                           title_selection == 2 ? 0xFF6B6B : 0xCBD5E1);
    }

    static void draw_focus(std::vector<uint8_t>* frame, const Rect& r) {
        stroke_rect(frame, r.x - 5, r.y - 5, r.w + 10, r.h + 10, 3, 255, 220, 120, 255);
    }

    void draw_japanese_help(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 20, 30, 62, 255);
        blit_sprite_pc(frame, sp_bg[0], 0, 0);
        if (cur_game == Game::ForestRun) draw_forest_scores(frame, 0, 0);
        const Sprite& page = sp_h2p[0];
        if (page.valid()) {
            // Match the first screen pixel sampling each edge of the cutout.
            constexpr auto edge = [](int v) { return (v * 6 + 4) / 5; };
            blit_sprite_scaled(frame, page, kPlayX + edge(kJetView.x), edge(kJetView.y),
                               edge(page.w), edge(page.h));
        } else if (cur_game == Game::ForestRun) {
            draw_text_centered(font, frame, "遊び方", 640, 276, 28.0f, 0xFFE66D);
            draw_text_centered(font, frame, "木や草をクリックして移動し、もう一度クリックして食べ物を集めよう。",
                               640, 360, 20.0f, 0xFFFFFF);
            draw_text_centered(font, frame, "３０秒以内に美春より多くの得点を取ろう。", 640, 411, 23.0f, 0xFFFFFF);
        } else {
            draw_text_centered(font, frame, "遊び方", 640, 276, 28.0f, 0xFFE66D);
            draw_text_centered(font, frame, "先頭の車両が照準に入ったら撮影しよう。", 640, 360, 23.0f, 0xFFFFFF);
            draw_text_centered(font, frame, "白い照準は「撮影」、赤い照準は「ZOOM」。", 640, 411, 23.0f, 0xFFFFFF);
        }
        draw_button(font, frame, rc_door_help_margin, dc1_help_close_label(help_lang, h2p_return != Phase::Title),
                    false, 146, 56, 72, 16.0f);
        draw_focus(frame, rc_door_help_margin);
    }

    void draw_how_to_play(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (cur_game == Game::HorrorDoor) {
            draw_door_how_to_play(font, frame);
            return;
        }
        if (help_lang == Dc1HelpLang::Jp) {
            draw_japanese_help(font, frame);
            return;
        }
        const bool is_id = (help_lang == Dc1HelpLang::Id);
        fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 20, 30, 62, 255);
        stroke_rect(frame, kPlayX + 24, 24, kPlayW - 48, kPlayH - 48, 3, 180, 210, 255, 240);
        const std::string title = is_id
            ? (cur_game == Game::JetCoaster ? "CARA MAIN JET COASTER" : "CARA MAIN FOREST FRUITS")
            : (cur_game == Game::JetCoaster ? "HOW TO PLAY JET COASTER" : "HOW TO PLAY FOREST FRUITS");
        draw_text_centered(font, frame, title, kScreenW / 2, 108, 28.0f, 0xFFE66D);

        const int lx = kPlayX + 86;
        if (cur_game == Game::JetCoaster) {
            draw_text_left(font, frame, is_id
                ? "Potret saat gerbong depan masuk ke bingkai."
                : "Take a photo when the front car enters the frame.", lx, 190, 23.0f, 0xFFFFFF);
            draw_text_left(font, frame, is_id
                ? "Putih  +1     Ketuk FOTO di kanan, klik kiri, atau tekan Enter."
                : "White  +1     Tap PHOTO on the right, left-click, or press Enter.", lx, 264, 21.0f, 0xFFFFFF);
            draw_text_left(font, frame, is_id
                ? "Merah  +2     Ketuk ZOOM di kiri, klik kanan, atau tekan panah kanan."
                : "Red  +2     Tap ZOOM on the left, right-click, or press Right Arrow.", lx, 308, 21.0f, 0xFF9898);
            draw_text_left(font, frame, is_id
                ? "Salah tombol, salah waktu, atau foto ulang mengurangi 1 poin."
                : "You lose 1 point for the wrong button, a mistimed shot or a repeat shot.", lx, 386, 19.0f, 0xFFFFFF);
            draw_text_left(font, frame, is_id
                ? "Skor tetap jika bingkai terlewat."
                : "You can skip a frame without losing points.", lx, 422, 19.0f, 0xFFFFFF);
            draw_text_left(font, frame, is_id
                ? "Raih 60 poin untuk lulus dan 120 untuk kembang api."
                : "Earn 60 points to qualify and 120 for fireworks.", lx, 510, 22.0f, 0x7CFFB2);
        } else {
            draw_text_left(font, frame, is_id
                ? "Kumpulkan lebih banyak poin dari Miharu dalam 30 detik."
                : "Outscore Miharu in 30 seconds.", lx, 174, 23.0f, 0x7CFFB2);
            draw_text_left(font, frame, is_id
                ? "Ketuk pohon, rumput, sungai, atau kolam untuk mendekat."
                : "Tap a tree, grass, the river or a pond to walk over to it.", lx, 238, 21.0f, 0xFFFFFF);
            draw_text_left(font, frame, is_id
                ? "Setelah tiba, ketuk lagi di tempat yang sama untuk mengambil makanan."
                : "Once you arrive, tap the same spot again to gather food.", lx, 277, 20.0f, 0xFFFFFF);
            draw_text_left(font, frame, is_id
                ? "Beri jeda tiap ketukan. Terlalu cepat bisa mengurangi poin."
                : "Space out your taps. Tapping too fast can cost you points.", lx, 316, 20.0f, 0xFF9898);
            constexpr int samples[] = {0, 1, 4, 5, 7, 8, 9};
            for (int j = 0; j < 7; ++j) {
                const int item = samples[j];
                const int x = lx + 52 + j * 112;
                const int pts = forest::kPoints[item];
                blit_sprite_scaled(frame, ara_food[item], x - 40, 342, 80, 80);
                draw_text_centered(font, frame, (pts > 0 ? "+" : "") + std::to_string(pts),
                                   x, 445, 22.0f, pts > 0 ? 0xFFE66D : 0xFF9898);
            }
            draw_text_left(font, frame, is_id
                ? "Jika Miharu mengganggu atau objek menggelap, pindah ke tempat lain."
                : "Move to a new spot if Miharu gets in the way or the spot turns dark.", lx, 496, 20.0f, 0xFFFFFF);
            draw_text_left(font, frame, is_id
                ? "Di PC, gunakan klik kiri atau pilih dengan panah lalu tekan Enter."
                : "On PC, left-click or select a spot with the arrow keys and press Enter.", lx, 547, 18.0f, 0xBDD6FF);
        }

        if (dc1_help_has_toggle(sp_h2p[0].valid())) {
            draw_button(font, frame, rc_h2p_lang_full, dc1_help_toggle_label(help_lang),
                        false, 36, 74, 138, 15.0f);
        }
        draw_button(font, frame, rc_h2p_next, dc1_help_close_label(help_lang, h2p_return != Phase::Title),
                    false, 146, 56, 72, 19.0f);
        draw_focus(frame, help_language_focus ? rc_h2p_lang_full : rc_h2p_next);
    }

    void draw_door_how_to_play(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (sp_bg[0].valid()) blit_sprite_pc(frame, sp_bg[0], 0, 0);
        else fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 24, 24, 42, 255);

        // Play window rect in screen space: PC (144, 152, 512, 384) -> (332, 182, 614, 460)
        const int wx = pc_to_screen_x(144);
        const int wy = pc_to_screen_y(152);
        const int ww = pc_to_screen_len(512);
        const int wh = pc_to_screen_len(384);
        const bool is_id = (help_lang == Dc1HelpLang::Id);
        const bool use_jp = (help_lang == Dc1HelpLang::Jp && sp_h2p[h2p_page].valid());

        if (use_jp) {
            blit_sprite_pc(frame, sp_h2p[h2p_page], 144, 152);
        } else {
            fill_rect(frame, wx, wy, ww, wh, 22, 36, 118, 248);
            stroke_rect(frame, wx, wy, ww, wh, 3, 180, 210, 255, 255);
            // Header pill matching original H2P03 aesthetic (with crisp spacing from side buttons)
            fill_rect(frame, wx + 168, wy + 12, 270, 42, 212, 138, 28, 255);
            stroke_rect(frame, wx + 168, wy + 12, 270, 42, 2, 255, 244, 180, 255);
            const char* hdr = is_id
                ? (h2p_page == 0 ? "CARA MAIN (1/2)" : "CARA MAIN (2/2)")
                : (h2p_page == 0 ? "HOW TO PLAY (1/2)" : "HOW TO PLAY (2/2)");
            draw_text_centered(font, frame, hdr, wx + 168 + 135, wy + 40, 20.5f, 0xFFFFFF, 0x5C1B0C);

            if (h2p_page == 0) {
                for (int i = 0; i < 4; ++i) {
                    const int sx = wx + 76 + i * 124;
                    if (door_uta_a[i].valid()) {
                        blit_sprite_scaled(frame, door_uta_a[i], sx, wy + 68, 60, 60);
                    } else {
                        fill_circle(frame, sx + 30, wy + 98, 22, 230, 230, 230, 255);
                    }
                    const char* cname = is_id
                        ? (i == 0 ? "PUTIH" : (i == 1 ? "MERAH" : (i == 2 ? "BIRU" : "HIJAU")))
                        : door_color_name(i + 1);
                    draw_text_centered(font, frame, cname, sx + 30, wy + 146, 14.0f,
                                       door_color_rgb(i + 1));
                }

                const int lx = wx + 28;
                draw_text_left(font, frame, is_id
                    ? "1. TUJUAN (PUZZLE LOGIKA HIT & BLOW)"
                    : "1. GOAL (HIT & BLOW LOGIC PUZZLE)", lx, wy + 180, 17.5f, 0xFFE66D);
                draw_text_left(font, frame, is_id
                    ? "Susun 4 patung Utamaru berwarna di 4 alas atas sesuai"
                    : "Arrange all 4 colored Utamaru statues on the 4 top", lx, wy + 206, 15.5f, 0xFFFFFF);
                draw_text_left(font, frame, is_id
                    ? "urutan rahasia sebelum pasir di jam habis."
                    : "pedestals in the secret order before the sand runs out.", lx, wy + 228, 15.5f, 0xFFFFFF);
                draw_text_left(font, frame, is_id
                    ? "Setiap warna dipakai tepat SATU kali (tidak boleh ganda)."
                    : "Every color is used ONCE (no duplicates).", lx, wy + 252, 15.5f, 0x93C5FD);

                draw_text_left(font, frame, is_id
                    ? "2. TEKAN CONFIRM UNTUK CEK PETUNJUK"
                    : "2. PRESS CONFIRM (kettei) TO CHECK CLUES", lx, wy + 286, 17.5f, 0xFFE66D);
                draw_text_left(font, frame, is_id
                    ? "HIT  = Warna benar dan POSISI benar."
                    : "HIT  = Right color in the RIGHT pedestal slot.", lx, wy + 312, 16.0f, 0x7CFFB2);
                draw_text_left(font, frame, is_id
                    ? "BLOW = Warna benar, tetapi POSISI masih salah."
                    : "BLOW = Right color, but in the WRONG slot.", lx, wy + 336, 16.0f, 0xFBBF24);
                draw_text_left(font, frame, is_id
                    ? "Capai 4 HIT untuk membuka pintu dan MENANG!"
                    : "Reach 4 HIT to unlock the door and CLEAR!", lx, wy + 366, 16.5f, 0xFFFFFF);
            } else {
                const int lx = wx + 28;
                draw_text_left(font, frame, is_id
                    ? "3. KONTROL (SENTUH & KEYBOARD)"
                    : "3. CONTROLS (TOUCH & KEYBOARD)", lx, wy + 94, 17.5f, 0xFFE66D);
                draw_text_left(font, frame, is_id
                    ? "- Tarik patung ke alas atas, ATAU ketuk patung lalu"
                    : "- Drag a statue onto any top pedestal, OR tap a statue", lx, wy + 120, 15.5f, 0xFFFFFF);
                draw_text_left(font, frame, is_id
                    ? "  ketuk alas. Mengetuk alas berisi akan menukar posisinya."
                    : "  then tap a pedestal. Tapping a filled slot swaps them.", lx, wy + 142, 15.5f, 0xFFFFFF);
                draw_text_left(font, frame, is_id
                    ? "- Ketuk luar / lantai (atau tombol Back) untuk kembali."
                    : "- Tap outside / floor (or right-click) to put it back.", lx, wy + 166, 15.5f, 0xCBD5E1);
                draw_text_left(font, frame, is_id
                    ? "- Tekan Confirm setelah 4 alas terisi semua."
                    : "- Press Confirm once all 4 pedestals are filled.", lx, wy + 190, 15.5f, 0xCBD5E1);

                draw_text_left(font, frame, is_id
                    ? "4. RIWAYAT, JAM PASIR & MENYERAH"
                    : "4. HISTORY, HOURGLASS & GIVE UP", lx, wy + 228, 17.5f, 0xFFE66D);
                draw_text_left(font, frame, is_id
                    ? "- Panel kanan menampilkan 3 tebakan terakhir + HIT/BLOW."
                    : "- Sidebar shows your last 3 guesses + HIT/BLOW.", lx, wy + 254, 15.5f, 0xFFFFFF);
                draw_text_left(font, frame, is_id
                    ? "- Ketuk tombol Riwayat (bawah Confirm) untuk 30 percobaan."
                    : "- Tap History (below Confirm) to see up to 30 tries.", lx, wy + 278, 15.5f, 0xFFFFFF);
                draw_text_left(font, frame, is_id
                    ? "- Jam pasir = 5 menit (Hurry Up saat sisa 1 menit)."
                    : "- Hourglass = 5 min (10 steps; Hurry Up at 1 min left).", lx, wy + 302, 15.5f, 0x93C5FD);
                draw_text_left(font, frame, is_id
                    ? "- Ketuk jam pasir 2x (Give Up?) untuk menyerah."
                    : "- Tap the Hourglass twice (Give Up?) to forfeit early.", lx, wy + 326, 15.5f, 0xFCA5A5);
                draw_text_left(font, frame, is_id
                    ? "TIPS: Coba P-M-B-H dulu, lalu tukar 2 warna per tebakan!"
                    : "TIP: Use 1st guess (W-R-B-G), then swap 2 colors!", lx, wy + 362, 15.5f, 0x7CFFB2);
            }
        }

        // Toggle shown ONLY on Indonesian patch (ID/EN) or raw JP mode (JP/EN); hidden on English patch (EN only).
        if (dc1_help_has_toggle(sp_h2p[0].valid())) {
            draw_button(font, frame, rc_h2p_lang, dc1_help_toggle_label(help_lang),
                        false, 36, 74, 138, 15.0f);
        }
        draw_button(font, frame, rc_h2p_nav, dc1_help_next_label(help_lang, h2p_page),
                    false, 42, 118, 92, 16.0f);
        draw_button(font, frame, rc_h2p_close, dc1_help_close_label(help_lang, h2p_return != Phase::Title),
                    false, 146, 56, 72, 17.0f);
    }

    static void draw_jet_sprite(std::vector<uint8_t>* frame, const Sprite& sprite, JetPoint p) {
        const int x = pc_to_screen_x(p.x), y = pc_to_screen_y(p.y);
        blit_sprite_scaled(frame, sprite, x, y, pc_to_screen_x(p.x + sprite.w) - x,
                           pc_to_screen_y(p.y + sprite.h) - y, 255, false, kJetScreenView);
    }

    void draw_jet_tracks(std::vector<uint8_t>* frame, JetPoint scroll, bool foreground) const {
        for (const auto& rail : jet_rail) {
            if (rail.foreground != foreground) continue;
            const auto p = rail.tile + scroll;
            if (!kJetVisible128.contains(p.x, p.y)) continue;
            draw_jet_sprite(frame, jet_course[rail.direction], p);
        }
    }

    void draw_jet_targets(std::vector<uint8_t>* frame, JetPoint scroll, bool foreground) const {
        constexpr JetPoint fine[] = {
            {-65,-142}, {-103,-132}, {-132,-102}, {-142,-64}, {-132,-26}, {-104,2},
            {-64,13}, {-26,3}, {2,-25}, {13,-64}, {2,-104}, {-26,-132}
        };
        for (const auto& rail : jet_rail) {
            if (!rail.kind || rail.foreground != foreground) continue;
            const int dir = rail.direction;
            const JetPoint p = rail.tile + scroll;
            draw_jet_sprite(frame, jet_fine[rail.kind - 1][dir % 6], p + fine[dir]);
        }
        for (const auto& zoom : jet_zooms) {
            if (zoom.age_ms < 0 || zoom.foreground != foreground) continue;
            draw_jet_sprite(frame, jet_zoom[(zoom.age_ms / 100) % 7], zoom.pos + scroll);
        }
    }

    void draw_jet_cars(std::vector<uint8_t>* frame, bool foreground) const {
        constexpr JetPoint rider[12][2] = {
            {{-15,-48},{-14,-48}}, {{-37,-33},{-36,-34}}, {{-49,-8},{-48,-8}}, {{-47,15},{-48,17}},
            {{-33,37},{-33,37}}, {{-11,48},{-10,52}}, {{15,49},{16,53}}, {{37,34},{38,40}},
            {{50,11},{53,15}}, {{50,-15},{53,-13}}, {{34,-38},{37,-37}}, {{11,-49},{13,-47}}
        };
        // Both car bodies sit behind the riders on the same layer.
        for (bool passengers : {false, true}) {
            for (int car : {1, 0}) {
                const int index = jet_motion.front() - car;
                const JetRail& rail = jet_rail[index];
                const bool above = rail.foreground && jet_rail[index - 1].foreground && jet_rail[index + 1].foreground;
                if (above != foreground) continue;
                const int dir = rail.direction;
                const JetPoint p = jet_motion.cars[car] + JetPoint{jet_exit_px, 0};
                const int pose = (jet_motion.pose_ms[car] / 100) % 2;
                if (passengers) draw_jet_sprite(frame, jet_riders[car][pose][dir], p + rider[dir][car]);
                else draw_jet_sprite(frame, jet_ride[car][dir], p);
            }
        }
    }

    void draw_jet_feedback(std::vector<uint8_t>* frame) const {
        for (const auto& photo : jet_photos) {
            const int t = std::min(500, photo.age_ms);
            const int index = std::clamp((photo.age_ms - 500) / 30, 0, 5);
            // NICE travels past the playfield border to the score display.
            blit_sprite_pc(frame, jet_nice[index], 360 - t * 170 / 500, 204 - t * 149 / 500);
        }
        if (jet_miss_ms > 0) {
            const int age = kJetMissMs - jet_miss_ms;
            draw_jet_sprite(frame, jet_miss[age < 100 ? 0 : 1 + (age - 100) / 30], {360, 204});
        }
        if (jet_clear_ms > 0 && jet_clear_ms < 3200)
            draw_jet_sprite(frame, sp_clear[std::min(4, jet_clear_ms / 50)], {144,152});
    }

    void draw_jet_score(std::vector<uint8_t>* frame, int value, int x) const {
        for (int i = 2; i >= 0; --i) {
            blit_sprite_pc(frame, jet_digits[value % 10], x + 40 * i, 88);
            value /= 10;
        }
    }

    void draw_intro(std::vector<uint8_t>* frame) const {
        const int ms = int(phase_ms);
        if (ms < kIntroFadeMs) {
            fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 0, 0, 0, uint8_t(255 - 255 * ms / kIntroFadeMs));
            return;
        }
        if (ms >= kReadyEndMs && ms < kGoStartMs) return;
        const bool go = ms >= kGoStartMs;
        const int t = ms - (go ? kGoStartMs : kIntroFadeMs);
        const int hold = go ? 9 : 11;
        // One frame lasts a second. Every other frame lasts 30 ms.
        const int i = t < hold * 30 + 1000 ? std::min(hold, t / 30) : (t - 970) / 30;
        blit_sprite_pc(frame, go ? sp_go_l[i] : sp_ready_l[i], 144, 216);
        blit_sprite_pc(frame, go ? sp_go_r[i] : sp_ready_r[i], 400, 216);
    }

    void draw_jet_gameplay(std::vector<uint8_t>* frame) const {
        fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 23, 33, 61, 255);
        if (jet_rail.empty()) return;
        const JetPoint camera = jet_motion.camera(jet_rail);
        const JetPoint scroll = jet_motion.scroll(jet_rail);
        const int bx = 144 - ((camera.x / 5 % 512 + 512) % 512);
        const int by = -120 - camera.y / 20;
        draw_jet_sprite(frame, sp_bg[1], {bx, by});
        draw_jet_sprite(frame, sp_bg[1], {bx + 512, by});
        for (const auto& b : jet_bursts)
            draw_jet_sprite(frame, jet_fireworks[b.color][b.age_ms / b.frame_ms], b.pos);
        for (bool foreground : {false, true}) {
            draw_jet_cars(frame, foreground);
            draw_jet_tracks(frame, scroll, foreground);
            draw_jet_targets(frame, scroll, foreground);
        }
        blit_sprite_pc(frame, sp_bg[0], 0, 0);
        draw_jet_score(frame, score, 184);
        draw_jet_score(frame, kJetQualify, 664);
        draw_jet_feedback(frame);
    }

    void draw_forest_score(std::vector<uint8_t>* frame, int value, int x) const {
        int digits = std::abs(value);
        for (int j = 3; j >= 0; --j) {
            const Sprite& digit = value < 0 && j == 0 ? ara_minus : ara_digits[digits % 10];
            blit_sprite_pc(frame, digit, x + 24 * j, 88);
            digits /= 10;
        }
    }

    void draw_forest_scores(std::vector<uint8_t>* frame, int left, int right) const {
        draw_forest_score(frame, left, 192);
        draw_forest_score(frame, right, 672);
    }

    void draw_forest_field(std::vector<uint8_t>* frame, const forest::Round& f) const {
        struct Layer { int depth, x, y; const Sprite* image; };
        std::array<Layer, forest::kCells + 3> layers;
        int n = 0;
        for (int i = 0; i < f.count; ++i) {
            const auto& s = f.spots[i];
            layers[n++] = {s.depth(), s.x, s.y, &ara_objects[s.kind][s.frame()]};
            if (i == forest_hover && phase == Phase::Playing)
                layers[n++] = {s.y + 128, s.x, s.y, &ara_cursor[s.kind]};
        }
        const auto& p = f.player;
        const auto& m = f.miharu;
        const bool end = phase == Phase::Result;
        layers[n++] = {p.y() + 130, p.x(), p.y(), &ara_player[end ? 0 : p.frame()]};
        layers[n++] = {m.y() + 130, m.x(), m.y(), &ara_miharu[end ? 0 : m.frame()]};
        std::stable_sort(layers.begin(), layers.begin() + n,
                         [](const Layer& a, const Layer& b) { return a.depth < b.depth; });
        for (int i = 0; i < n; ++i) {
            const auto& l = layers[i];
            blit_sprite_pc(frame, *l.image, l.x, l.y);
        }
    }

    void draw_forest_result(std::vector<uint8_t>* frame) const {
        if (phase_ms < kForestOverMs) {
            constexpr uint32_t ends[] = {100, 250, 450, 700, 1000};
            int i = 0;
            while (i < 5 && phase_ms >= ends[i]) ++i;
            blit_sprite_pc(frame, ara_time_over[i], 272, 172);
            return;
        }
        if (ara_result.empty()) return;
        const size_t index = std::min(ara_result.size() - 1, size_t((phase_ms - kForestOverMs) / 100));
        blit_sprite_pc(frame, ara_result[index], 144, 152);
        if (phase_ms > forest_title_ms() - 300) {
            const auto alpha = uint8_t(255 * (phase_ms + 300 - forest_title_ms()) / 300);
            fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 0, 0, 0, alpha);
        }
    }

    void draw_forest_gameplay(std::vector<uint8_t>* frame) const {
        if (!forest_round) return;
        const auto& f = *forest_round;
        blit_sprite_pc(frame, sp_bg[1], 0, 0);
        draw_forest_scores(frame, score, f.rival_score);
        draw_forest_field(frame, f);
        const int time = time_left_ms / forest::kTickMs;
        blit_sprite_pc(frame, ara_seconds[time / 1000], 332, 152);
        blit_sprite_pc(frame, ara_seconds[time / 100 % 10], 368, 152);
        blit_sprite_pc(frame, ara_dot, 414, 194);
        blit_sprite_pc(frame, ara_fraction[time / 10 % 10], 427, 180);
        blit_sprite_pc(frame, ara_fraction[time % 10], 442, 180);
        if (phase == Phase::Result) return draw_forest_result(frame);
        for (const auto& p : f.pickups) {
            blit_sprite_pc(frame, ara_food[p.item], p.x, p.y - p.age);
            if (!p.rival) blit_sprite_pc(frame, ara_points[p.item], p.x, p.y - p.age - 48);
        }
        if (f.jam > 0) {
            const int age = 30 - f.jam;
            blit_sprite_pc(frame, ara_jama[(age / 5) % 2], f.jam_x, f.jam_y - age);
        }
    }

    void draw_door_digits_pc(std::vector<uint8_t>* frame, int val, int px, int py,
                             int min_digits) const {
        val = std::max(0, std::min(99, val));
        if (min_digits == 2 && val >= 10) {
            blit_sprite_pc(frame, door_num[val / 10], px, py);
            blit_sprite_pc(frame, door_num[val % 10], px + 8, py);
        } else if (min_digits == 2) {
            blit_sprite_pc(frame, door_num[val], px + 8, py);
        } else {
            blit_sprite_pc(frame, door_num[val % 10], px, py);
        }
    }

    void draw_door_hourglass(std::vector<uint8_t>* frame) const {
        if (door_giveup_arm_ms > 0 && door_outcome == DoorOutcome::None && !door_history_open &&
            door_btn_give.valid()) {
            blit_sprite_pc(frame, door_btn_give, 584, 168);
            return;
        }
        if (door_outcome == DoorOutcome::TimeOver || door_outcome == DoorOutcome::Miss ||
            door_elapsed_ms >= kDoorTimeLimitMs) {
            blit_sprite_pc(frame, door_time_empty, 584, 168);
            return;
        }
        if (phase == Phase::Ready || door_elapsed_ms <= 0) {
            blit_sprite_pc(frame, door_time_full, 584, 168);
            return;
        }
        const int seg = std::clamp((door_elapsed_ms * 10) / kDoorTimeLimitMs, 0, 9);
        const bool alt = ((total_ms / 240) % 2) != 0;
        const Sprite& hsp = alt ? door_time_b[seg] : door_time_a[seg];
        if (hsp.valid()) blit_sprite_pc(frame, hsp, 584, 168);
    }

    void draw_door_sidebar_history(std::vector<uint8_t>* frame) const {
        // Exact PC sidebar rows (newest at top: y=272/288, mid=360/376, bot=448/464)
        static constexpr int kNumY[3] = {272, 360, 448};
        static constexpr int kIconY[3] = {288, 376, 464};
        const int total = int(door_history.size());
        for (int row = 0; row < 3; ++row) {
            const int idx = total - 1 - row;
            if (idx < 0) break;
            const auto& att = door_history[idx];
            draw_door_digits_pc(frame, idx + 1, 504, kNumY[row], 2);
            draw_door_digits_pc(frame, att.hit, 548, kNumY[row], 1);
            draw_door_digits_pc(frame, att.blow, 596, kNumY[row], 1);
            for (int c = 0; c < 4; ++c) {
                const int id = att.guess[c];
                if (id >= 1 && id <= 8) {
                    blit_sprite_pc(frame, door_uta_b[id - 1], 512 + c * 32, kIconY[row]);
                }
            }
        }
    }

    void draw_door_full_history(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (door_flame_history.valid()) {
            blit_sprite_pc(frame, door_flame_history, 0, 0);
        } else {
            fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 20, 22, 34, 255);
        }
        // Highlight Back (戻る) button at (504, 168) + live Hourglass at (584, 168)
        blit_sprite_pc(frame, door_btn_back, 504, 168);
        draw_door_hourglass(frame);

        // 30-attempt grid: col 0..2 have 8 rows (y=152+r*48), col 3 has 6 rows (y=248+r*48)
        const int total = int(door_history.size());
        const int start = (total > 30) ? (total - 30) : 0;
        for (int slot = 0; slot < 30; ++slot) {
            const int idx = start + slot;
            const int col = (slot < 24) ? (slot / 8) : 3;
            const int row = (slot < 24) ? (slot % 8) : (slot - 24);
            const int bx = 152 + col * 120;
            const int by = (col < 3) ? (152 + row * 48) : (248 + row * 48);

            draw_door_digits_pc(frame, idx + 1, bx, by, 2);
            if (idx < total) {
                const auto& att = door_history[idx];
                draw_door_digits_pc(frame, att.hit, bx + 40, by, 1);
                draw_door_digits_pc(frame, att.blow, bx + 76, by, 1);
                for (int c = 0; c < 4; ++c) {
                    const int id = att.guess[c];
                    if (id >= 1 && id <= 8) {
                        blit_sprite_pc(frame, door_uta_c[id - 1], bx + 32 + c * 16, by + 16);
                    }
                }
            } else {
                draw_door_digits_pc(frame, 0, bx + 40, by, 1);
                draw_door_digits_pc(frame, 0, bx + 76, by, 1);
            }
        }
        (void)font;
    }

    void draw_door_statue_pc(std::vector<uint8_t>* frame, int id, int px, int py) const {
        if (id < 1 || id > 8) return;
        if (door_uta_a[id - 1].valid()) {
            blit_sprite_pc(frame, door_uta_a[id - 1], px, py);
            return;
        }
        const uint32_t c = door_color_rgb(id);
        fill_circle(frame, pc_to_screen_x(px + 32), pc_to_screen_y(py + 32), 28,
                    uint8_t((c >> 16) & 0xFF), uint8_t((c >> 8) & 0xFF), uint8_t(c & 0xFF), 255);
    }

    void draw_door_gameplay(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (door_history_open) {
            draw_door_full_history(font, frame);
            return;
        }

        if (door_flame_stage1.valid()) {
            blit_sprite_pc(frame, door_flame_stage1, 0, 0);
        } else {
            fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 24, 22, 34, 255);
            for (int i = 0; i < 4; ++i) {
                stroke_rect(frame, pc_to_screen_x(kDoorPedestalX[i]), pc_to_screen_y(kDoorPedestalY),
                            pc_to_screen_len(64), pc_to_screen_len(64), 2, 160, 160, 190, 220);
            }
        }

        // Highlight Confirm (決定) when all 4 pedestals are filled
        if (door_all_placed() && door_held == 0 && door_outcome == DoorOutcome::None) {
            blit_sprite_pc(frame, door_btn_enter, 504, 168);
        }
        // Highlight History (履歴) when >= 1 attempt exists
        if (!door_history.empty() && door_outcome == DoorOutcome::None) {
            blit_sprite_pc(frame, door_btn_recode, 544, 240);
        }

        draw_door_hourglass(frame);
        draw_door_sidebar_history(frame);

        // Subtle target ring on hovered pedestal while holding a statue
        if (door_held != 0) {
            const int hped = door_hit_pedestal(door_cursor_px, door_cursor_py);
            for (int i = 0; i < 4; ++i) {
                const bool focus = (i == hped);
                stroke_rect(frame, pc_to_screen_x(kDoorPedestalX[i]) - 2,
                            pc_to_screen_y(kDoorPedestalY) - 2,
                            pc_to_screen_len(64) + 4, pc_to_screen_len(64) + 4,
                            focus ? 3 : 2,
                            focus ? 255 : 160, focus ? 236 : 200, focus ? 96 : 255,
                            focus ? 255 : 115);
            }
        }

        // Draw pedestals' statues (0..3) and floor statues (0..3)
        for (int i = 0; i < 4; ++i) {
            if (door_pedestal[i] != 0) {
                draw_door_statue_pc(frame, door_pedestal[i], kDoorPedestalX[i], kDoorPedestalY);
            }
            if (door_floor[i] != 0) {
                draw_door_statue_pc(frame, door_floor[i], kDoorFloorX[i], kDoorFloorY);
            }
        }

        // Draw currently held statue floating under finger/cursor (centered)
        if (door_held != 0) {
            draw_door_statue_pc(frame, door_held, door_cursor_px - 32, door_cursor_py - 32);
        }

        // "Hurry up!" animated banner at 80% elapsed (60s left)
        if (door_hurry_ms > 0 && door_outcome == DoorOutcome::None) {
            const int fi = int((total_ms / 110) % 8);
            if (door_hurry[fi].valid()) {
                blit_sprite_pc(frame, door_hurry[fi], 256, 288);
            } else {
                draw_text_centered(font, frame, "HURRY UP!", kScreenW / 2, 360, 34.0f, 0xFF6B6B);
            }
        }

        // Outcome overlay animations: TIME OVER -> MISS!, or CLEAR!
        if (door_outcome == DoorOutcome::TimeOver) {
            const int fi = std::min(5, door_outcome_ms / 140);
            if (sp_over[fi].valid()) blit_sprite_pc(frame, sp_over[fi], 64, 152);
            else draw_text_centered(font, frame, "TIME OVER", kScreenW / 2, 360, 44.0f, 0xFF6B6B);
        } else if (door_outcome == DoorOutcome::Miss) {
            const int fi = std::min(5, door_outcome_ms / 120);
            if (sp_miss[fi].valid()) blit_sprite_pc(frame, sp_miss[fi], 144, 200);
            else draw_text_centered(font, frame, "MISS!", kScreenW / 2, 360, 48.0f, 0xFF6B6B);
        } else if (door_outcome == DoorOutcome::Clear) {
            const int fi = std::min(4, door_outcome_ms / 140);
            if (sp_clear[fi].valid()) blit_sprite_pc(frame, sp_clear[fi], 144, 152);
            else draw_text_centered(font, frame, "CLEAR!", kScreenW / 2, 360, 48.0f, 0x7CFFB2);
        }
    }

    void draw_overlay_modal(const FontRenderer* font, std::vector<uint8_t>* frame,
                            const std::string& title, uint32_t title_color,
                            const std::string& line1, const std::string& line2,
                            const std::string& primary_btn, const std::string& secondary_btn,
                            const std::string& tertiary_btn = "") const {
        fill_rect(frame, 0, 0, kScreenW, kScreenH, 8, 12, 22, 175);
        const int card_h = tertiary_btn.empty() ? 424 : 478;
        const Rect card{360, 150, 560, card_h};
        fill_rect(frame, card.x, card.y, card.w, card.h, 20, 28, 48, 248);
        stroke_rect(frame, card.x, card.y, card.w, card.h, 3, 255, 220, 130, 255);

        draw_text_centered(font, frame, title, kScreenW / 2, 224, 34.0f, title_color);
        draw_text_centered(font, frame, line1, kScreenW / 2, 294, 21.0f, 0xFFFFFF);
        draw_text_centered(font, frame, line2, kScreenW / 2, 340, 19.0f, 0xCBD5E1);

        draw_button(font, frame, rc_modal_primary, primary_btn, false, 44, 136, 86, 22.0f);
        draw_button(font, frame, rc_modal_secondary, secondary_btn, false, 146, 54, 68, 22.0f);
        if (!tertiary_btn.empty()) {
            draw_button(font, frame, rc_modal_tertiary, tertiary_btn, false, 48, 86, 152, 19.0f);
        }
        if (cur_game != Game::HorrorDoor) {
            const Rect choices[] = {rc_modal_primary, rc_modal_secondary, rc_modal_tertiary};
            draw_focus(frame, choices[modal_selection]);
        }
    }
};

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
DcsvCircusPartyMinigame::DcsvCircusPartyMinigame() : impl_(std::make_unique<Impl>()) {}
DcsvCircusPartyMinigame::~DcsvCircusPartyMinigame() = default;

bool DcsvCircusPartyMinigame::start(Game game, const std::string& tcd_path,
                                    const std::string& save_path, uint32_t seed,
                                    std::string* error) {
    impl_ = std::make_unique<Impl>();
    impl_->cur_game = game;
    impl_->save_path = save_path;
    impl_->rng = seed ? seed : 0xC12C05u;
    impl_->persist = load_persistent_state(save_path);
    impl_->audio_queue.clear();
    impl_->stop_bgm_pending = false;
    impl_->finished = false;
    impl_->cleared_run = false;
    impl_->paused = false;

    std::string tcd_err;
    impl_->tcd_loaded = !tcd_path.empty() && impl_->tcd.open(tcd_path, &tcd_err);
    if (!impl_->tcd_loaded && error) *error = tcd_err;
    if (game != Game::HorrorDoor && !tcd_path.empty() && !impl_->tcd_loaded) return false;
    if (game == Game::JetCoaster) {
        // Empty paths are used for the asset-free input and pause tests.
        const auto table = tcd_path.empty() ? "0,0\n0,1\n0,0\n0,2\n0,0\n0,0\n" : impl_->tcd.rail_table();
        if (!impl_->load_jet_rail(table)) {
            if (error) *error = "Missing or invalid SYSTEM/RAIL_TBL in DATA.TCD";
            return false;
        }
    }
    impl_->load_game_assets();
    if (game == Game::ForestRun && impl_->tcd_loaded &&
        (!impl_->sp_title.valid() || !impl_->sp_bg[1].valid() || !impl_->ara_player[0].valid() ||
         !impl_->ara_miharu[0].valid())) {
        if (error) *error = "Missing Forest Fruits sprites in DATA.TCD";
        return false;
    }
    impl_->help_lang = dc1_help_initial_lang(impl_->sp_h2p[0].valid());

    impl_->enter_title();
    return true;
}

void DcsvCircusPartyMinigame::update(uint32_t elapsed_ms) {
    if (!active() || impl_->paused || impl_->phase == Impl::Phase::HowToPlay) return;
    const bool door = impl_->cur_game == Game::HorrorDoor;
    const uint32_t dt = std::min(elapsed_ms, door ? 50u : 1000u);
    impl_->total_ms += dt;
    impl_->phase_ms += dt;

    if (impl_->phase == Impl::Phase::Result && impl_->cur_game == Game::ForestRun)
        return impl_->update_forest_result(dt);

    if (impl_->phase == Impl::Phase::Ready) {
        const uint32_t intro_ms = door ? 1100 : kIntroMs;
        if (!door && impl_->phase_ms - dt < kIntroFadeMs && impl_->phase_ms >= kIntroFadeMs)
            impl_->queue_se("0X_GAMESTART");
        if (impl_->phase_ms >= intro_ms) {
            impl_->phase = Impl::Phase::Playing;
            impl_->phase_ms -= intro_ms;
            if (!door) impl_->queue_game_bgm();
            if (impl_->cur_game == Game::JetCoaster) {
                impl_->queue_se("01_START_SPEED", false, false, PcmRequest::Effect::Launch);
                impl_->update_jet(impl_->phase_ms);
            } else if (!door) {
                impl_->update_forest();
            }
        }
        return;
    }
    if (impl_->phase != Impl::Phase::Playing) return;

    if (impl_->cur_game == Game::JetCoaster) {
        impl_->update_jet(dt);
        return;
    }
    if (impl_->cur_game == Game::HorrorDoor) {
        impl_->update_door(dt);
        return;
    }

    impl_->update_forest();
}

void DcsvCircusPartyMinigame::pointer(int action, int x, int y) {
    if (!active()) return;
    if (action == kSecondaryDown) {
        if (impl_->cur_game == Game::JetCoaster && kJetScreenView.contains(x, y))
            impl_->photograph_jet_target(2);
        return;
    }
    // Android JNI contract: 0=DOWN, 1=UP, 2=MOVE, 3=CANCEL
    if (action == 0) {
        impl_->handle_pointer_down(x, y);
        return;
    }
    if (action == 2) {
        if (impl_->phase == Impl::Phase::Title) {
            impl_->hover_title(x, y);
            return;
        }
        if (impl_->paused || impl_->phase != Impl::Phase::Playing) return;
        if (impl_->cur_game == Game::HorrorDoor) {
            impl_->handle_door_play_move(x, y);
            return;
        }
        if (impl_->cur_game == Game::ForestRun)
            impl_->forest_hover = impl_->forest_round->hit(screen_to_pc_x(x), screen_to_pc_y(y));
        return;
    }
    if (action == 1 || action == 3) {
        if (impl_->cur_game == Game::HorrorDoor && !impl_->paused &&
            impl_->phase == Impl::Phase::Playing) {
            if (action == 3) impl_->door_return_held();
            else impl_->handle_door_play_up(x, y);
        }
    }
}

void DcsvCircusPartyMinigame::key(Dc2dmMinigame::Key key) {
    if (!active()) return;
    using K = Dc2dmMinigame::Key;

    const bool door = impl_->cur_game == Game::HorrorDoor;
    if (impl_->cur_game == Game::ForestRun && impl_->phase == Impl::Phase::Result) {
        if (key == K::Cancel || (impl_->phase_ms >= Impl::kForestOverMs && key == K::Accept))
            impl_->return_to_forest_title();
        return;
    }

    if (key == K::Cancel) {
        if (impl_->phase == Impl::Phase::Title || impl_->phase == Impl::Phase::Result) {
            impl_->stop_bgm_pending = true;
            impl_->finished = true;
            impl_->phase = Impl::Phase::Idle;
        } else if (impl_->phase == Impl::Phase::HowToPlay) {
            impl_->phase = impl_->h2p_return;
        } else if (impl_->cur_game == Game::HorrorDoor && impl_->door_held != 0) {
            impl_->door_return_held();
            impl_->queue_se("16_DOWN_01");
        } else if (impl_->cur_game == Game::HorrorDoor && impl_->door_history_open) {
            impl_->door_history_open = false;
        } else {
            impl_->modal_selection = 0;
            impl_->paused = !impl_->paused;
        }
        return;
    }

    if (!door && (impl_->paused || impl_->phase == Impl::Phase::Result)) {
        const int count = impl_->paused ? 3 : 2;
        if (key == K::Up || key == K::Previous) impl_->modal_selection = (impl_->modal_selection + count - 1) % count;
        if (key == K::Down || key == K::Next) impl_->modal_selection = (impl_->modal_selection + 1) % count;
        if (key == K::Accept) impl_->activate_modal(impl_->modal_selection);
        return;
    }
    if (impl_->paused) {
        if (key == K::Accept) impl_->paused = false;
        return;
    }
    if (impl_->phase == Impl::Phase::Title) {
        if (key == K::Up || (!door && key == K::Previous)) impl_->move_title_selection(-1);
        if (key == K::Down || (!door && key == K::Next)) impl_->move_title_selection(1);
        if (key == K::Accept) impl_->confirm_title_selection();
        return;
    }
    if (impl_->phase == Impl::Phase::HowToPlay) {
        if (!door) return impl_->handle_help_key(key);
        if (key == K::Left || key == K::Right) {
            impl_->h2p_page = (impl_->h2p_page == 0) ? 1 : 0;
        } else if (key == K::Accept) {
            impl_->phase = impl_->h2p_return;
        }
        return;
    }
    if (impl_->phase == Impl::Phase::Result && key == K::Accept) { impl_->begin_gameplay(); return; }
    if (impl_->phase != Impl::Phase::Playing) return;

    if (impl_->cur_game == Game::HorrorDoor) {
        impl_->handle_door_key(key);
        return;
    }

    if (impl_->cur_game == Game::JetCoaster) {
        if (key == K::Accept) impl_->photograph_jet_target(1);
        if (key == K::Right) impl_->photograph_jet_target(2);
        return;
    }
    impl_->handle_forest_key(key);
}

void DcsvCircusPartyMinigame::draw(const FontRenderer* font, std::vector<uint8_t>* frame) const {
    if (!frame || frame->size() < size_t(kScreenW) * kScreenH * 4) return;
    impl_->draw_side_margins(font, frame);

    if (impl_->phase == Impl::Phase::Title) { impl_->draw_title(font, frame); return; }
    if (impl_->phase == Impl::Phase::HowToPlay) { impl_->draw_how_to_play(font, frame); return; }

    switch (impl_->cur_game) {
    case Game::JetCoaster: impl_->draw_jet_gameplay(frame); break;
    case Game::ForestRun:  impl_->draw_forest_gameplay(frame); break;
    case Game::HorrorDoor: impl_->draw_door_gameplay(font, frame); break;
    }

    if (impl_->phase == Impl::Phase::Ready) {
        if (impl_->cur_game != Game::HorrorDoor) {
            impl_->draw_intro(frame);
        } else if (impl_->cur_game == Game::HorrorDoor && impl_->sp_ready_l[0].valid()) {
            if (impl_->phase_ms < 750) {
                const int fi = std::min(16, int((impl_->phase_ms * 17) / 750));
                blit_sprite_pc(frame, impl_->sp_ready_l[fi], 144, 216);
                blit_sprite_pc(frame, impl_->sp_ready_r[fi], 400, 216);
            } else {
                const int fi = std::min(13, int(((impl_->phase_ms - 750) * 14) / 350));
                blit_sprite_pc(frame, impl_->sp_go_l[fi], 144, 216);
                blit_sprite_pc(frame, impl_->sp_go_r[fi], 400, 216);
            }
        } else {
            fill_rect(frame, kPlayX + 220, 290, kPlayW - 440, 124, 14, 20, 38, 228);
            stroke_rect(frame, kPlayX + 220, 290, kPlayW - 440, 124, 3, 255, 220, 120, 255);
            draw_text_centered(font, frame, (impl_->phase_ms < 750) ? "READY..." : "GO!",
                               kScreenW / 2, 368, 42.0f, 0xFFE66D);
        }
    }

    if (impl_->paused) {
        impl_->draw_overlay_modal(
            font, frame, dc1_ui_paused(), 0xFFE66D,
            game_title(impl_->cur_game),
            impl_->cur_game == Game::HorrorDoor
                ? (std::string(dc1_tr("試行回数: ", "TRIES: ", "COBA: ")) + std::to_string(impl_->door_history.size()))
                : (std::string(dc1_tr("スコア: ", "SCORE: ", "SKOR: ")) + format_number(impl_->score)),
            dc1_ui_resume(), dc1_ui_exit(),
            dc1_help_pause_label());
    } else if (impl_->phase == Impl::Phase::Result) {
        const int idx = game_index(impl_->cur_game);
        if (impl_->cur_game == Game::HorrorDoor) {
            std::string ans = std::string(door_color_name(impl_->door_secret[0])) + " - " +
                              door_color_name(impl_->door_secret[1]) + " - " +
                              door_color_name(impl_->door_secret[2]) + " - " +
                              door_color_name(impl_->door_secret[3]);
            impl_->draw_overlay_modal(
                font, frame,
                impl_->cleared_run ? dc1_tr("開錠成功！", "DOOR UNLOCKED!", "PINTU TERBUKA!")
                                   : dc1_tr("失敗！（時間切れ）", "MISS! (TIME OVER)", "GAGAL! (WAKTU HABIS)"),
                impl_->cleared_run ? 0x7CFFB2 : 0xFF9E7D,
                impl_->cleared_run
                    ? (std::string(dc1_tr("クリア回数: ", "CLEARED IN ", "SELESAI: ")) +
                       std::to_string(impl_->door_history.size()) +
                       dc1_tr("回  |  スコア: ", " TRIES  |  SCORE: ", " COBA  |  SKOR: ") +
                       format_number(impl_->score))
                    : (std::string(dc1_tr("正解: ", "ANSWER: ", "JAWABAN: ")) + ans),
                impl_->cleared_run
                    ? (std::string(dc1_tr("ベスト: ", "BEST: ", "TERBAIK: ")) + format_number(impl_->persist.high_score[idx]))
                    : (std::string(dc1_tr("試行回数: ", "TRIES USED: ", "PERCOBAAN: ")) + std::to_string(impl_->door_history.size())),
                dc1_ui_play_again(), dc1_ui_exit_story());
        } else if (impl_->cur_game == Game::JetCoaster) {
            impl_->draw_overlay_modal(font, frame,
                impl_->cleared_run ? dc1_tr("クリア！", "QUALIFIED!", "LULUS!")
                                   : dc1_tr("終了", "RIDE OVER", "PERJALANAN SELESAI"),
                impl_->cleared_run ? 0x7CFFB2 : 0xFF9E7D,
                std::string(dc1_tr("スコア ", "SCORE ", "SKOR ")) + std::to_string(impl_->score) +
                    dc1_tr("     ベスト ", "     BEST ", "     TERBAIK ") + format_number(impl_->persist.high_score[idx]),
                "NICE " + std::to_string(impl_->hits) + "     MISS " + std::to_string(impl_->misses),
                dc1_ui_play_again(), dc1_ui_exit_story());
        }
    }
}

bool DcsvCircusPartyMinigame::active() const { return impl_->phase != Impl::Phase::Idle && !impl_->finished; }
bool DcsvCircusPartyMinigame::finished() const { return impl_->finished; }
bool DcsvCircusPartyMinigame::cleared_this_run() const { return impl_->cleared_run; }
DcsvCircusPartyMinigame::Game DcsvCircusPartyMinigame::game() const { return impl_->cur_game; }
int DcsvCircusPartyMinigame::score() const { return impl_->score; }
int DcsvCircusPartyMinigame::time_remaining_ms() const { return impl_->time_left_ms; }
bool DcsvCircusPartyMinigame::paused() const { return impl_->paused; }
bool DcsvCircusPartyMinigame::in_gameplay() const { return impl_->phase == Impl::Phase::Playing; }
const DcsvCircusPartyMinigame::PersistentState& DcsvCircusPartyMinigame::persistent_state() const {
    return impl_->persist;
}

bool DcsvCircusPartyMinigame::take_audio_request(PcmRequest* out) {
    if (!out) return false;
    if (impl_->audio_queue.empty())
        return impl_->cur_game == Game::JetCoaster && impl_->take_jet_track_audio(*out);
    *out = std::move(impl_->audio_queue.front());
    impl_->audio_queue.erase(impl_->audio_queue.begin());
    return true;
}

bool DcsvCircusPartyMinigame::take_stop_bgm_request() {
    if (!impl_->stop_bgm_pending) return false;
    impl_->stop_bgm_pending = false;
    return true;
}

DcsvCircusPartyMinigame::PersistentState
DcsvCircusPartyMinigame::load_persistent_state(const std::string& save_path) {
    PersistentState st;
    if (save_path.empty()) return st;
    std::ifstream f(save_path, std::ios::binary);
    if (!f) return st;
    uint8_t buf[24] = {};
    f.read(reinterpret_cast<char*>(buf), sizeof(buf));
    if (!f || read_u32(buf) != kSaveMagic) return st;
    const uint32_t mask = read_u32(buf + 4);
    for (int i = 0; i < 3; ++i) {
        st.cleared[i] = ((mask >> i) & 1u) != 0;
        st.high_score[i] = int(read_u32(buf + 8 + i * 4));
    }
    return st;
}

void DcsvCircusPartyMinigame::save_persistent_state(const std::string& save_path,
                                                    const PersistentState& state) {
    if (save_path.empty()) return;
    std::ofstream f(save_path, std::ios::binary | std::ios::trunc);
    if (!f) return;
    uint32_t mask = 0;
    for (int i = 0; i < 3; ++i) {
        if (state.cleared[i]) mask |= (1u << i);
    }
    uint32_t words[6] = {
        kSaveMagic,
        mask,
        uint32_t(std::max(0, state.high_score[0])),
        uint32_t(std::max(0, state.high_score[1])),
        uint32_t(std::max(0, state.high_score[2])),
        0u,
    };
    f.write(reinterpret_cast<const char*>(words), sizeof(words));
}

} // namespace dc4scene
