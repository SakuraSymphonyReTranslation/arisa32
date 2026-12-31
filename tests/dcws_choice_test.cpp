#include "arisa32/resource.h"
#include "arisa32/scene.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace {
int failures = 0;
void check(bool ok, const char* expression, int line) {
    if (ok) return;
    std::cerr << line << ": " << expression << '\n';
    ++failures;
}
#define CHECK(value) check(bool(value), #value, __LINE__)

struct TemporaryDirectory {
    const fs::path parent = fs::weakly_canonical(fs::temp_directory_path());
    const fs::path path = parent / ("arisa32-dcws-choices-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TemporaryDirectory() {
        if (!fs::create_directory(path)) throw std::runtime_error("Temporary directory already exists");
    }
    ~TemporaryDirectory() {
        std::error_code error;
        const auto resolved = fs::weakly_canonical(path, error);
        if (error || resolved.parent_path() != parent) return;
        fs::remove_all(resolved, error);
        if (error) std::cerr << "Cannot remove fixture directory: " << error.message() << '\n';
    }
};

struct Title {
    uint16_t version;
    uint8_t dialogue, choice, caption, label;
    bool xor_text = false;
};
constexpr Title white_season{0x656C, 0x4F, 0x47, 0x50, 0x38};
constexpr Title summer_vacation{0x636C, 0x4F, 0x47, 0x50, 0x38};
constexpr Title after_seasons{0x4E69, 0x4C, 0x44, 0x4D, 0x35};
constexpr Title plus_communication{0x2163, 0x4C, 0x45, 0x4D, 0x32, true};

std::string script_caption(std::string value, const Title& title) {
    if (!title.xor_text) std::replace(value.begin(), value.end(), ' ', '\x7F');
    return value;
}
struct Script {
    Title title;
    std::vector<uint8_t> bytes;
    explicit Script(const Title& profile) : title(profile),
        bytes{0, 0, 0, 0, uint8_t(profile.version), uint8_t(profile.version >> 8)} {}
    void pair(uint8_t op, uint8_t first = 0, uint8_t second = 0) {
        bytes.insert(bytes.end(), {op, first, second});
    }
    void string(uint8_t op, const std::string& value, bool encoded = false) {
        bytes.push_back(op);
        for (unsigned char ch : value) {
            bytes.push_back(!encoded ? ch : title.xor_text ? uint8_t(ch ^ 0xFF) : uint8_t(ch - 0x20));
        }
        bytes.push_back(0);
    }
    void text(uint8_t op, const std::string& value) { string(op, script_caption(value, title), true); }
    void end() {
        bytes.push_back(0);
        if (!title.xor_text) bytes.insert(bytes.end(), {0, 0});
    }
};
void write_file(const fs::path& path, const std::vector<uint8_t>& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    if (!out) throw std::runtime_error("Cannot write choice fixture");
}

struct Fixture {
    fs::path root;
    dc4scene::FontRenderer* font;
    dc4::Language language = dc4::Language::Japanese;
    std::unique_ptr<dc4scene::SceneRunner> load(const std::vector<std::string>& captions,
                                             const Title& title = white_season) {
        Script ui(title);
        ui.pair(0x08);
        ui.end();
        const auto ui_path = root / "MES" / ("ui-" + std::to_string(title.version) + ".mes");
        write_file(ui_path, ui.bytes);
        Script script(title);
        script.text(title.dialogue, "QUESTION");
        script.pair(0x08, 1);
        for (size_t i = 0; i < captions.size(); ++i) {
            script.string(title.choice, "branch" + std::to_string(i));
            script.text(title.caption, captions[i]);
        }
        script.pair(0x09);
        for (size_t i = 0; i < captions.size(); ++i) {
            script.string(title.label, "branch" + std::to_string(i));
            script.text(title.dialogue, "BRANCH" + std::to_string(i));
        }
        script.end();
        const auto path = root / "MES" / ("choices-" + std::to_string(title.version) + ".mes");
        write_file(path, script.bytes);
        CHECK(dc4::configure_resources(root.u8string(), {}, "utf-8"));
        dc4::set_language(language);
        auto scene = std::make_unique<dc4scene::SceneRunner>(root.u8string());
        scene->set_font(font);
        CHECK(scene->load_ui_script(ui_path.u8string()));
        CHECK(scene->load_script(path.u8string()));
        CHECK(scene->advance_to_next_text());
        CHECK(scene->current_line() == "QUESTION");
        CHECK(!scene->advance_to_next_text());
        CHECK(scene->waiting_for_choice());
        CHECK(scene->choices().size() == captions.size());
        scene->set_message_visible(false);
        scene->set_wait_marker(false);
        CHECK(dc4::get_language() == language);
        return scene;
    }
    std::vector<uint8_t> frame(dc4scene::SceneRunner& scene) {
        scene.draw(-1);
        return scene.frame();
    }
};

void original_choices(const dc4scene::SceneRunner& scene, const std::vector<std::string>& captions) {
    CHECK(scene.choices().size() == captions.size());
    for (size_t i = 0; i < std::min(scene.choices().size(), captions.size()); ++i) {
        CHECK(scene.choices()[i].text == script_caption(captions[i], white_season));
        CHECK(scene.choices()[i].label == "branch" + std::to_string(i));
    }
}

void markers(Fixture& fixture) {
    const std::vector<std::string> captions{
        u8"Cepat　pulang　saja　lah...", u8"Melamun　sebentar.",
        u8"さっさと帰ろう……。", u8"しばらくぼうっとする。"
    };
    for (const auto& caption : captions) {
        auto plain = fixture.load({caption});
        const auto actual = fixture.frame(*plain);
        original_choices(*plain, {caption});
        CHECK(plain->current_line() == "QUESTION");
        CHECK(fixture.frame(*plain) == actual);
        auto reference = fixture.load({u8"○ " + caption}, summer_vacation);
        CHECK(actual == fixture.frame(*reference));
        auto unmarked = fixture.load({caption}, summer_vacation);
        CHECK(actual != fixture.frame(*unmarked));
        auto marked = fixture.load({u8"○ " + caption});
        CHECK(actual == fixture.frame(*marked));
        marked->set_font(nullptr);
        CHECK(actual != fixture.frame(*marked));
    }
    const std::vector<std::string> prefixes{"", " ", "\t\r\n", u8"　 "};
    for (const auto& prefix : prefixes) {
        const std::string caption = u8"Cepat　pulang　saja　lah...";
        auto plain = fixture.load({prefix + caption});
        auto reference = fixture.load({prefix + u8"○ " + caption}, summer_vacation);
        CHECK(fixture.frame(*plain) == fixture.frame(*reference));
        for (const std::string marker : {u8"○", u8"○ ", u8"○　"}) {
            auto marked = fixture.load({prefix + marker + caption});
            auto expected = fixture.load({prefix + marker + caption}, summer_vacation);
            CHECK(fixture.frame(*marked) == fixture.frame(*expected));
        }
    }
}

void empty_and_other_titles(Fixture& fixture) {
    for (const std::string caption : {"", " ", "\t\r\n", u8"　 "}) {
        auto scene = fixture.load({caption});
        auto reference = fixture.load({caption}, summer_vacation);
        CHECK(fixture.frame(*scene) == fixture.frame(*reference));
        original_choices(*scene, {caption});
    }
    for (const auto title : {summer_vacation, after_seasons, plus_communication}) {
        auto plain = fixture.load({"Choice"}, title);
        auto marked = fixture.load({u8"○ Choice"}, title);
        CHECK(fixture.frame(*plain) != fixture.frame(*marked));
    }
}

void interactions(Fixture& fixture) {
    const std::vector<std::string> captions{u8"Cepat　pulang　saja　lah...", u8"Melamun　sebentar."};
    auto scene = fixture.load(captions);
    std::vector<uint8_t> state;
    CHECK(scene->capture_state(&state));
    const auto normal = fixture.frame(*scene);
    original_choices(*scene, captions);
    CHECK(!scene->choose(captions.size()));
    for (size_t i = 0; i < captions.size(); ++i) {
        const int y = int(std::lround((200 + i * 56) * 1.2)) + 24;
        CHECK(scene->choice_at(400, y) == int(i));
        CHECK(scene->choose(i));
        CHECK(scene->advance_to_next_text());
        CHECK(scene->current_line() == "BRANCH" + std::to_string(i));
        CHECK(scene->restore_state(state));
        CHECK(scene->waiting_for_choice());
        CHECK(fixture.frame(*scene) == normal);
        original_choices(*scene, captions);
    }
}
}

int main() {
    fs::path root;
    try {
        {
            TemporaryDirectory temporary;
            root = temporary.path;
            const auto fonts = fs::path(__FILE__).parent_path().parent_path() /
                "android/app/src/main/assets/fonts";
            for (const char* name : {"MSGOTHIC.TTC", "PretendardJP-Bold.ttf"}) {
                dc4scene::FontRenderer font;
                CHECK(font.load((fonts / name).u8string(), 0, 22, false));
                Fixture fixture{root, &font};
                for (const auto language : {dc4::Language::Japanese, dc4::Language::Indonesian, dc4::Language::English}) {
                    fixture.language = language;
                    markers(fixture);
                    empty_and_other_titles(fixture);
                    interactions(fixture);
                }
                std::cout << "Checked White Season choices with " << name << '\n';
            }
            dc4::configure_resources({});
            dc4::set_language(dc4::Language::Japanese);
        }
        CHECK(!fs::exists(root));
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        ++failures;
    }
    std::cout << "White Season choice checks: " << failures << " failure(s)\n";
    return failures ? 1 : 0;
}
