#pragma once

#include "arisa32/scene.h"

#include <algorithm>
#include <cstring>

namespace dc4scene::scene_internal {

void blit(std::vector<uint8_t>* dst, int dst_w, int dst_h, int dx, int dy,
          const Image& src, float scale, int alpha);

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
