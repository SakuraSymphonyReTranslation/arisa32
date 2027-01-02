#include "arisa32/scene.h"
#include "scene_internal.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace dc4scene {

using namespace dc4;
using scene_internal::blit;
using scene_internal::clip_dc2pc_viewport;
using scene_internal::kClassicSceneScale;

namespace {
#if defined(__ARM_NEON)
inline uint8x8_t neon_div255(uint16x8_t v) {
    return vshrn_n_u16(vaddq_u16(vaddq_u16(v, vdupq_n_u16(1)), vshrq_n_u16(v, 8)), 8);
}
#endif

void blit_row_unit(uint8_t* d, const uint8_t* s, int count, int alpha) {
    const uint8_t* end = s + size_t(count) * 4;
#if defined(__ARM_NEON)
    const uint8x8_t alpha_vec = vdup_n_u8(uint8_t(alpha));
    while (end - s >= 32) {
        const uint8x8x4_t src_px = vld4_u8(s);
        const uint8x8_t sa = alpha == 255 ? src_px.val[3] : neon_div255(vmull_u8(src_px.val[3], alpha_vec));
        const uint64_t bits = vget_lane_u64(vreinterpret_u64_u8(sa), 0);
        if (bits == 0xFFFFFFFFFFFFFFFFULL) {
            std::memcpy(d, s, 32);
        } else if (bits != 0) {
            const uint8x8_t inv_sa = vmvn_u8(sa);
            uint8x8x4_t dst_px = vld4_u8(d);
            for (int c = 0; c < 3; ++c)
                dst_px.val[c] = neon_div255(vmlal_u8(vmull_u8(src_px.val[c], sa), dst_px.val[c], inv_sa));
            dst_px.val[3] = vadd_u8(sa, neon_div255(vmull_u8(dst_px.val[3], inv_sa)));
            vst4_u8(d, dst_px);
        }
        s += 32;
        d += 32;
    }
#endif
    while (s < end) {
        if (alpha == 255 && s[3] == 255) {
            const auto* begin = s;
            do { s += 4; } while (s < end && s[3] == 255);
            std::memcpy(d, begin, s - begin);
            d += s - begin;
            continue;
        }
        const int sa = int(s[3]) * alpha / 255;
        if (sa) {
            for (int k = 0; k < 3; ++k) d[k] = uint8_t((s[k] * sa + d[k] * (255 - sa)) / 255);
            d[3] = uint8_t(sa + int(d[3]) * (255 - sa) / 255);
        }
        s += 4;
        d += 4;
    }
}

// Pixel-centred bilinear sampling, matching the original D3D texture filtering.
void blit_subrect(std::vector<uint8_t>* dst, int dst_w, int dst_h, int dx, int dy,
                  const Image& src, int src_x, int src_y, int sub_w, int sub_h,
                  float scale, int alpha) {
    if (!src.valid() || alpha <= 0 || scale <= 0 || sub_w <= 0 || sub_h <= 0) return;
    if (src_x < 0 || src_y < 0 || src_x + sub_w > src.w || src_y + sub_h > src.h) return;
    const int sw = int(float(sub_w) * scale), sh = int(float(sub_h) * scale);
    if (sw <= 0 || sh <= 0) return;
    const int x0 = std::max(dx, 0), y0 = std::max(dy, 0);
    const int x1 = std::min(dx + sw, dst_w), y1 = std::min(dy + sh, dst_h);
    if (x0 >= x1 || y0 >= y1) return;
    // UI sheets and unscaled sprites need no resampling. This path is also
    // pixel-identical to the filtered path at integer, unit-scale positions.
    if (scale == 1.0f) {
        const int row_pixels = x1 - x0;
        for (int y = y0; y < y1; ++y) {
            const auto* s = src.rgba.data() + (size_t(src_y + y - dy) * src.w + src_x + x0 - dx) * 4;
            auto* d = dst->data() + (size_t(y) * dst_w + x0) * 4;
            blit_row_unit(d, s, row_pixels, alpha);
        }
        return;
    }
    const float inv = float(sub_w) / float(sw);
    const float invy = float(sub_h) / float(sh);
    for (int y = y0; y < y1; ++y) {
        uint8_t* drow = &(*dst)[size_t(y) * dst_w * 4];
        const float v = std::clamp((y - dy + 0.5f) * invy - 0.5f, 0.0f, float(sub_h - 1));
        const int iy = int(v);
        const int iy1 = std::min(iy + 1, sub_h - 1);
        const float fy = v - iy;
        const uint8_t* row0 = &src.rgba[(size_t(src_y + iy) * src.w + src_x) * 4];
        const uint8_t* row1 = &src.rgba[(size_t(src_y + iy1) * src.w + src_x) * 4];
        for (int x = x0; x < x1; ++x) {
            const float u = std::clamp((x - dx + 0.5f) * inv - 0.5f, 0.0f, float(sub_w - 1));
            const int ix = int(u);
            const int ix1 = std::min(ix + 1, sub_w - 1);
            const float fx = u - ix;
            const uint8_t* p = row0 + size_t(ix) * 4;
            const uint8_t* q = row0 + size_t(ix1) * 4;
            const uint8_t* r = row1 + size_t(ix) * 4;
            const uint8_t* t = row1 + size_t(ix1) * 4;
            const float w0 = (1 - fx) * (1 - fy);
            const float w1 = fx * (1 - fy);
            const float w2 = (1 - fx) * fy;
            const float w3 = fx * fy;
            const float a0 = w0 * p[3], a1 = w1 * q[3], a2 = w2 * r[3], a3 = w3 * t[3];
            const float a_sum = a0 + a1 + a2 + a3;
            uint8_t sa = uint8_t(int(std::lround(a_sum)) * alpha / 255);
            if (sa == 0 || a_sum <= 0.0f) continue;
            uint8_t s[3];
            for (int k = 0; k < 3; ++k)
                s[k] = uint8_t(std::clamp(int(std::lround((p[k] * a0 + q[k] * a1 + r[k] * a2 + t[k] * a3) / a_sum)), 0, 255));
            uint8_t* d = &drow[size_t(x) * 4];
            if (sa == 255) {
                d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
            } else {
                int ia = 255 - sa;
                d[0] = uint8_t((s[0] * sa + d[0] * ia) / 255);
                d[1] = uint8_t((s[1] * sa + d[1] * ia) / 255);
                d[2] = uint8_t((s[2] * sa + d[2] * ia) / 255);
                d[3] = uint8_t(sa + int(d[3]) * ia / 255);
            }
        }
    }
}

}

void scene_internal::blit(std::vector<uint8_t>* dst, int dst_w, int dst_h, int dx, int dy,
          const Image& src, float scale, int alpha) {
    blit_subrect(dst, dst_w, dst_h, dx, dy, src, 0, 0, src.w, src.h, scale, alpha);
}

void SceneRunner::compose_scene() {
    if (scene_dirty_) {
    const bool dcpc = dc4::is_dc1_dialect(mes_.dialect);
    std::fill(frame_.begin(), frame_.end(), 0);
    for (size_t i = 3; i < frame_.size(); i += 4) frame_[i] = 255;
    if (ds_screen_black_) {
        scene_frame_ = frame_;
        scene_dirty_ = false;
        return;
    }
    for (auto& kv : layers_) {
        Image& l = kv.second;
        if (l.name.find("EFF") != std::string::npos) continue;  // particles
        if (!l.valid()) continue;
        if (dc4::is_dalsegno_version(mes_.version) && l.native_placement) {
            if (dc4::is_dalsegno_if_version(mes_.version) && kv.first == 1 && camera_scale_ != 1.0f) {
                const float sc = l.native_scale * camera_scale_;
                int dx = int(std::lround(l.native_x * camera_scale_ - (camera_scale_ - 1.0f) * camera_x_));
                int dy = int(std::lround(l.native_y * camera_scale_ - (camera_scale_ - 1.0f) * camera_y_));
                const int scaled_w = int(std::lround(l.w * sc));
                const int scaled_h = int(std::lround(l.h * sc));
                if (scaled_w >= kScreenW) dx = std::clamp(dx, kScreenW - scaled_w, 0);
                if (scaled_h >= kScreenH) dy = std::clamp(dy, kScreenH - scaled_h, 0);
                blit(&frame_, kScreenW, kScreenH, dx, dy, l, sc, l.native_alpha);
            } else {
                blit(&frame_, kScreenW, kScreenH, int(std::lround(l.native_x)), int(std::lround(l.native_y)),
                     l, l.native_scale, l.native_alpha);
            }
            continue;
        }
        if (dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version) || dcpc) {
            const bool pan_background = dcpc && kv.first == 1;
            const int dx = pan_background ? int(std::lround(dcpc_background_offset_[0] * kClassicSceneScale)) : 0;
            const int dy = pan_background ? int(std::lround(dcpc_background_offset_[1] * kClassicSceneScale)) : 0;
            const auto& scaled = dcpc_pan_.scaled_background;
            const bool use_scaled = pan_background && scaled.valid();
            blit(&frame_, kScreenW, kScreenH, 160 + dx, dy,
                 use_scaled ? scaled : l, use_scaled ? 1.0f : kClassicSceneScale, 255);
            continue;
        }
        if (is_dc3_profile_ && kv.first == 1 && l.name == ":capture" && l.w == kScreenW && l.h == kScreenH) {
            blit(&frame_, kScreenW, kScreenH, 0, 0, l, 1.0f, 255);
            continue;
        }
        if (is_dc3_profile_ && kv.first == 1 &&
            (dc3pp_pub_view_.active || dc3pp_bg_offset_x_ != 0 || dc3pp_bg_offset_y_ != 0 || l.h > 600 || l.w > 1024)) {
            const float sc = 1.25f * camera_scale_;
            const int sw = int(std::lround(l.w * sc));
            const int sh = int(std::lround(l.h * sc));
            int dx = int(std::lround(dc3pp_bg_offset_x_ * 1.25f));
            int dy = int(std::lround((dc3pp_pub_view_.active ? -dc3pp_pub_view_.scroll_y : float(dc3pp_bg_offset_y_)) * 1.25f));
            if (sw >= kScreenW) dx = std::clamp(dx, kScreenW - sw, 0);
            if (sh >= kScreenH) dy = std::clamp(dy, kScreenH - sh, 0);
            blit(&frame_, kScreenW, kScreenH, dx, dy, l, sc, 255);
            continue;
        }
        // Background art is authored at 1280x720 / 1600x900 / 1920x1080.
        float sx = float(kScreenW) / l.w, sy = float(kScreenH) / l.h;
        float sc = (sx > sy ? sx : sy) * camera_scale_;
        // Scale around the pivot selected by MES rather than permanently
        // zooming the image. 0x9D(...,100,...) returns to the unzoomed frame.
        const int dx = int(std::lround(-(camera_scale_ - 1) * camera_x_));
        const int dy = int(std::lround(-(camera_scale_ - 1) * camera_y_));
        blit(&frame_, kScreenW, kScreenH, dx, dy, l,
             sc, 255);
    }
    if (dcpc && sidebar_visible_) dcpc_sidebar_background_ = frame_;
    const bool dc2dm = mes_.dialect == dc4::MesDialect::ClassicDM;
    const bool dc3 = dc4::is_dc3_version(mes_.version);
    const bool ds = dc4::is_dalsegno_version(mes_.version);
    const bool split_accessories = dc2dm || ds || dc4::is_dc3pp_version(mes_.version);
    std::array<size_t, 16> draw_order{};
    for (size_t i = 0; i < draw_order.size(); ++i)
        draw_order[i] = split_accessories && i < 8 ? i / 2 + (i % 2) * 4 : i;
    std::stable_sort(draw_order.begin(), draw_order.end(), [&](size_t a, size_t b) {
        return sprites_[a].priority < sprites_[b].priority;
    });
    for (int pass = 0; pass < 3; ++pass) {
        for (size_t layer = 0; layer < sprites_.size(); ++layer) {
            // DC2DM draws each accessory immediately after its parent body.
            const size_t index = draw_order[layer];
            if ((ds || dc3) && index == 13) continue;
            if ((dc2dm || dc4::is_dc3pp_version(mes_.version) || dc4_message_faces()) && (index == 8 || index == 9)) continue;
            const BstSprite& s = sprites_[index];
            if (!s.visible || !s.img.valid() || s.z != pass) continue;
            if (dcpc) {
                blit(&frame_, kScreenW, kScreenH,
                     160 + int(std::lround(s.cur_x * 1.2f)), int(std::lround(s.cur_y * 1.2f)),
                     s.img, 1.2f, s.alpha);
                continue;
            }
            if (dc2dm || ds || dc3) {
                const auto& transform = sprites_[(split_accessories && index >= 4 && index < 8) ? index - 4 : index];
                if ((ds || dc3) && !transform.visible) continue;
                const float scale = transform.scale;
                const float left = float(transform.position(0)) + transform.x * (1 - scale)
                                 + (s.frame_cx - s.img.w / 2.f) * scale;
                const float top = float(transform.position(1)) + transform.y * (1 - scale)
                                + (s.frame_cy - s.img.h / 2.f) * scale;
                const float output_scale = (dc2dm || dc3) ? 1.25f : 1.0f;
                float dx = left * output_scale;
                float dy = top * output_scale;
                float draw_scale = scale * output_scale;
                if ((dc4::is_dalsegno_if_version(mes_.version) || dc3) && index < 8 && camera_scale_ != 1.0f) {
                    const float pivot_x = (512.f + (camera_x_ - 512.f) * 0.8f) * output_scale;
                    const float pivot_y = (288.f + (camera_y_ - 288.f) * 0.8f) * output_scale;
                    dx = pivot_x + (dx - pivot_x) * camera_scale_;
                    dy = pivot_y + (dy - pivot_y) * camera_scale_;
                    draw_scale *= camera_scale_;
                }
                blit(&frame_, kScreenW, kScreenH, int(std::lround(dx)), int(std::lround(dy)),
                     s.img, draw_scale, (ds || dc3) ? transform.alpha : s.alpha);
                continue;
            }
            // 0x423AA0 -> 0x41F540: characters use 80% of the camera
            // offset, then compose their own scale/position with the zoom.
            const int pivot_x = 512 + int((camera_x_ - 512) * 80 / 100);
            const int pivot_y = 288 + int((camera_y_ - 288) * 80 / 100);
            // Native placement: the frame point (tgt) sits at screen
            // (cur + tgt); the canvas centre then lands at
            // cur + tgt*(1-s) + frame_centre*s. At scale 1 the 0x8B target
            // cancels and the mode-0 position alone moves the sprite.
            // DC4/DC4PH loose CRX: zero selects the crop midpoint per axis
            // (native DC4 0x443616, DC4PH 0x4433F6), before camera scaling.
            const bool implicit_pivot = is_dc4_or_dc4ph_ &&
                (mes_.version == 0xAAB6 || mes_.version == 0xABB6) &&
                !s.canvas_w && !s.canvas_h;
            const float anchor_x = implicit_pivot && s.x == 0 ? s.img.w / 2.f : float(s.x);
            const float anchor_y = implicit_pivot && s.y == 0 ? s.img.h / 2.f : float(s.y);
            const float centre_x = float(s.position(0))
                                 + anchor_x * (1.0f - s.scale)
                                 + s.frame_cx * s.scale;
            const float centre_y = float(s.position(1))
                                 + anchor_y * (1.0f - s.scale)
                                 + s.frame_cy * s.scale;
            const int base_x = int(std::lround(centre_x - float(s.img.w) * s.scale / 2));
            const int base_y = int(std::lround(centre_y - float(s.img.h) * s.scale / 2));
            if (dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version)) {
                int dx = base_x, dy = base_y;
                if (s.scale == 1 && mes_.version != 0x3B69) {
                    if (s.canvas_w > 882) dx += s.x - (s.canvas_w*100/882)*s.x/100;
                    if (s.canvas_h > 756) dy += s.y - (s.canvas_h*100/756)*s.y/100;
                }
                blit(&frame_, kScreenW, kScreenH,
                     160 + int(std::lround(dx * 1.2f)), int(std::lround(dy * 1.2f)),
                     s.img, s.scale * 1.2f, s.alpha);
                continue;
            }
            const int dx = int(std::lround(pivot_x + (base_x - pivot_x) * camera_scale_));
            const int dy = int(std::lround(pivot_y + (base_y - pivot_y) * camera_scale_));
            blit(&frame_, kScreenW, kScreenH, dx, dy, s.img,
                 s.scale * camera_scale_, s.alpha);
        }
    }
    if (ds) draw_dalsegno_character_counters();
    // Retained 0x7A chip blits (the script-driven date HUD). The native draws
    // them top-left anchored at dst + the 0x88 offset, 1:1 from the sheet.
    for (const UiChip& ch : scene_chips_) {
        UiChip chip = ch;
        int alpha = 255;
        if (is_dc3pp_profile_ && (chip.sheet & 0x80)) {
            chip.sheet &= 0x7F;
            alpha = std::clamp(variable(99, 11), 0, 14) * 255 / 14;
        }
        if (chip.anim_duration_ms > 0 && chip.anim_elapsed_ms < chip.anim_duration_ms) {
            const double t = std::clamp(chip.anim_elapsed_ms / chip.anim_duration_ms, 0.0, 1.0);
            const double ease = 1.0 - (1.0 - t) * (1.0 - t);
            chip.dst_x += int(std::lround(chip.slide_x * (1.0 - ease)));
            blit_chip(chip, int(std::lround(alpha * t)));
        } else {
            blit_chip(chip, alpha);
        }
    }
    if (dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version) || dc4::is_dc1_dialect(mes_.dialect))
        clip_dc2pc_viewport(frame_);
    scene_frame_ = frame_;
    scene_dirty_ = false;
    } else {
        frame_ = scene_frame_;
    }
    if (ds_screen_black_) return;
    // Particles and COMU overlay onto frame_ without invalidating the static scene cache.
    draw_sakura();
    if (comu_visible_) draw_comu();
}

void SceneRunner::draw_ds_slider(const UiButton& b, bool hover, bool captured) {
    if (!b.is_slider || (!b.has_knob && !b.slider_fill.valid)) return;
    const int count = std::max(b.slider_count - 1, 1);
    const int value = std::clamp(variable(b.slider_bank, b.slider_index), 0, count);
    if (is_dc3pp_profile_ && b.slider_fill.valid && b.has_knob && b.slider_fill.w > 6) {
        if (value == 0) {
            if ((hover || captured) && b.slider_caption.valid) blit_chip(b.slider_caption, 255);
            return;
        }
        if (value >= count) {
            blit_chip(b.slider_fill, 255);
        } else {
            const int inner_w = b.slider_fill.w - 6;
            const int edge_x = b.slider_fill.dst_x + 3 + (inner_w * value + count / 2) / count;
            UiChip fill = b.slider_fill;
            fill.w = std::clamp(edge_x - fill.dst_x, 3, b.slider_fill.w - 3);
            blit_chip(fill, 255);
            UiChip knob = (hover || captured) && b.knob[1].valid ? b.knob[1] : b.knob[0];
            knob.dst_x = edge_x;
            blit_chip(knob, 255);
        }
        if ((hover || captured) && b.slider_caption.valid) blit_chip(b.slider_caption, 255);
        return;
    }
    if (b.slider_fill.valid && value > 0) {
        UiChip fill = b.slider_fill;
        fill.w = std::max(1, fill.w * value / count);
        blit_chip(fill, 255);
    }
    if (b.has_knob) {
        UiChip knob = (hover || captured) && b.knob[1].valid ? b.knob[1] : b.knob[0];
        knob.dst_x = b.slider_left + value * (b.slider_right - b.slider_left) / count - knob.w / 2;
        blit_chip(knob, 255);
    }
    if ((hover || captured) && b.slider_caption.valid) blit_chip(b.slider_caption, 255);
}

void SceneRunner::draw_ui_button(const UiButton& b, int state) {
    const bool ds = dc4::is_dalsegno_version(mes_.version) || dc4::is_dc3_version(mes_.version);
    if (ds && !b.layers[state].empty()) {
        for (const auto& chip : b.layers[state]) {
            if (ds_music_active_ && b.is_slider && chip.src_x == 236 && chip.src_y == 312) continue;
            blit_chip(chip, 255);
        }
    } else if (ds && !b.layers[0].empty()) {
        for (const auto& chip : b.layers[0]) blit_chip(chip, 255);
    } else {
        blit_chip(b.state[state].valid ? b.state[state] : b.state[0], 255);
    }
}

void SceneRunner::draw_ds_menu_overlays(bool ignore_hide) {
    const bool dc3_fandisk = is_dc3wy_profile_ || is_dc3dd_profile_;
    const bool hide_menu = !ignore_hide && ((is_dc3pp_profile_ &&
        (dc2dm_transition_.active || dc2dm_transition_.black || ds_quit_requested_)) ||
        (dc3_fandisk && ds_screen_black_));
    if (hide_menu) return;
    int active_button = -1;
    if (!ignore_hide && ds_modal_buttons_.empty()) {
        active_button = ds_focus_;
        if (active_button < 0) {
            const auto hit = std::find_if(buttons_.begin(), buttons_.end(), [&](const UiButton& b) {
                return pointer_x_ >= b.x && pointer_x_ < b.x + b.w &&
                       pointer_y_ >= b.y && pointer_y_ < b.y + b.h;
            });
            if (hit != buttons_.end()) active_button = int(hit - buttons_.begin());
        }
    }
    if (!dalsegno_dialogue_controls()) {
        for (size_t i = 0; i < buttons_.size(); ++i) {
            const auto& b = buttons_[i];
            const bool hover = active_button == int(i);
            const bool captured = captured_slider_ == int(i);
            draw_ui_button(b, hover ? (pointer_down_ ? 2 : 1) : 0);
            draw_ds_slider(b, hover, captured);
        }
    }
    if (dc3dd_grid_.active) draw_dc3dd_grid();
    const int caption_btn = (active_button >= 0) ? active_button
        : (dc3_fandisk ? dc3_last_caption_button_ : -1);
    const int caption_state = (active_button >= 0) ? (pointer_down_ ? 2 : 1) : 1;
    draw_dalsegno_captions(caption_btn, caption_state);
    if (ds_music_active_) draw_dalsegno_music();
    if (dc3pp_music_.active) draw_dc3pp_music();
    if (dc3pp_pub_view_.active) draw_dc3pp_pub_viewer();
}

// Copies one chip out of its sheet and blits it at full alpha.
void SceneRunner::blit_chip(const UiChip& ch, int alpha) {
    const bool dc3_alpha = (dc4::is_dc3wy_version(mes_.version) || dc4::is_dc3dd_version(mes_.version)) &&
                           ch.sheet >= 128 && ch.sheet < 256;
    const bool ds_alpha = (dc4::is_dalsegno_version(mes_.version) && ch.sheet >= 128 && ch.sheet < 256) || dc3_alpha;
    const bool background = (mes_.dc2pc_story_controls || dc4::is_dc1_fandisk_dialect(mes_.dialect)) && ch.sheet == 0;
    const auto& images = background ? layers_ : sheets_;
    const int base_sheet = ds_alpha ? (ch.sheet & 127) : ch.sheet;
    auto it = images.find(background ? 1 : base_sheet);
    if (ds_alpha) {
        // DC3WY/DC3DD draw BG\BLACK at slot 144 (0x80|16) as a 50% dim scrim behind popups,
        // and CONFIGCHIP01 at slot 142 (0x80|14) as the live window-opacity preview box.
        const int chip_alpha = (dc3_alpha && base_sheet == 16) ? 128 : dalsegno_window_alpha();
        alpha = alpha * chip_alpha / 255;
    }
    if (it == images.end() || ch.w <= 0 || ch.h <= 0 || alpha <= 0) return;
    const Image& s = it->second;
    const bool narrow_viewport = dc2pc_ui_ || mes_.dc2pc_story_controls || dc4::is_dc1_dialect(mes_.dialect);
    const float scale = narrow_viewport ? 1.2f
        : (dc2dm_ui_ || mes_.dialect == dc4::MesDialect::ClassicDM || dc4::is_dc3_version(mes_.version)) ? 1.25f : 1.0f;
    const int dst_x = (narrow_viewport ? 160 : 0) + int(std::lround(ch.dst_x * scale));
    const int dst_y = int(std::lround(ch.dst_y * scale));
    if (ch.src_x >= 0 && ch.src_y >= 0 && ch.src_x + ch.w <= s.w && ch.src_y + ch.h <= s.h) {
        blit_subrect(&frame_, kScreenW, kScreenH, dst_x, dst_y, s, ch.src_x, ch.src_y, ch.w, ch.h, scale, alpha);
        return;
    }
    Image piece;
    piece.w = ch.w;
    piece.h = ch.h;
    piece.name = "chip";
    piece.rgba.assign(size_t(ch.w) * ch.h * 4, 0);
    for (int y = 0; y < ch.h; ++y) {
        if (ch.src_y + y < 0 || ch.src_y + y >= s.h) continue;
        const int left = std::max(0, -ch.src_x), right = std::min(ch.w, s.w - ch.src_x);
        if (left >= right) continue;
        memcpy(&piece.rgba[(size_t(y) * ch.w + left) * 4],
               &s.rgba[(size_t(ch.src_y + y) * s.w + ch.src_x + left) * 4], size_t(right - left) * 4);
    }
    blit(&frame_, kScreenW, kScreenH, dst_x, dst_y, piece, scale, alpha);
}

}  // namespace dc4scene
