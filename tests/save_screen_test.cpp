#include "arisa32/save_screen.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <climits>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

namespace fs = std::filesystem;
using dc4ui::SaveActionType;
using dc4ui::SaveMode;
using dc4ui::SaveScreen;
namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (!value) { std::cerr << line << ": " << expression << '\n'; ++failures; }
}
#define CHECK(value) check(bool(value), #value, __LINE__)

bool is_action(dc4ui::SaveAction a, SaveActionType type, int index = -1) {
    return a.type == type && a.index == index;
}
dc4ui::SaveAction click(SaveScreen& screen, int x, int y) {
    screen.pointer_down(x, y);
    return screen.pointer_up(x, y);
}

void geometry_and_navigation() {
    SaveScreen screen;
    CHECK(screen.page() == 0);
    CHECK(screen.mode() == SaveMode::Save);
    // Native 0x7E rows enumerate down the left, then down the right column.
    CHECK(screen.slot_hit(152, 95) == 0);
    CHECK(screen.slot_hit(601, 200) == 0);
    CHECK(screen.slot_hit(152, 563) == 4);
    CHECK(screen.slot_hit(617, 95) == 5);
    CHECK(screen.slot_hit(1066, 668) == 9);
    CHECK(screen.slot_hit(602, 95) == -1);
    CHECK(screen.slot_hit(616, 95) == -1);
    CHECK(screen.slot_hit(152, 201) == -1);
    CHECK(screen.slot_hit(152, 211) == -1);
    CHECK(screen.slot_hit(1067, 669) == -1);

    std::set<int> all_slots;
    for (int page = 0; page < 10; ++page) {
        screen.set_page(page);
        for (int row = 0; row < 10; ++row) {
            const int slot = screen.slot_hit(row < 5 ? 200 : 700, 100 + (row % 5) * 117);
            CHECK(slot == SaveScreen::slot_index(page, row));
            all_slots.insert(slot);
        }
    }
    CHECK(all_slots.size() == 100);
    CHECK(*all_slots.begin() == 0);
    CHECK(*all_slots.rbegin() == 99);
    CHECK(screen.slot_hit(617, 563) == 99);
    CHECK(is_action(click(screen, 1240, 40), SaveActionType::Page, 0));
    CHECK(screen.page() == 0);
    CHECK(is_action(click(screen, 780, 40), SaveActionType::Page, 9));
    CHECK(screen.page() == 9);
    CHECK(is_action(click(screen, 810, 30), SaveActionType::Page, 0));
    CHECK(is_action(click(screen, 810, 30), SaveActionType::None));
    CHECK(is_action(click(screen, 850, 700), SaveActionType::Mode, 1));
    CHECK(screen.mode() == SaveMode::Load);
    CHECK(screen.page() == 0);
    CHECK(is_action(click(screen, 850, 700), SaveActionType::None));
    CHECK(is_action(click(screen, 730, 700), SaveActionType::Mode, 0));
    CHECK(is_action(screen.hit_test(1279, 683), SaveActionType::Back));
    CHECK(is_action(screen.hit_test(1280, 683), SaveActionType::None));
    CHECK(is_action(screen.hit_test(-1, 40), SaveActionType::None));
    CHECK(is_action(screen.hit_test(800, 720), SaveActionType::None));

    screen.set_page(INT_MAX); CHECK(screen.page() == 9);
    screen.set_page(INT_MIN); CHECK(screen.page() == 0);
    screen.change_page(-1); CHECK(screen.page() == 9);
    screen.change_page(INT_MAX); CHECK(screen.page() == 6);
    screen.change_page(INT_MIN); CHECK(screen.page() == 8);
    for (int invalid : {-1, 10, INT_MIN, INT_MAX}) {
        CHECK(SaveScreen::slot_index(invalid, 0) == -1);
        CHECK(SaveScreen::slot_index(0, invalid) == -1);
    }
}

void input_lifecycle() {
    SaveScreen screen;
    CHECK(is_action(screen.pointer_up(200, 100), SaveActionType::None));
    screen.pointer_down(200, 100);
    CHECK(is_action(screen.pointer_up(700, 100), SaveActionType::None));
    screen.pointer_down(200, 100);
    screen.cancel_pointer();
    CHECK(is_action(screen.pointer_up(200, 100), SaveActionType::None));
    screen.pointer_down(200, 100);
    screen.set_page(1);
    CHECK(is_action(screen.pointer_up(200, 100), SaveActionType::None));
    screen.set_page(0);
    CHECK(is_action(click(screen, 200, 100), SaveActionType::Slot, 0));
    CHECK(is_action(screen.pointer_up(200, 100), SaveActionType::None));

    // Two controls with the same Page action must not share an armed click.
    screen.pointer_down(1240, 40);
    CHECK(is_action(screen.pointer_up(850, 40), SaveActionType::None));
    CHECK(screen.page() == 0);
    screen.pointer_down(850, 40);
    CHECK(is_action(screen.pointer_up(1240, 40), SaveActionType::None));
    CHECK(screen.page() == 0);

    screen.set_mode(SaveMode::Load);
    CHECK(screen.slot_hit(200, 100) == 0);  // Geometry exists, action does not.
    CHECK(is_action(click(screen, 200, 100), SaveActionType::None));
    screen.set_slot_occupied(0, true);
    CHECK(is_action(click(screen, 200, 100), SaveActionType::Slot, 0));
    screen.pointer_down(200, 100);
    screen.set_slot_occupied(0, false);
    CHECK(is_action(screen.pointer_up(200, 100), SaveActionType::None));
    screen.set_slot_occupied(-1, true);
    screen.set_slot_occupied(100, true);
    screen.set_slot_occupied(INT_MAX, true);
    screen.set_slot_occupied(INT_MIN, true);
    CHECK(is_action(click(screen, 200, 100), SaveActionType::None));
    screen.set_slot_occupied(99, true);
    screen.set_page(9);
    CHECK(is_action(click(screen, 700, 600), SaveActionType::Slot, 99));

    CHECK(is_action(click(screen, 360, 30), SaveActionType::None));
    CHECK(is_action(click(screen, 500, 30), SaveActionType::None));
    CHECK(is_action(click(screen, 620, 30), SaveActionType::None));
    screen.set_shortcuts(true, false, true);
    CHECK(is_action(click(screen, 360, 30), SaveActionType::None));
    CHECK(is_action(click(screen, 500, 30), SaveActionType::LatestLoad));
    CHECK(is_action(click(screen, 620, 30), SaveActionType::QuickLoad));
    screen.set_shortcuts(true, true, true);
    CHECK(is_action(click(screen, 360, 30), SaveActionType::AutoLoad));
    screen.pointer_down(620, 30);
    screen.set_shortcuts(false, false, false);
    CHECK(is_action(screen.pointer_up(620, 30), SaveActionType::None));
    screen.set_mode(SaveMode::Save);
    screen.set_shortcuts(true, true, true);
    CHECK(is_action(click(screen, 500, 30), SaveActionType::None));

    CHECK(is_action(click(screen, 950, 700), SaveActionType::None));
    CHECK(is_action(click(screen, 1100, 700), SaveActionType::None));
    CHECK(is_action(click(screen, 1200, 700), SaveActionType::None));
    screen.set_navigation(true, true, true);
    CHECK(is_action(click(screen, 950, 700), SaveActionType::Config));
    CHECK(is_action(click(screen, 1100, 700), SaveActionType::Title));
    CHECK(is_action(click(screen, 1200, 700), SaveActionType::Quit));

    screen.set_confirm_enabled(true);
    CHECK(is_action(click(screen, 1100, 700), SaveActionType::None));
    CHECK(screen.confirming());
    CHECK(is_action(click(screen, 720, 380), SaveActionType::None));
    CHECK(!screen.confirming());
    CHECK(is_action(click(screen, 1100, 700), SaveActionType::None));
    CHECK(screen.confirming());
    CHECK(is_action(click(screen, 539 + 40, 368 + 16), SaveActionType::Title));
    CHECK(!screen.confirming());
}

using Color = std::array<uint8_t, 3>;
Color atlas_color(int x, int y) {
    return {uint8_t(x % 251), uint8_t(y % 251), uint8_t((x + y) % 251)};
}
void write_bytes(const fs::path& path, const std::vector<uint8_t>& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    if (!out) throw std::runtime_error("Cannot write SaveScreen test fixture");
}
// Literal CRX, not a screenshot of the implementation: every atlas source
// coordinate has known color so tests detect crop and destination mistakes.
void write_crx(const fs::path& path, int width, int height, Color solid = {}, bool atlas = false) {
    std::vector<uint8_t> bytes{'C','R','X','G',0,0,0,0};
    auto word = [&](int v) { bytes.push_back(uint8_t(v)); bytes.push_back(uint8_t(v >> 8)); };
    word(width); word(height); word(1); word(0); word(0); word(0);
    const int stride = (width * 3 + 3) & ~3;
    std::vector<uint8_t> raw(size_t(stride) * height, 0);
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
        const Color c = atlas ? atlas_color(x, y) : solid;
        const size_t at = size_t(y) * stride + x * 3;
        raw[at] = c[2]; raw[at + 1] = c[1]; raw[at + 2] = c[0];
    }
    for (size_t i = 0; i < raw.size(); i += 8) {
        bytes.push_back(255);
        bytes.insert(bytes.end(), raw.begin() + i, raw.begin() + std::min(i + 8, raw.size()));
    }
    write_bytes(path, bytes);
}
bool pixel_is(const std::vector<uint8_t>& frame, int x, int y, Color expected) {
    if (frame.size() != size_t(1280) * 720 * 4) return false;
    const size_t at = (size_t(y) * 1280 + x) * 4;
    return frame[at] == expected[0] && frame[at + 1] == expected[1] &&
           frame[at + 2] == expected[2] && frame[at + 3] == 255;
}

void rendering_and_failure(const fs::path& root) {
    const auto system = root / "GRP/SYSTEM";
    write_crx(system / "saveback.crx", 1280, 720, {4, 5, 6});
    write_crx(system / "loadback.crx", 1280, 720, {7, 8, 9});
    write_crx(system / "slchip.crx", 447, 627, {}, true);
    write_crx(system / "systemgoto.crx", 530, 132, {}, true);
    SaveScreen screen;
    std::string error = "old error";
    CHECK(screen.load(root.string(), &error)); CHECK(screen.loaded()); CHECK(error.empty());
    const dc4scene::FontRenderer no_font;
    std::vector<uint8_t> frame{1,2,3};
    std::vector<dc4ui::SaveSlot> slots;
    screen.draw(slots, -1, -1, false, no_font, &frame);
    CHECK(pixel_is(frame, 0, 0, {4, 5, 6}));
    CHECK(pixel_is(frame, 152, 95, atlas_color(2, 21)));
    CHECK(pixel_is(frame, 596, 95, atlas_color(446, 21)));
    CHECK(pixel_is(frame, 597, 95, {4, 5, 6})); // Native crop clips 2px beyond source width.
    CHECK(pixel_is(frame, 166, 109, atlas_color(16, 127)));
    CHECK(pixel_is(frame, 806, 24, atlas_color(6, 250))); // Selected page1.
    CHECK(pixel_is(frame, 849, 24, atlas_color(48, 210))); // Normal page2.
    CHECK(pixel_is(frame, 1170, 638, atlas_color(10, 441)));
    screen.draw(slots, 1240, 40, false, no_font, &frame);
    CHECK(pixel_is(frame, 849, 24, atlas_color(48, 210))); // Arrow hover does not hover page2.
    screen.draw(slots, 850, 40, true, no_font, &frame);
    CHECK(pixel_is(frame, 849, 24, atlas_color(48, 250)));
    screen.draw(slots, 200, 100, false, no_font, &frame);
    CHECK(pixel_is(frame, 166, 109, atlas_color(148, 127)));

    screen.set_mode(SaveMode::Load);
    screen.draw(slots, 200, 100, true, no_font, &frame);
    CHECK(pixel_is(frame, 0, 0, {7, 8, 9}));
    CHECK(pixel_is(frame, 166, 109, atlas_color(16, 127))); // Empty LOAD stays unhighlighted.
    slots.resize(100);
    slots[0].occupied = true;
    slots[0].thumbnail.w = 128; slots[0].thumbnail.h = 72;
    slots[0].thumbnail.rgba.resize(128 * 72 * 4);
    for (int y = 0; y < 72; ++y) for (int x = 0; x < 128; ++x) {
        const size_t at = (size_t(y) * 128 + x) * 4;
        slots[0].thumbnail.rgba[at] = uint8_t(x);
        slots[0].thumbnail.rgba[at + 1] = uint8_t(y);
        slots[0].thumbnail.rgba[at + 2] = 230;
        slots[0].thumbnail.rgba[at + 3] = 255;
    }
    screen.set_slot_occupied(0, true);
    screen.draw(slots, 200, 100, false, no_font, &frame);
    CHECK(pixel_is(frame, 166, 109, atlas_color(148, 127)));
    CHECK(pixel_is(frame, 168, 111, {0, 0, 230}));
    CHECK(pixel_is(frame, 292, 181, {124, 70, 230})); // Crop, not rescale whole128x72 to125x71.
    slots[0].thumbnail.w = INT_MAX; slots[0].thumbnail.h = INT_MAX;
    slots[0].thumbnail.rgba = {1,2,3,4};
    screen.draw(slots, -1, -1, false, no_font, &frame);
    CHECK(pixel_is(frame, 168, 111, atlas_color(18, 129))); // Malformed thumbnail ignored.
    screen.set_page(9);
    slots.resize(1);
    screen.draw(slots, 700, 600, true, no_font, &frame); // Missing metadata rows are empty.
    CHECK(frame.size() == size_t(1280) * 720 * 4);

    // A failed reload must clear the previously valid art, then still draw
    // a complete usable fallback. This catches stale/partially loaded screens.
    CHECK(!screen.load((root / "missing").string(), &error));
    CHECK(!screen.loaded()); CHECK(error.find("SAVEBACK") != std::string::npos);
    screen.draw({}, -1, -1, false, no_font, &frame);
    CHECK(pixel_is(frame, 0, 0, {4, 35, 68}));
    CHECK(is_action(click(screen, 1200, 640), SaveActionType::Back));
    write_bytes(system / "slchip.crx", {'C','R','X','G'});
    CHECK(!screen.load(root.string(), &error)); CHECK(!screen.loaded());
    CHECK(error.find("SLCHIP") != std::string::npos);
    write_crx(system / "slchip.crx", 2, 2, {1,2,3});
    CHECK(!screen.load(root.string(), &error)); CHECK(!screen.loaded());
    CHECK(error.find("dimensions") != std::string::npos);
}

void dcpc_artwork_and_actions(const fs::path& root) {
    write_bytes(root / "MES/main.mes", {1, 0, 0, 0, 2, 0, 0, 0, 0x63, 0x21, 0});
    const auto system = root / "GRP/SYSTEM";
    write_crx(system / "save2.CRX", 800, 600, {10, 20, 30});
    write_crx(system / "save.CRX", 800, 600, {20, 30, 40});
    write_crx(system / "load2.CRX", 800, 600, {30, 40, 50});
    write_crx(system / "load.CRX", 800, 600, {40, 50, 60});
    write_crx(system / "savechip.CRX", 696, 455, {}, true);
    write_crx(system / "saveicon.CRX", 448, 400, {}, true);
    write_crx(system / "Messwin.CRX", 560, 512, {}, true);

    SaveScreen screen;
    std::string error;
    if (!screen.load(root.string(), &error)) throw std::runtime_error(error);
    CHECK(screen.dcpc());
    CHECK(screen.page_count() == 10);
    const auto scale = [](int v) { return (v * 6 + 2) / 5; };
    const auto frame_x = [&](int x) { return 160 + scale(x); };
    const auto tap = [&](int x, int y) { return click(screen, frame_x(x), scale(y)); };
    std::vector<dc4ui::SaveSlot> slots(SaveScreen::kSlotCount);
    std::vector<uint8_t> frame;
    dc4scene::FontRenderer font;
    screen.draw(slots, -1, -1, false, font, &frame);
    CHECK(pixel_is(frame, frame_x(100), scale(60), {10, 20, 30}));
    CHECK(pixel_is(frame, 100, scale(60), {0, 0, 0}));

    dc4ui::ConfirmDialog title;
    CHECK(title.load(root.string(), &error));
    CHECK(title.open(dc4ui::ConfirmKind::Title));
    title.draw(-1, -1, false, font, &frame);
    CHECK(pixel_is(frame, frame_x(296), scale(136), atlas_color(0, 384)));
    CHECK(!title.hit_checkbox(600, 443));
    const int button_x = frame_x(500);
    const int yes_y = scale(196), no_y = scale(236);
    CHECK(!title.hit_yes(button_x, scale(378)));
    title.pointer_down(button_x, no_y);
    CHECK(title.pointer_up(button_x, no_y) == dc4ui::ConfirmResult::No);
    CHECK(title.open(dc4ui::ConfirmKind::Title));
    title.pointer_down(button_x, yes_y);
    title.draw(button_x, yes_y, true, font, &frame);
    CHECK(pixel_is(frame, frame_x(424), scale(184), atlas_color(272, 448)));
    CHECK(title.pointer_up(button_x, yes_y) == dc4ui::ConfirmResult::Yes);

    CHECK(is_action(screen.visible_slot_action(0), SaveActionType::None));
    CHECK(is_action(screen.visible_slot_action(1), SaveActionType::None));
    CHECK(is_action(screen.visible_slot_action(2), SaveActionType::Slot, 0));
    CHECK(is_action(screen.visible_slot_action(4), SaveActionType::Slot, 2));

    CHECK(is_action(tap(170, 480), SaveActionType::Page, 9));
    CHECK(is_action(screen.visible_slot_action(4), SaveActionType::Slot, 47));
    CHECK(is_action(tap(315, 480), SaveActionType::Page, 0));
    CHECK(is_action(tap(270, 480), SaveActionType::Page, 1));
    CHECK(is_action(screen.visible_slot_action(0), SaveActionType::Slot, 3));
    screen.draw(slots, -1, -1, false, font, &frame);
    CHECK(pixel_is(frame, frame_x(100), scale(60), {20, 30, 40}));
    CHECK(is_action(tap(215, 480), SaveActionType::Page, 0));

    CHECK(is_action(tap(550, 332), SaveActionType::None) && screen.choosing_icon());
    CHECK(is_action(tap(410, 474), SaveActionType::None) && screen.confirming());
    CHECK(screen.selected_icon() == 17);
    CHECK(is_action(tap(500, 420), SaveActionType::None));
    CHECK(screen.selected_icon() == -1 && !screen.confirming() && !screen.choosing_icon());
    CHECK(is_action(tap(550, 332), SaveActionType::None) && screen.choosing_icon());
    CHECK(is_action(tap(410, 474), SaveActionType::None) && screen.confirming());
    CHECK(is_action(tap(500, 378), SaveActionType::Slot, 0));
    CHECK(screen.selected_icon() == 17);

    screen.set_mode(SaveMode::Load);
    screen.draw(slots, -1, -1, false, font, &frame);
    CHECK(pixel_is(frame, frame_x(100), scale(60), {30, 40, 50}));
    CHECK(is_action(tap(550, 332), SaveActionType::None) && !screen.confirming());
    screen.set_shortcuts(true, true, false);
    CHECK(is_action(screen.visible_slot_action(0), SaveActionType::AutoLoad));
    CHECK(is_action(screen.visible_slot_action(1), SaveActionType::LatestLoad));
    CHECK(is_action(tap(550, 172), SaveActionType::None) && screen.confirming());
    CHECK(is_action(tap(500, 378), SaveActionType::AutoLoad));
    screen.set_page(1);
    screen.draw(slots, -1, -1, false, font, &frame);
    CHECK(pixel_is(frame, frame_x(100), scale(60), {40, 50, 60}));
    CHECK(is_action(tap(346, 539), SaveActionType::Back));

    screen.set_slot_occupied(99, true);
    CHECK(screen.page_count() == 21);
    screen.set_page(20);
    CHECK(is_action(screen.visible_slot_action(1), SaveActionType::Slot, 99));
    CHECK(is_action(screen.visible_slot_action(2), SaveActionType::None));
    screen.set_slot_occupied(99, false);
    CHECK(screen.page_count() == 10 && screen.page() == 9);
}

void dc2dm_artwork_and_actions(const fs::path& root) {
    const auto system = root / "GRP/SYSTEM";
    write_bytes(root / "MES/main.mes", {0,0,0,0,0x72,0x9D,0,0});
    write_crx(system / "save_back.crx", 1024, 576, {10, 20, 30});
    write_crx(system / "load_back.crx", 1024, 576, {40, 50, 60});
    write_crx(system / "save_back02.crx", 1024, 576, {70, 80, 90});
    write_crx(system / "load_back02.crx", 1024, 576, {100, 110, 120});
    write_crx(system / "sl_chip.crx", 1340, 568, {}, true);
    write_crx(system / "goto.crx", 598, 193, {}, true);
    SaveScreen screen;
    std::string error;
    CHECK(screen.load(root.string(), &error));
    CHECK(screen.dc2dm()); CHECK(!screen.dc2pc()); CHECK(screen.page_count() == 10);
    screen.set_confirm_enabled(false);
    CHECK(screen.slot_hit(310, 100) == -1);
    CHECK(screen.slot_hit(310, 415) == 0);
    CHECK(screen.slot_hit(729, 519) == 0);
    CHECK(screen.slot_hit(730, 100) == 2);
    CHECK(screen.slot_hit(1149, 624) == 6);
    CHECK(screen.slot_hit(1150, 624) == -1);
    CHECK(screen.slot_hit(310, 625) == -1);
    CHECK(screen.slot_hit(INT_MAX, INT_MIN) == -1);
    CHECK(is_action(screen.visible_slot_action(0), SaveActionType::QuickSave));
    CHECK(is_action(screen.visible_slot_action(1), SaveActionType::None));
    CHECK(is_action(screen.visible_slot_action(3), SaveActionType::Slot, 0));
    CHECK(is_action(click(screen, 400, 140), SaveActionType::QuickSave));
    CHECK(is_action(click(screen, 400, 240), SaveActionType::None));
    CHECK(is_action(click(screen, 400, 350), SaveActionType::None));
    CHECK(is_action(click(screen, 400, 450), SaveActionType::Slot, 0));

    std::set<int> all_slots;
    for (int page = 0; page < screen.page_count(); ++page) {
        screen.set_page(page);
        for (int visible = 0; visible < 10; ++visible) {
            const int index = screen.slot_hit(visible < 5 ? 400 : 800, 140 + visible % 5 * 105);
            if (index >= 0) all_slots.insert(index);
        }
    }
    CHECK(all_slots.size() == 97); CHECK(*all_slots.rbegin() == 96);
    screen.set_slot_occupied(97, true);
    CHECK(screen.page_count() == 11);
    all_slots.clear();
    for (int page = 0; page < screen.page_count(); ++page) {
        screen.set_page(page);
        for (int visible = 0; visible < 10; ++visible) {
            const int index = screen.slot_hit(visible < 5 ? 400 : 800, 140 + visible % 5 * 105);
            if (index >= 0) all_slots.insert(index);
        }
    }
    CHECK(all_slots.size() == 100);
    CHECK(*all_slots.begin() == 0); CHECK(*all_slots.rbegin() == 99);
    CHECK(screen.slot_hit(400, 140) == 97);
    CHECK(screen.slot_hit(400, 350) == 99);
    CHECK(screen.slot_hit(400, 450) == -1);
    CHECK(screen.slot_hit(800, 140) == -1);
    CHECK(is_action(screen.visible_slot_action(2), SaveActionType::Slot, 99));
    CHECK(is_action(screen.visible_slot_action(3), SaveActionType::None));
    CHECK(is_action(screen.visible_slot_action(-1), SaveActionType::None));
    CHECK(is_action(screen.visible_slot_action(10), SaveActionType::None));
    screen.set_slot_occupied(97, false);
    CHECK(screen.page_count() == 10); CHECK(screen.page() == 9);
    screen.set_slot_occupied(97, true);
    screen.set_page(INT_MAX); CHECK(screen.page() == 10);
    CHECK(is_action(click(screen, 240, 600), SaveActionType::Page, 0));
    CHECK(is_action(click(screen, 100, 600), SaveActionType::Page, 10));
    screen.change_page(1); CHECK(screen.page() == 0);
    screen.pointer_down(100, 600);
    CHECK(is_action(screen.pointer_up(240, 600), SaveActionType::None));
    CHECK(screen.page() == 0);
    CHECK(is_action(click(screen, 640, 680), SaveActionType::Mode, 1));
    CHECK(screen.mode() == SaveMode::Load);
    CHECK(is_action(click(screen, 400, 450), SaveActionType::None));
    screen.set_slot_occupied(0, true);
    CHECK(is_action(click(screen, 400, 450), SaveActionType::Slot, 0));
    screen.pointer_down(400, 450);
    screen.set_slot_occupied(0, false);
    CHECK(is_action(screen.pointer_up(400, 450), SaveActionType::None));
    screen.set_shortcuts(true, true, true);
    CHECK(is_action(screen.visible_slot_action(0), SaveActionType::QuickLoad));
    CHECK(is_action(screen.visible_slot_action(1), SaveActionType::AutoLoad));
    CHECK(is_action(screen.visible_slot_action(2), SaveActionType::LatestLoad));
    CHECK(is_action(click(screen, 400, 140), SaveActionType::QuickLoad));
    CHECK(is_action(click(screen, 400, 240), SaveActionType::AutoLoad));
    CHECK(is_action(click(screen, 400, 350), SaveActionType::LatestLoad));
    screen.set_shortcuts(false, false, false);
    CHECK(is_action(click(screen, 400, 140), SaveActionType::None));
    CHECK(is_action(click(screen, 400, 240), SaveActionType::None));
    CHECK(is_action(click(screen, 400, 350), SaveActionType::None));
    CHECK(is_action(click(screen, 800, 680), SaveActionType::None));
    screen.set_navigation(true, true, true);
    CHECK(is_action(click(screen, 800, 680), SaveActionType::Config));
    CHECK(is_action(click(screen, 960, 680), SaveActionType::Title));
    CHECK(is_action(click(screen, 1120, 680), SaveActionType::Quit));
    CHECK(is_action(click(screen, 1200, 600), SaveActionType::Back));
    CHECK(is_action(screen.hit_test(1260, 600), SaveActionType::None));

    const dc4scene::FontRenderer no_font;
    std::vector<uint8_t> frame;
    screen.set_mode(SaveMode::Save);
    screen.draw({}, -1, -1, false, no_font, &frame);
    CHECK(pixel_is(frame, 0, 0, {10, 20, 30}));
    CHECK(pixel_is(frame, 1279, 719, {10, 20, 30}));
    CHECK(pixel_is(frame, 310, 100, atlas_color(1008, 0)));
    CHECK(pixel_is(frame, 310, 205, atlas_color(0, 0)));
    CHECK(pixel_is(frame, 310, 310, atlas_color(0, 84)));
    CHECK(pixel_is(frame, 310, 415, atlas_color(0, 168)));
    CHECK(pixel_is(frame, 375, 446, atlas_color(336, 504)));
    CHECK(pixel_is(frame, 395, 446, atlas_color(352, 504)));
    CHECK(pixel_is(frame, 65, 575, atlas_color(0, 364)));
    CHECK(pixel_is(frame, 1155, 560, atlas_color(152, 364)));
    CHECK(pixel_is(frame, 440, 653, atlas_color(0, 100)));
    CHECK(pixel_is(frame, 593, 653, atlas_color(120, 0)));
    screen.draw({}, 400, 450, false, no_font, &frame);
    CHECK(pixel_is(frame, 310, 415, atlas_color(336, 168)));
    screen.draw({}, 400, 450, true, no_font, &frame);
    CHECK(pixel_is(frame, 310, 415, atlas_color(672, 168)));
    screen.draw({}, 100, 600, false, no_font, &frame);
    CHECK(pixel_is(frame, 65, 575, atlas_color(0, 408)));
    screen.draw({}, 240, 600, true, no_font, &frame);
    CHECK(pixel_is(frame, 200, 585, atlas_color(76, 460)));
    screen.set_page(10);
    screen.draw({}, -1, -1, false, no_font, &frame);
    CHECK(pixel_is(frame, 0, 0, {70, 80, 90}));
    CHECK(pixel_is(frame, 730, 100, {70, 80, 90}));
    CHECK(pixel_is(frame, 115, 420, atlas_color(32, 252)));
    CHECK(pixel_is(frame, 155, 420, atlas_color(32, 252)));
    screen.set_mode(SaveMode::Load);
    screen.draw({}, 400, 240, true, no_font, &frame);
    CHECK(pixel_is(frame, 0, 0, {100, 110, 120}));
    CHECK(pixel_is(frame, 310, 100, atlas_color(0, 168)));
    CHECK(pixel_is(frame, 310, 205, atlas_color(336, 168)));
    screen.set_page(0);
    screen.draw({}, 400, 450, true, no_font, &frame);
    CHECK(pixel_is(frame, 0, 0, {40, 50, 60}));
    CHECK(pixel_is(frame, 310, 415, atlas_color(336, 168)));
    std::vector<dc4ui::SaveSlot> slots(100);
    slots[0].occupied = true;
    screen.set_slot_occupied(0, true);
    screen.draw(slots, -1, -1, false, no_font, &frame);
    CHECK(pixel_is(frame, 310, 415, atlas_color(0, 168)));
    screen.draw(slots, 400, 450, false, no_font, &frame);
    CHECK(pixel_is(frame, 310, 415, atlas_color(336, 168)));
    screen.set_mode(SaveMode::Save);
    screen.set_confirm_enabled(true);
    CHECK(is_action(click(screen, 400, 140), SaveActionType::None));
    CHECK(screen.confirming());
    CHECK(is_action(screen.answer_confirmation(true), SaveActionType::QuickSave));

    write_bytes(system / "sl_chip.crx", {'C','R','X','G'});
    CHECK(!screen.load(root.string(), &error)); CHECK(!screen.loaded());
    CHECK(error.find("SL_CHIP") != std::string::npos);
    screen.draw({}, -1, -1, false, no_font, &frame);
    CHECK(pixel_is(frame, 0, 0, {255, 234, 240}));
    CHECK(is_action(click(screen, 1200, 600), SaveActionType::Back));
}

void dalsegno_artwork_and_actions(const fs::path& root) {
    const auto system = root / "GRP/SYSTEM";
    write_bytes(root / "MES/main.mes", {0,0,0,0,0x9A,0x9F,0,0});
    write_bytes(root / "MES/DS_1129B_CM.mes", {0,0,0,0,0x9A,0x9F,0,0});
    write_crx(system / "saveback.crx", 1280, 720, {10,20,30});
    write_crx(system / "loadback.crx", 1280, 720, {40,50,60});
    write_crx(system / "saveloadchip.crx", 940, 820, {}, true);
    write_crx(system / "systemgoto.crx", 472, 230, {}, true);
    SaveScreen screen;
    std::string error;
    CHECK(screen.load(root.string(), &error));
    CHECK(screen.dalsegno()); CHECK(screen.page_count() == 10); CHECK(screen.slot_count() == 97);
    screen.set_confirm_enabled(false);
    CHECK(is_action(click(screen, 450, 100), SaveActionType::None));
    CHECK(is_action(click(screen, 450, 200), SaveActionType::None));
    CHECK(is_action(click(screen, 450, 300), SaveActionType::QuickSave));
    CHECK(is_action(click(screen, 450, 400), SaveActionType::Slot, 0));
    CHECK(screen.slot_hit(762, 386) == -1); CHECK(screen.slot_hit(422, 474) == -1);
    std::set<int> indices;
    for (int page=0;page<10;++page) {
        screen.set_page(page);
        for (int visible=0;visible<10;++visible) {
            const int slot = screen.slot_hit(visible < 5 ? 450 : 850, 100 + visible % 5 * 102);
            if (slot >= 0) { indices.insert(slot); CHECK(is_action(screen.visible_slot_action(visible), SaveActionType::Slot, slot)); }
        }
    }
    CHECK(indices.size() == 97); CHECK(*indices.begin() == 0); CHECK(*indices.rbegin() == 96);
    CHECK(screen.slot_hit(850, 520) == 96);
    screen.set_slot_occupied(99, true); CHECK(screen.page_count() == 10);
    CHECK(is_action(screen.activate({SaveActionType::Slot,97}), SaveActionType::None));
    CHECK(is_action(click(screen, 330, 580), SaveActionType::Page, 0));
    CHECK(is_action(click(screen, 60, 580), SaveActionType::Page, 9));
    screen.set_page(0); screen.pointer_down(60,580);
    CHECK(is_action(screen.pointer_up(330,580), SaveActionType::None)); CHECK(screen.page()==0);
    screen.set_mode(SaveMode::Load);
    CHECK(is_action(click(screen,450,400),SaveActionType::None));
    screen.set_slot_occupied(0,true);
    CHECK(is_action(click(screen,450,400),SaveActionType::Slot,0));
    screen.set_shortcuts(true,true,true);
    CHECK(is_action(click(screen,450,100),SaveActionType::LatestLoad));
    CHECK(is_action(click(screen,450,200),SaveActionType::AutoLoad));
    CHECK(is_action(click(screen,450,300),SaveActionType::QuickLoad));
    screen.set_navigation(true,true,true);
    CHECK(is_action(click(screen,740,680),SaveActionType::Mode,0));
    CHECK(is_action(click(screen,850,680),SaveActionType::Mode,1));
    CHECK(is_action(click(screen,960,680),SaveActionType::Config));
    CHECK(is_action(click(screen,1100,680),SaveActionType::Title));
    CHECK(is_action(click(screen,1220,680),SaveActionType::Quit));
    CHECK(is_action(click(screen,1250,620),SaveActionType::Back));
    const dc4scene::FontRenderer no_font;
    std::vector<uint8_t> frame;
    screen.draw({},-1,-1,false,no_font,&frame);
    CHECK(pixel_is(frame,422,80,atlas_color(190,185)));
    CHECK(pixel_is(frame,800,80,atlas_color(190,452)));
    screen.draw({},450,100,false,no_font,&frame);
    CHECK(pixel_is(frame,422,80,atlas_color(532,185)));
    screen.set_page(9); screen.draw({},-1,-1,false,no_font,&frame);
    CHECK(pixel_is(frame,422,80,atlas_color(190,452)));
    CHECK(pixel_is(frame,110,468,atlas_color(478,541)));
    CHECK(pixel_is(frame,146,468,atlas_color(430,541)));
    CHECK(pixel_is(frame,196,518,atlas_color(688,0)));
    write_bytes(system / "saveloadchip.crx", {'C','R','X','G'});
    CHECK(!screen.load(root.string(),&error)); CHECK(error.find("SAVELOADCHIP")!=std::string::npos);
    CHECK(is_action(click(screen,1250,620),SaveActionType::Back));
}

void dsif_slot_preview_and_layout(const fs::path& root) {
    const auto system = root / "GRP/SYSTEM";
    write_bytes(root / "MES/main.mes", {0,0,0,0,0xA1,0xA1,0,0});
    write_bytes(root / "MES/fd_cm1221a.mes", {0,0,0,0,0xA1,0xA1,0,0});
    write_crx(system / "saveback.crx", 1280, 720, {10,20,30});
    write_crx(system / "loadback.crx", 1280, 720, {40,50,60});
    write_crx(system / "saveloadchip.crx", 940, 891, {}, true);
    write_crx(system / "systemgoto.crx", 472, 230, {}, true);
    SaveScreen screen;
    std::string error;
    CHECK(screen.load(root.string(), &error));
    CHECK(screen.dalsegno() && screen.dalsegno_if());

    dc4scene::Image thumb;
    thumb.w = 128; thumb.h = 72;
    thumb.rgba.resize(size_t(thumb.w) * thumb.h * 4);
    for (size_t i = 0; i < thumb.rgba.size(); i += 4) {
        thumb.rgba[i] = 20; thumb.rgba[i + 1] = 200; thumb.rgba[i + 2] = 60; thumb.rgba[i + 3] = 255;
    }
    std::vector<dc4ui::SaveSlot> slots(97);
    slots[0].occupied = true;
    slots[0].timestamp = u"2026 12/07 16:00:00";
    slots[0].excerpt = u"Preview test";
    slots[0].thumbnail = thumb;
    dc4ui::SaveSlot quick = slots[0], latest = slots[0], auto_slot = slots[0];
    screen.set_slot_occupied(0, true);
    screen.set_special_slots(quick, latest, auto_slot);
    screen.set_shortcuts(true, true, true);

    const dc4scene::FontRenderer no_font;
    std::vector<uint8_t> frame;
    screen.draw(slots, -1, -1, false, no_font, &frame);
    // Data slot 0 (visible 3, card at 422,386) and Quick Save (visible 2, card at 422,284) render 64x36 preview at (+7,+37).
    CHECK(pixel_is(frame, 422 + 7, 386 + 37, {20, 200, 60}));
    CHECK(pixel_is(frame, 422 + 70, 386 + 72, {20, 200, 60}));
    CHECK(pixel_is(frame, 422 + 7, 284 + 37, {20, 200, 60}));
    // Empty Data slot 1 (visible 4, card at 422,488) keeps card atlas pixel (no preview drawn).
    CHECK(pixel_is(frame, 422 + 7, 488 + 37, atlas_color(190 + 7, 452 + 37)));
    // Latest (visible 0) and Auto (visible 1) have document icons, not preview boxes.
    CHECK(pixel_is(frame, 422 + 7, 80 + 37, atlas_color(190 + 7, 185 + 37)));
    CHECK(pixel_is(frame, 422 + 7, 182 + 37, atlas_color(190 + 7, 274 + 37)));
}

void installed_assets(const fs::path& data) {
    SaveScreen screen;
    std::string error;
    CHECK(screen.load(data.string(), &error));
    if (!screen.loaded()) { std::cerr << error << '\n'; return; }
    const dc4scene::FontRenderer no_font;
    std::vector<uint8_t> normal, hovered;
    screen.draw({}, -1, -1, false, no_font, &normal);
    const int x = screen.dalsegno() ? 450 : screen.dc2dm() ? 400 : 200;
    const int y = screen.dalsegno() ? 400 : screen.dc2dm() ? 450 : 100;
    screen.draw({}, x, y, false, no_font, &hovered);
    CHECK(normal != hovered);
    screen.set_mode(SaveMode::Load);
    screen.draw({}, -1, -1, false, no_font, &normal);
    screen.draw({}, x, y, true, no_font, &hovered);
    CHECK(screen.dc2dm() ? normal != hovered : normal == hovered);
    if (const char* output = std::getenv("SAVE_SCREEN_CAPTURES")) {
        fs::create_directories(output);
        dc4scene::FontRenderer font;
        font.load("C:/Windows/Fonts/msgothic.ttc", 0, 22, false);
        std::vector<dc4ui::SaveSlot> slots(100);
        slots[0].occupied = true;
        slots[0].timestamp = u"2026/10/29 15:45:10";
        slots[0].excerpt = screen.dalsegno() ? u"Welcome to Paradise" : u"\u3053\u308c\u306f\u30bb\u30fc\u30d6\u753b\u9762\u306e\u9577\u3044\u8868\u793a\u78ba\u8a8d\u7528\u30c6\u30ad\u30b9\u30c8\u3067\u3059\u3002";
        slots[96] = slots[0];
        slots[99] = slots[0];
        screen.set_slot_occupied(0, true);
        screen.set_special_slots(slots[0], slots[0]);
        screen.set_shortcuts(true, false, true);
        screen.set_navigation(true, true, true);
        for (SaveMode mode : {SaveMode::Save, SaveMode::Load}) {
            screen.set_mode(mode);
            const std::vector<int> pages = screen.dc2dm() ? std::vector<int>{0, 9, 10}
                : std::vector<int>{0, screen.page_count() - 1};
            for (int page : pages) {
                if (screen.dc2dm()) screen.set_slot_occupied(99, page == 10);
                screen.set_page(page);
                std::vector<uint8_t> frame;
                screen.draw(slots, -1, -1, false, font, &frame);
                const auto name = std::string(mode == SaveMode::Save ? "save" : "load") +
                    "-page" + std::to_string(page + 1) + ".ppm";
                std::ofstream out(fs::path(output) / name, std::ios::binary);
                out << "P6\n1280 720\n255\n";
                for (size_t at = 0; at < frame.size(); at += 4)
                    out.write(reinterpret_cast<const char*>(frame.data() + at), 3);
                CHECK(bool(out));
            }
        }
    }
}
}  // namespace

int main(int argc, char** argv) {
    try {
        const fs::path root = fs::temp_directory_path() / "arisa32-save-screen-tests" /
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        geometry_and_navigation(); input_lifecycle(); rendering_and_failure(root);
        dcpc_artwork_and_actions(root / "dcpc");
        dc2dm_artwork_and_actions(root / "dc2dm");
        dalsegno_artwork_and_actions(root / "dalsegno");
        dsif_slot_preview_and_layout(root / "dsif");
        if (argc > 1) installed_assets(argv[1]);
        fs::remove_all(root);
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; ++failures; }
    std::cout << (failures ? "Save screen regressions FAILED\n" : "Save screen regressions passed\n");
    return failures ? 1 : 0;
}
