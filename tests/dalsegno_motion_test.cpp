#include "arisa32/scene.h"
#include "arisa32/crx.h"
#include "arisa32/resource.h"
#include "arisa32/save_paths.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
namespace {
int failures = 0;
#define CHECK(v) do { if (!(v)) { std::cerr << __LINE__ << ": " #v "\n"; ++failures; } } while (0)
bool near(double a, double b) { return std::abs(a - b) < .001; }
float scalar(const std::vector<uint8_t>& bytes, size_t at) {
    float value; std::memcpy(&value, bytes.data()+at, 4); return value;
}
void seal(std::vector<uint8_t>& bytes) {
    const uint32_t size = uint32_t(bytes.size() - 24);
    for (int i = 0; i < 4; ++i) bytes[12+i] = uint8_t(size >> (i*8));
    uint64_t hash = 14695981039346656037ull;
    for (size_t i = 24; i < bytes.size(); ++i) { hash ^= bytes[i]; hash *= 1099511628211ull; }
    for (int i = 0; i < 8; ++i) bytes[16+i] = uint8_t(hash >> (i*8));
}
void write(const fs::path& path, const std::vector<uint8_t>& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    CHECK(bool(out));
}
struct Script {
    std::vector<uint8_t> bytes{0,0,0,0,0x9A,0x9F,0};
    std::vector<uint32_t> labels;
    void words(int op, int a, int b, int c, int d) {
        bytes.push_back(uint8_t(op));
        for (int v : {a,b,c,d}) { bytes.push_back(uint8_t(v)); bytes.push_back(uint8_t(v >> 8)); }
    }
    void slot(int index, const std::string& name) {
        bytes.insert(bytes.end(), {0x3A,uint8_t(index)});
        bytes.insert(bytes.end(), name.begin(), name.end()); bytes.push_back(0);
    }
    void text(const std::string& line) {
        const auto index=labels.size();
        bytes.insert(bytes.end(), {3,uint8_t(index),uint8_t(index>>8)});
        labels.push_back(uint32_t(bytes.size()-4));
        bytes.push_back(0x61);
        for (unsigned char c : line) bytes.push_back(uint8_t(c - 0x20));
        bytes.insert(bytes.end(), {0,6,0,0});
    }
    void save(const fs::path& root) {
        auto data = bytes; data.push_back(0);
        std::vector<uint8_t> table;
        for (auto offset:labels) for (int i=0;i<4;++i) table.push_back(uint8_t(offset>>(i*8)));
        for (size_t index=0;index<labels.size();++index) {
            table.push_back(uint8_t(index)); table.push_back(uint8_t(index>>8));
        }
        for (int i=0;i<4;++i) data[i]=uint8_t(labels.size()>>(i*8));
        data.insert(data.begin()+4,table.begin(),table.end());
        write(root / "MES/main.mes", data);
        write(root / "MES/DS_1129B_CM.mes", {0,0,0,0,0x9A,0x9F,0,0});
    }
};
void image(const fs::path& path, int width = 8, int height = 8, int (*shade)(int) = nullptr) {
    std::vector<uint8_t> bytes{'C','R','X','G',0,0,0,0,uint8_t(width),uint8_t(width >> 8),
                               uint8_t(height),uint8_t(height >> 8),1,0,0,0,0,0,0,0};
    const int stride = (width * 3 + 3) & ~3;
    for (int i = 0; i < stride * height; ++i) {
        if (i % 8 == 0) bytes.push_back(255);
        bytes.push_back(shade ? uint8_t(shade(i % stride / 3)) : 200);
    }
    write(path, bytes);
}
void start(dc4scene::SceneRunner& scene, const fs::path& root, bool animate = true) {
    scene.set_animation_enabled(animate);
    CHECK(scene.load_script((root / "MES/main.mes").string()));
    CHECK(scene.advance_to_next_text());
}
void masked_transitions(const fs::path& root) {
    image(root / "GRP/BG/light.CRX",1280,8);
    image(root / "GRP/BG/black.CRX",1280,8,[](int) { return 0; });
    image(root / "GRP/MSK/forward.CRX",1280,4,[](int x) { return x * 255 / 1279; });
    image(root / "GRP/MSK/reverse.CRX",1280,4,[](int x) { return 255 - x * 255 / 1279; });
    Script script;
    script.slot(1,"BG\\light"); script.slot(16,"MSK\\forward"); script.text("AIRPORT");
    script.bytes.insert(script.bytes.end(), {0x0E,32,0});
    script.slot(1,"BG\\black");
    script.bytes.insert(script.bytes.end(), {0x0E,21,5,0x13,1,0,0x0E,32,0});
    script.slot(1,"BG\\light"); script.slot(16,"MSK\\reverse");
    script.bytes.insert(script.bytes.end(), {0x0E,21,3}); script.text("COAST");
    script.slot(16,"MSK\\missing"); script.bytes.insert(script.bytes.end(), {0x0E,32,0});
    script.slot(1,"BG\\black"); script.bytes.insert(script.bytes.end(), {0x0E,21,5}); script.text("DONE");
    script.save(root);
    dc4scene::SceneRunner scene(root.string()); start(scene,root);
    scene.set_variable(99,10,1);
    const auto pixel = [&](int x) { return scene.frame()[(360 * 1280 + x) * 4]; };
    std::vector<uint8_t> state, pc;
    CHECK(scene.capture_state(&state)); CHECK(scene.capture_pc_save(&pc));
    for (bool native : {false,true}) {
        CHECK(native ? scene.restore_pc_save(pc) : scene.restore_state(state));
        scene.set_effect_speed(native ? 0 : 11);
        CHECK(!scene.advance_to_next_text() && scene.waiting_for_time() && scene.current_line().empty());
        scene.draw(-1); CHECK(pixel(0)==200 && pixel(1279)==200);
        scene.update(500); scene.draw(-1);
        CHECK(pixel(0)<=1 && pixel(640)>=98 && pixel(640)<=101 && pixel(1279)>=199);
        scene.update(499); CHECK(scene.waiting_for_time());
        scene.update(1); scene.draw(-1); CHECK(scene.script_ready() && pixel(1279)==0);
        CHECK(!scene.advance_to_next_text()); scene.update(199); CHECK(scene.waiting_for_time());
        scene.update(1); CHECK(scene.script_ready());
        CHECK(!scene.advance_to_next_text()); scene.update(300); scene.draw(-1);
        CHECK(pixel(0)<=1 && pixel(640)>=98 && pixel(640)<=101 && pixel(1279)>=199);
        scene.update(299); CHECK(scene.waiting_for_time());
        scene.update(1); CHECK(scene.advance_to_next_text() && scene.current_line()=="COAST");
        CHECK(scene.advance_to_next_text() && scene.current_line()=="DONE");
    }
    CHECK(scene.restore_state(state)); CHECK(!scene.advance_to_next_text());
    scene.finish_script_wait(); scene.draw(-1); CHECK(pixel(0)==0 && pixel(1279)==0);
    CHECK(scene.restore_state(state)); scene.set_variable(99,10,0);
    CHECK(!scene.advance_to_next_text()); scene.update(200);
    CHECK(scene.advance_to_next_text() && scene.current_line()=="COAST");
}
void screen_petals(const fs::path& root) {
    image(root / "GRP/SYSTEM/EFFCHANGESCREEN.CRX", 998,720,[](int) { return 255; });
    for (int pattern : {0,1}) {
        const int duration = pattern ? 10 : 6;
        Script script;
        script.slot(1,"BG\\BLACK"); script.slot(17,"SYSTEM\\EFFCHANGESCREEN"); script.text("START");
        script.bytes.insert(script.bytes.end(), {0x37,uint8_t(duration),uint8_t(pattern),0x13,254,0});
        script.text("AFTER");
        script.slot(17,"-"); script.bytes.insert(script.bytes.end(), {0x37,6,0,0x13,254,0}); script.text("END");
        script.save(root);
        dc4scene::SceneRunner scene(root.string()); start(scene,root);
        scene.set_variable(99,10,1);
        std::vector<uint8_t> state,pc;
        CHECK(scene.capture_state(&state) && scene.capture_pc_save(&pc));
        for (bool native : {false,true}) {
            CHECK(native ? scene.restore_pc_save(pc) : scene.restore_state(state));
            scene.set_effect_speed(native ? 11 : 0);
            CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
            scene.update(duration * 50); scene.draw(-1);
            const auto bright = [&](int x) {return scene.frame()[(360 * 1280 + x) * 4] == 255;};
            CHECK(bright(130) && (bright(1150) == bool(pattern)));
            scene.update(duration * 150 + 40); scene.draw(-1);
            CHECK(scene.animating() && scene.waiting_for_time());
            int lit=0, solid=0;
            for (size_t i=0;i<scene.frame().size();i+=4) {
                lit += scene.frame()[i] > 0;
                solid += scene.frame()[i] == 255;
            }
            CHECK(lit > 100 && solid == 0);
            scene.update(359); CHECK(scene.waiting_for_time());
            scene.update(1); CHECK(!scene.animating() && scene.advance_to_next_text());
            CHECK(scene.current_line()=="AFTER");
            CHECK(scene.advance_to_next_text() && scene.current_line()=="END");
        }
        CHECK(scene.restore_state(state)); scene.set_visual_effects_enabled(false);
        CHECK(scene.advance_to_next_text() && scene.current_line()=="AFTER");
    }
}
void sprites(const fs::path& root) {
    image(root / "GRP/BST/body.CRX"); image(root / "GRP/BST/accessory.CRX");
    Script script;
    script.slot(2,"BST\\body"); script.slot(3,"BST\\body"); script.slot(6,"BST\\accessory");
    script.words(0x7E,100,100,0,0); script.words(0x7E,200,100,1,0);
    script.words(0x7E,0,0,0,0x40); script.text("ENTRANCE");
    script.words(0x80,160,120,0,32); script.text("SLIDE");
    script.words(0x80,999,999,16,1); script.text("NOOP");
    script.words(0x7E,0,2,0,0x80); script.text("EXIT"); script.text("DONE"); script.save(root);
    dc4scene::SceneRunner scene(root.string()); start(scene,root);
    CHECK(scene.sprite(0).cur_x == 80 && scene.sprite(0).alpha == 0 && scene.animating());
    scene.update(167); CHECK(scene.sprite(0).position(0) > 80 && scene.sprite(0).position(0) < 100);
    scene.finish_animations(); CHECK(scene.sprite(0).cur_x == 100 && scene.sprite(0).alpha == 255);
    CHECK(scene.advance_to_next_text());
    CHECK(scene.sprite(0).moves.size() == 1 && scene.sprite(0).moves.front().frames == 192);
    scene.draw(-1); const auto before = scene.frame();
    scene.update(1000); scene.draw(-1); CHECK(scene.frame() != before);
    std::vector<uint8_t> state; std::string error;
    CHECK(scene.capture_state(&state,&error)); scene.update(500); scene.draw(-1); const auto middle = scene.frame();
    CHECK(scene.restore_state(state,&error)); scene.update(500); scene.draw(-1); CHECK(scene.frame() == middle);
    scene.finish_animations(); CHECK(scene.sprite(0).cur_x == 160 && scene.sprite(0).cur_y == 120);
    CHECK(scene.advance_to_next_text()); CHECK(!scene.animating() && scene.sprite(0).cur_x == 160);
    CHECK(scene.advance_to_next_text()); CHECK(scene.sprite(0).fade.active() && scene.sprite(1).visible);
    scene.update(200); CHECK(scene.sprite(0).alpha < 255 && scene.sprite(0).alpha > 0 && scene.sprite(1).alpha == 255);
    scene.update(201); CHECK(!scene.sprite(0).visible && scene.sprite(1).visible);
    scene.draw(-1); CHECK(scene.frame()[(120*1280+160)*4] == 0);
    CHECK(scene.capture_state(&state,&error)); CHECK(scene.restore_state(state,&error));
    CHECK(!scene.sprite(0).visible && scene.sprite(1).visible);
    start(scene,root,false); CHECK(!scene.animating() && scene.sprite(0).cur_x == 100);
    CHECK(scene.advance_to_next_text()); CHECK(scene.sprite(0).cur_x == 160);
    CHECK(scene.advance_to_next_text()); CHECK(scene.advance_to_next_text()); CHECK(!scene.sprite(0).visible);
}
void lens(const fs::path& root) {
    image(root / "GRP/SYSTEM/EFFLENS.CRX", 208, 80);
    Script script;
    script.words(0x93,0,550,264,0); script.words(0x93,1,120,370,15);
    script.bytes.insert(script.bytes.end(), {0x27,15,5});
    script.text("SWEEP");
    script.bytes.insert(script.bytes.end(), {0x27,13,1});
    script.text("AFTER"); script.save(root);
    dc4scene::SceneRunner scene(root.string()); start(scene,root);
    scene.set_variable(99,10,1);
    scene.set_message_visible(false);
    scene.set_visual_effects_enabled(false); scene.draw(-1); const auto base=scene.frame();
    scene.set_visual_effects_enabled(true);
    const auto direction = [&](uint32_t elapsed, double expected) {
        scene.update(elapsed); scene.draw(-1);
        double mx=0, my=0;
        for (int y=0;y<720;y+=2) for (int x=0;x<1280;x+=2) {
            const int dx=x-560, dy=y-274;
            if (dx*dx+dy*dy < 150*150) continue;
            const size_t offset=(size_t(y)*1280+x)*4;
            const int light=int(scene.frame()[offset])-base[offset];
            mx+=double(light)*dx; my+=double(light)*dy;
        }
        CHECK(mx!=0 || my!=0);
        const double degrees=std::atan2(mx,my)*180.0/3.141592653589793;
        CHECK(std::abs(std::remainder(degrees-expected,360.0)) < 15);
    };
    direction(0,120); direction(1000,203.3); direction(1000,286.7); direction(1000,370);
    const auto held=scene.frame();
    scene.update(1200); scene.draw(-1); CHECK(scene.frame()==held);
    scene.set_variable(99,10,0); scene.draw(-1); CHECK(scene.frame()==base);
    scene.set_variable(99,10,1); scene.draw(-1); CHECK(scene.frame()==held);
    CHECK(scene.advance_to_next_text()); scene.set_message_visible(false); scene.draw(-1);
    CHECK(scene.frame()==base);
}
void camera(const fs::path& root) {
    image(root / "GRP/BST/body.CRX"); image(root / "GRP/BG/background.CRX");
    Script script; script.slot(1,"BG\\background"); script.slot(2,"BST\\body");
    script.words(0x7E,128,-40,0,0); script.words(0x7E,78,494,298,16);
    script.text("BASE"); script.words(0x8E,1,140,0,-120); script.text("ZOOM");
    script.words(0x8E,1,140,0,110); script.text("PAN");
    script.words(0x8E,1,100,0,0); script.text("RESET");
    script.words(0x7C,30,-20,99,2); script.text("BACKGROUND");
    script.words(0x8E,0,170,-360,-180); script.text("CLOSEUP");
    script.slot(1,"BG\\background"); script.slot(2,"BST\\body"); script.text("RELOADED");
    script.text("DONE"); script.save(root);
    dc4scene::SceneRunner scene(root.string()); start(scene,root);
    scene.draw(-1); const auto base = scene.frame();
    std::vector<uint8_t> legacy;
    CHECK(scene.capture_state(&legacy)); CHECK(legacy[8] == 15);
    legacy[8] = 14;
    CHECK(scene.restore_state(legacy)); scene.draw(-1); CHECK(scene.frame() == base);
    legacy.resize(legacy.size() - 8); legacy[8] = 13; seal(legacy);
    CHECK(scene.restore_state(legacy)); scene.draw(-1); CHECK(scene.frame() == base);
    CHECK(scene.advance_to_next_text()); CHECK(scene.animating());
    CHECK(near(scene.sprite(0).scale,.78)); scene.update(500);
    CHECK(near(scene.sprite(0).scale,1.015));
    std::vector<uint8_t> state; std::string error;
    CHECK(scene.capture_state(&state,&error)); scene.update(500); scene.draw(-1); const auto zoom = scene.frame();
    CHECK(near(scene.sprite(0).scale,1.25)); CHECK(scene.sprite(0).cur_x == -654 && scene.sprite(0).cur_y == 83);
    CHECK(!scene.animating()); CHECK(scene.restore_state(state,&error)); scene.update(500); scene.draw(-1);
    CHECK(scene.frame() == zoom && !scene.animating());
    std::vector<uint8_t> native;
    CHECK(scene.capture_pc_save(&native,&error));
    if (native.size()==0x11AF8) {
        const size_t bg=0x4C4C,body=bg+10*0x1B0;
        CHECK(near(scalar(native,bg),636) && near(scalar(native,bg+4),524));
        CHECK(near(scalar(native,bg+0x54),140) && near(scalar(native,bg+0x58),140));
        CHECK(near(scalar(native,bg+0xB8),636) && near(scalar(native,bg+0xBC),356));
        CHECK(near(scalar(native,bg+0xC0),100) && native[bg+0xC4]==1);
        CHECK(near(scalar(native,body),-654) && near(scalar(native,body+4),83));
        CHECK(near(scalar(native,body+0x54),125) && near(scalar(native,body+0x58),125));
        CHECK(near(scalar(native,body+0xB8),128) && near(scalar(native,body+0xBC),-40));
        CHECK(near(scalar(native,body+0xC0),78) && native[body+0xC4]==1);
        dc4scene::SceneRunner imported(root.string());
        CHECK(imported.restore_pc_save(native,&error)); imported.draw(-1); CHECK(imported.frame()==zoom);
        auto corrupt=native; std::fill_n(corrupt.begin()+body+0xC0,4,0);
        CHECK(!imported.restore_pc_save(corrupt,&error)); imported.draw(-1); CHECK(imported.frame()==zoom);
        CHECK(imported.advance_to_next_text()); imported.finish_animations(); CHECK(imported.sprite(0).cur_y==-271);
        CHECK(imported.advance_to_next_text()); imported.finish_animations(); imported.draw(-1); CHECK(imported.frame()==base);
        CHECK(near(imported.sprite(0).scale,.78) && imported.sprite(0).cur_x==128 && imported.sprite(0).cur_y==-40);
        CHECK(imported.capture_pc_save(&native,&error));
        CHECK(native[bg+0xC4]==0 && native[body+0xC4]==0);
    } else CHECK(false);
    auto damaged = state;
    for (int i = 1; i <= 8; ++i) damaged[damaged.size()-i] = 255;
    seal(damaged); CHECK(!scene.restore_state(damaged,&error)); scene.draw(-1); CHECK(scene.frame() == zoom);
    CHECK(scene.advance_to_next_text()); scene.finish_animations(); CHECK(scene.sprite(0).cur_y == -271);
    CHECK(scene.advance_to_next_text()); scene.finish_animations(); scene.draw(-1); CHECK(scene.frame() == base);
    CHECK(near(scene.sprite(0).scale,.78) && scene.sprite(0).cur_x == 128 && scene.sprite(0).cur_y == -40);
    CHECK(scene.advance_to_next_text()); scene.update(200); CHECK(scene.animating());
    CHECK(scene.capture_state(&state,&error)); scene.update(200); scene.draw(-1); const auto moved = scene.frame();
    CHECK(!scene.animating()); CHECK(scene.restore_state(state,&error)); scene.finish_animations(); scene.draw(-1);
    CHECK(scene.frame() == moved);
    CHECK(scene.advance_to_next_text()); CHECK(scene.sprite(0).cur_x != 128);
    CHECK(scene.advance_to_next_text());
    CHECK(near(scene.sprite(0).scale,.78) && scene.sprite(0).cur_x == 128 && scene.sprite(0).cur_y == -40);
}
void real_wipes(const fs::path& data, const fs::path& root) {
    std::vector<fs::path> masks;
    for (const auto& file : fs::directory_iterator(data / "GRP/MSK")) {
        if (file.path().extension()==".CRX" || file.path().extension()==".crx") masks.push_back(file.path());
    }
    std::sort(masks.begin(),masks.end());
    CHECK(!masks.empty());
    Script script;
    script.slot(1,"BG\\WHITE"); script.text("START");
    bool outgoing=true;
    for (const auto& file : masks) {
        script.bytes.insert(script.bytes.end(), {0x0E,32,0});
        script.slot(1,outgoing ? "BG\\BLACK" : "BG\\WHITE");
        script.slot(16,"MSK\\"+file.stem().string());
        script.bytes.insert(script.bytes.end(), {0x0E,21,3}); script.text("AFTER");
        outgoing=!outgoing;
    }
    script.save(root);
    dc4scene::SceneRunner scene(data.string()); start(scene,root); scene.set_variable(99,10,1);
    for (const auto& file : masks) {
        std::ifstream in(file,std::ios::binary);
        std::vector<uint8_t> bytes(std::istreambuf_iterator<char>(in),{}), rgba;
        dc4::CrxInfo info{};
        CHECK(dc4::crx_decode(bytes.data(),bytes.size(),&rgba,&info));
        if (info.width<1280 || info.height<720 || rgba.empty()) { CHECK(false); return; }
        scene.set_message_visible(false); scene.draw(-1);
        const auto source=scene.frame();
        CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
        scene.update(300); scene.draw(-1);
        const auto middle=scene.frame();
        scene.update(300); scene.draw(-1);
        const auto& target=scene.frame();
        int max_error=0;
        for (int y=4;y<720;y+=19) for (int x=3;x<1280;x+=17) {
            const int mask=rgba[(size_t(y)*info.width+x)*4+2];
            const size_t pixel=(y*1280+x)*4;
            const int expected=(source[pixel]*mask+target[pixel]*(255-mask))/255;
            max_error=std::max(max_error,std::abs(middle[pixel]-expected));
        }
        std::cout << file.filename().string() << " midpoint max error " << max_error << '\n';
        CHECK(max_error<=1);
        CHECK(scene.advance_to_next_text());
    }
}
void real_camera(const fs::path& data, const fs::path& root) {
    Script script;
    script.slot(1,"BG\\BG025N");
    script.words(0x7E,128,-40,0,0); script.words(0x7E,78,494,298,16);
    script.slot(2,"BST\\AM_B1_B12_B,BST\\AM_B");
    script.text("BASE"); script.words(0x8E,1,140,0,-120); script.text("ZOOM");
    script.words(0x8E,1,140,0,110); script.text("PAN");
    script.words(0x8E,1,100,0,0); script.text("RESET"); script.save(root);
    dc4scene::SceneRunner scene(data.string()); start(scene,root);
    for (const char* label : {"base", "zoom", "pan", "reset"}) {
        scene.finish_animations(); scene.draw(-1);
        const auto& body = scene.sprite(0);
        CHECK(body.img.w==812 && body.img.h==935 && body.canvas_w==1024 && body.canvas_h==1024);
        CHECK(near(body.frame_cx-body.img.w/2.f,75) && near(body.frame_cy-body.img.h/2.f,89));
        const bool close=std::string(label)=="zoom" || std::string(label)=="pan";
        CHECK(near(body.scale,close?1.25:.78) && body.cur_x==128);
        CHECK(body.cur_y==(std::string(label)=="zoom"?83:std::string(label)=="pan"?-271:-40));
        std::cout << label << ": " << body.cur_x << ',' << body.cur_y << " scale " << body.scale
                  << " crop " << body.frame_cx - body.img.w / 2.f << ',' << body.frame_cy - body.img.h / 2.f
                  << " size " << body.img.w << ',' << body.img.h << " canvas " << body.canvas_w << ',' << body.canvas_h << '\n';
        std::ofstream shot(root / (std::string(label) + ".ppm"), std::ios::binary);
        shot << "P6\n1280 720\n255\n";
        const auto& frame = scene.frame();
        for (size_t i = 0; i < frame.size(); i += 4) shot.write(reinterpret_cast<const char*>(frame.data()+i),3);
        if (std::string(label) != "reset") CHECK(scene.advance_to_next_text());
    }
}
void dsif_effects_and_motion(const fs::path& root) {
    image(root / "GRP/BG/room.CRX", 1280, 720, [](int x) { return 40 + (x * 160 / 1279); });
    image(root / "GRP/BG/cg1.CRX", 1280, 720, [](int x) { return 80 + (x * 120 / 1279); });
    image(root / "GRP/BG/cg2.CRX", 1280, 720, [](int x) { return 120 + (x * 100 / 1279); });
    image(root / "GRP/BG/black.CRX", 1280, 720, [](int) { return 0; });
    image(root / "GRP/BST/heroine.CRX", 32, 32, [](int) { return 210; });
    image(root / "GRP/BST/CUT001.CRX", 64, 64, [](int) { return 240; });

    std::vector<uint8_t> bytes{0,0,0,0,0xA1,0xA1,0};
    std::vector<uint32_t> labels;
    auto words = [&](int op, int a, int b, int c, int d) {
        bytes.push_back(uint8_t(op));
        for (int v : {a, b, c, d}) { bytes.push_back(uint8_t(v)); bytes.push_back(uint8_t(v >> 8)); }
    };
    auto p2 = [&](int op, int a, int b) { bytes.insert(bytes.end(), {uint8_t(op), uint8_t(a), uint8_t(b)}); };
    auto pstr = [&](int op, int p1, const std::string& s) {
        bytes.insert(bytes.end(), {uint8_t(op), uint8_t(p1)});
        bytes.insert(bytes.end(), s.begin(), s.end()); bytes.push_back(0);
    };
    auto str = [&](int op, const std::string& s) {
        bytes.push_back(uint8_t(op));
        bytes.insert(bytes.end(), s.begin(), s.end()); bytes.push_back(0);
    };
    auto text = [&](const std::string& line) {
        const auto index = labels.size();
        bytes.insert(bytes.end(), {3, uint8_t(index), uint8_t(index >> 8)});
        labels.push_back(uint32_t(bytes.size() - 4));
        bytes.push_back(0x63);
        for (unsigned char c : line) bytes.push_back(uint8_t(c - 0x20));
        bytes.insert(bytes.end(), {0, 6, 0, 0});
    };

    // 1. Initial room + heroine + Indonesian patch space '"' decode.
    pstr(0x3B, 1, "BG\\room"); str(0x44, "BG\\room");
    words(0x81, 200, 100, 0, 0);
    pstr(0x3B, 3, "BST\\heroine"); pstr(0x3E, 0, ".");
    text("\x81\x67Halo\"dunia!\x81\x68");
    // 2. Shock hop (0x0F 52, 1) and sprite horizontal shake (0x0F 51, 1).
    p2(0x0F, 52, 1); text("HOP");
    p2(0x0F, 51, 1); text("SHIVER");
    // 3. Screen shake (0x0F 4, 0) & white flash (0x0F 17, 1).
    p2(0x0F, 4, 0); text("SHAKE");
    p2(0x0F, 17, 1); text("FLASH");
    // 4. Black fade-out (0x0F 2, 0 -> bg\black) + fade-in (0x0F 32 -> cg1 -> 0x0F 1, 0).
    p2(0x0F, 2, 0); pstr(0x3B, 1, "bg\\black"); str(0x44, "bg\\black");
    p2(0x0F, 32, 0); pstr(0x3B, 1, "BG\\cg1"); str(0x44, "BG\\cg1"); p2(0x0F, 1, 0);
    text("CG1");
    // 5. Fast camera zoom (0x8F 1 + 0x93) preserved across :n CG swap, plus slow zoom (0x8F 100)
    //    continuing across dialogue advances without snapping or leaving black borders!
    str(0x44, ":n"); words(0x8F, 1, 0, 0, 0); words(0x93, 1, 140, 200, uint16_t(-50));
    pstr(0x3B, 1, "BG\\cg2"); str(0x44, "BG\\cg2");
    text("ZOOMED");
    words(0x8F, 100, 0, 0, 0); words(0x93, 1, 200, uint16_t(-100), 450);
    words(0x8F, 100, 0, 0, 0); words(0x93, 1, 200, uint16_t(-100), 450);
    text("SLOW1"); text("SLOW2");
    // 6. Cut-in entrance (0x82 w3=64) & fade-out (0x82 w3=128).
    pstr(0x3B, 20, "BST\\CUT001"); pstr(0x3F, 0, ".");
    words(0x82, 3, 2, 0, 64); text("CUTIN");
    words(0x82, 0, 2, 0, 128); text("CUTOUT");

    bytes.push_back(0);
    std::vector<uint8_t> table;
    for (auto offset : labels) for (int i = 0; i < 4; ++i) table.push_back(uint8_t(offset >> (i * 8)));
    for (size_t idx = 0; idx < labels.size(); ++idx) {
        table.push_back(uint8_t(idx)); table.push_back(uint8_t(idx >> 8));
    }
    for (int i = 0; i < 4; ++i) bytes[i] = uint8_t(labels.size() >> (i * 8));
    bytes.insert(bytes.begin() + 4, table.begin(), table.end());
    write(root / "MES/main.mes", bytes);
    write(root / "MES/fd_cm1221a.mes", {0,0,0,0,0xA1,0xA1,0,0});

    dc4scene::SceneRunner scene(root.string());
    scene.set_animation_enabled(true);
    scene.set_message_visible(false);
    CHECK(scene.load_script((root / "MES/main.mes").string()));
    scene.set_variable(99, 10, 1);
    CHECK(scene.advance_to_next_text());
    // Patch space decode: '"' -> ' ', Shift-JIS quotes preserved in JP and tightened to '"' in Latin mode.
    CHECK(scene.visible_text() == u"\u201cHalo dunia!\u201d");
    dc4::set_language(dc4::Language::Indonesian);
    CHECK(scene.visible_text() == u"\"Halo dunia!\"");
    dc4::set_language(dc4::Language::Japanese);

    // Shock hop moves sprite UP (negative dy) then returns.
    CHECK(scene.advance_to_next_text());
    CHECK(scene.sprite(0).moving());
    scene.update(67);
    CHECK(scene.sprite(0).position(1) < 100);
    scene.finish_animations();
    CHECK(scene.sprite(0).cur_y == 100);

    // Sprite horizontal shake oscillates cur_x then returns.
    CHECK(scene.advance_to_next_text());
    CHECK(scene.sprite(0).moving());
    scene.update(34);
    CHECK(scene.sprite(0).position(0) != 200);
    scene.finish_animations();
    CHECK(scene.sprite(0).cur_x == 200);

    // Screen shake shifts pixels while active and settles.
    scene.draw(-1);
    const auto steady = scene.frame();
    CHECK(scene.advance_to_next_text());
    CHECK(scene.animating());
    scene.update(30); scene.draw(-1);
    CHECK(scene.frame() != steady);
    scene.update(400); scene.draw(-1);
    CHECK(!scene.animating() && scene.frame() == steady);

    // White flash brightens frame while active.
    CHECK(scene.advance_to_next_text());
    CHECK(scene.animating());
    scene.update(20); scene.draw(-1);
    CHECK(scene.frame()[0] > steady[0]);
    scene.update(300);
    CHECK(!scene.animating());

    // Fade-out (0x0F 2,0 -> bg\black) waits ~400ms, then fade-in (0x0F 1,0) waits ~500ms.
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    scene.update(200); scene.draw(-1);
    CHECK(scene.frame()[(360 * 1280 + 640) * 4] > 0);
    scene.update(250); scene.draw(-1);
    CHECK(scene.frame()[(360 * 1280 + 640) * 4] == 0);
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    scene.update(250); scene.draw(-1);
    const uint8_t mid_in = scene.frame()[(360 * 1280 + 640) * 4];
    CHECK(mid_in > 20 && mid_in < 140);
    scene.update(300);
    CHECK(scene.advance_to_next_text() && scene.current_line() == "CG1");

    // Fast camera zoom (0x8F 1 = 200ms) preserved across :n CG swap!
    scene.draw(-1);
    const auto unzoomed = scene.frame();
    CHECK(scene.advance_to_next_text() && scene.current_line() == "ZOOMED");
    CHECK(scene.animating());
    scene.update(100); scene.draw(-1);
    CHECK(scene.animating() && scene.frame() != unzoomed);
    scene.update(120); scene.draw(-1);
    CHECK(!scene.animating() && near(scene.camera_scale(), 1.4));

    // Slow camera zoom (0x8F 100 = 20s, duplicate 0x93 ignored) MUST NOT snap on dialogue advance
    // and MUST never leave black borders at bottom/top/sides when settled!
    CHECK(scene.advance_to_next_text() && scene.current_line() == "SLOW1");
    CHECK(scene.animating());
    scene.update(2000);
    const float mid_scale = scene.camera_scale();
    CHECK(mid_scale > 1.41f && mid_scale < 1.95f);
    std::vector<uint8_t> zoom_state;
    CHECK(scene.capture_state(&zoom_state));
    CHECK(scene.restore_state(zoom_state));
    CHECK(scene.animating() && near(scene.camera_scale(), mid_scale));
    CHECK(scene.advance_to_next_text() && scene.current_line() == "SLOW2");
    CHECK(scene.animating() && near(scene.camera_scale(), mid_scale));
    scene.finish_animations(true);
    scene.draw(-1);
    CHECK(near(scene.camera_scale(), 2.0));
    // Bottom-center pixel MUST NOT be black (CG covers full 1280x720 viewport).
    CHECK(scene.frame()[(700 * 1280 + 640) * 4] >= 120);

    // Cut-in 0x82 entrance & fade-out on sprite 12.
    CHECK(scene.advance_to_next_text() && scene.current_line() == "CUTIN");
    CHECK(scene.sprite(12).visible && scene.sprite(12).fade.active());
    scene.finish_animations();
    CHECK(scene.sprite(12).visible && scene.sprite(12).alpha == 255);
    CHECK(scene.advance_to_next_text() && scene.current_line() == "CUTOUT");
    CHECK(scene.sprite(12).fade.active());
    scene.update(500);
    CHECK(!scene.sprite(12).visible);
}
void dalsegno_and_dsif_choices(const fs::path& root) {
    auto write_meswin = [&](const fs::path& path) {
        // 1280x544 24-bit CRX (comp=1 LZSS literal flags): normal (0,468) = RGB(30,90,200), hover (576,468) = RGB(230,90,190).
        std::vector<uint8_t> out{'C','R','X','G',0,0,0,0, 0,5, 32,2, 1,0,0,0, 0,0,0,0};
        const int stride = 1280 * 3;
        size_t emitted = 0;
        auto push = [&](uint8_t b) {
            if (emitted % 8 == 0) out.push_back(255);
            out.push_back(b);
            ++emitted;
        };
        for (int y = 0; y < 544; ++y) {
            for (int x = 0; x < 1280; ++x) {
                uint8_t r = 0, g = 0, b = 0;
                if (y >= 468 && x < 576) { r = 30; g = 90; b = 200; }
                else if (y >= 468 && x < 1152) { r = 230; g = 90; b = 190; }
                push(b); push(g); push(r);
            }
            for (int pad = stride; pad < ((stride + 3) & ~3); ++pad) push(0);
        }
        write(path, out);
    };

    auto run_choice_case = [&](const fs::path& dir, uint32_t version, int choice_count) {
        const bool dsif = dc4::is_dalsegno_if_version(version);
        write_meswin(dir / "GRP/SYSTEM/MESWIN.CRX");
        image(dir / "GRP/BG/bg0.CRX", 1280, 720, [](int) { return 20; });
        const std::vector<uint8_t> header{0,0,0,0, uint8_t(version), uint8_t(version >> 8), 0};
        Script scenario;
        auto& bytes = scenario.bytes;
        bytes = header;
        std::vector<uint32_t> labels;
        auto add_str = [&](int op, const std::string& s) {
            bytes.push_back(uint8_t(op));
            bytes.insert(bytes.end(), s.begin(), s.end()); bytes.push_back(0);
        };
        auto add_pstr = [&](int op, int p1, const std::string& s) {
            bytes.insert(bytes.end(), {uint8_t(op), uint8_t(p1)});
            bytes.insert(bytes.end(), s.begin(), s.end()); bytes.push_back(0);
        };
        auto add_text = [&](const std::string& line) {
            const auto index = labels.size();
            bytes.insert(bytes.end(), {3, uint8_t(index), uint8_t(index >> 8)});
            labels.push_back(uint32_t(bytes.size() - 4));
            bytes.push_back(uint8_t(dsif ? 0x63 : 0x61));
            for (unsigned char c : line) bytes.push_back(uint8_t(c - 0x20));
            bytes.insert(bytes.end(), {0, 6, 0, 0});
        };
        // Load MESWIN into native sheet (29 for DSIF, 26 for DS) via LOAD_SHEET (0x3C/0x3B).
        const int slot_op = dsif ? 0x3B : 0x3A;
        const int sheet_op = dsif ? 0x3C : 0x3B;
        const int bg_op = dsif ? 0x44 : 0x42;
        const int clear_op = dsif ? 0x09 : 0x08;
        const int choice_op = dsif ? 0x55 : 0x53;
        const int text_op = dsif ? 0x63 : 0x61;
        const int deflabel_op = dsif ? 0x45 : 0x43;
        const int show_op = dsif ? 0x0A : 0x09;
        Script menu;
        menu.bytes = header;
        menu.words(dsif ? 0x70 : 0x6D, 0, 0, 0, 652);
        menu.words(dsif ? 0x69 : 0x66, 10, 0, 247, 47);
        menu.bytes.insert(menu.bytes.end(), {uint8_t(dsif ? 0x4E : 0x4C), 's','a','v','e',0,0});
        write(dir / "MES/start.mes", menu.bytes);
        add_pstr(sheet_op, dsif ? 29 : 26, "SYSTEM\\MESWIN");
        add_pstr(slot_op, 1, "BG\\bg0");
        add_str(bg_op, "BG\\bg0");
        // fd_ne1308d.mes pans down by 400 before the choice, reaching the DSIF limit of 360.
        if (dsif) scenario.words(0x93, 0, 110, uint16_t(-300), 400);
        bytes.insert(bytes.end(), {3,0,0});
        labels.push_back(uint32_t(bytes.size() - 4));
        bytes.insert(bytes.end(), {uint8_t(clear_op), 1, 0});
        for (int i = 0; i < choice_count; ++i) {
            add_str(choice_op, "lbl" + std::to_string(i));
            bytes.push_back(uint8_t(text_op));
            for (unsigned char c : ("Choice" + std::to_string(i))) bytes.push_back(uint8_t(c - 0x20));
            bytes.push_back(0);
        }
        bytes.insert(bytes.end(), {uint8_t(show_op), 0, 0});
        for (int i = 0; i < choice_count; ++i) {
            add_str(deflabel_op, "lbl" + std::to_string(i));
            add_text("BRANCH_" + std::to_string(i));
            bytes.push_back(0);
        }
        std::vector<uint8_t> table;
        for (auto offset : labels) for (int i = 0; i < 4; ++i) table.push_back(uint8_t(offset >> (i * 8)));
        for (size_t idx = 0; idx < labels.size(); ++idx) {
            table.push_back(uint8_t(idx)); table.push_back(uint8_t(idx >> 8));
        }
        for (int i = 0; i < 4; ++i) bytes[i] = uint8_t(labels.size() >> (i * 8));
        bytes.insert(bytes.begin() + 4, table.begin(), table.end());
        write(dir / "MES/main.mes", bytes);
        write(dir / (dsif ? "MES/fd_cm1221a.mes" : "MES/DS_1129B_CM.mes"), bytes);

        const int expected_top = choice_count >= 5 ? 64 : 108;
        const auto slot = dc4::save_target(dir / "saves", version, 1);
        dc4scene::SceneRunner original(dir.string());
        CHECK(original.load_script((dir / "MES/main.mes").string()));
        CHECK(!original.advance_to_next_text() && original.waiting_for_choice());
        if (dsif) CHECK(near(original.camera_scale(), 1.1));
        CHECK(original.current_line().empty() && !original.dalsegno_menu_active());
        CHECK(original.set_sidebar_visible(true));
        const auto action = original.hit_test(100, 20);
        CHECK(action && *action == ":ds");
        CHECK(original.save_state(slot.string()));
        for (int target = 0; target < choice_count; ++target) {
            dc4scene::SceneRunner scene(dir.string());
            const bool restored = scene.load_state(slot.string());
            CHECK(restored);
            if (!restored) return;
            CHECK(near(scene.camera_scale(), original.camera_scale()));
            CHECK(scene.current_line().empty() && scene.waiting_for_choice());
            CHECK(scene.script_position() == original.script_position());
            CHECK(int(scene.choices().size()) == choice_count);
            CHECK(scene.choice_at(351, expected_top + 10) == -1);
            CHECK(scene.choice_at(928, expected_top + 10) == -1);
            CHECK(scene.choice_at(500, expected_top + 76) == -1);
            CHECK(scene.choice_at(500, expected_top + target * 90 + 30) == target);

            // Verify normal vs hovered chip pixels come from MESWIN (0,468) and (576,468).
            scene.set_pointer(0, 0, false);
            scene.draw(-1);
            const size_t px = (size_t(expected_top + target * 90 + 30) * 1280 + 400) * 4;
            CHECK(scene.frame()[px] == 30 && scene.frame()[px + 1] == 90 && scene.frame()[px + 2] == 200);
            scene.set_pointer(500, expected_top + target * 90 + 30, false);
            scene.draw(-1);
            CHECK(scene.frame()[px] == 230 && scene.frame()[px + 1] == 90 && scene.frame()[px + 2] == 190);

            CHECK(scene.choose(size_t(target)));
            CHECK(scene.advance_to_next_text());
            CHECK(scene.current_line() == "BRANCH_" + std::to_string(target));
        }
    };

    run_choice_case(root / "dsif_choices", dc4::kDalSegnoInFutureMesVersion, 5);
    run_choice_case(root / "ds_choices", dc4::kDalSegnoMesVersion, 4);
    run_choice_case(root / "dst_choices", dc4::kDalSegnoAllAgeMesVersion, 4);

    // DSIF Scenario Replay exit loads sce_end.mes (which has NO 'menu' label and transfers to SCE_HM:menu).
    const auto rdir = root / "dsif_replay_end";
    auto build_dsif_mes = [](const std::vector<uint8_t>& body) {
        std::vector<uint8_t> b{0,0,0,0, 0xA1,0xA1,0};
        b.insert(b.end(), body.begin(), body.end());
        b.push_back(0);
        return b;
    };
    auto str_cmd = [](std::vector<uint8_t>& out, uint8_t op, const std::string& s) {
        out.push_back(op); out.insert(out.end(), s.begin(), s.end()); out.push_back(0);
    };
    auto pstr_cmd = [](std::vector<uint8_t>& out, uint8_t op, uint8_t p1, const std::string& s) {
        out.push_back(op); out.push_back(p1); out.insert(out.end(), s.begin(), s.end()); out.push_back(0);
    };
    // sce_end.mes: has NO 'menu' label, jumps straight to SCE_HM:menu.
    std::vector<uint8_t> end_body;
    str_cmd(end_body, 0x4B, "menu");
    pstr_cmd(end_body, 0x3B, 0, "SCE_HM");
    str_cmd(end_body, 0x49, "SCE_HM");
    write(rdir / "MES/sce_end.mes", build_dsif_mes(end_body));
    // SCE_HM.mes: defines label 'menu' and prints text.
    std::vector<uint8_t> hm_body;
    str_cmd(hm_body, 0x45, "menu");
    hm_body.push_back(0x63);
    for (unsigned char c : std::string("REPLAY_MENU")) hm_body.push_back(uint8_t(c - 0x20));
    hm_body.insert(hm_body.end(), {0, 6, 0, 0});
    write(rdir / "MES/SCE_HM.mes", build_dsif_mes(hm_body));
    // Replay scene script that ends naturally after one line.
    std::vector<uint8_t> replay_body;
    replay_body.push_back(0x63);
    for (unsigned char c : std::string("IN_REPLAY")) replay_body.push_back(uint8_t(c - 0x20));
    replay_body.insert(replay_body.end(), {0, 6, 0, 0});
    write(rdir / "MES/fd_cm1221a.mes", build_dsif_mes(replay_body));
    // Trigger ds_replay_active_ via native 0x42(0, "sce_set") callback + jump_to_label("sce_set").
    std::vector<uint8_t> entry_body;
    pstr_cmd(entry_body, 0x42, 0, "sce_set");
    entry_body.push_back(0x63);
    for (unsigned char c : std::string("MENU")) entry_body.push_back(uint8_t(c - 0x20));
    entry_body.insert(entry_body.end(), {0, 6, 0, 0});
    str_cmd(entry_body, 0x45, "sce_set");
    pstr_cmd(entry_body, 0x3B, 0, "fd_cm1221a");
    str_cmd(entry_body, 0x49, "fd_cm1221a");
    // start.mes + MESWIN.CRX + config.mes to verify DSIF replay toolbar buttons (sheet 29 dimmed Q.S/Q.L/Save/Load + enabled Config).
    image(rdir / "GRP/SYSTEM/MESWIN.CRX", 920, 220, [](int x) { return 90 + (x % 120); });
    auto words_cmd = [](std::vector<uint8_t>& out, uint8_t op, int a, int b, int c, int d) {
        out.push_back(op);
        for (int v : {a, b, c, d}) { out.push_back(uint8_t(v)); out.push_back(uint8_t(v >> 8)); }
    };
    std::vector<uint8_t> start_body;
    pstr_cmd(start_body, 0x3C, 0, "SYSTEM\\MESWIN");
    auto add_btn = [&](int x, int sx, const std::string& act) {
        words_cmd(start_body, 0x69, x, 574, x + 28, 602);
        str_cmd(start_body, 0x4E, act);
        words_cmd(start_body, 0x6A, x, 574, sx, 154);
        words_cmd(start_body, 0x6D, 28, 27, 29, 99);
    };
    add_btn(1060, 701, ":qs");
    add_btn(1090, 730, ":ql");
    add_btn(1150, 788, ":ds");
    add_btn(1180, 817, ":dl");
    add_btn(1210, 846, ":option");
    start_body.insert(start_body.end(), {0x19, 6, 0});
    write(rdir / "MES/start.mes", build_dsif_mes(start_body));
    std::vector<uint8_t> cfg_body;
    pstr_cmd(cfg_body, 0x42, 3, "retchk");
    cfg_body.insert(cfg_body.end(), {0x09, 0, 0});
    write(rdir / "MES/config.mes", build_dsif_mes(cfg_body));
    write(rdir / "MES/main.mes", {0,0,0,0, 0xA1,0xA1,0,0});
    write(rdir / "MES/sce_entry.mes", build_dsif_mes(entry_body));
    dc4scene::SceneRunner replay_scene(rdir.string());
    replay_scene.set_use_system_menu(false);
    CHECK(replay_scene.load_ui_script((rdir / "MES/start.mes").string()));
    CHECK(replay_scene.load_script((rdir / "MES/sce_entry.mes").string()));
    replay_scene.advance_to_next_text();
    CHECK(replay_scene.jump_to_label("sce_set"));
    CHECK(replay_scene.advance_to_next_text() && replay_scene.current_line() == "IN_REPLAY");
    CHECK(replay_scene.dalsegno_replay_active());
    // Draw during DSIF replay: Q.S/Q.L/Save/Load must blit dimmed chips from sheet 29 (non-black) and Config (:option) must be enabled!
    replay_scene.draw(-1);
    const auto pixel_nonzero = [&](int x, int y) {
        const size_t off = (size_t(y) * 1280 + x) * 4;
        return replay_scene.frame()[off] > 0 || replay_scene.frame()[off + 1] > 0 || replay_scene.frame()[off + 2] > 0;
    };
    for (int bx : {1074, 1104, 1164, 1194, 1224}) CHECK(pixel_nonzero(bx, 588));
    const auto* opt_hit = replay_scene.hit_test(1224, 588);
    CHECK(opt_hit && *opt_hit == ":option");
    CHECK(replay_scene.open_dalsegno_config());
    CHECK(!replay_scene.dalsegno_replay_active() && replay_scene.dalsegno_back_action() == "retchk");
    CHECK(replay_scene.resume_dalsegno_config());
    CHECK(replay_scene.dalsegno_replay_active() && replay_scene.current_line() == "IN_REPLAY");
    // Natural end of DSIF replay loads sce_end.mes (NOT sc_end.mes) and lands cleanly on SCE_HM:menu!
    CHECK(replay_scene.advance_to_next_text());
    CHECK(replay_scene.last_error().empty() && replay_scene.current_line() == "REPLAY_MENU");
}
void dalsegno_camera_lock_and_effects(const fs::path& root) {
    image(root / "GRP/BST/ame.CRX");
    image(root / "GRP/BST/himari.CRX");
    image(root / "GRP/BG/bg1.CRX", 1280, 720, [](int x) { return 40 + (x % 160); });
    image(root / "GRP/BG/bg2.CRX", 1280, 720, [](int x) { return 120 + (x % 100); });
    Script script;
    const auto bg = [&](const std::string& name) {
        script.bytes.push_back(0x42);
        script.bytes.insert(script.bytes.end(), name.begin(), name.end());
        script.bytes.push_back(0);
    };
    const auto show = [&](int idx, const std::string& s) {
        script.bytes.insert(script.bytes.end(), {0x3D, uint8_t(idx)});
        script.bytes.insert(script.bytes.end(), s.begin(), s.end());
        script.bytes.push_back(0);
    };
    // Mirror ds_1129b_cm.mes lines 2150..2294:
    // Initial 0.78 scale -> 8E(0, 170, -360, -180) BEFORE 7E + 3A + 0E(0,0) ->
    // 7E(100, 524, 288, 17) must be ignored while camera-locked (Pair #1) ->
    // 8A(1) + 8E(1, 100, 0, 0) restores 0.78 in 200ms and KEEPS camera lock ->
    // 7E(100, 524, 288, 17) must still be ignored so Himari stays 0.78 (Pair #2).
    script.slot(1, "BG\\bg1"); bg("BG\\bg1");
    script.words(0x7E, 378, -40, 0, 0);
    script.words(0x7E, -122, -40, 1, 0);
    script.words(0x7E, 78, 494, 298, 16); script.slot(2, "BST\\ame"); show(0, ".");
    script.words(0x7E, 78, 524, 288, 17); script.slot(3, "BST\\himari"); show(1, ".");
    script.words(0x8E, 0, 170, -360, -180);
    script.text("ZOOM1");
    // New non-preserved BG clears lock, then deferred 8E precedes 7E/3A/0E(0,0).
    script.bytes.insert(script.bytes.end(), {0x0E, 32, 0});
    script.slot(1, "BG\\bg1"); bg("BG\\bg1");
    script.words(0x8E, 0, 170, -360, -180);
    script.words(0x7E, 78, 494, 298, 16); script.slot(2, "BST\\ame"); show(0, ".");
    script.words(0x7E, 78, 524, 288, 17); script.slot(3, "BST\\himari"); show(1, ".");
    script.bytes.insert(script.bytes.end(), {0x0E, 0, 0});
    // Must be ignored because 8E locked 0x7E (mode & 0x10).
    script.words(0x7E, 100, 524, 288, 17);
    script.slot(3, "BST\\himari"); show(1, ".");
    script.text("PAIR1");
    // 8A(1) sets 200ms duration for 8E(1, 100, 0, 0); camera lock stays active!
    script.words(0x8A, 1, 0, 0, 0);
    script.words(0x8E, 1, 100, 0, 0);
    script.bytes.insert(script.bytes.end(), {0x0E, 6, 0});
    script.text("HUWAHH");
    // Still locked -> 7E(100) ignored -> Himari stays 0.78!
    script.words(0x7E, 100, 524, 288, 17);
    script.slot(3, "BST\\himari"); show(1, ".");
    script.text("PAIR2");
    // Unlock via bank 3[98] == slot + 1 (2 for slot 1).
    script.words(0x75, 3, 98, 2, 0);
    script.words(0x7E, 90, 524, 288, 17);
    script.words(0x75, 3, 98, 0, 0);
    script.text("OVERRIDE");
    // Non-preserved 42 clears lock; 7E(100) applies again.
    script.slot(1, "BG\\bg2"); bg("BG\\bg2");
    script.words(0x7E, 100, 524, 288, 17);
    script.slot(3, "BST\\himari"); show(1, ".");
    script.text("UNLOCKED");
    // Slow zoom (8A 6 = 1200ms) keeps gliding across dialogue advance without snapping.
    script.words(0x8A, 6, 0, 0, 0);
    script.words(0x8E, 1, 160, -100, 80);
    script.text("SLOW1");
    script.text("SLOW2");
    // Sprite reaction 0E 52,1 (hop), dialogue @bt1 bounce, white flash 0E 3,0, and 0E 2,0 fade-to-black -> 0E 0,0 fade-in.
    script.slot(2, "BST\\ame"); show(0, ".");
    script.bytes.insert(script.bytes.end(), {0x0E, 52, 1});
    script.text("HOP");
    script.text("@bt1BOUNCE");
    script.bytes.insert(script.bytes.end(), {0x0E, 3, 0});
    script.text("FLASH");
    script.bytes.insert(script.bytes.end(), {0x0E, 2, 0, 0x0E, 32, 0});
    script.slot(1, "BG\\bg1"); bg("BG\\bg1");
    script.bytes.insert(script.bytes.end(), {0x0E, 0, 0});
    script.text("AFTER_FADE");
    script.save(root);

    dc4scene::SceneRunner scene(root.string());
    start(scene, root, true);
    scene.set_variable(99, 10, 1);
    scene.set_message_visible(false);
    // ZOOM1: Himari zoomed to 1.52 (floor(170 * 0.78 * 1.15) / 100).
    CHECK(near(scene.sprite(1).scale, 1.52));
    // Deferred 8E + 0E(0,0) transition wait, then PAIR1 keeps Himari zoomed at 1.52!
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    scene.update(1000);
    CHECK(scene.advance_to_next_text() && scene.current_line() == "PAIR1");
    CHECK(near(scene.sprite(1).scale, 1.52));
    // HUWAHH: 8A(1) -> 200ms zoom-out (at 100ms halfway, at 200ms done!) + 0E 6,0 screen shake!
    CHECK(scene.advance_to_next_text() && scene.current_line() == "HUWAHH");
    CHECK(scene.animating());
    scene.update(100);
    CHECK(scene.sprite(1).scale > 0.85 && scene.sprite(1).scale < 1.45);
    scene.update(100);
    CHECK(near(scene.sprite(1).scale, 0.78));
    // Capture & restore state AFTER zoom-out completed (ds_camera_layers_ empty, ds_camera_locked_ true!).
    std::vector<uint8_t> saved;
    std::string err;
    CHECK(scene.capture_state(&saved, &err));
    CHECK(saved[8] == 16);
    CHECK(scene.restore_state(saved, &err));
    // PAIR2: 7E(100) is STILL ignored -> Himari stays 0.78!
    CHECK(scene.advance_to_next_text() && scene.current_line() == "PAIR2");
    CHECK(near(scene.sprite(1).scale, 0.78));
    // OVERRIDE via bank 3[98] == 2 allows 7E(90).
    CHECK(scene.advance_to_next_text() && scene.current_line() == "OVERRIDE");
    CHECK(near(scene.sprite(1).scale, 0.90));
    // Non-preserved BG unlocks 7E(100).
    CHECK(scene.advance_to_next_text() && scene.current_line() == "UNLOCKED");
    CHECK(near(scene.sprite(1).scale, 1.00));
    // SLOW1 -> SLOW2: 1200ms zoom continues smoothly across dialogue advance without snapping!
    CHECK(scene.advance_to_next_text() && scene.current_line() == "SLOW1");
    scene.update(300);
    const float mid_slow = scene.sprite(1).scale;
    CHECK(mid_slow > 1.05f && mid_slow < 1.80f);
    CHECK(scene.advance_to_next_text() && scene.current_line() == "SLOW2");
    CHECK(near(scene.sprite(1).scale, mid_slow));
    scene.update(950);
    CHECK(!scene.animating());
    // HOP (0E 52,1) moves Ame up then returns.
    CHECK(scene.advance_to_next_text() && scene.current_line() == "HOP");
    CHECK(scene.sprite(0).moving());
    scene.update(67);
    CHECK(scene.sprite(0).position(1) < scene.sprite(0).cur_y);
    scene.finish_animations();
    // @bt1 dialogue bounce animates Ame during dialogue.
    CHECK(scene.advance_to_next_text());
    scene.update(50);
    CHECK(scene.sprite(0).moving());
    scene.finish_animations();
    // FLASH (0E 3,0) brightens frame while active.
    scene.draw(-1);
    const auto before_flash = scene.frame();
    CHECK(scene.advance_to_next_text() && scene.current_line() == "FLASH");
    scene.update(20); scene.draw(-1);
    CHECK(scene.frame()[0] > before_flash[0]);
    scene.update(250);
    // 0E 2,0 fades out to black (~333ms), then 0E 0,0 fades in from black!
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    scene.update(350); scene.draw(-1);
    CHECK(scene.frame()[(360 * 1280 + 640) * 4] == 0);
    CHECK(!scene.advance_to_next_text() && scene.waiting_for_time());
    scene.update(1000);
    CHECK(scene.advance_to_next_text() && scene.current_line() == "AFTER_FADE");
}
}
int main(int argc, char** argv) {
    const auto root = fs::temp_directory_path() / ("dalsegno-motion-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (argc == 3 && std::string(argv[1]) == "--wipes") {
        real_wipes(argv[2],root / "wipes");
    } else if (argc > 1) {
        const auto captures = argc > 2 ? fs::path(argv[2]) : root / "real";
        real_camera(argv[1], captures);
    } else { sprites(root / "sprites"); camera(root / "camera"); lens(root / "lens"); masked_transitions(root / "wipes"); screen_petals(root / "petals"); dsif_effects_and_motion(root / "dsif"); dalsegno_and_dsif_choices(root / "choices"); dalsegno_camera_lock_and_effects(root / "ds_lock_fx"); }
    fs::remove_all(root);
    return failures ? 1 : 0;
}
