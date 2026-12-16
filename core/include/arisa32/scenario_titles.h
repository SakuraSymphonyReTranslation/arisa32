#pragma once

#include <map>
#include <string>

namespace dc4 {

// Extracts scenario script stem (lowercase, e.g. "wy_8_0711_f1_smm") -> raw
// caption bytes (in the script's encoding, stripped of @s and diamond markers)
// from any sce_*.mes files inside an active patch overlay directory.
std::map<std::string, std::string> extract_overlay_scenario_titles(const std::string& overlay_dir);

}  // namespace dc4
