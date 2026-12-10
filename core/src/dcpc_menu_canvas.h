#pragma once

#include "arisa32/scene.h"

#include <algorithm>

namespace dc4ui::dcpc_canvas {

constexpr int kWidth = dc4scene::kDcpcCanvasW;
constexpr int kHeight = dc4scene::kDcpcCanvasH;
constexpr int kLeft = dc4scene::kDcpcViewportLeft;

constexpr int frame_y(int y) { return (y * 6 + 2) / 5; }
constexpr int frame_x(int x) { return kLeft + frame_y(x); }
constexpr int native_y(int y) { return (y * 5 + 2) / 6; }
constexpr int native_x(int x) { return native_y(x - kLeft); }

inline void blit(const dc4scene::Image& image, int sx, int sy, int w, int h,
                 int x, int y, std::vector<uint8_t>* frame) {
    const int left = frame_x(x), top = frame_y(y);
    const int width = frame_x(x + w) - left, height = frame_y(y + h) - top;
    for (int dy = 0; dy < height; ++dy) {
        const int source_y = sy + dy * h / height;
        const auto* source = image.rgba.data() + (size_t(source_y) * image.w + sx) * 4;
        auto* dest = frame->data() + (size_t(top + dy) * dc4scene::kScreenW + left) * 4;
        for (int dx = 0; dx < width; ++dx, dest += 4) {
            const auto* pixel = source + (dx * w / width) * 4;
            const int alpha = pixel[3];
            if (alpha == 0) continue;
            if (alpha == 255) {
                std::copy_n(pixel, 4, dest);
                continue;
            }
            for (int c = 0; c < 3; ++c)
                dest[c] = uint8_t((pixel[c] * alpha + dest[c] * (255 - alpha)) / 255);
            dest[3] = 255;
        }
    }
}

} // namespace dc4ui::dcpc_canvas
