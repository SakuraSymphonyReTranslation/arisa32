#pragma once

#include "arisa32/scene.h"

#include <algorithm>
#include <cstring>

namespace dc4scene::scene_internal {

constexpr float kClassicSceneScale = 1.2f;
constexpr UiChip kDcpcWaitMarker{672, 544, 736, 224, 24, 24, 37, true};

std::u16string decode_mes_text(const std::string& s, bool preserve_middle_dot, bool try_utf8 = true);
bool dcpc_history_has_text(const std::string& line);

void blit(std::vector<uint8_t>* dst, int dst_w, int dst_h, int dx, int dy,
          const Image& src, float scale, int alpha);

inline void clip_dc2pc_viewport(std::vector<uint8_t>& frame) {
    // Native DC2PC clips all layers to its 800x600 drawing surface.
    for (int y=0;y<kScreenH;++y) for (int x=0;x<160;++x) {
        for (const int at_x : {x, kScreenW-160+x}) {
            auto* pixel = frame.data()+(size_t(y)*kScreenW+at_x)*4;
            pixel[0]=pixel[1]=pixel[2]=0; pixel[3]=255;
        }
    }
}

inline Image crop_image(const Image& src, int rx, int ry, int rw, int rh) {
    Image out;
    if (!src.valid()) return out;
    rw = std::min(rw, src.w - rx);
    rh = std::min(rh, src.h - ry);
    if (rw <= 0 || rh <= 0) return out;
    out.w = rw;
    out.h = rh;
    out.rgba.resize(size_t(rw) * rh * 4);
    for (int y = 0; y < rh; ++y)
        std::memcpy(out.rgba.data() + size_t(y) * rw * 4,
                    src.rgba.data() + (size_t(ry + y) * src.w + rx) * 4,
                    size_t(rw) * 4);
    return out;
}

}  // namespace dc4scene::scene_internal
