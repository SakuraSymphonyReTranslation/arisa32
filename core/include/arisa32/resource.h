#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace dc4 {
enum class Language {
    Japanese = 0,
    Indonesian = 1,
    English = 2
};

// Configure only while no engine is executing. Overlays replace GRP/MES/MOVIE
// resources individually; everything else, including saves, keeps its path.
bool configure_resources(const std::string& base, const std::string& overlay = {},
                         const std::string& text_encoding = "windows-31j");
std::string resolve_asset(const std::string& path);
std::string resolve_original_asset(const std::string& directory, const std::string& relative);
bool asset_exists(const std::string& path);
bool read_asset(const std::string& path, std::vector<uint8_t>* bytes);
// Title tables read the base and the patch separately, even with an active overlay.
bool read_asset_exact(const std::string& path, std::vector<uint8_t>* bytes);
bool prefers_utf8_text();
bool decode_utf8(const std::string& bytes, std::u16string* text);

void set_language(Language lang);
Language get_language();
bool is_latin();
std::string translate_ui(const std::string& text);
std::u16string translate_ui(const std::u16string& text);
int romanized_face_id(const std::u16string& name);

// Modular game & cutscene detection for Da Capo 4 & Da Capo 4 Plus Harmony
bool is_dc4_or_dc4ph_game(const std::string& data_dir);
bool is_dc2pc_game(const std::string& data_dir);
bool is_dcpc_game(const std::string& data_dir);
bool is_dcws_game(const std::string& data_dir);
bool is_dcsv_game(const std::string& data_dir);
bool is_dcas_game(const std::string& data_dir);
bool is_dc1_fandisk_game(const std::string& data_dir);
bool is_dc1_game(const std::string& data_dir);
bool is_dc2fl_game(const std::string& data_dir);
bool is_dc2sc_game(const std::string& data_dir);
bool is_dalsegno_game(const std::string& data_dir);
bool is_dalsegno_in_future_game(const std::string& data_dir);
uint32_t dalsegno_game_version(const std::string& data_dir);
uint32_t dc3_game_version(const std::string& data_dir);
bool is_dc3pp_game(const std::string& data_dir);
bool is_dc3wy_game(const std::string& data_dir);
bool is_dc3dd_game(const std::string& data_dir);
bool is_dc3_game(const std::string& data_dir);
bool is_kotori_song_movie(const std::string& asset);
}  // namespace dc4

