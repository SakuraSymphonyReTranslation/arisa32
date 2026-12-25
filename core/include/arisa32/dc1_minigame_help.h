#pragma once

#include "arisa32/resource.h"

namespace dc4scene {

enum class Dc1HelpLang {
    Id,
    En,
    Jp,
};

inline bool dc1_help_is_indo_patch() {
    return dc4::get_language() == dc4::Language::Indonesian;
}

inline bool dc1_help_is_jp_mode() {
    return dc4::get_language() == dc4::Language::Japanese;
}

// Indonesian patch exposes Bahasa Indonesia + English toggle.
// English patch is strictly English only (no toggle).
// Raw Japanese mode keeps native JP sheets where available, with an EN toggle.
inline bool dc1_help_has_toggle(bool has_native_jp = false) {
    if (dc1_help_is_indo_patch()) return true;
    return dc1_help_is_jp_mode() && has_native_jp;
}

inline Dc1HelpLang dc1_help_initial_lang(bool has_native_jp = false) {
    switch (dc4::get_language()) {
    case dc4::Language::Indonesian: return Dc1HelpLang::Id;
    case dc4::Language::English:    return Dc1HelpLang::En;
    case dc4::Language::Japanese:   return has_native_jp ? Dc1HelpLang::Jp : Dc1HelpLang::En;
    }
    return Dc1HelpLang::En;
}

inline Dc1HelpLang dc1_help_toggle_lang(Dc1HelpLang cur, bool has_native_jp = false) {
    if (dc1_help_is_indo_patch()) {
        return (cur == Dc1HelpLang::Id) ? Dc1HelpLang::En : Dc1HelpLang::Id;
    }
    if (dc1_help_is_jp_mode() && has_native_jp) {
        return (cur == Dc1HelpLang::Jp) ? Dc1HelpLang::En : Dc1HelpLang::Jp;
    }
    return Dc1HelpLang::En;
}

inline const char* dc1_help_margin_label() {
    return dc1_help_is_indo_patch() ? "BANTUAN" : "HELP";
}

inline const char* dc1_help_pause_label() {
    return dc1_help_is_indo_patch() ? "CARA MAIN (ID / EN)" : "HOW TO PLAY";
}

inline const char* dc1_help_toggle_label(Dc1HelpLang cur) {
    switch (cur) {
    case Dc1HelpLang::Id: return "ENGLISH";
    case Dc1HelpLang::Jp: return "ENGLISH";
    case Dc1HelpLang::En: return dc1_help_is_indo_patch() ? "INDONESIA" : "JP ORIGINAL";
    }
    return "ENGLISH";
}

inline const char* dc1_help_close_label(Dc1HelpLang cur, bool return_to_play) {
    if (cur == Dc1HelpLang::Id) return return_to_play ? "KEMBALI" : "TUTUP";
    return return_to_play ? "BACK TO GAME" : "CLOSE";
}

inline const char* dc1_help_next_label(Dc1HelpLang cur, int page) {
    if (cur == Dc1HelpLang::Id) return page == 0 ? "LANJUT >>" : "<< SEBELUM";
    return page == 0 ? "NEXT >>" : "<< PREV";
}

} // namespace dc4scene
