#pragma once
#include "arisa32/crx.h"
#include "arisa32/resource.h"
#include "arisa32/asset_input.h"
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace dc4ui {
inline std::vector<uint8_t> load_circle_particle_sheet(const std::string& data, const char* name) {
    dc4::AssetInput file(dc4::resolve_asset(data + "/GRP/SYSTEM/" + name), std::ios::binary);
    if (!file) return {};
    const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
    std::vector<uint8_t> rgba;
    dc4::CrxInfo info;
    if (!dc4::crx_decode(bytes.data(), bytes.size(), &rgba, &info) || info.width != 800 || info.height != 32)
        return {};
    return rgba;
}

inline std::vector<uint8_t> dc2dm_title_particle_sheet(const std::string& data) {
    return load_circle_particle_sheet(data, "EFF.CRX");
}

inline std::vector<uint8_t> dc3wy_break_particle_sheet(const std::string& data) {
    auto sheet = load_circle_particle_sheet(data, "EFFBREAK.CRX");
    if (!sheet.empty()) return sheet;
    return load_circle_particle_sheet(data, "EFF.CRX");
}
} // namespace dc4ui
