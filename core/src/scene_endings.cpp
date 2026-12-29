#include "arisa32/scene.h"
#include "arisa32/resource.h"
#include "arisa32/asset_input.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace dc4scene {
namespace {

// Blit an authored image in virtual canvas space (canvas_w x canvas_h) onto the
// host 1280x720 RGBA framebuffer, preserving 4:3 pillarbox for 800x600 classic titles.
void paint_scaled(std::vector<uint8_t>& frame, const Image& image,
                  double dx, double dy, int canvas_w, int canvas_h, int alpha = 255) {
    if (!image.valid() || alpha <= 0 || canvas_w <= 0 || canvas_h <= 0) return;
    const bool pillarbox = (canvas_w == 800 && canvas_h == 600);
    const double sx = pillarbox ? 1.2 : double(kScreenW) / canvas_w;
    const double sy = pillarbox ? 1.2 : double(kScreenH) / canvas_h;
    const double ox = pillarbox ? 160.0 : 0.0;
    const int clip_x0 = pillarbox ? 160 : 0;
    const int clip_x1 = pillarbox ? (kScreenW - 160) : kScreenW;
    const int x0 = std::max(clip_x0, int(std::floor(ox + dx * sx)));
    const int y0 = std::max(0, int(std::floor(dy * sy)));
    const int x1 = std::min(clip_x1, int(std::ceil(ox + (dx + image.w) * sx)));
    const int y1 = std::min(kScreenH, int(std::ceil((dy + image.h) * sy)));
    for (int y = y0; y < y1; ++y) {
        const double v = std::clamp((y + 0.5) / sy - dy - 0.5, 0.0, double(image.h - 1));
        const int iy = int(v), ny = std::min(iy + 1, image.h - 1);
        const double fy = v - iy;
        for (int x = x0; x < x1; ++x) {
            const double u = std::clamp((x + 0.5 - ox) / sx - dx - 0.5, 0.0, double(image.w - 1));
            const int ix = int(u), nx = std::min(ix + 1, image.w - 1);
            const double fx = u - ix;
            const auto* a = image.rgba.data() + (size_t(iy) * image.w + ix) * 4;
            const auto* b = image.rgba.data() + (size_t(iy) * image.w + nx) * 4;
            const auto* c = image.rgba.data() + (size_t(ny) * image.w + ix) * 4;
            const auto* d = image.rgba.data() + (size_t(ny) * image.w + nx) * 4;
            int sample[4];
            for (int k = 0; k < 4; ++k) {
                sample[k] = int(std::lround((a[k] * (1.0 - fx) + b[k] * fx) * (1.0 - fy) +
                                            (c[k] * (1.0 - fx) + d[k] * fx) * fy));
            }
            const int opacity = sample[3] * alpha / 255;
            if (opacity <= 0) continue;
            auto* dst = frame.data() + (size_t(y) * kScreenW + x) * 4;
            if (opacity >= 255) {
                dst[0] = uint8_t(sample[0]);
                dst[1] = uint8_t(sample[1]);
                dst[2] = uint8_t(sample[2]);
            } else {
                for (int k = 0; k < 3; ++k) {
                    dst[k] = uint8_t((sample[k] * opacity + dst[k] * (255 - opacity)) / 255);
                }
            }
        }
    }
}

void clear_black(std::vector<uint8_t>& frame) {
    std::fill(frame.begin(), frame.end(), 0);
    for (size_t i = 3; i < frame.size(); i += 4) frame[i] = 255;
}

bool load_crx_file(const std::string& full_path, Image* out, std::string* error) {
    const std::string resolved = dc4::resolve_asset(full_path);
    dc4::AssetInput in(resolved, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const auto sz = in.tellg();
    if (sz < 20 || sz > 32 * 1024 * 1024) return false;
    std::vector<uint8_t> bytes(static_cast<size_t>(sz));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), sz)) return false;
    dc4::CrxInfo info;
    if (!dc4::crx_decode(bytes.data(), bytes.size(), &out->rgba, &info, error)) return false;
    out->w = info.width;
    out->h = info.height;
    return true;
}

std::string format_two_digits(const std::string& prefix, int n) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d", n);
    return prefix + buf + ".CRX";
}

} // namespace

void SceneRunner::draw_scrolling_pck(std::vector<uint8_t>& frame, const EndingArchive& archive,
                                     std::map<size_t, Image>& cache, double scroll_px,
                                     double x_center_or_left, bool centered, int page_h,
                                     int canvas_w, int canvas_h, std::string* error) {
    if (archive.entries.empty() || page_h <= 0) return;
    const size_t first = size_t(std::max(0.0, scroll_px) / page_h);
    for (auto it = cache.begin(); it != cache.end();) {
        if (it->first < first || it->first > first + 1) it = cache.erase(it);
        else ++it;
    }
    for (size_t i = first; i <= first + 1 && i < archive.entries.size(); ++i) {
        auto [it, inserted] = cache.try_emplace(i);
        if (inserted && !archive.decode(i, &it->second, error)) continue;
        const auto& img = it->second;
        if (!img.valid()) continue;
        const double x = centered ? (x_center_or_left - img.w * 0.5) : x_center_or_left;
        const double y = double(i) * page_h - scroll_px;
        paint_scaled(frame, img, x, y, canvas_w, canvas_h);
    }
}

void SceneRunner::draw_pck_slideshow(std::vector<uint8_t>& frame, const EndingArchive& archive,
                                     std::map<size_t, Image>& cache, double elapsed_ms, double slide_ms,
                                     double fade_ms, double dx, double dy,
                                     int canvas_w, int canvas_h, std::string* error) {
    if (archive.entries.empty() || slide_ms <= 0) return;
    const size_t idx = std::min(archive.entries.size() - 1, size_t(std::max(0.0, elapsed_ms) / slide_ms));
    const double local_ms = std::max(0.0, elapsed_ms - idx * slide_ms);
    const bool fading = idx > 0 && fade_ms > 0 && local_ms < fade_ms;
    const size_t first = fading ? idx - 1 : idx;
    for (auto it = cache.begin(); it != cache.end();) {
        if (it->first < first || it->first > idx) it = cache.erase(it);
        else ++it;
    }
    for (size_t i = first; i <= idx; ++i) {
        auto [it, inserted] = cache.try_emplace(i);
        if (inserted && !archive.decode(i, &it->second, error)) continue;
        const int alpha = (fading && i == idx) ? std::clamp(int(local_ms * 255.0 / fade_ms), 0, 255) : 255;
        paint_scaled(frame, it->second, dx, dy, canvas_w, canvas_h, alpha);
    }
}

bool SceneRunner::start_dc3pp_ending() {
    ending_ = {};
    ending_.kind = MultiEnding::Kind::Dc3ppGed;
    ending_.canvas_w = 1024;
    ending_.canvas_h = 600;
    ending_.page_h = 600;
    if (!ending_.credits.open(data_ + "/GRP/ED/GED.PCK", 128, 0, 0, &last_error_)) {
        ending_ = {};
        return false;
    }
    const size_t count = ending_.credits.entries.size();
    // DC3PP.EXE 0x40EF70: total = count * 600000 / 273800 pixels/sec (~273.8 s for full scroll).
    ending_.duration_ms = 273800.0;
    ending_.scroll_px_per_ms = (double(count) * ending_.page_h) / ending_.duration_ms;
    ending_.credits_x = 0.0;
    ending_.credits_centered = false;
    ending_.active = true;
    script_wait_pending_ = true;
    script_wait_ms_ = ending_.duration_ms;
    script_wait_skippable_ = true;
    scene_dirty_ = true;
    return true;
}

bool SceneRunner::start_dalsegno_ending(bool is_dsif, bool route_mode) {
    ending_ = {};
    ending_.canvas_w = 1280;
    ending_.canvas_h = 720;
    ending_.page_h = 720;
    static constexpr const char* kRoutes[5] = {"hm", "hd", "io", "ne", "am"};

    if (!is_dsif) {
        if (!route_mode) {
            ending_.kind = MultiEnding::Kind::DalsegnoGrand;
            ending_.duration_ms = 289000.0; // DSAO.exe 0x429BC4: 0x468E8 ms
            if (!ending_.credits.open(data_ + "/GRP/ED/ed.pck", 128, 0, 0, &last_error_)) {
                ending_ = {};
                return false;
            }
            for (int i = 1; i <= 3; ++i) {
                Image bg;
                if (load_crx_file(data_ + "/GRP/ED/gedback0" + std::to_string(i) + ".CRX", &bg, &last_error_))
                    ending_.bgs.push_back(std::move(bg));
            }
            ending_.credits_x = 640.0;
            ending_.credits_centered = true;
            ending_.scroll_px_per_ms = (double(ending_.credits.entries.size()) * 720.0) / ending_.duration_ms;
        } else {
            ending_.kind = MultiEnding::Kind::DalsegnoRoute;
            const int route = std::clamp(variable(5, 10), 0, 4);
            ending_.duration_ms = (route == 4) ? 117000.0 : 176000.0; // 0x1C908 / 0x2AF80
            const std::string tag = kRoutes[route];
            if (!ending_.montage.open(data_ + "/GRP/ED/ed" + tag + ".PCK", 64, 0, 0, &last_error_) ||
                !ending_.credits.open(data_ + "/GRP/ED/ed" + tag + "list.PCK", 64, 0, 0, &last_error_)) {
                ending_ = {};
                return false;
            }
            Image base;
            if (load_crx_file(data_ + "/GRP/ED/edcharbase.CRX", &base, &last_error_))
                ending_.bgs.push_back(std::move(base));
            ending_.credits_x = 744.0;
            ending_.credits_centered = false;
            ending_.slide_ms = ending_.duration_ms / std::max<size_t>(1, ending_.montage.entries.size());
            ending_.scroll_px_per_ms = (double(ending_.credits.entries.size()) * 720.0) / ending_.duration_ms;
        }
    } else {
        // DSIF: var(5, 4) == 1 -> Grand Ending; otherwise var(5, 0..3) selects hm/hd/io/ne, fallback am.
        const bool grand = variable(5, 4) == 1;
        if (grand) {
            ending_.kind = MultiEnding::Kind::DsifGrand;
            ending_.duration_ms = 193000.0; // DSIF.exe 0x434534: 0x2F1E8 ms
            if (!ending_.credits.open(data_ + "/GRP/ED/ed.PCK", 128, 0, 0, &last_error_)) {
                ending_ = {};
                return false;
            }
            Image bg;
            if (load_crx_file(data_ + "/GRP/ED/edgdback.CRX", &bg, &last_error_))
                ending_.bgs.push_back(std::move(bg));
            load_crx_file(data_ + "/GRP/ED/edlast.CRX", &ending_.final_image, &last_error_);
            ending_.credits_x = 920.0; // DSIF.exe 0x43469B: 0x398 - w/2
            ending_.credits_centered = true;
            ending_.scroll_px_per_ms = (double(ending_.credits.entries.size()) * 720.0) / ending_.duration_ms;
        } else {
            ending_.kind = MultiEnding::Kind::DsifRoute;
            int route = 4;
            for (int i = 0; i < 4; ++i) {
                if (variable(5, i) == 1) { route = i; break; }
            }
            ending_.duration_ms = 113000.0; // DSIF.exe 0x434542: 0x1B968 ms
            const std::string tag = kRoutes[route];
            if (!ending_.montage.open(data_ + "/GRP/ED/ed" + tag + ".PCK", 64, 0, 0, &last_error_) ||
                !ending_.credits.open(data_ + "/GRP/ED/ed" + tag + "list.PCK", 64, 0, 0, &last_error_)) {
                ending_ = {};
                return false;
            }
            Image base;
            if (load_crx_file(data_ + "/GRP/ED/edcharbase.CRX", &base, &last_error_))
                ending_.bgs.push_back(std::move(base));
            ending_.credits_x = 744.0;
            ending_.credits_centered = false;
            ending_.slide_ms = ending_.duration_ms / std::max<size_t>(1, ending_.montage.entries.size());
            ending_.scroll_px_per_ms = (double(ending_.credits.entries.size()) * 720.0) / ending_.duration_ms;
        }
    }

    ending_.active = true;
    script_wait_pending_ = true;
    script_wait_ms_ = ending_.duration_ms;
    script_wait_skippable_ = true;
    scene_dirty_ = true;
    return true;
}

bool SceneRunner::start_dc3_fandisk_ending(bool is_dd) {
    ending_ = {};
    ending_.canvas_w = 1024;
    ending_.canvas_h = 576;
    ending_.page_h = 576;
    const int route = variable(5, 10);

    if (!is_dd) {
        static constexpr const char* kWy[9] = {"rcc", "srr", "hmn", "sra", "aoi", "ski", "mkt", "smm", "htn"};
        const int idx = std::clamp(route, 0, 8);
        ending_.kind = MultiEnding::Kind::Dc3wy;
        ending_.duration_ms = (idx <= 4) ? 112000.0 : 97000.0; // 0x1B580 / 0x17AE8
        const std::string tag = kWy[idx];
        if (!ending_.credits.open(data_ + "/GRP/ED/ED.PCK", 128, 0, 0, &last_error_)) {
            ending_ = {};
            return false;
        }
        ending_.montage.open(data_ + "/GRP/ED/ED" + tag + "01.PCK", 64, 0, 0, &last_error_);
        ending_.montage2.open(data_ + "/GRP/ED/ED" + tag + "02.PCK", 64, 0, 0, &last_error_);
        Image bg;
        if (load_crx_file(data_ + "/GRP/ED/EDBACK.CRX", &bg, &last_error_))
            ending_.bgs.push_back(std::move(bg));
        ending_.credits_x = 740.0; // DC3WY.exe 0x42F30C: 0x2E4 - w/2
        ending_.credits_centered = true;
        const double lead = (idx <= 4) ? 6550.0 : 5800.0; // 0x1996 / 0x16A8
        ending_.slide_ms = std::max(1000.0, (ending_.duration_ms - lead) /
                                    std::max<size_t>(1, ending_.montage.entries.size()));
        ending_.scroll_px_per_ms = (double(ending_.credits.entries.size()) * 576.0) / ending_.duration_ms;
    } else {
        static constexpr const char* kDd[7] = {"RCC", "SRR", "HMN", "SRA", "AOI", "MKT", "SMM"};
        const int idx = std::clamp(route, 0, 6);
        ending_.kind = MultiEnding::Kind::Dc3dd;
        ending_.duration_ms = (idx <= 2) ? 262000.0 : 265500.0; // 0x3FF70 / 0x40D1C
        const std::string tag = kDd[idx];
        if (!ending_.credits.open(data_ + "/GRP/ED/ED" + tag + ".PCK", 128, 0, 0, &last_error_)) {
            ending_ = {};
            return false;
        }
        ending_.montage.open(data_ + "/GRP/ED/ED" + tag + "01.PCK", 64, 0, 0, &last_error_);
        ending_.montage2.open(data_ + "/GRP/ED/ED" + tag + "02.PCK", 64, 0, 0, &last_error_);
        Image bg;
        if (load_crx_file(data_ + "/GRP/ED/EDBACK.CRX", &bg, &last_error_))
            ending_.bgs.push_back(std::move(bg));
        ending_.credits_x = 0.0;
        ending_.credits_centered = false;
        ending_.slide_ms = std::max(1000.0, (ending_.duration_ms - 13500.0) /
                                    std::max<size_t>(1, ending_.montage.entries.size()));
        ending_.scroll_px_per_ms = (double(ending_.credits.entries.size()) * 576.0) / ending_.duration_ms;
    }

    ending_.active = true;
    script_wait_pending_ = true;
    script_wait_ms_ = ending_.duration_ms;
    script_wait_skippable_ = true;
    scene_dirty_ = true;
    return true;
}

bool SceneRunner::start_dc2pc_grand_ending(int variant) {
    if (variant < 1 || variant > 4) return false;
    static constexpr const char* kPrefixes[4] = {"ED/GEND_", "ED/GEND_SKR_", "ED/GEND_SNB_", "ED/GEND_RNO_"};
    ending_ = {};
    ending_.kind = MultiEnding::Kind::ClassicCrxScroll;
    ending_.canvas_w = 800;
    ending_.canvas_h = 600;
    ending_.page_h = 600;
    const std::string prefix = data_ + "/GRP/" + kPrefixes[variant - 1];
    for (int i = 1; i <= 31; ++i) ending_.crx_files.push_back(format_two_digits(prefix, i));
    // DC2PC.exe 0x408305: speed = 0.070073 px/ms across 30 * 600 = 18000 px (~256.8 s).
    ending_.scroll_px_per_ms = 0.0700729936;
    ending_.duration_ms = (30.0 * 600.0) / ending_.scroll_px_per_ms;
    ending_.active = true;
    script_wait_pending_ = true;
    script_wait_ms_ = ending_.duration_ms;
    script_wait_skippable_ = variable(100, 29) != 0;
    scene_dirty_ = true;
    return true;
}

bool SceneRunner::start_dc2fl_ending(int mode) {
    ending_ = {};
    ending_.canvas_w = 800;
    ending_.canvas_h = 600;
    if (mode == 0) {
        // DC2FL.exe 0x408245: ed\ged (800x10190) scroll at 0.057236 px/ms.
        ending_.kind = MultiEnding::Kind::ClassicTallScroll;
        if (!load_crx_file(data_ + "/GRP/ED/ged.CRX", &ending_.tall_image, &last_error_)) {
            ending_ = {};
            return false;
        }
        ending_.scroll_px_per_ms = 0.0572359562;
        const double travel = std::max(600.0, double(ending_.tall_image.h - 600));
        ending_.duration_ms = travel / ending_.scroll_px_per_ms;
        ending_.active = true;
        script_wait_pending_ = true;
        script_wait_ms_ = ending_.duration_ms;
        script_wait_skippable_ = variable(100, 53) != 0;
        scene_dirty_ = true;
        return true;
    }

    // DC2FL.exe 0x408295: route slideshow based on var(3, 50) (1..15).
    struct RouteEntry { const char* stem; int count; };
    static constexpr RouteEntry kRoutes[15] = {
        {"aft/ed_af_akn", 17}, {"aft/ed_af_mya", 17}, {"aft/ed_af_myk", 17},
        {"aft/ed_af_erk", 17}, {"aft/ed_af_ais", 17}, {"aft/ed_af_mhr", 17},
        {"drm/ed_dm_akn", 9},  {"drm/ed_dm_mya", 9},  {"drm/ed_dm_myk", 9},  {"drm/ed_dm_erk", 9},
        {"etc/ed_au", 20},     {"koi/ed_ku", 20},     {"ask/ed_su", 20},
        {"etc/ed_au", 20},     {"etc/ed_au", 20}
    };
    const int r = std::clamp(variable(3, 50), 1, 15);
    const auto& entry = kRoutes[r - 1];
    ending_.kind = MultiEnding::Kind::ClassicCrxSlideshow;
    ending_.crx_files.push_back(data_ + "/GRP/BG/white.CRX");
    const char* header = (r < 7) ? "ED/aft.CRX" : (r < 11) ? "ED/drm.CRX" : "ED/ult.CRX";
    ending_.crx_files.push_back(data_ + "/GRP/" + header);
    const std::string prefix = data_ + "/GRP/ED/" + entry.stem;
    for (int i = 1; i <= entry.count; ++i) ending_.crx_files.push_back(format_two_digits(prefix, i));
    ending_.crx_files.push_back(data_ + "/GRP/" + ((r >= 7 && r < 11) ? "BG/white.CRX" : "ED/logo.CRX"));
    const double total_sec = (r < 7) ? 85.0 : (r < 11) ? 119.0 : 111.0; // 0x55 / 0x77 / 0x6F
    ending_.duration_ms = total_sec * 1000.0;
    ending_.slide_ms = ending_.duration_ms / std::max<size_t>(1, ending_.crx_files.size());
    ending_.active = true;
    script_wait_pending_ = true;
    script_wait_ms_ = ending_.duration_ms;
    script_wait_skippable_ = variable(100, 52) != 0;
    scene_dirty_ = true;
    return true;
}

bool SceneRunner::start_dcpc_staff_ending() {
    ending_ = {};
    ending_.kind = MultiEnding::Kind::ClassicCrxScroll;
    ending_.canvas_w = 800;
    ending_.canvas_h = 600;
    ending_.page_h = 1200; // staff2_01..11 are 800x1200, staff2_12 is 800x600.
    const std::string prefix = data_ + "/GRP/STAFF/staff2_";
    for (int i = 1; i <= 12; ++i) ending_.crx_files.push_back(format_two_digits(prefix, i));
    // DCPCDVD.EXE 0x4051E0: 3 px per 30 ms tick = 0.1 px/ms; 11 * 1200 = 13200 px -> 132 s.
    ending_.scroll_px_per_ms = 0.1;
    ending_.duration_ms = (11.0 * 1200.0) / ending_.scroll_px_per_ms;
    ending_.active = true;
    script_wait_pending_ = true;
    script_wait_ms_ = ending_.duration_ms;
    script_wait_skippable_ = variable(100, 59) != 0;
    scene_dirty_ = true;
    return true;
}

void SceneRunner::finish_multi_ending(bool skipped) {
    if (!ending_.active) return;
    const auto kind = ending_.kind;
    ending_ = {};
    if (skipped && kind == MultiEnding::Kind::Dc3ppGed) {
        scene_audio_.stop_for_movie();
    }
    scene_dirty_ = true;
}

void SceneRunner::draw_multi_ending() {
    if (!ending_.active) return;
    clear_black(frame_);
    auto& e = ending_;
    const double t = std::clamp(e.elapsed_ms, 0.0, e.duration_ms);

    switch (e.kind) {
    case MultiEnding::Kind::Dc3ppGed: {
        const double max_scroll = std::max(0.0, double(e.credits.entries.size() - 1) * e.page_h);
        const double scroll = std::min(max_scroll, t * e.scroll_px_per_ms);
        draw_scrolling_pck(frame_, e.credits, e.credit_pages, scroll, 0.0, false, e.page_h,
                           e.canvas_w, e.canvas_h, &last_error_);
        break;
    }
    case MultiEnding::Kind::DalsegnoGrand: {
        if (!e.bgs.empty()) {
            const double seg = e.duration_ms / e.bgs.size();
            const size_t bg_idx = std::min(e.bgs.size() - 1, size_t(t / seg));
            const double local = t - bg_idx * seg;
            const double pan_y = -180.0 * std::clamp(local / seg, 0.0, 1.0);
            paint_scaled(frame_, e.bgs[bg_idx], 0.0, pan_y, e.canvas_w, e.canvas_h);
        }
        const double max_scroll = std::max(0.0, double(e.credits.entries.size() - 1) * e.page_h);
        const double scroll = std::min(max_scroll, t * e.scroll_px_per_ms);
        draw_scrolling_pck(frame_, e.credits, e.credit_pages, scroll, e.credits_x, true, e.page_h,
                           e.canvas_w, e.canvas_h, &last_error_);
        break;
    }
    case MultiEnding::Kind::DalsegnoRoute:
    case MultiEnding::Kind::DsifRoute: {
        if (!e.bgs.empty()) paint_scaled(frame_, e.bgs[0], 0.0, 0.0, e.canvas_w, e.canvas_h);
        draw_pck_slideshow(frame_, e.montage, e.montage_pages, t, e.slide_ms, 500.0,
                           0.0, 0.0, e.canvas_w, e.canvas_h, &last_error_);
        const double max_scroll = std::max(0.0, double(e.credits.entries.size() - 1) * e.page_h);
        const double scroll = std::min(max_scroll, t * e.scroll_px_per_ms);
        draw_scrolling_pck(frame_, e.credits, e.credit_pages, scroll, e.credits_x, false, e.page_h,
                           e.canvas_w, e.canvas_h, &last_error_);
        break;
    }
    case MultiEnding::Kind::DsifGrand: {
        if (!e.bgs.empty()) paint_scaled(frame_, e.bgs[0], 0.0, 0.0, e.canvas_w, e.canvas_h);
        const double max_scroll = std::max(0.0, double(e.credits.entries.size() - 1) * e.page_h);
        const double scroll = std::min(max_scroll, t * e.scroll_px_per_ms);
        draw_scrolling_pck(frame_, e.credits, e.credit_pages, scroll, e.credits_x, true, e.page_h,
                           e.canvas_w, e.canvas_h, &last_error_);
        if (e.final_image.valid() && t > e.duration_ms - 5000.0) {
            const int alpha = std::clamp(int((t - (e.duration_ms - 5000.0)) * 255.0 / 2000.0), 0, 255);
            paint_scaled(frame_, e.final_image, 0.0, 0.0, e.canvas_w, e.canvas_h, alpha);
        }
        break;
    }
    case MultiEnding::Kind::Dc3wy:
    case MultiEnding::Kind::Dc3dd: {
        if (!e.bgs.empty()) paint_scaled(frame_, e.bgs[0], -1.0, -1.0, e.canvas_w, e.canvas_h);
        draw_pck_slideshow(frame_, e.montage, e.montage_pages, t, e.slide_ms, 500.0,
                           0.0, 0.0, e.canvas_w, e.canvas_h, &last_error_);
        if (!e.montage2.entries.empty()) {
            draw_pck_slideshow(frame_, e.montage2, e.montage2_pages, t, e.slide_ms, 500.0,
                               0.0, 0.0, e.canvas_w, e.canvas_h, &last_error_);
        }
        const double max_scroll = std::max(0.0, double(e.credits.entries.size() - 1) * e.page_h);
        const double scroll = std::min(max_scroll, t * e.scroll_px_per_ms);
        draw_scrolling_pck(frame_, e.credits, e.credit_pages, scroll, e.credits_x, e.credits_centered, e.page_h,
                           e.canvas_w, e.canvas_h, &last_error_);
        break;
    }
    case MultiEnding::Kind::ClassicCrxScroll: {
        if (e.crx_files.empty()) break;
        const double max_scroll = std::max(0.0, double(e.crx_files.size() - 1) * e.page_h);
        const double scroll = std::min(max_scroll, t * e.scroll_px_per_ms);
        const size_t first = size_t(scroll / e.page_h);
        for (auto it = e.credit_pages.begin(); it != e.credit_pages.end();) {
            if (it->first < first || it->first > first + 1) it = e.credit_pages.erase(it);
            else ++it;
        }
        for (size_t i = first; i <= first + 1 && i < e.crx_files.size(); ++i) {
            auto [it, inserted] = e.credit_pages.try_emplace(i);
            if (inserted) load_crx_file(e.crx_files[i], &it->second, &last_error_);
            paint_scaled(frame_, it->second, 0.0, double(i) * e.page_h - scroll, e.canvas_w, e.canvas_h);
        }
        break;
    }
    case MultiEnding::Kind::ClassicTallScroll: {
        const double max_scroll = std::max(0.0, double(e.tall_image.h - e.canvas_h));
        const double scroll = std::min(max_scroll, t * e.scroll_px_per_ms);
        paint_scaled(frame_, e.tall_image, 0.0, -scroll, e.canvas_w, e.canvas_h);
        break;
    }
    case MultiEnding::Kind::ClassicCrxSlideshow: {
        if (e.crx_files.empty() || e.slide_ms <= 0) break;
        const size_t idx = std::min(e.crx_files.size() - 1, size_t(t / e.slide_ms));
        const double local = t - idx * e.slide_ms;
        const bool fading = idx > 0 && local < 500.0;
        const size_t first = fading ? idx - 1 : idx;
        for (auto it = e.credit_pages.begin(); it != e.credit_pages.end();) {
            if (it->first < first || it->first > idx) it = e.credit_pages.erase(it);
            else ++it;
        }
        for (size_t i = first; i <= idx; ++i) {
            auto [it, inserted] = e.credit_pages.try_emplace(i);
            if (inserted) load_crx_file(e.crx_files[i], &it->second, &last_error_);
            const int alpha = (fading && i == idx) ? std::clamp(int(local * 255.0 / 500.0), 0, 255) : 255;
            paint_scaled(frame_, it->second, 0.0, 0.0, e.canvas_w, e.canvas_h, alpha);
        }
        break;
    }
    case MultiEnding::Kind::None:
        break;
    }
}

} // namespace dc4scene
