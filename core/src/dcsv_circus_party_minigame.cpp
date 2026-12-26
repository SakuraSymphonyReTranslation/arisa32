#include "arisa32/dcsv_circus_party_minigame.h"

#include "arisa32/dc1_minigame_help.h"
#include "arisa32/scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dc4scene {

namespace {

constexpr int kPlayX = 160; // Centered 4:3 (960x720) inside 1280x720
constexpr int kPlayW = 960;
constexpr int kPlayH = 720;
constexpr float kPi = 3.14159265f;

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
        std::ifstream f(path, std::ios::binary);
        if (!f) {
            if (error) *error = "Failed to open DATA.TCD: " + path;
            return false;
        }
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
        std::ifstream f(path_, std::ios::binary);
        if (!f) return false;
        f.seekg(it->second.offset);
        out->resize(it->second.size);
        f.read(reinterpret_cast<char*>(out->data()), it->second.size);
        return bool(f);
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
    static void lzss_decompress(const uint8_t* src, size_t src_sz, uint8_t* dst, size_t dst_sz) {
        size_t si = 0, di = 0;
        while (di < dst_sz && si < src_sz) {
            uint8_t flags = src[si++];
            for (int bit = 0; bit < 8 && di < dst_sz && si < src_sz; ++bit) {
                if (flags & 1u) {
                    dst[di++] = src[si++];
                } else {
                    if (si + 1 >= src_sz) return;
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
    }

    bool parse_slot(std::ifstream& f, uint32_t fcnt, uint32_t dcnt,
                    uint32_t name_off, uint32_t dlen, uint32_t flen) {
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
            if (o1 >= o0) entries_[dir_name + "/" + names[i]] = Entry{o0, o1 - o0};
        }
        return true;
    }

    std::string path_;
    std::unordered_map<std::string, Entry> entries_;
};

// ---------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------
std::u16string to_u16(const std::string& s) {
    std::u16string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(char16_t(c));
    return out;
}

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

void draw_line(std::vector<uint8_t>* frame, int x0, int y0, int x1, int y1,
               int thick, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    const int steps = std::max(1, std::max(std::abs(x1 - x0), std::abs(y1 - y0)));
    const int half = std::max(1, thick / 2);
    for (int i = 0; i <= steps; ++i) {
        const int px = x0 + ((x1 - x0) * i) / steps;
        const int py = y0 + ((y1 - y0) * i) / steps;
        fill_rect(frame, px - half, py - half, thick, thick, r, g, b, a);
    }
}

void blit_sprite_scaled(std::vector<uint8_t>* frame, const Sprite& sp,
                        int dx, int dy, int dw, int dh, uint8_t alpha = 255,
                        bool flip_x = false) {
    if (!frame || !sp.valid() || dw <= 0 || dh <= 0 || alpha == 0) return;
    const int x0 = std::max(0, dx);
    const int y0 = std::max(0, dy);
    const int x1 = std::min(kScreenW, dx + dw);
    const int y1 = std::min(kScreenH, dy + dh);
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
inline int pc_to_screen_x(int px) { return kPlayX + (px * 6) / 5; }
inline int pc_to_screen_y(int py) { return (py * 6) / 5; }
inline int pc_to_screen_len(int len) { return (len * 6) / 5; }
inline int screen_to_pc_x(int sx) { return ((sx - kPlayX) * 5) / 6; }
inline int screen_to_pc_y(int sy) { return (sy * 5) / 6; }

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
    case DcsvCircusPartyMinigame::Game::JetCoaster: return "CIRCUS COASTER";
    case DcsvCircusPartyMinigame::Game::ForestRun: return "FOREST FRUITS";
    case DcsvCircusPartyMinigame::Game::HorrorDoor: return "THE LOCKED DOOR";
    }
    return "CIRCUS PARTY";
}

const char* game_subtitle(DcsvCircusPartyMinigame::Game g) {
    switch (g) {
    case DcsvCircusPartyMinigame::Game::JetCoaster: return "Track the coaster car & snap Kotori when she smiles!";
    case DcsvCircusPartyMinigame::Game::ForestRun: return "Shake trees & bushes to grab more fruits than Nemu!";
    case DcsvCircusPartyMinigame::Game::HorrorDoor: return "Deduce the secret 4-statue order using HIT & BLOW clues!";
    }
    return "";
}

int clear_target_score(DcsvCircusPartyMinigame::Game g) {
    switch (g) {
    case DcsvCircusPartyMinigame::Game::JetCoaster: return 1000;
    case DcsvCircusPartyMinigame::Game::ForestRun: return 600;
    case DcsvCircusPartyMinigame::Game::HorrorDoor: return 4; // 4 HITs to clear
    }
    return 1000;
}

// Exact PC (800x600) layout constants for Game 3 (/3: Akazu no Tobira / The Locked Door)
constexpr int kDoorTimeLimitMs = 300000; // 5 minutes (0x45ACB8 stage 0 = 300,000 ms)
constexpr int kDoorPedestalX[4] = {168, 248, 328, 408};
constexpr int kDoorPedestalY = 168;
constexpr int kDoorFloorX[4] = {152, 232, 312, 392};
constexpr int kDoorFloorY = 392;
constexpr Rect kDoorBtnConfirmPc{504, 168, 64, 64};
constexpr Rect kDoorBtnHistoryPc{532, 234, 88, 34};
constexpr Rect kDoorBtnHourglassPc{584, 168, 64, 64};
constexpr Rect kDoorTitleBtnPc[3] = {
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
    int time_left_ms = 45000;
    int score = 0;
    int cpu_score = 0; // Rival Nemu score in Forest Fruits
    int combo = 0;
    int best_combo = 0;
    int hits = 0;
    int misses = 0;

    std::string popup_text;
    uint32_t popup_color = 0xFFE66D;
    int popup_ms = 0;

    // Input state
    bool pointer_down = false;
    bool btn_left = false;
    bool btn_right = false;
    bool btn_up = false;
    bool btn_down = false;
    bool btn_action = false;

    // Audio queue
    std::vector<PcmRequest> audio_queue;
    bool stop_bgm_pending = false;

    // Loaded sprites
    Sprite sp_title;
    Sprite sp_h2p[2];
    int h2p_page = 0;
    Dc1HelpLang help_lang = Dc1HelpLang::En; // Resolved from dc4::get_language() (ID patch: ID/EN toggle, EN patch: EN only)
    bool h2p_return_to_play = false;
    Sprite sp_bg[2];
    Sprite sp_frame_overlay;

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
    std::array<Sprite, 6> jet_kotori;     // JET_CHRA00_00..05 (smiling/posing)
    std::array<Sprite, 6> jet_junichi;    // JET_CHRE00_00..05 (blurry/facing away)
    std::array<Sprite, 6> jet_ride;       // JET_RIDE01_00..05 (coaster car)
    std::array<Sprite, 4> jet_hana;       // JET_HANAP01..04 (sparkle petals)
    Sprite sp_jet_joint;

    // Game 2 (/2 Forest Fruits) sprites
    std::array<Sprite, 5> ara_miharu;     // ARA_CHRA01..05 (player)
    std::array<Sprite, 5> ara_nemu;       // ARA_CHRB01..05 (rival CPU)
    std::array<Sprite, 2> ara_tree;       // ARA_TREE01..02
    std::array<Sprite, 2> ara_grass;      // ARA_GRASS01..02
    Sprite ara_lake;                      // ARA_LAKE01
    std::array<Sprite, 6> ara_fruits;     // ARA_FOODB03..08
    std::array<Sprite, 2> ara_jama;       // ARA_JAMA01..02 (trap/bug)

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
    float jet_cam_x = 640.0f;
    float jet_cam_y = 360.0f;
    float jet_coaster_t = 0.0f;  // parametric position along rollercoaster loop
    float jet_car_x = 640.0f;
    float jet_car_y = 360.0f;
    float jet_car_speed = 0.55f;
    bool jet_kotori_posing = true;
    int jet_pose_timer_ms = 2000;
    bool jet_zoom = false;
    int jet_flash_ms = 0;
    int jet_cooldown_ms = 0;
    int jet_film_left = 12;
    int jet_sparkle_ms = 0;

    // --- Game 2: Forest Fruits vs Nemu (/2) ---
    struct ForestSpot {
        float x = 0, y = 0;
        int kind = 0; // 0=tree, 1=grass, 2=lake
        int fruit_idx = 0;
        bool has_item = false;
        bool is_trap = false;
        int respawn_ms = 0;
        int shake_ms = 0;
    };
    struct FallingFruit {
        float x = 0, y = 0, vx = 0, vy = 0;
        int fruit_idx = 0;
        int life_ms = 0;
        bool for_player = true;
    };
    float ara_x = 460.0f, ara_y = 430.0f;
    int ara_facing = 0;
    int ara_anim_ms = 0;
    int ara_stun_ms = 0;
    int ara_action_ms = 0;
    // Rival CPU (Nemu)
    float nemu_x = 820.0f, nemu_y = 430.0f;
    int nemu_facing = 1;
    int nemu_anim_ms = 0;
    int nemu_target_spot = -1;
    int nemu_action_cd_ms = 800;
    std::vector<ForestSpot> ara_spots;
    std::vector<FallingFruit> ara_drops;

    // --- Game 3: Akazu no Tobira — Utamaru Hit & Blow Logic Puzzle (/3) ---
    struct DoorAttempt {
        std::array<int, 4> guess = {0, 0, 0, 0}; // statue IDs 1..4
        int hit = 0;
        int blow = 0;
    };
    enum class DoorOutcome { None, TimeOver, Miss, Clear };

    int door_title_sel = 0;                  // 0=START, 1=HOW TO PLAY, 2=EXIT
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
    Rect rc_title_start{460, 560, 190, 58};
    Rect rc_title_h2p{670, 560, 190, 58};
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

    // Left D-pad (below y=350, clear of top-left Android pills)
    Rect rc_pad_up{48, 360, 68, 68};
    Rect rc_pad_down{48, 504, 68, 68};
    Rect rc_pad_left{8, 432, 68, 68};
    Rect rc_pad_right{88, 432, 68, 68};
    // Right action buttons
    Rect rc_act_primary{1130, 468, 136, 112};
    Rect rc_act_secondary{1130, 342, 136, 102};

    uint32_t next_rand() {
        rng = rng * 1664525u + 1013904223u;
        return rng;
    }

    int rand_range(int lo, int hi) {
        if (hi <= lo) return lo;
        return lo + int(next_rand() % uint32_t(hi - lo + 1));
    }

    void queue_se(const std::string& name, bool loop = false, bool is_bgm = false) {
        if (!tcd_loaded) return;
        PcmRequest req;
        if (tcd.decode_se(name, &req, loop, is_bgm)) {
            audio_queue.push_back(std::move(req));
        }
    }

    void show_popup(const std::string& text, uint32_t color, int ms = 900) {
        popup_text = text;
        popup_color = color;
        popup_ms = ms;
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

    void load_game_assets() {
        sp_title = {};
        sp_h2p[0] = {};
        sp_h2p[1] = {};
        sp_bg[0] = {};
        sp_bg[1] = {};
        sp_frame_overlay = {};
        if (!tcd_loaded) return;

        switch (cur_game) {
        case Game::JetCoaster:
            tcd.decode_spd8("TITLE01", &sp_title);
            tcd.decode_spd8("H2P01", &sp_h2p[0]);
            tcd.decode_spd8("JET_BG", &sp_bg[0]);
            tcd.decode_spd8("JET_BG2", &sp_bg[1]);
            tcd.decode_spd8("JET_FLAME", &sp_frame_overlay, true);
            tcd.decode_spd8("JET_JOINT", &sp_jet_joint, true);
            for (int i = 0; i < 12; ++i) {
                char nm[32];
                std::snprintf(nm, sizeof(nm), "JET_COURSE%03d", i * 30);
                tcd.decode_spd8(nm, &jet_course[i], true);
            }
            for (int i = 0; i < 6; ++i) {
                tcd.decode_spd8(fmt2("JET_CHRA00_", i), &jet_kotori[i], true);
                tcd.decode_spd8(fmt2("JET_CHRE00_", i), &jet_junichi[i], true);
                tcd.decode_spd8(fmt2("JET_RIDE01_", i), &jet_ride[i], true);
            }
            for (int i = 0; i < 4; ++i) {
                tcd.decode_spd8(fmt2("JET_HANAP", i + 1), &jet_hana[i], true);
            }
            break;

        case Game::ForestRun:
            tcd.decode_spd8("TITLE02", &sp_title);
            tcd.decode_spd8("H2P02", &sp_h2p[0]);
            tcd.decode_spd8("ARA_FLAME", &sp_bg[0]);
            tcd.decode_spd8("ARA_FLAME2", &sp_frame_overlay, true);
            for (int i = 0; i < 5; ++i) {
                tcd.decode_spd8(fmt2("ARA_CHRA", i + 1), &ara_miharu[i], true);
                tcd.decode_spd8(fmt2("ARA_CHRB", i + 1), &ara_nemu[i], true);
            }
            tcd.decode_spd8("ARA_TREE01", &ara_tree[0], true);
            tcd.decode_spd8("ARA_TREE02", &ara_tree[1], true);
            tcd.decode_spd8("ARA_GRASS01", &ara_grass[0], true);
            tcd.decode_spd8("ARA_GRASS02", &ara_grass[1], true);
            tcd.decode_spd8("ARA_LAKE01", &ara_lake, true);
            for (int i = 0; i < 6; ++i) {
                tcd.decode_spd8(fmt2("ARA_FOODB", i + 3), &ara_fruits[i], true);
            }
            tcd.decode_spd8("ARA_JAMA01", &ara_jama[0], true);
            tcd.decode_spd8("ARA_JAMA02", &ara_jama[1], true);
            break;

        case Game::HorrorDoor:
            load_door_assets();
            break;
        }
    }

    void begin_gameplay() {
        phase = Phase::Ready;
        phase_ms = 0;
        paused = false;
        score = 0;
        cpu_score = 0;
        combo = 0;
        best_combo = 0;
        hits = 0;
        misses = 0;
        popup_ms = 0;
        cleared_run = false;
        btn_left = btn_right = btn_up = btn_down = btn_action = false;

        switch (cur_game) {
        case Game::JetCoaster:
            time_left_ms = 45000;
            jet_cam_x = float(kPlayX + kPlayW / 2);
            jet_cam_y = float(kPlayH / 2);
            jet_coaster_t = 0.0f;
            jet_car_speed = 0.62f;
            jet_kotori_posing = true;
            jet_pose_timer_ms = 2200;
            jet_zoom = false;
            jet_flash_ms = 0;
            jet_cooldown_ms = 0;
            jet_film_left = 12;
            jet_sparkle_ms = 0;
            update_jet_car_pos();
            queue_se("0X_BGM_COURSE", true, true);
            queue_se("01_START_SPEED");
            break;

        case Game::ForestRun:
            time_left_ms = 45000;
            ara_x = float(kPlayX + 260);
            ara_y = 430.0f;
            ara_facing = 0;
            ara_stun_ms = 0;
            ara_action_ms = 0;
            nemu_x = float(kPlayX + kPlayW - 260);
            nemu_y = 430.0f;
            nemu_facing = 1;
            nemu_target_spot = -1;
            nemu_action_cd_ms = 900;
            ara_drops.clear();
            init_forest_spots();
            queue_se("0X_BGM_FOREST", true, true);
            break;

        case Game::HorrorDoor:
            time_left_ms = kDoorTimeLimitMs;
            setup_door_game();
            queue_se("0X_BGM_HORROR", true, true);
            break;
        }
        queue_se("0X_GAMESTART");
    }

    void finish_gameplay() {
        phase = Phase::Result;
        phase_ms = 0;
        paused = false;
        stop_bgm_pending = true;

        const int target = clear_target_score(cur_game);
        bool ok = false;
        if (cur_game == Game::HorrorDoor) {
            ok = (door_outcome == DoorOutcome::Clear);
        } else if (cur_game == Game::ForestRun) {
            ok = (score >= target && score >= cpu_score);
        } else {
            ok = (score >= target);
        }
        cleared_run = ok;

        const int idx = game_index(cur_game);
        if (ok) {
            persist.cleared[idx] = true;
            if (cur_game != Game::HorrorDoor) queue_se("17_GAMECLEAR");
        } else {
            if (cur_game != Game::HorrorDoor) queue_se("0X_GAMEOVER");
        }
        if (score > persist.high_score[idx]) {
            persist.high_score[idx] = score;
        }
        save_persistent_state(save_path, persist);
    }

    // -----------------------------------------------------------------------
    // Game 1 (/1): Jet Coaster Rail Photo Shoot
    // -----------------------------------------------------------------------
    void update_jet_car_pos() {
        // Figure-8 / looping amusement park coaster path inside the 960x720 viewport
        const float cx = float(kPlayX + kPlayW / 2);
        const float cy = 370.0f;
        jet_car_x = cx + std::sin(jet_coaster_t) * 340.0f;
        jet_car_y = cy + std::sin(jet_coaster_t * 2.0f) * 145.0f - std::cos(jet_coaster_t) * 55.0f;
    }

    void snap_jet_photo() {
        if (jet_cooldown_ms > 0 || jet_film_left <= 0) return;
        jet_cooldown_ms = 320;
        jet_flash_ms = 160;
        --jet_film_left;
        queue_se("06_SHOT_01");

        const float rx = jet_zoom ? 90.0f : 128.0f;
        const float ry = jet_zoom ? 76.0f : 108.0f;
        const float dx = std::fabs(jet_car_x - jet_cam_x);
        const float dy = std::fabs(jet_car_y - jet_cam_y);
        if (dx > rx || dy > ry) {
            combo = 0;
            ++misses;
            queue_se("08_MISS");
            show_popup("OUT OF FRAME!", 0xFF7B7B, 750);
        } else if (!jet_kotori_posing) {
            combo = 0;
            ++misses;
            score = std::max(0, score - 50);
            queue_se("0X_BAD");
            show_popup("NOT SMILING! -50", 0xFFB86C, 800);
        } else {
            ++hits;
            ++combo;
            best_combo = std::max(best_combo, combo);
            const float center_acc = 1.0f - std::clamp((dx / rx + dy / ry) * 0.5f, 0.0f, 1.0f);
            const int pts = int((jet_zoom ? 320 : 200) + center_acc * 160.0f) + std::min(combo - 1, 5) * 40;
            score += pts;
            jet_sparkle_ms = 700;
            queue_se("07_SUCCESS");
            show_popup((center_acc > 0.65f ? "PERFECT SMILE! +" : "NICE SHOT! +") + std::to_string(pts),
                       0x7CFFB2, 900);
        }

        if (jet_film_left <= 0) {
            finish_gameplay();
        }
    }

    void update_jet(uint32_t dt_ms) {
        const float dt = float(dt_ms) / 1000.0f;
        if (jet_flash_ms > 0) jet_flash_ms = std::max(0, jet_flash_ms - int(dt_ms));
        if (jet_cooldown_ms > 0) jet_cooldown_ms = std::max(0, jet_cooldown_ms - int(dt_ms));
        if (jet_sparkle_ms > 0) jet_sparkle_ms = std::max(0, jet_sparkle_ms - int(dt_ms));

        // Coaster speeds up gently over time
        const float elapsed_ratio = 1.0f - float(time_left_ms) / 45000.0f;
        jet_car_speed = 0.60f + elapsed_ratio * 0.48f;
        jet_coaster_t += jet_car_speed * dt;
        update_jet_car_pos();

        // Toggle Kotori smiling vs ducking/turning away
        jet_pose_timer_ms -= int(dt_ms);
        if (jet_pose_timer_ms <= 0) {
            jet_kotori_posing = !jet_kotori_posing;
            jet_pose_timer_ms = jet_kotori_posing ? rand_range(2200, 3400) : rand_range(950, 1550);
        }

        const float speed = jet_zoom ? 320.0f : 440.0f;
        if (btn_left) jet_cam_x -= speed * dt;
        if (btn_right) jet_cam_x += speed * dt;
        if (btn_up) jet_cam_y -= speed * dt;
        if (btn_down) jet_cam_y += speed * dt;
        jet_cam_x = std::clamp(jet_cam_x, float(kPlayX + 90), float(kPlayX + kPlayW - 90));
        jet_cam_y = std::clamp(jet_cam_y, 120.0f, float(kPlayH - 90));
    }

    // -----------------------------------------------------------------------
    // Game 2 (/2): Forest Fruits vs Nemu
    // -----------------------------------------------------------------------
    void init_forest_spots() {
        ara_spots.clear();
        const struct { float x; float y; int kind; } layout[] = {
            {290, 210, 0}, {500, 185, 0}, {740, 190, 0}, {970, 215, 0},
            {340, 405, 1}, {640, 375, 2}, {940, 415, 1},
            {310, 585, 1}, {590, 595, 0}, {890, 585, 1},
        };
        for (const auto& p : layout) {
            ForestSpot s;
            s.x = p.x;
            s.y = p.y;
            s.kind = p.kind;
            roll_forest_spot(&s);
            ara_spots.push_back(s);
        }
    }

    void roll_forest_spot(ForestSpot* s) {
        s->has_item = true;
        s->is_trap = (next_rand() % 5u) == 0;
        s->fruit_idx = int(next_rand() % 6u);
        s->respawn_ms = 0;
        s->shake_ms = 0;
    }

    void trigger_forest_search() {
        if (ara_stun_ms > 0) return;
        ara_action_ms = 240;
        int best = -1;
        float best_d = 128.0f;
        for (int i = 0; i < int(ara_spots.size()); ++i) {
            const float dx = ara_spots[i].x - ara_x;
            const float dy = ara_spots[i].y - ara_y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < best_d) {
                best_d = d;
                best = i;
            }
        }
        if (best < 0) {
            queue_se("11_GRASS_ATTACK_01");
            return;
        }
        auto& sp = ara_spots[best];
        sp.shake_ms = 340;
        queue_se(sp.kind == 0 ? "10_WOOD_ATTACK_01" : (sp.kind == 2 ? "12_WATER" : "11_GRASS_ATTACK_01"));
        if (!sp.has_item) {
            show_popup("EMPTY...", 0xCBD5E1, 550);
            return;
        }
        sp.has_item = false;
        sp.respawn_ms = rand_range(2600, 4200);
        if (sp.is_trap) {
            combo = 0;
            ++misses;
            ara_stun_ms = 750;
            score = std::max(0, score - 80);
            queue_se("0X_JAM");
            show_popup("BUG TRAP! -80", 0xFF7B7B, 850);
            return;
        }
        ++hits;
        ++combo;
        best_combo = std::max(best_combo, combo);
        const int pts = 110 + (sp.fruit_idx % 3) * 35 + std::min(combo - 1, 5) * 25;
        score += pts;
        ara_drops.push_back({sp.x, sp.y - 44.0f, float(rand_range(-50, 50)), -130.0f, sp.fruit_idx, 560, true});
        queue_se("0X_FRUIT_GET");
        show_popup("FRUIT! +" + std::to_string(pts), 0xFFE66D, 800);
    }

    void update_forest(uint32_t dt_ms) {
        const float dt = float(dt_ms) / 1000.0f;
        if (ara_stun_ms > 0) ara_stun_ms = std::max(0, ara_stun_ms - int(dt_ms));
        if (ara_action_ms > 0) ara_action_ms = std::max(0, ara_action_ms - int(dt_ms));

        bool moved = false;
        if (ara_stun_ms == 0) {
            const float speed = 350.0f;
            if (btn_left) { ara_x -= speed * dt; ara_facing = 1; moved = true; }
            if (btn_right) { ara_x += speed * dt; ara_facing = 0; moved = true; }
            if (btn_up) { ara_y -= speed * dt; moved = true; }
            if (btn_down) { ara_y += speed * dt; moved = true; }
            ara_x = std::clamp(ara_x, float(kPlayX + 64), float(kPlayX + kPlayW - 64));
            ara_y = std::clamp(ara_y, 145.0f, float(kPlayH - 64));
        }
        if (moved) ara_anim_ms += int(dt_ms);

        // Rival Nemu AI gently roaming & harvesting fruits
        nemu_action_cd_ms = std::max(0, nemu_action_cd_ms - int(dt_ms));
        if (nemu_target_spot < 0 || nemu_target_spot >= int(ara_spots.size()) ||
            !ara_spots[nemu_target_spot].has_item) {
            nemu_target_spot = -1;
            float best_d = 1e9f;
            for (int i = 0; i < int(ara_spots.size()); ++i) {
                if (!ara_spots[i].has_item || ara_spots[i].is_trap) continue;
                const float d = std::hypot(ara_spots[i].x - nemu_x, ara_spots[i].y - nemu_y);
                if (d < best_d) { best_d = d; nemu_target_spot = i; }
            }
        }
        if (nemu_target_spot >= 0) {
            auto& sp = ara_spots[nemu_target_spot];
            const float dx = sp.x - nemu_x;
            const float dy = sp.y - nemu_y;
            const float dist = std::hypot(dx, dy);
            if (dist > 46.0f) {
                const float nspd = 175.0f;
                nemu_x += (dx / dist) * nspd * dt;
                nemu_y += (dy / dist) * nspd * dt;
                nemu_facing = (dx < 0) ? 1 : 0;
                nemu_anim_ms += int(dt_ms);
            } else if (nemu_action_cd_ms == 0) {
                sp.shake_ms = 280;
                sp.has_item = false;
                sp.respawn_ms = rand_range(2800, 4400);
                cpu_score += 95;
                ara_drops.push_back({sp.x, sp.y - 44.0f, float(rand_range(-40, 40)), -110.0f, sp.fruit_idx, 520, false});
                nemu_action_cd_ms = 1400;
                nemu_target_spot = -1;
            }
        }

        for (auto& sp : ara_spots) {
            if (sp.shake_ms > 0) sp.shake_ms = std::max(0, sp.shake_ms - int(dt_ms));
            if (!sp.has_item) {
                sp.respawn_ms -= int(dt_ms);
                if (sp.respawn_ms <= 0) roll_forest_spot(&sp);
            }
        }
        for (auto& d : ara_drops) {
            d.x += d.vx * dt;
            d.y += d.vy * dt;
            d.vy += 380.0f * dt;
            d.life_ms -= int(dt_ms);
        }
        ara_drops.erase(
            std::remove_if(ara_drops.begin(), ara_drops.end(), [](const FallingFruit& d) {
                return d.life_ms <= 0;
            }),
            ara_drops.end());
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

    void open_help(bool return_to_play) {
        h2p_page = 0;
        h2p_return_to_play = return_to_play;
        help_lang = dc1_help_initial_lang(sp_h2p[0].valid());
        phase = Phase::HowToPlay;
    }

    void door_confirm_title_selection() {
        if (door_title_sel == 0) {
            begin_gameplay();
        } else if (door_title_sel == 1) {
            open_help(false);
            queue_se("15_PIC_02");
        } else {
            stop_bgm_pending = true;
            finished = true;
            phase = Phase::Idle;
        }
    }

    void handle_door_title_down(int x, int y) {
        if (rc_title_exit.contains(x, y)) {
            stop_bgm_pending = true;
            finished = true;
            phase = Phase::Idle;
            return;
        }
        if (rc_door_menu_up.contains(x, y)) {
            door_title_sel = (door_title_sel + 2) % 3;
            queue_se("15_PIC_02");
            return;
        }
        if (rc_door_menu_down.contains(x, y)) {
            door_title_sel = (door_title_sel + 1) % 3;
            queue_se("15_PIC_02");
            return;
        }
        if (rc_door_menu_ok.contains(x, y)) {
            door_confirm_title_selection();
            return;
        }
        const int px = screen_to_pc_x(x);
        const int py = screen_to_pc_y(y);
        for (int i = 0; i < 3; ++i) {
            if (!kDoorTitleBtnPc[i].contains(px, py)) continue;
            door_title_sel = i;
            door_confirm_title_selection();
            return;
        }
        if (rc_door_help_margin.contains(x, y)) {
            open_help(false);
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
            phase = h2p_return_to_play ? Phase::Playing : Phase::Title;
            h2p_return_to_play = false;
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
            open_help(true);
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
    void handle_pointer_down(int x, int y) {
        if (phase == Phase::Title) {
            if (cur_game == Game::HorrorDoor) {
                handle_door_title_down(x, y);
                return;
            }
            if (rc_title_exit.contains(x, y)) {
                stop_bgm_pending = true;
                finished = true;
                phase = Phase::Idle;
                return;
            }
            if (rc_title_h2p.contains(x, y) || rc_door_help_margin.contains(x, y)) {
                open_help(false);
                queue_se("14_GET");
                return;
            }
            if (rc_title_start.contains(x, y) || (x >= kPlayX && x < kPlayX + kPlayW && y > 160)) {
                begin_gameplay();
                return;
            }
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
                phase = h2p_return_to_play ? Phase::Playing : Phase::Title;
                h2p_return_to_play = false;
                queue_se("14_GET");
                return;
            }
            if (sp_h2p[1].valid() && h2p_page == 0) {
                h2p_page = 1;
                queue_se("14_GET");
            } else {
                phase = h2p_return_to_play ? Phase::Playing : Phase::Title;
                h2p_return_to_play = false;
                queue_se("14_GET");
            }
            return;
        }

        if (phase == Phase::Result) {
            if (rc_modal_primary.contains(x, y)) {
                begin_gameplay();
                return;
            }
            if (rc_modal_secondary.contains(x, y)) {
                stop_bgm_pending = true;
                finished = true;
                phase = Phase::Idle;
                return;
            }
            return;
        }

        if (phase == Phase::Playing || phase == Phase::Ready) {
            if (paused) {
                if (rc_modal_primary.contains(x, y)) { paused = false; return; }
                if (rc_modal_tertiary.contains(x, y)) {
                    paused = false;
                    open_help(true);
                    return;
                }
                if (rc_modal_secondary.contains(x, y)) {
                    stop_bgm_pending = true;
                    finished = true;
                    phase = Phase::Idle;
                    return;
                }
                return;
            }
            if (rc_pause.contains(x, y)) {
                paused = true;
                pointer_down = false;
                btn_left = btn_right = btn_up = btn_down = btn_action = false;
                return;
            }
            if (phase != Phase::Playing) return;

            if (cur_game == Game::HorrorDoor) {
                handle_door_play_down(x, y);
                return;
            }

            if (rc_act_primary.contains(x, y)) {
                btn_action = true;
                if (cur_game == Game::JetCoaster) snap_jet_photo();
                else if (cur_game == Game::ForestRun) trigger_forest_search();
                return;
            }
            if (cur_game == Game::JetCoaster && rc_act_secondary.contains(x, y)) {
                jet_zoom = !jet_zoom;
                queue_se("14_GET");
                return;
            }
            if (update_dpad(x, y)) return;

            if (x >= kPlayX && x < kPlayX + kPlayW) {
                if (cur_game == Game::JetCoaster) {
                    jet_cam_x = std::clamp(float(x), float(kPlayX + 90), float(kPlayX + kPlayW - 90));
                    jet_cam_y = std::clamp(float(y), 120.0f, float(kPlayH - 90));
                    snap_jet_photo();
                } else if (cur_game == Game::ForestRun) {
                    const float dx = float(x) - ara_x;
                    const float dy = float(y) - ara_y;
                    if (dx * dx + dy * dy < 105.0f * 105.0f) {
                        trigger_forest_search();
                    } else {
                        btn_left = dx < -24.0f;
                        btn_right = dx > 24.0f;
                        btn_up = dy < -24.0f;
                        btn_down = dy > 24.0f;
                    }
                }
            }
        }
    }

    bool update_dpad(int x, int y) {
        if (x >= kPlayX) return false;
        btn_left = rc_pad_left.contains(x, y);
        btn_right = rc_pad_right.contains(x, y);
        btn_up = rc_pad_up.contains(x, y);
        btn_down = rc_pad_down.contains(x, y);
        return btn_left || btn_right || btn_up || btn_down;
    }

    // -----------------------------------------------------------------------
    // Drawing
    // -----------------------------------------------------------------------
    void draw_side_margins(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        fill_rect(frame, 0, 0, kPlayX, kScreenH, 16, 22, 36, 255);
        fill_rect(frame, kPlayX + kPlayW, 0, kScreenW - (kPlayX + kPlayW), kScreenH, 16, 22, 36, 255);
        stroke_rect(frame, kPlayX - 2, 0, kPlayW + 4, kScreenH, 2, 90, 120, 165, 255);

        if (cur_game == Game::HorrorDoor) {
            draw_door_side_margins(font, frame);
            return;
        }
        if (phase == Phase::Title) {
            draw_button(font, frame, rc_door_help_margin, dc1_help_margin_label(),
                        false, 48, 86, 152, 17.0f);
            return;
        }
        if (phase != Phase::Playing && phase != Phase::Ready) return;

        draw_button(font, frame, rc_pause, dc1_ui_pause_btn(), paused, 42, 62, 102, 18.0f);

        const int rx = kPlayX + kPlayW + 80;
        draw_text_centered(font, frame, "SCORE", rx, 114, 16.0f, 0x94A3B8);
        draw_text_centered(font, frame, format_number(score), rx, 142, 22.0f, 0xFFE66D);

        draw_text_centered(font, frame, "TIME", rx, 186, 16.0f, 0x94A3B8);
        const int secs = std::max(0, (time_left_ms + 999) / 1000);
        draw_text_centered(font, frame, std::to_string(secs) + "s", rx, 214, 23.0f,
                           secs <= 10 ? 0xFF7B7B : 0xFFFFFF);

        if (cur_game == Game::JetCoaster) {
            draw_text_centered(font, frame, "FILM LEFT", rx, 258, 15.0f, 0x94A3B8);
            draw_text_centered(font, frame, std::to_string(jet_film_left), rx, 286, 22.0f, 0x7CFFB2);
        } else {
            draw_text_centered(font, frame, "NEMU", rx, 258, 15.0f, 0xFFAECC);
            draw_text_centered(font, frame, format_number(cpu_score), rx, 286, 20.0f, 0xFFAECC);
        }

        // Left-side D-pad (clear of top-left Android pills y < 230)
        draw_button(font, frame, rc_pad_up, "^", btn_up, 44, 62, 92, 24.0f);
        draw_button(font, frame, rc_pad_down, "v", btn_down, 44, 62, 92, 24.0f);
        draw_button(font, frame, rc_pad_left, "<", btn_left, 44, 62, 92, 24.0f);
        draw_button(font, frame, rc_pad_right, ">", btn_right, 44, 62, 92, 24.0f);

        if (cur_game == Game::JetCoaster) {
            draw_button(font, frame, rc_act_secondary, jet_zoom ? "ZOOM ON" : "ZOOM",
                        jet_zoom, 52, 82, 130, 18.0f);
            draw_button(font, frame, rc_act_primary, "SNAP", btn_action, 196, 68, 92, 24.0f);
        } else {
            draw_button(font, frame, rc_act_primary, "SEARCH", btn_action, 56, 142, 78, 22.0f);
        }
    }

    void draw_door_side_margins(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        const int rx = kPlayX + kPlayW + 80;
        if (phase == Phase::Title) {
            draw_button(font, frame, rc_title_exit, dc1_tr("終了", "EXIT", "KELUAR"), false, 146, 52, 64, 18.0f);
            draw_button(font, frame, rc_door_help_margin, dc1_help_margin_label(),
                        false, 48, 86, 152, 17.0f);
            if (persist.cleared[2]) {
                draw_text_centered(font, frame, "CLEARED", rx, 136, 18.0f, 0x7CFFB2);
            }
            if (persist.high_score[2] > 0) {
                draw_text_centered(font, frame, "BEST", rx, 176, 15.0f, 0x94A3B8);
                draw_text_centered(font, frame, format_number(persist.high_score[2]), rx, 204, 20.0f, 0xFFE66D);
            }
            draw_button(font, frame, rc_door_menu_up, "UP", false, 38, 48, 84, 19.0f);
            draw_button(font, frame, rc_door_menu_down, "DOWN", false, 38, 48, 84, 19.0f);
            draw_button(font, frame, rc_door_menu_ok, "OK", true, 54, 126, 84, 21.0f);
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
        if (cur_game == Game::HorrorDoor) {
            draw_door_title(font, frame);
            return;
        }
        if (sp_title.valid()) {
            blit_sprite_scaled(frame, sp_title, kPlayX, 0, kPlayW, kPlayH);
        } else {
            fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 24, 34, 62, 255);
        }
        fill_rect(frame, kPlayX + 60, 520, kPlayW - 120, 168, 12, 18, 34, 215);
        stroke_rect(frame, kPlayX + 60, 520, kPlayW - 120, 168, 2, 255, 220, 120, 235);

        const int idx = game_index(cur_game);
        draw_text_centered(font, frame, game_title(cur_game), kScreenW / 2, 548, 22.0f, 0xFFE66D);
        draw_button(font, frame, rc_title_start, "START", false, 44, 138, 86, 22.0f);
        draw_button(font, frame, rc_title_h2p, "HOW TO PLAY", false, 52, 92, 158, 18.0f);
        draw_button(font, frame, rc_title_exit, "EXIT", false, 146, 52, 64, 18.0f);

        const std::string status = std::string(persist.cleared[idx] ? "CLEARED  |  " : "") +
                                   "BEST: " + format_number(persist.high_score[idx]);
        draw_text_centered(font, frame, status, kScreenW / 2, 660, 18.0f,
                           persist.cleared[idx] ? 0x7CFFB2 : 0xE2E8F0);
    }

    void draw_door_title(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (sp_bg[0].valid()) {
            blit_sprite_pc(frame, sp_bg[0], 0, 0);
        } else {
            fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 24, 24, 42, 255);
        }
        if (sp_title.valid()) {
            blit_sprite_pc(frame, sp_title, 144, 152);
            // Highlight selected button using authentic T_TRG* sprites (0x45AA38 + (144, 152))
            if (door_title_sel == 0) {
                blit_sprite_pc(frame, sp_title_trg1[0], 260, 336);
                blit_sprite_pc(frame, sp_title_trg1[1], 388, 336);
                blit_sprite_pc(frame, sp_title_trg1[2], 516, 336);
            } else if (door_title_sel == 1) {
                blit_sprite_pc(frame, sp_title_trg2[0], 274, 403);
                blit_sprite_pc(frame, sp_title_trg2[1], 402, 403);
            } else if (door_title_sel == 2) {
                blit_sprite_pc(frame, sp_title_trg3[0], 274, 472);
                blit_sprite_pc(frame, sp_title_trg3[1], 402, 472);
            }
            return;
        }
        // Fallback when DATA.TCD is absent (desktop unit tests)
        fill_rect(frame, kPlayX + 172, 182, 616, 462, 14, 18, 32, 230);
        stroke_rect(frame, kPlayX + 172, 182, 616, 462, 3, 220, 180, 255, 245);
        draw_text_centered(font, frame, "THE LOCKED DOOR", kScreenW / 2, 286, 34.0f, 0xFFE66D);
        draw_text_centered(font, frame, "GAME START", kScreenW / 2, 434, 26.0f,
                           door_title_sel == 0 ? 0xFF6B6B : 0xCBD5E1);
        draw_text_centered(font, frame, "HOW TO PLAY", kScreenW / 2, 514, 24.0f,
                           door_title_sel == 1 ? 0xFF6B6B : 0xCBD5E1);
        draw_text_centered(font, frame, "EXIT", kScreenW / 2, 594, 24.0f,
                           door_title_sel == 2 ? 0xFF6B6B : 0xCBD5E1);
    }

    void draw_how_to_play(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (cur_game == Game::HorrorDoor) {
            draw_door_how_to_play(font, frame);
            return;
        }
        const bool is_id = (help_lang == Dc1HelpLang::Id);
        const bool use_jp = (help_lang == Dc1HelpLang::Jp && sp_h2p[0].valid());
        if (use_jp) {
            blit_sprite_scaled(frame, sp_h2p[0], kPlayX, 0, kPlayW, kPlayH);
        } else {
            fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 20, 30, 62, 255);
            stroke_rect(frame, kPlayX + 24, 24, kPlayW - 48, kPlayH - 48, 3, 180, 210, 255, 240);
            const std::string title = is_id
                ? (cur_game == Game::JetCoaster ? "CARA MAIN: CIRCUS COASTER" : "CARA MAIN: FOREST FRUITS")
                : (cur_game == Game::JetCoaster ? "HOW TO PLAY: CIRCUS COASTER" : "HOW TO PLAY: FOREST FRUITS");
            draw_text_centered(font, frame, title, kScreenW / 2, 108, 28.0f, 0xFFE66D);

            const int lx = kPlayX + 86;
            if (cur_game == Game::JetCoaster) {
                draw_text_left(font, frame, is_id ? "1. TUJUAN" : "1. GOAL", lx, 180, 21.0f, 0xFFE66D);
                draw_text_left(font, frame, is_id
                    ? "Ikuti kereta roller coaster dengan jendela kamera."
                    : "Track the roller coaster car inside the viewfinder.", lx, 218, 19.0f, 0xFFFFFF);
                draw_text_left(font, frame, is_id
                    ? "Ambil foto Kotori saat ia tersenyum (SMILE!)."
                    : "Snap Kotori's photo when she smiles (SMILE!).", lx, 250, 19.0f, 0x7CFFB2);
                draw_text_left(font, frame, is_id ? "2. KONTROL" : "2. CONTROLS", lx, 314, 21.0f, 0xFFE66D);
                draw_text_left(font, frame, is_id
                    ? "- D-Pad kiri atau sentuh layar untuk mengarahkan kamera."
                    : "- Left D-Pad or tap the screen to aim the camera.", lx, 352, 18.0f, 0xFFFFFF);
                draw_text_left(font, frame, is_id
                    ? "- ZOOM memperbesar bingkai & bonus skor lebih tinggi."
                    : "- ZOOM narrows the frame for a higher score bonus.", lx, 386, 18.0f, 0x93C5FD);
                draw_text_left(font, frame, is_id
                    ? "- SNAP untuk memotret (film terbatas: 12 lembar)."
                    : "- SNAP to take a shot (12 film shots total).", lx, 420, 18.0f, 0xFBBF24);
                draw_text_left(font, frame, is_id
                    ? "Target lulus: skor minimal 1.000 poin."
                    : "Clear goal: reach at least 1,000 points.", lx, 480, 19.0f, 0x7CFFB2);
            } else {
                draw_text_left(font, frame, is_id ? "1. TUJUAN" : "1. GOAL", lx, 180, 21.0f, 0xFFE66D);
                draw_text_left(font, frame, is_id
                    ? "Kumpulkan buah lebih banyak dari Nemu sebelum waktu habis!"
                    : "Collect more fruits than Nemu before time runs out!", lx, 218, 19.0f, 0xFFFFFF);
                draw_text_left(font, frame, is_id
                    ? "Hati-hati dengan jebakan serangga (mengurangi skor & stun)."
                    : "Watch out for bug traps (score penalty & brief stun).", lx, 250, 19.0f, 0xFCA5A5);
                draw_text_left(font, frame, is_id ? "2. KONTROL" : "2. CONTROLS", lx, 314, 21.0f, 0xFFE66D);
                draw_text_left(font, frame, is_id
                    ? "- D-Pad kiri atau sentuh area untuk bergerak."
                    : "- Left D-Pad or tap the field to move around.", lx, 352, 18.0f, 0xFFFFFF);
                draw_text_left(font, frame, is_id
                    ? "- SEARCH di dekat pohon, semak, atau danau untuk memetik."
                    : "- SEARCH near trees, bushes, or the lake to gather.", lx, 386, 18.0f, 0x93C5FD);
                draw_text_left(font, frame, is_id
                    ? "Target lulus: skor minimal 600 dan kalahkan Nemu."
                    : "Clear goal: reach 600+ points and beat Nemu.", lx, 456, 19.0f, 0x7CFFB2);
            }
        }

        if (dc1_help_has_toggle(sp_h2p[0].valid())) {
            draw_button(font, frame, rc_h2p_lang_full, dc1_help_toggle_label(help_lang),
                        false, 36, 74, 138, 15.0f);
        }
        draw_button(font, frame, rc_h2p_next, dc1_help_close_label(help_lang, h2p_return_to_play),
                    false, 146, 56, 72, 19.0f);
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
        draw_button(font, frame, rc_h2p_close, dc1_help_close_label(help_lang, h2p_return_to_play),
                    false, 146, 56, 72, 17.0f);
    }

    void draw_jet_gameplay(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        if (sp_bg[0].valid()) blit_sprite_scaled(frame, sp_bg[0], kPlayX, 0, kPlayW, kPlayH);
        else fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 52, 128, 210, 255);

        // Draw rollercoaster track loop using real JET_COURSE* segments / rail curve
        const float cx = float(kPlayX + kPlayW / 2);
        const float cy = 370.0f;
        int prev_x = int(cx + std::sin(0.0f) * 340.0f);
        int prev_y = int(cy + std::sin(0.0f) * 145.0f - std::cos(0.0f) * 55.0f) + 46;
        for (int s = 1; s <= 48; ++s) {
            const float a = (2.0f * kPi * float(s)) / 48.0f;
            const int nx = int(cx + std::sin(a) * 340.0f);
            const int ny = int(cy + std::sin(a) * 145.0f - std::cos(a) * 55.0f) + 46;
            draw_line(frame, prev_x, prev_y, nx, ny, 7, 230, 240, 255, 210);
            draw_line(frame, prev_x, prev_y + 12, nx, ny + 12, 4, 140, 175, 215, 190);
            prev_x = nx;
            prev_y = ny;
        }

        // Animated coaster car + rider (Kotori smiling vs Junichi/turning away)
        const int anim_i = int((total_ms / 140) % 6);
        const bool moving_left = (std::cos(jet_coaster_t) < 0.0f);
        const int car_sz = jet_zoom ? 172 : 138;
        const Sprite& ride_sp = jet_ride[anim_i];
        if (ride_sp.valid()) {
            blit_sprite_scaled(frame, ride_sp, int(jet_car_x) - car_sz / 2, int(jet_car_y) - car_sz / 2 + 24,
                               car_sz, car_sz, 255, moving_left);
        }
        const Sprite& rider_sp = jet_kotori_posing ? jet_kotori[anim_i] : jet_junichi[anim_i];
        const int rsz = jet_zoom ? 156 : 124;
        if (rider_sp.valid()) {
            blit_sprite_scaled(frame, rider_sp, int(jet_car_x) - rsz / 2, int(jet_car_y) - rsz / 2 - 14,
                               rsz, rsz, 255, moving_left);
        } else {
            fill_circle(frame, int(jet_car_x), int(jet_car_y), 40,
                        jet_kotori_posing ? 90 : 210, jet_kotori_posing ? 220 : 120, 140, 255);
        }

        // Pose indicator badge above coaster
        draw_text_centered(font, frame, jet_kotori_posing ? "SMILE!" : "...",
                           int(jet_car_x), int(jet_car_y) - rsz / 2 - 18, 20.0f,
                           jet_kotori_posing ? 0x7CFFB2 : 0xCBD5E1);

        // Sparkle burst on good photo
        if (jet_sparkle_ms > 0) {
            const Sprite& hsp = jet_hana[(total_ms / 80) % 4];
            if (hsp.valid()) {
                blit_sprite_scaled(frame, hsp, int(jet_cam_x) - 64, int(jet_cam_y) - 64, 128, 128, 220);
            }
        }

        // Camera viewfinder reticle
        const int fw = jet_zoom ? 180 : 256;
        const int fh = jet_zoom ? 152 : 216;
        const int fx = int(jet_cam_x) - fw / 2;
        const int fy = int(jet_cam_y) - fh / 2;
        stroke_rect(frame, fx, fy, fw, fh, 3, 255, 240, 120, 240);
        fill_rect(frame, int(jet_cam_x) - 14, int(jet_cam_y) - 1, 28, 3, 255, 90, 90, 220);
        fill_rect(frame, int(jet_cam_x) - 1, int(jet_cam_y) - 14, 3, 28, 255, 90, 90, 220);

        if (jet_flash_ms > 0) {
            const uint8_t fa = uint8_t(std::min(210, (jet_flash_ms * 210) / 160));
            fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 255, 255, 255, fa);
        }
    }

    void draw_forest_gameplay(const FontRenderer* font, std::vector<uint8_t>* frame) const {
        fill_rect(frame, kPlayX, 0, kPlayW, kPlayH, 46, 114, 58, 255);
        if (sp_bg[0].valid()) blit_sprite_scaled(frame, sp_bg[0], kPlayX, 0, kPlayW, kPlayH, 165);
        fill_rect(frame, kPlayX + 36, 98, kPlayW - 72, kPlayH - 124, 62, 136, 70, 125);

        for (const auto& sp : ara_spots) {
            const int shake = (sp.shake_ms > 0) ? ((sp.shake_ms / 40) % 2 == 0 ? -7 : 7) : 0;
            const Sprite& base_sp = (sp.kind == 0) ? ara_tree[0] : (sp.kind == 2 ? ara_lake : ara_grass[0]);
            if (base_sp.valid()) {
                blit_sprite_scaled(frame, base_sp, int(sp.x) - 58 + shake, int(sp.y) - 58, 116, 116);
            } else {
                fill_circle(frame, int(sp.x) + shake, int(sp.y), 44, 32, 92, 44, 255);
            }
            if (sp.has_item) {
                const Sprite& isp = sp.is_trap ? ara_jama[(total_ms / 180) % 2] : ara_fruits[sp.fruit_idx % 6];
                if (isp.valid()) {
                    blit_sprite_scaled(frame, isp, int(sp.x) - 24 + shake, int(sp.y) - 68, 48, 48);
                } else {
                    fill_circle(frame, int(sp.x) + shake, int(sp.y) - 42, 14,
                                sp.is_trap ? 220 : 255, sp.is_trap ? 60 : 210, 60, 255);
                }
            }
        }

        // Falling harvested fruits
        for (const auto& d : ara_drops) {
            const Sprite& fsp = ara_fruits[d.fruit_idx % 6];
            if (fsp.valid()) blit_sprite_scaled(frame, fsp, int(d.x) - 20, int(d.y) - 20, 40, 40);
        }

        // Rival Nemu (ARA_CHRB01..05)
        const Sprite& nsp = ara_nemu[(nemu_anim_ms / 140) % 5];
        if (nsp.valid()) {
            blit_sprite_scaled(frame, nsp, int(nemu_x) - 48, int(nemu_y) - 56, 96, 96, 255, nemu_facing == 1);
        } else {
            fill_circle(frame, int(nemu_x), int(nemu_y), 28, 255, 140, 180, 255);
        }
        draw_text_centered(font, frame, "NEMU", int(nemu_x), int(nemu_y) - 60, 15.0f, 0xFFAECC);

        // Player Miharu (ARA_CHRA01..05)
        const Sprite& psp = ara_miharu[(ara_anim_ms / 130) % 5];
        if (psp.valid()) {
            blit_sprite_scaled(frame, psp, int(ara_x) - 48, int(ara_y) - 56, 96, 96,
                               ara_stun_ms > 0 ? 150 : 255, ara_facing == 1);
        } else {
            fill_circle(frame, int(ara_x), int(ara_y), 30, 255, 220, 120, 255);
        }
        draw_text_centered(font, frame, "YOU", int(ara_x), int(ara_y) - 60, 15.0f, 0x7CFFB2);
        if (ara_action_ms > 0) {
            stroke_rect(frame, int(ara_x) - 64, int(ara_y) - 64, 128, 128, 3, 255, 240, 120, 200);
        }
        if (ara_stun_ms > 0) {
            draw_text_centered(font, frame, "STUNNED!", int(ara_x), int(ara_y) - 82, 18.0f, 0xFF7B7B);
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
    impl_->load_game_assets();
    impl_->help_lang = dc1_help_initial_lang(impl_->sp_h2p[0].valid());

    impl_->phase = Impl::Phase::Title;
    impl_->phase_ms = 0;
    return true;
}

void DcsvCircusPartyMinigame::update(uint32_t elapsed_ms) {
    if (!active() || impl_->paused) return;
    const uint32_t dt = std::min<uint32_t>(elapsed_ms, 50u);
    impl_->total_ms += dt;
    impl_->phase_ms += dt;

    if (impl_->popup_ms > 0) {
        impl_->popup_ms = std::max(0, impl_->popup_ms - int(dt));
    }

    if (impl_->phase == Impl::Phase::Ready) {
        if (impl_->phase_ms >= 1100) {
            impl_->phase = Impl::Phase::Playing;
            impl_->phase_ms = 0;
        }
        return;
    }
    if (impl_->phase != Impl::Phase::Playing) return;

    if (impl_->cur_game == Game::HorrorDoor) {
        impl_->update_door(dt);
        return;
    }

    impl_->time_left_ms -= int(dt);
    if (impl_->time_left_ms <= 0) {
        impl_->time_left_ms = 0;
        impl_->finish_gameplay();
        return;
    }

    switch (impl_->cur_game) {
    case Game::JetCoaster: impl_->update_jet(dt); break;
    case Game::ForestRun:  impl_->update_forest(dt); break;
    case Game::HorrorDoor: break;
    }
}

void DcsvCircusPartyMinigame::pointer(int action, int x, int y) {
    if (!active()) return;
    // Android JNI contract: 0=DOWN, 1=UP, 2=MOVE, 3=CANCEL
    if (action == 0) {
        impl_->pointer_down = true;
        impl_->handle_pointer_down(x, y);
        return;
    }
    if (action == 2) {
        if (impl_->cur_game == Game::HorrorDoor && impl_->phase == Impl::Phase::Title) {
            const int px = screen_to_pc_x(x);
            const int py = screen_to_pc_y(y);
            for (int i = 0; i < 3; ++i) {
                if (kDoorTitleBtnPc[i].contains(px, py)) impl_->door_title_sel = i;
            }
            return;
        }
        if (impl_->paused || impl_->phase != Impl::Phase::Playing) return;
        if (impl_->cur_game == Game::HorrorDoor) {
            impl_->handle_door_play_move(x, y);
            return;
        }
        if (!impl_->pointer_down) return;
        impl_->update_dpad(x, y);
        return;
    }
    if (action == 1 || action == 3) {
        if (impl_->cur_game == Game::HorrorDoor && !impl_->paused &&
            impl_->phase == Impl::Phase::Playing) {
            if (action == 3) impl_->door_return_held();
            else impl_->handle_door_play_up(x, y);
        }
        impl_->pointer_down = false;
        impl_->btn_left = impl_->btn_right = impl_->btn_up = impl_->btn_down = false;
        impl_->btn_action = false;
    }
}

void DcsvCircusPartyMinigame::key(Dc2dmMinigame::Key key) {
    if (!active()) return;
    using K = Dc2dmMinigame::Key;

    if (key == K::Cancel) {
        if (impl_->phase == Impl::Phase::Title || impl_->phase == Impl::Phase::Result) {
            impl_->stop_bgm_pending = true;
            impl_->finished = true;
            impl_->phase = Impl::Phase::Idle;
        } else if (impl_->phase == Impl::Phase::HowToPlay) {
            impl_->phase = impl_->h2p_return_to_play ? Impl::Phase::Playing : Impl::Phase::Title;
            impl_->h2p_return_to_play = false;
        } else if (impl_->cur_game == Game::HorrorDoor && impl_->door_held != 0) {
            impl_->door_return_held();
            impl_->queue_se("16_DOWN_01");
        } else if (impl_->cur_game == Game::HorrorDoor && impl_->door_history_open) {
            impl_->door_history_open = false;
        } else {
            impl_->paused = !impl_->paused;
        }
        return;
    }

    if (impl_->paused) {
        if (key == K::Accept) impl_->paused = false;
        return;
    }
    if (impl_->phase == Impl::Phase::Title) {
        if (impl_->cur_game == Game::HorrorDoor) {
            if (key == K::Up) { impl_->door_title_sel = (impl_->door_title_sel + 2) % 3; return; }
            if (key == K::Down) { impl_->door_title_sel = (impl_->door_title_sel + 1) % 3; return; }
            if (key == K::Accept) {
                if (impl_->door_title_sel == 0) impl_->begin_gameplay();
                else if (impl_->door_title_sel == 1) {
                    impl_->open_help(false);
                } else {
                    impl_->stop_bgm_pending = true;
                    impl_->finished = true;
                    impl_->phase = Impl::Phase::Idle;
                }
            }
            return;
        }
        if (key == K::Accept) impl_->begin_gameplay();
        return;
    }
    if (impl_->phase == Impl::Phase::HowToPlay) {
        if (key == K::Left || key == K::Right) {
            impl_->h2p_page = (impl_->h2p_page == 0) ? 1 : 0;
        } else if (key == K::Accept) {
            impl_->phase = impl_->h2p_return_to_play ? Impl::Phase::Playing : Impl::Phase::Title;
            impl_->h2p_return_to_play = false;
        }
        return;
    }
    if (impl_->phase == Impl::Phase::Result && key == K::Accept) { impl_->begin_gameplay(); return; }
    if (impl_->phase != Impl::Phase::Playing) return;

    if (impl_->cur_game == Game::HorrorDoor) {
        impl_->handle_door_key(key);
        return;
    }

    if (key == K::Left) {
        if (impl_->cur_game == Game::JetCoaster) impl_->jet_cam_x -= 40.0f;
        else { impl_->ara_x -= 36.0f; impl_->ara_facing = 1; }
    } else if (key == K::Right) {
        if (impl_->cur_game == Game::JetCoaster) impl_->jet_cam_x += 40.0f;
        else { impl_->ara_x += 36.0f; impl_->ara_facing = 0; }
    } else if (key == K::Up) {
        if (impl_->cur_game == Game::JetCoaster) impl_->jet_cam_y -= 40.0f;
        else impl_->ara_y -= 36.0f;
    } else if (key == K::Down) {
        if (impl_->cur_game == Game::JetCoaster) impl_->jet_cam_y += 40.0f;
        else impl_->ara_y += 36.0f;
    } else if (key == K::Accept) {
        if (impl_->cur_game == Game::JetCoaster) impl_->snap_jet_photo();
        else if (impl_->cur_game == Game::ForestRun) impl_->trigger_forest_search();
    }
}

void DcsvCircusPartyMinigame::draw(const FontRenderer* font, std::vector<uint8_t>* frame) const {
    if (!frame || frame->size() < size_t(kScreenW) * kScreenH * 4) return;
    impl_->draw_side_margins(font, frame);

    if (impl_->phase == Impl::Phase::Title) { impl_->draw_title(font, frame); return; }
    if (impl_->phase == Impl::Phase::HowToPlay) { impl_->draw_how_to_play(font, frame); return; }

    switch (impl_->cur_game) {
    case Game::JetCoaster: impl_->draw_jet_gameplay(font, frame); break;
    case Game::ForestRun:  impl_->draw_forest_gameplay(font, frame); break;
    case Game::HorrorDoor: impl_->draw_door_gameplay(font, frame); break;
    }

    if (impl_->phase == Impl::Phase::Ready) {
        if (impl_->cur_game == Game::HorrorDoor && impl_->sp_ready_l[0].valid()) {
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

    if (impl_->popup_ms > 0 && !impl_->popup_text.empty()) {
        draw_text_centered(font, frame, impl_->popup_text, kScreenW / 2, 168, 26.0f, impl_->popup_color);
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
        } else {
            const std::string sub = (impl_->cur_game == Game::ForestRun)
                ? ("YOU: " + format_number(impl_->score) + "   |   NEMU: " + format_number(impl_->cpu_score))
                : ("HITS: " + std::to_string(impl_->hits) + "   |   MAX COMBO: " + std::to_string(impl_->best_combo));
            impl_->draw_overlay_modal(
                font, frame,
                impl_->cleared_run ? dc1_tr("ステージクリア！", "STAGE CLEAR!", "STAGE SELESAI!")
                                   : dc1_tr("タイムアップ！", "TIME UP!", "WAKTU HABIS!"),
                impl_->cleared_run ? 0x7CFFB2 : 0xFF9E7D,
                "SCORE: " + format_number(impl_->score) + "   |   BEST: " + format_number(impl_->persist.high_score[idx]),
                sub, dc1_ui_play_again(), dc1_ui_exit_story());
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
    if (!out || impl_->audio_queue.empty()) return false;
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
