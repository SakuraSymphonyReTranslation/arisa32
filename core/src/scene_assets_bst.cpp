#include "arisa32/scene.h"
#include "arisa32/diag_trail.h"
#include "arisa32/resource.h"
#include "arisa32/save_paths.h"
#include "scene_internal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace dc4scene {

using namespace dc4;
using scene_internal::blit;

// Walks a UI script and collects its chips. Flow control is ignored: the
// widget definitions are laid out linearly in win_size.mes / main.mes. Only
// the bottom-bar widgets are kept — the right-hand drawer's chips are
// preloaded by the script but stay hidden until the player opens it.
// Reads a script's 0x3D sheet registrations. The engine registers each at
// index slot + 37 (MesVM case 61), which is what 0x77 then refers to.
bool SceneRunner::load_sheets(const std::string& mes_path) {
    dc4::MesFile ui;
    std::string err;
    if (!ui.load_file(mes_path, &err)) {
        printf("ui: %s\n", err.c_str());
        return false;
    }
    if (!dc4::dalsegno_script_matches(dalsegno_game_version_, ui.version)) return false;
    if (!dc4::dc3_script_matches(dc3_game_version_, ui.version)) return false;
    dc4::MesStream stream(ui);
    dc4::MesCommand c;
    int n = 0;
    while (stream.next(&c)) {
        if (c.dcpc && (c.op == 0x25 || c.op == 0x26)) {
            const int slot = c.p1;
            if (!stream.next(&c) || c.op != 0x46) return false;
            load_dcpc_sheet(slot, c.str);
            ++n;
            continue;
        }
        if (c.dc1_fandisk() && c.op == (c.dcas ? 0x2A : 0x2D)) {
            load_sheet(c.p1 + 11, c.str);
            if (c.p1 == 0) {
                const auto image = sheets_.find(11);
                if (image != sheets_.end()) sheets_[37] = image->second;
            }
            ++n;
            continue;
        }
        c = dc4::mes_engine_command(c);
        if (c.dc2dm && c.raw_op == 0x6C) dispatch_dc2dm_message_face(c);
        if (is_dc4_or_dc4ph_ && (ui.version == 0xAAB6 || ui.version == 0xABB6) && c.op == 0x8D)
            dispatch_dc4_message_face(c);
        if (c.kind == dc4::CmdKind::ParamStr && c.opcode() == dc4::Opcode::LOAD_SHEET) {
            Image img;
            std::string lower = c.str;
            for (char& ch : lower) ch = char(std::tolower((unsigned char)ch));
            if (load_grp_crx(lower + ".crx", &img, &err)) {
                const int base = c.dc3pp ? 21 : c.dc3wy ? 28 : c.dc3dd ? 36 : c.dsif ? 29 : c.ds ? 26 : c.dc2dm ? 21 : 37;
                sheets_[c.p1 + base] = std::move(img);
                ++n;
            } else if (debug_) {
                printf("  sheet %d: %s (%s)\n", c.p1 + 37, c.str.c_str(),
                       err.c_str());
            }
        }
    }
    printf("ui: %d sheets registered\n", n);
    return true;
}

void SceneRunner::load_dc2pc_sidebar() {
    sidebar_visible_ = false;
    sidebar_replay_ = !save_load_allowed();
    sidebar_buttons_.clear();
    sidebar_background_ = UiChip{};
    dc4::MesFile menu;
    std::string error;
    if (!menu.load_file(resolve_asset(data_ + "/MES/advmenu.mes"), &error)) return;
    Image sheet;
    const int sheet_id = dc2dm_ui_ ? 22 : 38;
    const bool dcws_menu = menu.dialect == dc4::MesDialect::DCWS;
    const bool dc1_fd_menu = dc4::is_dc1_fandisk_dialect(menu.dialect);
    const char* asset = dcws_menu ? "system/advoptchip.crx"
        : dcpc_ui_ ? "system/advchip.crx"
        : dc2dm_ui_ ? "system/advmenu_chip.crx" : "system/quickoption_chip00.crx";
    if (!load_grp_crx(asset, &sheet, &error)) return;
    sheets_[sheet_id] = std::move(sheet);
    dc4::MesStream stream(menu);
    dc4::MesCommand c;
    UiChip pending;
    bool button_chip = false;
    int control = -1;
    const std::map<std::string, std::string> actions = {
        {"screenChange", ":sidebarwin"}, {"save", ":ds"}, {"load", ":dl"},
        {"config", dc2dm_ui_ ? ":aaconfig" : ":option"}, {"win_size", ":sidebarwin"},
        {"window", ":sidebarwin"},
        {"title", ":aatitle"}, {"return", ":sidebarclose"}};
    bool found_layout = dcpc_ui_ || dc2dm_ui_ || !sidebar_replay_;
    while (stream.next(&c)) {
        c = dc4::mes_engine_command(c);
        if (!found_layout) {
            if (c.opcode() == dc4::Opcode::LABEL && c.str == "kaiso_menu") found_layout = true;
            continue;
        }
        if (c.opcode() == dc4::Opcode::ENTRY && !sidebar_buttons_.empty()) break;
        if (((dc2dm_ui_ && c.opcode() == dc4::Opcode::WAIT_INPUT) ||
             (dcpc_ui_ && c.raw_op == 0x0A)) && !sidebar_buttons_.empty()) break;
        if (c.opcode() == dc4::Opcode::CONTROL) {
            UiButton button;
            const double scale = dc2dm_ui_ ? 1.25 : 1.2;
            const int offset = dc2dm_ui_ ? 0 : 160;
            button.x = offset + int(std::lround(c.words[0] * scale));
            button.y = int(std::lround(c.words[1] * scale));
            button.w = int(std::lround(c.words[2] * scale)) + offset - button.x;
            button.h = int(std::lround(c.words[3] * scale)) - button.y;
            sidebar_buttons_.push_back(button);
            control = int(sidebar_buttons_.size()) - 1;
        } else if (c.opcode() == dc4::Opcode::JUMP && control >= 0) {
            const auto action = actions.find(c.str);
            if (action != actions.end()) sidebar_buttons_[size_t(control)].action = action->second;
        } else if (c.opcode() == dc4::Opcode::CHIP_POSITION || c.opcode() == dc4::Opcode::BUTTON_POSITION) {
            pending = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                             c.words[2], c.words[3], 0, 0, sheet_id, true};
            button_chip = c.opcode() == dc4::Opcode::BUTTON_POSITION;
        } else if (c.opcode() == dc4::Opcode::CHIP && pending.valid) {
            pending.w = c.words[0]; pending.h = c.words[1];
            if (control < 0 && dcpc_ui_) {
                if ((c.words[2] == 1 || c.words[2] == 6) && pending.dst_x == 496 && pending.dst_y == 0)
                    sidebar_background_ = pending;
            } else if (control < 0) sidebar_background_ = pending;
            else if ((!dc2dm_ui_ && !dc1_fd_menu) || button_chip) {
                const int state = c.words[3] == 99 ? 0 : int(c.words[3]);
                if (state >= 0 && state < 3) sidebar_buttons_[size_t(control)].state[state] = pending;
            }
            pending.valid = false;
        }
    }
    // The authored fullscreen conditional defines WIN/FULL twice at the same
    // position. Keep one interactive row, with the windowed default artwork.
    for (size_t i = 0; i < sidebar_buttons_.size(); ++i)
        for (size_t j = i + 1; j < sidebar_buttons_.size();)
            if (sidebar_buttons_[i].action == sidebar_buttons_[j].action) {
                sidebar_buttons_[i] = sidebar_buttons_[j];
                sidebar_buttons_.erase(sidebar_buttons_.begin() + j);
            } else ++j;
    sidebar_buttons_.erase(std::remove_if(sidebar_buttons_.begin(), sidebar_buttons_.end(),
        [&](const UiButton& button) {
            return button.action.empty() || (dcws_menu && sidebar_replay_ && button.action == ":ds");
        }), sidebar_buttons_.end());
    // Keep the authored 800x600 coordinates. blit_chip already adds the
    // centred viewport origin; a second gutter offset clips the row labels.
}

// Walks a UI script and collects its chips. Flow control is ignored: the
// widget definitions are laid out linearly in win_size.mes / main.mes. Only
// the bottom-bar widgets are kept — the right-hand drawer's chips are
// preloaded by the script but stay hidden until the player opens it.
void SceneRunner::load_dc2pc_choices(dc4::MesStream& stream) {
    dc2pc_choices_.clear();
    dc4::MesCommand c;
    UiChip pending;
    ChoiceUi candidate;
    bool in_row = false;
    while (stream.next(&c)) {
        const uint8_t raw_opcode = c.op;
        c = dc4::mes_engine_command(c);
        if ((c.opcode() == dc4::Opcode::END_CONTROL ||
             (c.dc1() && c.opcode() == dc4::Opcode::CLEAR_LAYOUT)) && !dc2pc_choices_.empty()) break;
        if (c.opcode() == dc4::Opcode::CONTROL) {
            candidate = ChoiceUi{};
            const double scale = dc2dm_ui_ ? 1.25 : 1.2;
            const int offset = dc2dm_ui_ ? 0 : 160;
            candidate.button.x = offset + int(std::lround(c.words[0] * scale));
            candidate.button.y = int(std::lround(c.words[1] * scale));
            candidate.button.w = offset + int(std::lround(c.words[2] * scale)) - candidate.button.x;
            candidate.button.h = int(std::lround(c.words[3] * scale)) - candidate.button.y;
            in_row = false;
        } else if (c.opcode() == dc4::Opcode::JUMP) {
            if (c.str.size() == 2 && c.str[0] == ':' && c.str[1] >= '1' && c.str[1] <= (dc2dm_ui_ ? '5' : '3')) {
                candidate.button.action = c.str;
                dc2pc_choices_.push_back(candidate);
                in_row = true;
            }
        } else if (in_row && c.opcode() == dc4::Opcode::BUTTON_POSITION) {
            pending = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                             c.words[2], c.words[3], 0, 0, dc2dm_ui_ ? 21 : 37, true};
        } else if (in_row && c.opcode() == dc4::Opcode::CHIP && pending.valid) {
            pending.w = c.words[0]; pending.h = c.words[1];
            const int state = c.words[3] == 99 ? 0 : int(c.words[3]);
            if (state >= 0 && state < 3) dc2pc_choices_.back().state[state].push_back(pending);
            pending.valid = false;
        } else if (in_row && ((!dc2dm_ui_ && raw_opcode == 0x51 && c.words[3] == (c.dcpc ? 99 : 9)) ||
                   ((dc2dm_ui_ || c.dc1_fandisk()) && c.opcode() == dc4::Opcode::CONTROL_CAPTION && c.words[3] == 99))) {
            // Raw 0x51 positions the caption. 0x44's following 0x4D supplies
            // its text at runtime, independently of the message window.
            dc2pc_choices_.back().text_x = c.words[0];
            dc2pc_choices_.back().text_y = c.words[1];
        }
    }
}

void SceneRunner::load_classic_dialogue_buttons(dc4::MesStream& stream) {
    dc4::MesCommand c;
    UiChip pending;
    open_button_ = UiButton{};
    while (stream.next(&c)) {
        c = dc4::mes_engine_command(c);
        if (c.opcode() == dc4::Opcode::END_CONTROL ||
            (c.dc1() && c.opcode() == dc4::Opcode::CLEAR_LAYOUT)) {
            if (!buttons_.empty()) break;
            continue;
        }
        if (c.opcode() == dc4::Opcode::LOAD_SHEET && c.kind == dc4::CmdKind::ParamStr) {
            Image sheet;
            if (load_grp_crx(c.str + ".crx", &sheet, nullptr)) {
                if (c.dc1_fandisk()) sheets_[c.p1 + 11] = sheet;
                if (c.p1 == 0) sheets_[37] = std::move(sheet);
            }
        } else if (c.opcode() == dc4::Opcode::CONTROL && c.kind == dc4::CmdKind::Words4) {
            UiButton button;
            button.x = 160 + int(std::lround(c.words[0] * 1.2));
            button.y = int(std::lround(c.words[1] * 1.2));
            button.w = 160 + int(std::lround(c.words[2] * 1.2)) - button.x;
            button.h = int(std::lround(c.words[3] * 1.2)) - button.y;
            buttons_.push_back(button);
        } else if (c.opcode() == dc4::Opcode::JUMP && c.kind == dc4::CmdKind::Str && !buttons_.empty()) {
            buttons_.back().action = c.str;
        } else if (c.opcode() == dc4::Opcode::BUTTON_POSITION) {
            pending = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                             c.words[2], c.words[3], 0, 0, 37, true};
        } else if (c.opcode() == dc4::Opcode::CHIP && pending.valid && !buttons_.empty()) {
            const int state = c.words[3] == 99 ? 0 : int(c.words[3]);
            pending.w = c.words[0]; pending.h = c.words[1];
            // A second chip may be a hover caption outside the hit rectangle.
            if (state >= 0 && state < 3 && !buttons_.back().state[state].valid)
                buttons_.back().state[state] = pending;
            pending.valid = false;
        }
    }
}

bool SceneRunner::load_ui_script(const std::string& mes_path) {
    dc4::MesFile ui;
    std::string err;
    if (!ui.load_file(mes_path, &err)) {
        printf("ui: %s\n", err.c_str());
        return false;
    }
    if (!dc4::dalsegno_script_matches(dalsegno_game_version_, ui.version)) return false;
    if (!dc4::dc3_script_matches(dc3_game_version_, ui.version)) return false;
    dc4::MesStream stream(ui);
    dc4::MesCommand c;
    UiChip pending;
    bool from_widget = false;   // 0x73 belongs to a widget, 0x7A draws outright
    bool saw_rect = false;
    int ds_control_group = 0;
    static_chips_.clear();
    buttons_.clear();
    dc2pc_choices_.clear();
    dc1_confirm_controls_.clear();
    dc2dm_toolbar_.clear();
    dcpc_ui_ = dc4::is_dc1_dialect(ui.dialect);
    dc2pc_ui_ = dc4::mes_uses_classic_dc2(ui.dialect, ui.version);
    dc2dm_ui_ = ui.dialect == dc4::MesDialect::ClassicDM;
    dc2dm_toolbar_count_ = 0;
    ui_bar_top_ = dc2pc_ui_ ? 458 : dc2dm_ui_ ? 520 : 690;
    layout_ = MesWinLayout{};
    set_latin_mode(latin_mode_);
    if (dcpc_ui_) {
        const bool compact_window = ui.dialect == dc4::MesDialect::DCWS || ui.dialect == dc4::MesDialect::DCAS;
        ui_bar_top_ = 528;
        layout_.bg_x = 16;
        layout_.bg_y = compact_window ? 384 : 376;
        layout_.bg_w = 760;
        layout_.bg_h = compact_window ? 216 : 224;
        layout_.bg_src_y = 0;
        layout_.text_x = 56;
        layout_.text_w = 636;
        layout_.text_baseline = 465;
        layout_.font_size = 28;
        layout_.line_spacing = 39;
        layout_.max_lines = 4;
        layout_.name_x = 148;
        layout_.name_baseline = 415;
        layout_.name_font = 28;
        static_chips_.push_back(UiChip{696, 440, 0, compact_window ? 216 : 224, 96, 160, 37, true});
        load_classic_dialogue_buttons(stream);
        load_dc2pc_choices(stream);
        load_sheets(mes_path);
        dc4::MesStream confirm_stream(ui);
        load_dc1_confirm_controls(confirm_stream);
        load_dc2pc_sidebar();
        return true;
    }
    if (dc4::is_dc3_version(ui.version)) {
        const int meswin_sheet = dc3_meswin_sheet();
        const bool pp = dc4::is_dc3pp_version(ui.version);
        if (pp) {
            layout_.bg_x = 0; layout_.bg_y = 416;
            layout_.bg_w = 952; layout_.bg_h = 156;
            layout_.bg_src_x = 0; layout_.bg_src_y = 156;
            layout_.text_x = 312; layout_.text_w = 600;
            layout_.text_baseline = 478;
            layout_.name_x = 264; layout_.name_baseline = 446;
            ui_bar_top_ = 510;
            layout_.gear_x = 48; layout_.gear_y = 628;
            static_chips_.push_back(UiChip{616, 416, 632, 632, 328, 36, meswin_sheet, true});
        } else {
            layout_.bg_x = 64; layout_.bg_y = 404;
            layout_.bg_w = 899; layout_.bg_h = 159;
            layout_.bg_src_x = 0; layout_.bg_src_y = 447;
            layout_.text_x = 312; layout_.text_w = 600;
            layout_.text_baseline = 470;
            layout_.name_x = 264; layout_.name_baseline = 438;
            ui_bar_top_ = 480;
            layout_.gear_x = 902; layout_.gear_y = 447;
        }
        layout_.name_font = dialogue_font_size_;
        layout_.font_size = dialogue_font_size_;
        layout_.line_spacing = dialogue_font_size_ + (latin_mode_ ? 6 : 8);
        layout_.max_lines = 4;
        layout_.gear_w = layout_.gear_h = 24;
        open_button_ = UiButton{};
        dc3_toolbar_buttons_.clear();
        int group = 0;
        while (stream.next(&c)) {
            c = dc4::mes_engine_command(c);
            if (c.opcode() == dc4::Opcode::LOAD_SHEET && c.kind == dc4::CmdKind::ParamStr) {
                load_sheet(c.p1 + meswin_sheet, c.str);
            } else if (c.raw_op == 0x04 && c.kind == dc4::CmdKind::Param2) {
                group = c.p1;
                if (group > 2) break;
            } else if (group == 1 || group == 2) {
                if (c.opcode() == dc4::Opcode::END_CONTROL) {
                    if (group == 1 && !buttons_.empty() && buttons_.front().action == ":n") {
                        open_button_ = buttons_.front();
                        buttons_.clear();
                    } else if (group == 2 && !buttons_.empty()) {
                        dc3_toolbar_buttons_ = buttons_;
                        break;
                    }
                } else if (c.opcode() == dc4::Opcode::CONTROL && c.kind == dc4::CmdKind::Words4) {
                    UiButton button;
                    button.x = int(std::lround(int16_t(c.words[0]) * 1.25));
                    button.y = int(std::lround(int16_t(c.words[1]) * 1.25));
                    button.w = int(std::lround(int16_t(c.words[2]) * 1.25)) - button.x;
                    button.h = int(std::lround(int16_t(c.words[3]) * 1.25)) - button.y;
                    buttons_.push_back(button);
                } else if (c.opcode() == dc4::Opcode::JUMP && c.kind == dc4::CmdKind::Str && !buttons_.empty()) {
                    buttons_.back().action = c.str;
                } else if (c.opcode() == dc4::Opcode::BUTTON_POSITION || c.opcode() == dc4::Opcode::CHIP_POSITION) {
                    from_widget = (c.opcode() == dc4::Opcode::BUTTON_POSITION);
                    pending = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                                     c.words[2], c.words[3], 0, 0, meswin_sheet, true};
                } else if (c.opcode() == dc4::Opcode::CHIP && pending.valid) {
                    pending.w = c.words[0]; pending.h = c.words[1]; pending.sheet = c.words[2];
                    const int state = c.words[3] == 99 ? 0 : int(c.words[3]);
                    if (from_widget && !buttons_.empty() && state >= 0 && state < 3) {
                        auto& button = buttons_.back();
                        const int px = int(std::lround(pending.dst_x * 1.25));
                        const int py = int(std::lround(pending.dst_y * 1.25));
                        const bool inside = px >= button.x - 4 && px < button.x + button.w + 4 &&
                            py >= button.y - 4 && py < button.y + button.h + 4;
                        if (inside) button.state[state] = pending;
                        if (pp && (inside || (state > 0 && pending.w == 328 && pending.h == 80))) {
                            button.layers[state].push_back(pending);
                        }
                    } else if (!from_widget && group == 2) {
                        static_chips_.push_back(pending);
                    }
                    pending.valid = false;
                }
            }
        }
        return true;
    }
    if (dc4::is_dalsegno_version(ui.version)) {
        layout_.bg_x = 0;
        layout_.bg_y = 567;
        layout_.bg_w = 1280;
        layout_.bg_h = 153;
        layout_.bg_src_x = 0;
        layout_.bg_src_y = 0;
        layout_.text_x = 390;
        layout_.text_w = 800;
        layout_.text_baseline = 656;
        layout_.name_x = 300;
        layout_.name_baseline = 597;
        layout_.name_font = 20;
        layout_.font_size = 22;
        layout_.line_spacing = 32;
        layout_.max_lines = 3;
        layout_.gear_x = 282; layout_.gear_y = 279;
        layout_.gear_w = 21; layout_.gear_h = 19;
        ui_bar_top_ = 540;
    }
    if (dc2dm_ui_) {
        layout_.bg_x = 0; layout_.bg_y = 416;
        layout_.bg_w = 952; layout_.bg_h = 155;
        layout_.bg_src_x = 0; layout_.bg_src_y = 156;
        layout_.text_x = 312;
        layout_.name_x = 264; layout_.name_baseline = 442;
        layout_.name_font = 22;
        layout_.max_lines = 4;
        layout_.gear_x = 72; layout_.gear_y = 628;
        layout_.gear_w = layout_.gear_h = 24;
        open_button_ = UiButton{};
        while (stream.next(&c)) {
            c = dc4::mes_engine_command(c);
            if (c.opcode() == dc4::Opcode::END_CONTROL && !buttons_.empty()) {
                if (buttons_.size() == 1 && buttons_.front().action == ":n") {
                    open_button_ = buttons_.front();
                    buttons_.clear();
                    dc2dm_toolbar_.clear();
                    continue;
                }
                break;
            }
            if (c.opcode() == dc4::Opcode::LOAD_SHEET && c.kind == dc4::CmdKind::ParamStr) {
                load_sheet(c.p1 + 21, c.str);
            } else if (c.opcode() == dc4::Opcode::CONTROL && c.kind == dc4::CmdKind::Words4) {
                UiButton button;
                button.x = int(std::lround(int16_t(c.words[0]) * 1.25));
                button.y = int(std::lround(int16_t(c.words[1]) * 1.25));
                button.w = int(std::lround(int16_t(c.words[2]) * 1.25)) - button.x;
                button.h = int(std::lround(int16_t(c.words[3]) * 1.25)) - button.y;
                buttons_.push_back(button);
                dc2dm_toolbar_.emplace_back();
            } else if (c.opcode() == dc4::Opcode::JUMP && c.kind == dc4::CmdKind::Str && !buttons_.empty()) {
                buttons_.back().action = c.str;
            } else if (c.opcode() == dc4::Opcode::BUTTON_POSITION) {
                pending = UiChip{int16_t(c.words[0]), int16_t(c.words[1]),
                                 c.words[2], c.words[3], 0, 0, 21, true};
            } else if (c.opcode() == dc4::Opcode::CHIP && pending.valid && !buttons_.empty()) {
                const int state = c.words[3] == 99 ? 0 : int(c.words[3]);
                pending.w = c.words[0]; pending.h = c.words[1]; pending.sheet = c.words[2];
                if (state >= 0 && state < 3) dc2dm_toolbar_.back().state[state].push_back(pending);
                auto& button = buttons_.back();
                const int x = int(std::lround(pending.dst_x * 1.25));
                const int y = int(std::lround(pending.dst_y * 1.25));
                if (state >= 0 && state < 3 && x >= button.x && x < button.x + button.w &&
                    y >= button.y && y < button.y + button.h)
                    button.state[state] = pending;
                pending.valid = false;
            }
        }
        dc2dm_toolbar_count_ = buttons_.size();
        load_dc2pc_choices(stream);
        load_dc2pc_sidebar();
        return true;
    }
    if (dc2pc_ui_) {
        // start.mes first control group is the right-hand dialogue toolbar.
        // Later groups define a second window style, confirmations and choices.
        // The flowers cross the nameplate/body boundary. Keep the complete
        // frame for narration too; only the speaker text is conditional.
        layout_.bg_x = 5; layout_.bg_y = 382;
        layout_.bg_w = 736; layout_.bg_h = 208;
        layout_.bg_src_x = 0; layout_.bg_src_y = 0;
        layout_.text_x = 44;
        layout_.name_x = 137; layout_.name_baseline = 408;
        layout_.max_lines = 4;
        layout_.gear_w = layout_.gear_h = 0;
        load_classic_dialogue_buttons(stream);
        printf("ui: %s dialogue toolbar: %zu buttons\n", dc4::mes_opcode_profile(ui.dialect, ui.version).name, buttons_.size());
        load_dc2pc_choices(stream);
        load_dc2pc_sidebar();
        return true;
    }
    while (stream.next(&c)) {
        c = dc4::mes_engine_command(c);
        using K = dc4::CmdKind;
        if (c.ds && c.raw_op == 0x7F && c.kind == K::Words4) {
            ds_face_x_ = int16_t(c.words[0]);
            ds_face_y_ = int16_t(c.words[1]);
            continue;
        }
        if (c.ds && c.raw_op == 0x04 && c.kind == K::Param2)
            ds_control_group = c.p1;
        if (c.kind == K::ParamStr && (c.opcode() == dc4::Opcode::LOAD_SHEET ||
                                      c.opcode() == dc4::Opcode::LEGACY_LOAD_SHEET ||
                                      c.opcode() == dc4::Opcode::LEGACY_LOAD_SLOT ||
                                      c.opcode() == dc4::Opcode::TRANSFER_WITH_PARAM)) {
            Image img;
            std::string lower = c.str;
            for (char& ch : lower)
                ch = char(std::tolower((unsigned char)ch));
            if (load_grp_crx(lower + ".crx", &img, &err))
                sheets_[c.p1 + (c.dsif ? 29 : c.ds ? 26 : 37)] = std::move(img);
            continue;
        }
        if (c.kind == K::Words4 &&
            (c.opcode() == dc4::Opcode::CONTROL || c.opcode() == dc4::Opcode::JUMP)) {
            // Hit rect: only widgets in the bottom bar band are always on.
            const int min_y = dc4::is_dalsegno_version(ui.version) ? 540 : 690;
            saw_rect = int16_t(c.words[1]) >= min_y && int16_t(c.words[1]) < kScreenH;
            if (saw_rect) {
                UiButton b;
                b.x = c.words[0];
                b.y = c.words[1];
                b.w = c.words[2] - c.words[0];
                b.h = c.words[3] - c.words[1];
                buttons_.push_back(b);
            }
            pending = UiChip();
            continue;
        }
        if (c.kind == K::Str &&
            (c.opcode() == dc4::Opcode::JUMP || c.opcode() == dc4::Opcode::LOAD_SHEET ||
             c.opcode() == dc4::Opcode::LEGACY_JUMP ||
             c.opcode() == dc4::Opcode::LEGACY_BUTTON_TARGET ||
             c.opcode() == dc4::Opcode::INPUT_SKIP_TARGET)) {
            if (saw_rect && !buttons_.empty() && buttons_.back().action.empty())
                buttons_.back().action = c.str;
            continue;
        }
        if (c.kind == K::Words4 && (c.opcode() == dc4::Opcode::BUTTON_POSITION ||
                                    c.opcode() == dc4::Opcode::CHIP_POSITION ||
                                    c.opcode() == dc4::Opcode::LEGACY_CHIP_POSITION_ALT ||
                                    c.opcode() == dc4::Opcode::LEGACY_CHIP_POSITION)) {
            pending = UiChip{
                int16_t(c.words[0]), int16_t(c.words[1]), c.words[2], c.words[3], 0, 0, 0, true};
            from_widget = (c.opcode() == dc4::Opcode::BUTTON_POSITION ||
                           c.opcode() == dc4::Opcode::LEGACY_CHIP_POSITION_ALT ||
                           c.opcode() == dc4::Opcode::LEGACY_CHIP_POSITION);
            continue;
        }
        if (c.kind == K::Words4 &&
            (c.opcode() == dc4::Opcode::CHIP || c.opcode() == dc4::Opcode::LEGACY_CHIP ||
             c.opcode() == dc4::Opcode::MOVIE) &&
            pending.valid) {
            pending.w = c.words[0];
            pending.h = c.words[1];
            pending.sheet = c.words[2];
            int state = c.words[3] == 99 ? 0 : c.words[3] == 1 ? 1 : c.words[3] == 2 ? 2 : -1;
            const int min_y = dc4::is_dalsegno_version(ui.version) ? 540 : 690;
            if ((pending.dst_y >= min_y || (c.ds && from_widget && saw_rect && pending.dst_y >= 510)) && pending.dst_y < kScreenH) {
                if (from_widget && state >= 0) {
                    if (!buttons_.empty()) {
                        buttons_.back().state[state] = pending;
                        if (dc4::is_dalsegno_version(ui.version))
                            buttons_.back().layers[state].push_back(pending);
                    }
                } else {
                    // Group 2 is the expanded toolbar; other groups draw dialogs and nameplates.
                    if (!c.ds || ds_control_group == 2)
                        static_chips_.push_back(pending);
                }
            }
            pending.valid = false;
        }
    }
    // Conditional branches contain repeated definitions of disabled buttons.
    // In win_size.mes, the first :n button is the "Open" button (shown when taskbar is collapsed),
    // and the second :n button is the "Close" button on the taskbar.
    open_button_ = UiButton();
    std::vector<UiButton> unique;
    for (const auto& button : buttons_) {
        if (button.action.empty())
            continue;
        if (button.action == ":n" && open_button_.action.empty()) {
            open_button_ = button;
            if (open_button_.w < 47)
                open_button_.w = 47;
            if (open_button_.h < 25)
                open_button_.h = 25;
            continue;
        }
        auto old = std::find_if(unique.begin(), unique.end(), [&](const UiButton& b) { return b.action == button.action; });
        if (old == unique.end()) unique.push_back(button);
        else *old = button;
    }
    buttons_ = std::move(unique);
    if (dc4::is_dalsegno_version(ui.version)) ds_dialogue_buttons_ = buttons_;
    if (open_button_.action.empty()) {
        open_button_.x = 1233;
        open_button_.y = 695;
        open_button_.w = 47;
        open_button_.h = 25;
        open_button_.action = ":n";
        open_button_.state[0] = UiChip{1233, 695, 1186, 367, 47, 25, 37, true};
        open_button_.state[1] = UiChip{1233, 695, 1233, 367, 47, 25, 37, true};
        open_button_.state[2] = UiChip{1233, 695, 1233, 367, 47, 25, 37, true};
    }
    printf("ui: %zu buttons, %zu static chips, %zu sheets\n", buttons_.size(),
           static_chips_.size(), sheets_.size());
    return true;
}

bool SceneRunner::show_message_window(const std::string& path) {
    std::string err;
    if (load_grp_crx(path, &meswin_, &err)) {
        if (sheets_.find(37) == sheets_.end()) sheets_[37] = meswin_;
        return true;
    }
    for (const char* alt : {"SYSTEM/Messwin.CRX", "SYSTEM/Wintype.CRX", "SYSTEM/meswin.crx", "SYSTEM/messwin.crx"}) {
        if (load_grp_crx(alt, &meswin_, &err)) {
            if (sheets_.find(37) == sheets_.end()) sheets_[37] = meswin_;
            return true;
        }
    }
    printf("meswin: %s\n", err.c_str());
    return false;
}

bool SceneRunner::load_layer(int layer, const std::string& path) {
    if (path.empty()) return false;
    std::string lower = path;
    for (char& c : lower) c = char(std::tolower((unsigned char)c));
    if (lower.size() <= 4 || lower.compare(lower.size() - 4, 4, ".crx") != 0) lower += ".crx";
    Image img;
    std::string err;
    if (!load_grp_crx(lower, &img, &err)) {
        dc4::diag_trail_log("load_layer FAIL layer=%d path=%s err=%s", layer, path.c_str(), err.c_str());
        if (debug_) printf("  bg: %s (%s)\n", path.c_str(), err.c_str());
        return false;
    }
    img.name = path;
    if (dc4::is_dalsegno_version(mes_.version)) {
        img.native_placement = true;
        if (layer == 1) {
            ds_screen_black_ = false;
            const auto existing = layers_.find(1);
            const bool keep_camera = preserve_scene_ && existing != layers_.end() &&
                existing->second.native_placement &&
                existing->second.w == img.w && existing->second.h == img.h;
            if (keep_camera) {
                img.native_x = existing->second.native_x;
                img.native_y = existing->second.native_y;
                img.native_scale = existing->second.native_scale;
            } else {
                std::replace(lower.begin(), lower.end(), '\\', '/');
                img.native_x = float((1280 - img.w) / 2);
                img.native_y = lower == "bg/bg062b" ? 0.f : float((720 - img.h) / 2);
                img.native_scale = 1;
                for (int slot = 16; slot <= 18; ++slot) layers_.erase(slot);
                ds_background_motion_.clear();
            }
        } else {
            img.native_scale = 1;
        }
    } else if (layer == 1 && (is_dc3wy_profile_ || is_dc3dd_profile_)) {
        ds_screen_black_ = false;
    }
    layers_[layer] = std::move(img);
    dc4::diag_trail_log("load_layer OK layer=%d path=%s size=%dx%d native=%d alpha=%d layers=%zu",
                        layer, path.c_str(), layers_[layer].w, layers_[layer].h,
                        int(layers_[layer].native_placement), layers_[layer].native_alpha, layers_.size());
    return true;
}

void SceneRunner::load_slot(int slot, const std::string& raw) {
    const int petal_slot = is_dalsegno_if_profile_ ? 18 : 17;
    const int mask_slot = is_dc3pp_profile_ ? 12 : is_dc3wy_profile_ ? 16 : is_dc3dd_profile_ ? 21 : is_dalsegno_if_profile_ ? 17 : 16;
    if (is_dalsegno_profile_ && slot == petal_slot && raw != "--") {
        std::string path = dc4::save_lower(raw);
        std::replace(path.begin(), path.end(), '\\', '/');
        if (path == "system/effchangescreen" || path == "system/effchangescreen.crx") {
            if (!ds_petals_.alpha.empty()) return;
            sheets_.erase(slot);
            Image image;
            if (load_grp_crx(raw, &image, nullptr) && ds_petals_.load(image)) ds_petals_.name = raw;
            return;
        }
        ds_petals_ = {};
        screen_effect_.clear();
    }
    if ((is_dalsegno_profile_ || is_dc3_profile_) && slot == mask_slot && raw != "--") {
        mask_ = {};
        const auto dir = dc4::save_lower(raw.substr(0, 4));
        if (dir == "msk\\" || dir == "msk/") {
            sheets_.erase(slot);
            if (load_grp_crx(raw, &mask_, nullptr)) mask_.name = raw;
            return;
        }
    }
    if (raw.empty()) return;
    if (dc4_message_faces() && (slot == 31 || slot == 32)) {
        const int index = slot - 23;
        if (raw == "-") release_dc4_message_face(index);
        else {
            const std::string name = raw == "--" ? sprites_[index].name : raw;
            if (name.empty()) return;
            load_bst(index, name, slot);
            auto& face = sprites_[index];
            face.x = 0;
            face.y = slot == 31 ? 225 - (face.canvas_h > 0 ? face.canvas_h : face.img.h) : sprites_[8].y;
            if (slot == 32) {
                face.cur_x = sprites_[8].cur_x;
                face.cur_y = sprites_[8].cur_y;
            }
        }
        return;
    }
    const bool dc2dm = mes_.dialect == dc4::MesDialect::ClassicDM;
    const bool dsif = dc4::is_dalsegno_if_version(mes_.version);
    const bool ds = dc4::is_dalsegno_version(mes_.version);
    const bool dc3pp = dc4::is_dc3pp_version(mes_.version);
    const bool dc3wy = dc4::is_dc3wy_version(mes_.version);
    const bool dc3dd = dc4::is_dc3dd_version(mes_.version);
    const bool dc3 = dc3pp || dc3wy || dc3dd;
    if ((dc2dm || dc3pp) && slot == 0) return;
    if ((dc2dm || dc3pp) && (slot == 18 || slot == 19)) {
        if (raw != "-") {
            load_bst(slot - 10, raw, slot);
            if (dc3pp && sprites_[8].cur_x == 0 && sprites_[8].cur_y == 0) {
                sprites_[8].cur_y = sprites_[9].cur_y = 320;
            }
        }
        return;
    }
    bool is_dash = raw.size() >= 2 && raw[0] == '-' && raw[1] == '-';
    int idx = -1;
    if (dc3pp) {
        if (slot >= 2 && slot <= 9) idx = slot - 2;
    } else if (dc3wy) {
        if (slot >= 2 && slot <= 5) idx = slot - 2;
        else if (slot == 25) idx = 13;
    } else if (dc3dd) {
        if (slot >= 4 && slot <= 9) idx = slot - 4;
        else if (slot == 30) idx = 13;
    } else if (dsif) {
        if (slot >= 3 && slot <= 10) idx = slot - 3;
        else if (slot == 20) idx = 12;
        else if (slot == 26) idx = 13;
    } else if (dc2dm || ds) {
        if (slot >= 2 && slot <= 9) idx = slot - 2;
        else if (ds && slot == 19) idx = 12;
        else if (ds && slot == 23) idx = 13;
    } else {
        if (slot >= 4 && slot <= 8) idx = slot - 4;
        else if (slot >= 25 && slot <= 27) idx = 12 + (slot - 25);
    }
    // Slots 19-23 are preload scratch in the native sheet-handle table: a BST
    // registered there is not bound to a character layer until a text blink
    // tag swaps it into the character's current slot, so it never renders as
    // a sprite of its own.
    const bool preload = (!dc2dm && !ds && !dc3 && slot >= 19 && slot <= 23) ||
        (dc3wy && (slot == 14 || slot == 15)) ||
        (dc3dd && (slot >= 19 && slot <= 21));

    if (raw == "-") {
        if (preload) { sheets_.erase(slot); return; }
        // Native raw 2B ignores empty body/accessory loads; raw 2E/2F removes them.
        if ((dc2dm || dc3pp) && idx >= 0 && idx < 8) return;
        if (idx >= 0) { sprites_[idx].visible = false; pending_sprites_[idx] = true; }
        else { layers_.erase(slot); sheets_.erase(slot); ds_background_motion_.erase(slot); }
        return;
    }

    std::string name = raw;
    while (!name.empty() && ((unsigned char)name.front() < 0x20 || name.front() == '!')) {
        name.erase(name.begin());
    }
    if (is_dash) {
        if (preload) {
            auto it = sheets_.find(slot);
            if (it == sheets_.end()) return;
            name = it->second.name;
        } else if (idx >= 0 && !sprites_[idx].name.empty()) {
            name = sprites_[idx].name;
        } else {
            return;
        }
    }
    std::string up = name;
    for (char& c : up) c = char(std::toupper((unsigned char)c));
    if (up.find(".PCK") != std::string::npos) {
        if (!is_dc4_or_dc4ph_ || up.find("KTR") == std::string::npos) {
            load_pck_effect(name);
        }
        return;
    }
    if (up.find("EFFCHANGESCREEN") != std::string::npos) {
        return;
    }
    const bool is_face_slot = (ds && slot == (dsif ? 26 : 23)) || (dc3 && slot == (dc3wy ? 25 : 30));
    if (up.rfind("BST\\", 0) == 0 || up.rfind("CUT", 0) == 0 ||
        (is_face_slot && (up.rfind("FACE\\", 0) == 0 || up.rfind("FACE/", 0) == 0))) {
        if (preload) load_preload(slot, name);
        else if (idx >= 0) { load_bst(idx, name, slot); pending_sprites_[idx] = true; }
        return;
    }
    if (is_dash) return;
    if (up == "BG\\BLACK" || up == "BG\\WHITE") preserve_scene_ = false;
    // The :n/:r flag governs background preparation, not commit cleanup.
    // Native MES case 60 resets camera state when preparing slot 1 unless :n
    // is active; case 73 still releases old, unqueued character resources.
    if (slot <= 1 && !preserve_scene_) {
        if (ds) {
            // A new background may reuse both actors without repeating their 0x7E positions.
            for (const auto& [index, camera] : ds_camera_layers_) {
                if (index < 0) continue;
                auto& actor = sprites_[index];
                actor.cur_x = int(std::lround(camera.base_x));
                actor.cur_y = int(std::lround(camera.base_y));
                actor.scale = camera.base_scale;
            }
        }
        reset_camera();
        effect_pck_.clear();
        for (size_t i = 0; i < sprites_.size(); ++i) {
            if ((dc2dm || dc3pp || dc4_message_faces()) && (i == 8 || i == 9)) continue;
            if ((ds || dc3) && i == 13) continue;
            if (!pending_sprites_[i]) {
                if (dc2dm || dc3pp) { release_dc2dm_sprite(i); continue; }
                sprites_[i].visible = false;
                sprites_[i].fade = BstSprite::Fade{};
            }
        }
    }
    if (slot > 1) {
        // Non-background images load into the sheet registry under their raw
        // slot id (the native sheet-handle table at VM+0x634).
        load_sheet(slot, name);
        return;
    }
    load_layer(1, name);
}

// Decodes an image and registers it for 0x77 chip blits under the raw id.
void SceneRunner::load_sheet(int id, const std::string& path) {
    if (path.empty()) return;
    std::string lower = path;
    for (char& c : lower) c = char(std::tolower((unsigned char)c));
    Image img;
    std::string err;
    if (!load_grp_crx(lower + ".crx", &img, &err)) {
        if (debug_) printf("  sheet %d: %s (%s)\n", id, path.c_str(), err.c_str());
        return;
    }
    img.name = path;
    scene_chips_.erase(
        std::remove_if(scene_chips_.begin(), scene_chips_.end(),
                       [id](const UiChip& c) { return c.sheet == id; }),
        scene_chips_.end());
    sheets_[id] = std::move(img);
}

void SceneRunner::load_dcpc_sheet(int slot, const std::string& path) {
    load_sheet(slot + 4, path);
    if (slot != 0) return;
    const auto image = sheets_.find(4);
    if (image != sheets_.end()) sheets_[37] = image->second;
}

void SceneRunner::release_dc2dm_sprite(size_t index) {
    auto& sprite = sprites_[index];
    sprite.visible = false;
    sprite.image.clear();
    sprite.img = Image{};
    sprite.expression.clear();
    sprite.fade = BstSprite::Fade{};
    pending_sprites_[index] = false;
    if (index < 4) release_dc2dm_sprite(index + 4);
}

bool SceneRunner::dc4_message_faces() const {
    return is_dc4_or_dc4ph_ && (mes_.version == 0xAAB6 || mes_.version == 0xABB6);
}

void SceneRunner::release_dc4_message_face(size_t index) {
    release_dc2dm_sprite(index);
    sprites_[index].name.clear();
}

bool SceneRunner::dispatch_dc4_message_face(const dc4::MesCommand& c) {
    if (!is_dc4_or_dc4ph_ || c.dc2dm || c.classic_dc2()) return false;
    if (c.op == 0x8D && c.kind == dc4::CmdKind::Words4) {
        sprites_[8].cur_x = int16_t(c.words[0]);
        sprites_[8].cur_y = int16_t(c.words[1]);
        return true;
    }
    if (c.op == 0x64 && c.kind == dc4::CmdKind::Str) {
        if (c.str == "-") for (size_t i : {8u, 9u}) release_dc4_message_face(i);
        return true;
    }
    return false;
}

void SceneRunner::draw_dc4_message_face() {
    if (vm_.read_variable(99, 234) != 0) return;
    for (size_t i : {8u, 9u}) {
        const auto& face = sprites_[i];
        if (!face.visible || !face.img.valid()) continue;
        const int left = face.cur_x + face.x + int(face.frame_cx - face.img.w / 2.f);
        const int top = face.cur_y + face.y + int(face.frame_cy - face.img.h / 2.f);
        blit(&frame_, kScreenW, kScreenH, left, top, face.img, 1, face.alpha);
    }
}

bool SceneRunner::dispatch_dc2dm_message_face(const dc4::MesCommand& c) {
    if (!c.dc2dm && !c.dc3pp) return false;
    // Native slots 18/19 share a clipped message-window canvas. Records 8/9
    // are unused by DC2DM's body/accessory layers and retain these in saves.
    if (((c.dc2dm && c.raw_op == 0x6C) || (c.dc3pp && c.raw_op == 0x8F)) && c.kind == dc4::CmdKind::Words4) {
        if (c.words[3] == 0) for (size_t i : {8u, 9u}) {
            sprites_[i].cur_x = int16_t(c.words[0]);
            sprites_[i].cur_y = int16_t(c.words[1]);
        }
        return true;
    }
    if (c.raw_op == 0x4C && c.kind == dc4::CmdKind::Str) {
        if (c.str.empty() || c.str == "-") for (size_t i : {8u, 9u}) {
            release_dc2dm_sprite(i);
            sprites_[i].name.clear();
        }
        return true;
    }
    return false;
}

void SceneRunner::draw_dc2dm_message_face() {
    if (!sprites_[8].visible || !sprites_[8].img.valid()) return;
    Image canvas;
    canvas.w = 248; canvas.h = is_dc3pp_profile_ ? 256 : 247;
    canvas.rgba.assign(size_t(canvas.w) * canvas.h * 4, 0);
    for (size_t i : {8u, 9u}) {
        const auto& face = sprites_[i];
        if (!face.visible || !face.img.valid()) continue;
        const int left = int(face.frame_cx - face.img.w / 2.f);
        const int top = int(face.frame_cy - face.img.h / 2.f);
        for (int y = std::max(0, top); y < std::min(canvas.h, top + face.img.h); ++y)
            for (int x = std::max(0, left); x < std::min(canvas.w, left + face.img.w); ++x) {
                const auto* src = &face.img.rgba[(size_t(y - top) * face.img.w + x - left) * 4];
                auto* dst = &canvas.rgba[(size_t(y) * canvas.w + x) * 4];
                const int alpha = src[3] * 255 + dst[3] * (255 - src[3]);
                if (!alpha) continue;
                for (int c = 0; c < 3; ++c)
                    dst[c] = uint8_t((src[c] * src[3] * 255 + dst[c] * dst[3] * (255 - src[3])) / alpha);
                dst[3] = uint8_t((alpha + 127) / 255);
            }
    }
    blit(&frame_, kScreenW, kScreenH, int(std::lround(sprites_[8].cur_x * 1.25f)),
         int(std::lround(sprites_[8].cur_y * 1.25f)), canvas, 1.25f, 255);
}

void SceneRunner::load_bst(int idx, const std::string& name, int slot) {
    BstSprite& s = sprites_[size_t(idx)];
    if (dc4::is_dc1_dialect(mes_.dialect)) {
        s.name = name;
        if (s.image != name || !s.img.valid()) {
            s.img = {};
            char marker = 0;
            std::string asset = name;
            s.visible = load_grp_crx(asset, &s.img, nullptr);
            if (!s.visible && dc4::is_dc1_fandisk_dialect(mes_.dialect) &&
                !asset.empty() && (asset.back() == '@' || asset.back() == '*')) {
                marker = asset.back();
                asset.pop_back();
                s.visible = load_grp_crx(asset, &s.img, nullptr);
            }
            if (s.visible && marker) {
                for (size_t i = 0; i < s.img.rgba.size(); i += 4) {
                    if (!s.img.rgba[i + 3]) continue;
                    if (marker == '@') {
                        for (int ch = 0; ch < 3; ++ch) s.img.rgba[i + ch] = uint8_t(s.img.rgba[i + ch] * 3 / 4);
                        s.img.rgba[i + 2] = uint8_t(std::min(255, int(s.img.rgba[i + 2]) + 16));
                    } else if (marker == '*') {
                        for (int ch = 0; ch < 3; ++ch) s.img.rgba[i + ch] = uint8_t(s.img.rgba[i + ch] * 7 / 8);
                    }
                }
            }
            s.image = s.visible ? name : std::string{};
        } else {
            s.visible = true;
        }
        return;
    }
    if (slot >= 25 && slot <= 27) effect_sprite_ = idx;
    s.name = name;
    // The native sheet-handle table holds whatever slot last loaded, so a BST
    // load replaces any chip sheet registered under the same raw slot id.
    sheets_.erase(slot);
    // A fresh (or re-shown) layer starts opaque; a stale 0x8C fade must not
    // leave a newly loaded cut-in invisible.
    s.alpha = 255;
    s.fade = BstSprite::Fade{};
    if (s.image == name && s.img.valid() && s.expression.empty()) { s.visible = true; return; }
    s.expression.clear();
    CrxInfo info;
    std::string err;
    const bool dc2pc = dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version);
    const bool dsif = dc4::is_dalsegno_if_version(mes_.version);
    const bool ds = dc4::is_dalsegno_version(mes_.version);
    const bool dc3wy = dc4::is_dc3wy_version(mes_.version);
    const bool dc3dd = dc4::is_dc3dd_version(mes_.version);
    const bool message_face = (ds && slot == (dsif ? 26 : 23)) ||
        (dc3wy && slot == 25) || (dc3dd && slot == 30) ||
        ((mes_.dialect == dc4::MesDialect::ClassicDM || dc4::is_dc3pp_version(mes_.version) || dc4_message_faces()) && (idx == 8 || idx == 9));
    s.visible = false;
    s.img = Image{};
    const bool preserve_variant = ds || dc4::is_dc3_version(mes_.version);
    if (!bst_load(data_ + (message_face ? "/GRP/FACE" : "/GRP/BST"), name, &s.img.rgba, &info, &err, dc2pc, preserve_variant) &&
        (message_face || !bst_load(data_ + "/GRP/FACE", name, &s.img.rgba, &info, &err, dc2pc, preserve_variant))) {
        if (debug_) printf("  bst: %s\n", err.c_str());
        return;
    }
    s.img.name = name;
    s.img.w = info.width;
    s.img.h = info.height;
    // The canvas sits at (inner, inner+size) inside a 1280-tall registration
    // frame; its centre is what the placement math anchors around.
    const int shift_x = (!ds && !message_face && info.canvas_width > 1024) ? int(info.canvas_width - 1024) / 2 : 0;
    const int shift_y = (!ds && !message_face && info.canvas_height > 2048) ? int(info.canvas_height - 2048) / 2 : 0;
    s.frame_cx = (info.offset_x - shift_x) + float(info.width) / 2;
    s.frame_cy = (info.offset_y - shift_y) + float(info.height) / 2;
    s.canvas_w = info.canvas_width; s.canvas_h = info.canvas_height;
    if (dc2pc) {
        // Native classic DC2 uses bitmap dimensions for loose CRX close-ups.
        if (!s.canvas_w) s.canvas_w = info.width;
        if (!s.canvas_h) s.canvas_h = info.height;
        const auto ref = dc4::bst_parse_name(name, true);
        for (size_t i = 0; i < s.img.rgba.size(); i += 4) {
            if (!s.img.rgba[i+3]) continue;
            if (ref.marker == '@') {
                for (int c=0;c<3;++c) s.img.rgba[i+c] = uint8_t(s.img.rgba[i+c]*3/4);
                s.img.rgba[i+2] = uint8_t(s.img.rgba[i+2]+16);
            } else if (ref.marker == '*') {
                for (int c=0;c<3;++c) s.img.rgba[i+c] = uint8_t(s.img.rgba[i+c]*7/8);
            }
        }
    }
    s.image = name;
    s.visible = true;
    s.z = ds ? (slot == 19 || slot == 23 ? 2 : 0)
        : (dc3wy && (slot == 14 || slot == 15)) || (dc3dd && (slot == 19 || slot == 20 || slot == 21)) ? 1
        : (slot >= 25) ? 2 : (slot >= 19 ? 1 : 0);
    if (debug_)
        printf("  3C slot %d -> sprite %d: %s %dx%d frame_c(%.1f,%.1f)\n", slot,
               idx, name.c_str(), s.img.w, s.img.h, s.frame_cx, s.frame_cy);
}

bool SceneRunner::load_bst_expression(int idx, const std::string& requested) {
    auto& s = sprites_[size_t(idx)];
    if (!s.img.valid() || s.image.empty() || requested.empty()) return false;
    std::string name = requested == "--" ? s.expression : requested;
    if (name.empty()) return false;
    if (name != "-") {
        const auto suffix = name.find_first_of("*@");
        const char marker = suffix == std::string::npos ? dc4::bst_parse_name(s.name, true).marker : name[suffix];
        if (suffix != std::string::npos) name.resize(suffix);
        std::string up = name;
        for (char& ch : up) ch = char(std::toupper((unsigned char)ch));
        const bool has_closeup = up.size() >= 2 && up.substr(up.size()-2) == "_B";
        const bool closeup = s.canvas_w > 882 && s.canvas_h > 756;
        if (has_closeup && !closeup) name.resize(name.size()-2);
        else if (!has_closeup && closeup) name += "_b";
        if (marker == '*' || marker == '@') name += marker;
    }
    // Decode before touching the body, so a missing face keeps the current image.
    Image face;
    CrxInfo info;
    std::string error;
    if (name != "-" && !bst_load(data_ + "/GRP/BST", name, &face.rgba, &info, &error, true) &&
        !bst_load(data_ + "/GRP/FACE", name, &face.rgba, &info, &error, true)) {
        if (debug_) printf("  expression: %s\n", error.c_str());
        return false;
    }
    const bool visible = s.visible;
    const int alpha = s.alpha, z = s.z;
    const std::string body = s.image, stored_name = s.name;
    // Native 0x2C restores the clean body before applying each partial face.
    s.image.clear();
    load_bst(idx, body, idx + 4);
    s.name = stored_name; s.visible = visible; s.alpha = alpha; s.z = z;
    if (!s.img.valid()) return false;
    if (name == "-") return true;
    const int shift_x = (info.canvas_width > 1024) ? int(info.canvas_width - 1024) / 2 : 0;
    const int shift_y = (info.canvas_height > 2048) ? int(info.canvas_height - 2048) / 2 : 0;
    const int dx = (info.offset_x - shift_x) - int(std::lround(s.frame_cx - float(s.img.w)/2));
    const int dy = (info.offset_y - shift_y) - int(std::lround(s.frame_cy - float(s.img.h)/2));
    const char marker = dc4::bst_parse_name(name, true).marker;
    for (int y = 0; y < info.height; ++y) for (int x = 0; x < info.width; ++x) {
        if (x+dx < 0 || x+dx >= s.img.w || y+dy < 0 || y+dy >= s.img.h) continue;
        const size_t src = (size_t(y)*info.width+x)*4;
        const size_t dst = (size_t(y+dy)*s.img.w+x+dx)*4;
        const int a = face.rgba[src+3];
        for (int c=0;c<3;++c) {
            int v = face.rgba[src+c];
            if (marker == '@') v = v*3/4 + (c == 2 ? 16 : 0);
            else if (marker == '*') v = v*7/8;
            // Both images use straight alpha, including clipped transparent edges.
            const int out_a = a*255 + s.img.rgba[dst+3]*(255-a);
            s.img.rgba[dst+c] = out_a ? uint8_t((v*a*255 + s.img.rgba[dst+c]*s.img.rgba[dst+3]*(255-a))/out_a) : 0;
        }
        s.img.rgba[dst+3] = uint8_t(a + s.img.rgba[dst+3]*(255-a)/255);
    }
    s.expression = name;
    return true;
}

// Decodes a preloaded BST into the sheet-handle table under its raw slot id
// (19-23). The image stays invisible until a text tag swaps it into a
// character's current slot; the native blink preload works the same way.
void SceneRunner::load_preload(int slot, const std::string& name) {
    Image img;
    CrxInfo info;
    std::string err;
    const bool dc2pc = dc4::mes_uses_classic_dc2(mes_.dialect, mes_.version);
    const bool ds = dc4::is_dalsegno_version(mes_.version);
    const bool preserve_variant = ds || dc4::is_dc3_version(mes_.version);
    if (!bst_load(data_ + "/GRP/BST", name, &img.rgba, &info, &err, dc2pc, preserve_variant) &&
        !bst_load(data_ + "/GRP/FACE", name, &img.rgba, &info, &err, dc2pc, preserve_variant)) {
        if (debug_) printf("  preload bst: %s\n", err.c_str());
        return;
    }
    img.w = info.width;
    img.h = info.height;
    img.name = name;
    sheets_[slot] = std::move(img);
}

void SceneRunner::set_sprite_transform(uint16_t scale_pct, uint16_t x, uint16_t y,
                                       uint16_t mode) {
    if (mes_.dialect == dc4::MesDialect::ClassicDM || dc4::is_dc3pp_version(mes_.version)) {
        if (mode == 0 && y < 4) {
            auto& sprite = sprites_[y];
            sprite.finish_motion();
            sprite.relative_origin_valid = false;
            sprite.cur_x = int16_t(scale_pct); sprite.cur_y = int16_t(x);
            sprite.scale = 1;
            sprite.x = sprite.y = 0;
        } else if (mode >= 16 && mode < 20) {
            auto& sprite = sprites_[mode - 16];
            sprite.scale = scale_pct ? float(scale_pct) / 100.0f : 1.0f;
            sprite.x = int16_t(x); sprite.y = int16_t(y);
        }
        scene_dirty_ = true;
        return;
    }
    if ((mode & 0xFF) == 0xFF) return;
    if ((dc4_message_faces() || is_dc3wy_profile_ || is_dc3dd_profile_) && (mode & 0xC0) == 0x40) {
        const size_t index = mode & 15;
        if (index >= sprites_.size()) return;
        if (is_dc3wy_profile_ || is_dc3dd_profile_) {
            if (scale_pct < 4) {
                queue_sprite_entrance(index, scale_pct == 0 ? 1 : scale_pct == 1 ? 2 : 0,
                                      scale_pct == 3 ? std::max(1u, uint32_t(x) * 12u) : 20u);
                pending_sprites_[index] = true;
            }
        } else if (scale_pct < 3) {
            queue_sprite_entrance(index, scale_pct, 12);
        }
        return;
    }
    if (mode & 0x80) {
        const size_t index = mode & 0x0F;
        if (index < sprites_.size()) {
            auto& s = sprites_[index];
            s.finish_motion();
            s.fade = BstSprite::Fade{};
            pending_sprites_[index] = true;
            const double frames = (is_dc3wy_profile_ || is_dc3dd_profile_) ? double(x) * 12.0 : 0.0;
            if (animation_enabled_ && effects_enabled_ && frames > 0) {
                s.fade.start_alpha = s.alpha;
                s.fade.end_alpha = 0;
                s.fade.rate_per_frame = -255.0 / frames;
                s.fade.duration_frames = frames;
            } else {
                s.visible = false;
                s.alpha = 255;
            }
            scene_dirty_ = true;
        }
        return;
    }
    if (mode == 0) {
        // Native case 139 mode 0: sub_401040 -> sub_444260 stores the CURRENT
        // position (p0, p1) on the character body layer 10*(p2+1) and
        // snapshots it. This is what actually moves a sprite at scale 1.
        if (y < sprites_.size()) {
            BstSprite& s = sprites_[y];
            s.finish_motion(); s.relative_origin_valid = false;
            scene_dirty_ = true;
            s.cur_x = int(int16_t(scale_pct));
            s.cur_y = int(int16_t(x));
            if (debug_)
                printf("  8B mode0 -> sprite %zu: cur (%d,%d)\n",
                       size_t(y), s.cur_x, s.cur_y);
        }
        return;
    }
    if (mode & 0x20) {
        const size_t index = mode & 0x0F;
        if (index < sprites_.size()) sprites_[index].priority = std::min(int(scale_pct), 100);
        scene_dirty_ = true;
        return;
    }
    if ((mode & 0x10) == 0) return;
    int idx = mode & 0xF;
    if (idx < 0 || idx >= int(sprites_.size())) return;
    BstSprite& s = sprites_[size_t(idx)];
    s.scale = scale_pct ? float(scale_pct) / 100.0f : 1.0f;
    s.x = int(int16_t(x));
    s.y = int(int16_t(y));
    s.visible = true;
    if (debug_)
        printf("  8B -> sprite %d: scale %.2f tgt (%d,%d) [%s]\n", idx, s.scale,
               s.x, s.y, s.image.c_str());
}

}
