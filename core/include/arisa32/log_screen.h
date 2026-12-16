// The original Log screen (MES/LOG.mes -> native backlog renderer, RE'd from
// DC4.EXE Backlog_InitGraphics 0x405CE0 + sub_404EE0, verified against
// in-game screenshots):
//   BKLOGBACK.CRX  full-screen background; the "Log" title, header rule,
//                  scrollbar track and scroll arrows are baked into it
//   BKLOGCHIP.CRX  row bar (0,220)-(1203,343), face grid 8x121px cells from
//                  y=370 (151px pitch, speaker name plate baked per cell),
//                  thumbnail checkbox, scene-jump/voice buttons, scroll thumb,
//                  back button
//   rows start at y=82, pitch 150; bar at (20, top+14); face at (20, top+18);
//   text x=480 (Japanese keeps authored lines); preview (184,top+38), 128x72;
//   jump button (328,top+28)-(488,top+62);
//   voice button (328,top+68)-(488,top+101); checkbox (327,44); back (1100,672)
#pragma once
#include <algorithm>
#include <string>
#include <vector>

#include "arisa32/scene.h"

namespace dc4ui {

struct LogRow {
    std::u16string name;    // speaker ("" = narration)
    std::u16string text;    // full dialogue, including authored line breaks
    std::string voice;      // voice entry name for replay ("" when silent)
    std::string script;     // scene captured with this entry, used by DC2DM portrait variants
    int line = 0;           // dialogue index, for the scene-jump button
    std::vector<uint8_t> snapshot; // Exact VM/scene state at this line, bounded by the host.
    static constexpr int kThumbW = 128, kThumbH = 72;
    std::vector<uint8_t> thumb; // Whole scene, downsampled to 128x72 RGBA;
                                // displayed beside the portrait on scene-jump hover.
};

// Shared desktop/Android capture: text, snapshot and fresh scene-only preview.
LogRow capture_log_row(dc4scene::SceneRunner& scene, int line);

class LogScreen {
public:
    bool load(const std::string& data_dir);
    bool loaded() const { return !back_.rgba.empty(); }

    void draw(const std::vector<LogRow>& rows, int scroll, bool thumbnails,
              int mouse_x, int mouse_y, const dc4scene::FontRenderer& font,
              std::vector<uint8_t>* frame);

    // Touch events can finish before draw sees their pointer coordinates.
    void select_at(int x, int y, int scroll, size_t row_count);
    void select_top(int scroll, size_t row_count);
    bool preview_drag_hit(int x, int y, size_t row_count) const;
    void select_preview_y(int y, int scroll, size_t row_count);

    bool back_hit(int x, int y) const;
    bool checkbox_hit(int x, int y) const;
    // Absolute row index under (x,y) for the jump/voice buttons, -1 if none.
    int jump_hit(int x, int y, int scroll, size_t row_count) const;
    int voice_hit(int x, int y, int scroll, size_t row_count) const;
    // Thumb/track interaction: returns clamped scroll for a thumb drag.
    int thumb_scroll(int y, size_t row_count) const;
    bool thumb_hit(int x, int y, int scroll, size_t row_count) const;
    static int thumb_y(size_t row_count, int scroll);
    int scroll_button(int x, int y, int scroll, size_t row_count) const;
    int visible_rows() const { return dalsegno_ ? 5 : kVisibleRows; }
    int row_pitch() const { return dalsegno_ ? 125 : (dc2dm_ || dc3wy_) ? 166 : kRowPitch; }
    int last_scroll(size_t row_count) const {
        return std::max(0, int(row_count) - visible_rows());
    }

    static constexpr int kRowPitch = 150;
    static constexpr int kTopY = 82;
    static constexpr int kVisibleRows = 4;
    static int max_scroll(size_t row_count) {
        return row_count <= kVisibleRows
                   ? 0
                   : int(row_count) - kVisibleRows;
    }

    void set_latin_mode(bool latin) { latin_mode_ = latin; }
    bool latin_mode() const { return latin_mode_; }
    void set_font_size(int size) { font_size_ = std::clamp(size, 18, 22); }
    int font_size() const { return font_size_; }
    // Japanese preserves authored lines/indentation; translations reflow words.
    static std::vector<std::u16string> text_lines(const std::u16string& text, bool latin, bool dc2dm = false,
                                                const dc4scene::FontRenderer* font = nullptr,
                                                bool force_proportional = false, int custom_size = 0);

private:
    void draw_dalsegno(const std::vector<LogRow>& rows, int scroll, bool thumbnails,
                       int mouse_x, int mouse_y, const dc4scene::FontRenderer& font,
                       std::vector<uint8_t>* frame);
    int dalsegno_row_hit(int x, int y, int scroll, size_t count, bool voice) const;
    void draw_dc2dm(const std::vector<LogRow>& rows, int scroll,
                    int mouse_x, int mouse_y, const dc4scene::FontRenderer& font,
                    std::vector<uint8_t>* frame);
    void draw_dc3wy(const std::vector<LogRow>& rows, int scroll, bool thumbnails,
                    int mouse_x, int mouse_y, const dc4scene::FontRenderer& font,
                    std::vector<uint8_t>* frame);
    void blit(const dc4scene::Image& img, int sx, int sy, int sw, int sh,
              int dx, int dy, std::vector<uint8_t>* frame) const;
    void blit_image(const std::vector<uint8_t>& rgba, int w, int h,
                    int dx, int dy, std::vector<uint8_t>* frame) const;
    void blit_scaled_image(const std::vector<uint8_t>& rgba, int sw, int sh,
                           int dx, int dy, int dw, int dh, std::vector<uint8_t>* frame) const;
    void draw_text(const dc4scene::FontRenderer& font, const std::u16string& text,
                   int x, int baseline, std::vector<uint8_t>* frame, int size = 22,
                   const dc4scene::Image* inline_dash = nullptr,
                   const dc4scene::Image* inline_note = nullptr) const;
    int face_id(const std::u16string& name, const std::string& script = {}) const;

    dc4scene::Image back_, chip_;
    dc4scene::Image inline_bar_, inline_note_;
    std::vector<std::u16string> face_names_;
    std::vector<std::pair<std::u16string, int>> alias_names_;
    bool latin_mode_ = false;
    bool dc2dm_ = false;
    bool dc3pp_ = false;
    bool dc3wy_ = false;
    bool dc3dd_ = false;
    bool dalsegno_ = false;
    bool dalsegno_if_ = false;
    uint32_t dc2dm_text_rgb_ = 0xC8A0DC;
    uint32_t dc2dm_selected_rgb_ = 0xFFFFFF;
    int dc2dm_selected_reverse_ = 0;
    int dc3dd_preview_row_ = -1;
    int font_size_ = 22;
};

}  // namespace dc4ui
