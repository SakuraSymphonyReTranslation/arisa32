#include "arisa32/mesvm.h"
#include "arisa32/scene.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace {
int failures = 0;
void check(bool value, const char* expression, int line) {
    if (value) return;
    std::cerr << line << " failed " << expression << '\n';
    ++failures;
}
#define CHECK(value) check(bool(value), #value, __LINE__)

struct TempDirectory {
    fs::path path;
    TempDirectory() {
        const auto seed = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int i = 0; i < 100; ++i) {
            path = fs::temp_directory_path() /
                ("arisa32-strict-test-" + std::to_string(seed) + "-" + std::to_string(i));
            if (fs::create_directory(path)) return;
        }
        throw std::runtime_error("cannot create strict opcode test directory");
    }
    ~TempDirectory() { std::error_code error; fs::remove_all(path, error); }
};

struct Script {
    std::vector<uint8_t> bytes;
    bool classic;
    explicit Script(uint16_t version = 0xAAB6, bool classic_table = false)
        : classic(classic_table) {
        bytes = classic ? std::vector<uint8_t>{1,0,0,0,2,0,0,0}
                        : std::vector<uint8_t>{1,0,0,0,3,0,0,0,0,0};
        word(version);
        if (!classic) bytes.push_back(0);
    }
    void word(uint16_t value) { bytes.push_back(uint8_t(value)); bytes.push_back(uint8_t(value >> 8)); }
    void pair(uint8_t op, uint8_t a, uint8_t b) {
        bytes.insert(bytes.end(), {op, a, b});
    }
    void words(uint8_t op, uint16_t a, uint16_t b, uint16_t c, uint16_t d) {
        bytes.push_back(op); word(a); word(b); word(c); word(d);
    }
    void string(uint8_t op, const std::string& value) {
        bytes.push_back(op); bytes.insert(bytes.end(), value.begin(), value.end()); bytes.push_back(0);
    }
    void message(const std::string& value, uint8_t op = 0x6B) {
        bytes.push_back(op);
        for (unsigned char ch : value) bytes.push_back(uint8_t(ch - 0x20));
        bytes.push_back(0);
    }
    void end() { if (classic) pair(0, 0, 0); else bytes.push_back(0); }
    void write(const fs::path& path) const {
        fs::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        if (!out) throw std::runtime_error("cannot write synthetic MES");
    }
};

Script unknown_script() {
    Script script;
    script.words(0xFE, 0, 0, 0, 0);
    script.words(0x82, 0, 0, 1, 0);
    script.message("AFTER_UNKNOWN"); script.end();
    return script;
}

void expect_fault(const dc4scene::SceneRunner& scene, const std::string& name,
                  const std::string& opcode, const std::string& selector = {}) {
    CHECK(scene.scene_ended());
    CHECK(scene.last_error().find(name) != std::string::npos);
    CHECK(scene.last_error().find("PC 0x3") != std::string::npos);
    CHECK(scene.last_error().find("opcode 0x" + opcode) != std::string::npos);
    if (!selector.empty()) CHECK(scene.last_error().find(selector) != std::string::npos);
}

void strict_and_default(const fs::path& root) {
    const auto path = root / "MES/unknown.mes";
    unknown_script().write(path);
    dc4scene::SceneRunner normal(root.string());
    CHECK(normal.load_script(path.string()));
    CHECK(normal.advance_to_next_text());
    CHECK(normal.current_line() == "AFTER_UNKNOWN");
    CHECK(normal.variable(0, 0) == 1);
    CHECK(normal.last_error().empty());
    for (bool explicit_disable : {false, true}) {
        dc4scene::SceneRunner strict(root.string());
        strict.set_strict_opcodes(true);
        if (explicit_disable) strict.set_strict_opcodes(false);
        CHECK(strict.load_script(path.string()));
        CHECK(strict.advance_to_next_text() == explicit_disable);
        if (explicit_disable) { CHECK(strict.last_error().empty()); continue; }
        expect_fault(strict, "unknown.mes", "fe");
        CHECK(strict.variable(0, 0) == 0);
        const auto error = strict.last_error();
        CHECK(!strict.advance_to_next_text()); CHECK(strict.last_error() == error);
        CHECK(strict.load_script(path.string()));
        CHECK(!strict.advance_to_next_text()); expect_fault(strict, "unknown.mes", "fe");
    }
}

void selectors(const fs::path& root) {
    struct Case { uint8_t op; uint16_t a, b, c, d; bool pair; const char* selector; };
    const Case cases[] = {
        {0x1E, 254, 0, 0, 0, true, "p1=0xfe"},
        {0xAB, 254, 0, 0, 0, false, "words[0]=0xfe"},
        {0xAF, 0, 0, 0, 254, false, "words[3]=0xfe"},
        {0x9D, 254, 100, 0, 0, false, "words[0]=0xfe"},
        {0x28, 254, 0, 0, 0, true, "p1=0xfe"},
        {0x38, 254, 1, 0, 0, true, "p1=0xfe"},
    };
    for (const auto& item : cases) {
        Script script;
        if (item.pair) script.pair(item.op, uint8_t(item.a), uint8_t(item.b));
        else script.words(item.op, item.a, item.b, item.c, item.d);
        script.message("AFTER_SELECTOR"); script.end();
        const auto path = root / "MES/selector.mes"; script.write(path);
        dc4scene::SceneRunner normal(root.string());
        CHECK(normal.load_script(path.string())); CHECK(normal.advance_to_next_text());
        CHECK(normal.last_error().empty());
        dc4scene::SceneRunner strict(root.string()); strict.set_strict_opcodes(true);
        CHECK(strict.load_script(path.string())); CHECK(!strict.advance_to_next_text());
        CHECK(strict.last_error().find(item.selector) != std::string::npos);
        CHECK(strict.last_error().find("selector.mes") != std::string::npos);
    }
}

void transfers_and_skipped_code(const fs::path& root) {
    Script first; first.string(0x4F, "unknown"); first.end();
    const auto path = root / "MES/transfer.mes"; first.write(path);
    dc4scene::SceneRunner strict(root.string()); strict.set_strict_opcodes(true);
    CHECK(strict.load_script(path.string())); CHECK(!strict.advance_to_next_text());
    expect_fault(strict, "unknown.mes", "fe");
    Script skipped; skipped.string(0x54, "safe"); skipped.words(0xFE, 0, 0, 0, 0);
    skipped.string(0x4B, "safe"); skipped.message("SAFE"); skipped.end();
    const auto skip_path = root / "MES/skipped.mes"; skipped.write(skip_path);
    CHECK(strict.load_script(skip_path.string())); CHECK(strict.advance_to_next_text());
    CHECK(strict.current_line() == "SAFE"); CHECK(strict.last_error().empty());
}

void known_commands_and_saves(const fs::path& root) {
    Script script;
    script.pair(0x09, 0, 0); script.pair(0x15, 1, 0); script.pair(0x1E, 9, 0);
    script.message("SAVE_HERE"); script.words(0xFE, 0, 0, 0, 0); script.message("END"); script.end();
    const auto path = root / "MES/save.mes"; script.write(path);
    dc4scene::SceneRunner normal(root.string());
    dc4scene::SceneRunner strict(root.string()); strict.set_strict_opcodes(true);
    std::vector<uint8_t> normal_bytes, strict_bytes;
    for (auto* scene : {&normal, &strict}) {
        scene->set_animation_enabled(false);
        CHECK(scene->load_script(path.string())); CHECK(scene->advance_to_next_text());
        CHECK(scene->current_line() == "SAVE_HERE"); CHECK(scene->last_error().empty());
    }
    CHECK(normal.capture_state(&normal_bytes)); CHECK(strict.capture_state(&strict_bytes));
    CHECK(normal_bytes == strict_bytes);
    CHECK(normal.restore_state(strict_bytes)); CHECK(normal.advance_to_next_text());
    CHECK(strict.restore_state(normal_bytes)); CHECK(!strict.advance_to_next_text());
    CHECK(strict.last_error().find("opcode 0xfe") != std::string::npos);
}

void legacy_raw_commands(const fs::path& root) {
    const auto data = root / "dcas";
    Script script(dc4::kDcasMesVersion, true); script.pair(0x07, 0, 0);
    script.words(0xF9, 0, 0, 0, 0); script.end();
    const auto path = data / "MES/legacy.mes"; script.write(path); script.write(data / "MES/start.mes");
    dc4scene::SceneRunner normal(data.string());
    CHECK(normal.load_script(path.string())); CHECK(!normal.advance_to_next_text());
    CHECK(normal.last_error().empty());
    dc4scene::SceneRunner strict(data.string()); strict.set_strict_opcodes(true);
    CHECK(strict.load_script(path.string())); CHECK(!strict.advance_to_next_text());
    CHECK(strict.last_error().find("opcode 0xf9") != std::string::npos);
    CHECK(strict.last_error().find("PC 0x5") != std::string::npos);
}

void deferred_commands(const fs::path& root) {
    Script script; script.words(0xB0, 0, 0, 0, 0);
    script.words(0xFE, 0, 0, 0, 0); script.words(0xAB, 254, 0, 0, 0);
    script.words(0x8B, 17, 0, 0, 0x21); script.words(0xB0, 0, 0, 0, 0);
    script.message("@cmd1LINE"); script.end();
    const auto path = root / "MES/deferred.mes"; script.write(path);
    dc4scene::SceneRunner normal(root.string());
    CHECK(normal.load_script(path.string())); CHECK(normal.advance_to_next_text());
    CHECK(normal.sprite(1).priority == 17); CHECK(normal.last_error().empty());
    dc4scene::SceneRunner strict(root.string()); strict.set_strict_opcodes(true);
    CHECK(strict.load_script(path.string())); CHECK(!strict.advance_to_next_text());
    CHECK(strict.scene_ended());
    CHECK(strict.last_error().find("deferred.mes") != std::string::npos);
    if (strict.last_error().find("opcode 0xfe") == std::string::npos)
        std::cerr << "Deferred diagnostic " << strict.last_error() << '\n';
    CHECK(strict.last_error().find("opcode 0xfe") != std::string::npos);
    CHECK(strict.last_error().find("PC 0xc") != std::string::npos);
    CHECK(strict.sprite(1).priority == 50);
}

void vm_selector_diagnostics() {
    for (uint8_t opcode : {0x82, 0x86}) {
        dc4::MesFile file; file.version = 0xAAB6;
        file.code = {0xB6,0xAA,0,opcode,0,0,0,0,1,0,126,0,0};
        dc4::MesCommand command;
        dc4::MesVm vm(file);
        CHECK(!vm.next(&command));
        const std::string operation = opcode == 0x82 ? "assignment" : "comparison";
        CHECK(vm.error() == "unsupported " + operation + " operator at MES offset 0x3");
        vm.set_strict_opcodes(true); vm.reset(); CHECK(vm.bind(file)); CHECK(!vm.next(&command));
        const std::string byte = opcode == 0x82 ? "82" : "86";
        CHECK(vm.error().find("opcode 0x" + byte) != std::string::npos);
        CHECK(vm.error().find("selector 0x7e") != std::string::npos);
    }
}

void cli_fixtures(const fs::path& root) {
    fs::create_directories(root / "GRP");
    for (const auto& name : {"main", "config", "music"}) {
        Script menu; menu.string(0x4B, name); menu.pair(0x0B, 0, 0); menu.end();
        menu.write(root / "MES" / (std::string(name) + ".mes"));
    }
    std::vector<uint8_t> names(244, 0); names[0] = 7;
    {
        std::ofstream out(root / "GRP/NAMES.DAT", std::ios::binary);
        out.write(reinterpret_cast<const char*>(names.data()), std::streamsize(names.size()));
        if (!out) throw std::runtime_error("cannot write synthetic catalogue");
    }
    // Literal-only 8x8 grey CRX images satisfy menu startup without game artwork.
    std::vector<uint8_t> image{'C','R','X','G',0,0,0,0,8,0,8,0,1,0,0,0,0,0,0,0};
    for (int i = 0; i < 24; ++i) {
        image.push_back(255); image.insert(image.end(), 8, 100);
    }
    fs::create_directories(root / "GRP/system");
    for (const auto& name : {"titleback02", "titlechip01", "configback01", "configchip01", "exchip"}) {
        std::ofstream out(root / "GRP/system" / (std::string(name) + ".crx"), std::ios::binary);
        out.write(reinterpret_cast<const char*>(image.data()), std::streamsize(image.size()));
        if (!out) throw std::runtime_error("cannot write synthetic menu image");
    }
    Script safe; safe.message("SAFE"); safe.end();
    safe.write(root / "MES/start.mes"); safe.write(root / "MES/win_size.mes");
    safe.write(root / "MES/dc4_start.mes");
    safe.write(root / "MES/safe.mes"); unknown_script().write(root / "MES/unknown.mes");
    Script selector; selector.pair(0x1E, 254, 0); selector.message("AFTER"); selector.end();
    selector.write(root / "MES/selector.mes");
    Script first; first.string(0x4F, "unknown"); first.end(); first.write(root / "MES/transfer.mes");
}
}

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string(argv[1]) == "--fixtures") { cli_fixtures(argv[2]); return 0; }
        TempDirectory temp;
        cli_fixtures(temp.path);
        strict_and_default(temp.path); selectors(temp.path);
        transfers_and_skipped_code(temp.path); known_commands_and_saves(temp.path);
        legacy_raw_commands(temp.path); deferred_commands(temp.path); vm_selector_diagnostics();
        if (!failures) std::cout << "Strict opcode tests passed\n";
        return failures ? 1 : 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
