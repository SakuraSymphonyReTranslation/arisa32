#pragma once

#include "arisa32/resource.h"

#include <cstdint>
#include <string>

namespace dc4scene {

enum class Dc1HelpLang {
    Id,
    En,
    Jp,
};

// Decodes UTF-8 (Japanese, English, Indonesian, ASCII) to UTF-16 for FontRenderer.
inline std::u16string dc1_utf8_to_u16(const std::string& s) {
    std::u16string out;
    out.reserve(s.size());
    size_t i = 0;
    while (i < s.size()) {
        const uint8_t c = uint8_t(s[i]);
        if (c < 0x80) {
            out.push_back(char16_t(c));
            ++i;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) {
            const uint32_t cp = ((c & 0x1Fu) << 6) | (uint8_t(s[i + 1]) & 0x3Fu);
            out.push_back(char16_t(cp));
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
            const uint32_t cp = ((c & 0x0Fu) << 12) |
                                ((uint8_t(s[i + 1]) & 0x3Fu) << 6) |
                                (uint8_t(s[i + 2]) & 0x3Fu);
            out.push_back(char16_t(cp));
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
            uint32_t cp = ((c & 0x07u) << 18) |
                          ((uint8_t(s[i + 1]) & 0x3Fu) << 12) |
                          ((uint8_t(s[i + 2]) & 0x3Fu) << 6) |
                          (uint8_t(s[i + 3]) & 0x3Fu);
            cp -= 0x10000u;
            out.push_back(char16_t(0xD800u + (cp >> 10)));
            out.push_back(char16_t(0xDC00u + (cp & 0x3FFu)));
            i += 4;
        } else {
            ++i;
        }
    }
    return out;
}

inline bool dc1_help_is_indo_patch() {
    return dc4::get_language() == dc4::Language::Indonesian;
}

inline bool dc1_help_is_jp_mode() {
    return dc4::get_language() == dc4::Language::Japanese;
}

// Selects UI string strictly matching the active patch language (Raw JP / EN / ID).
inline const char* dc1_tr(const char* jp, const char* en, const char* id) {
    switch (dc4::get_language()) {
    case dc4::Language::Japanese:   return jp;
    case dc4::Language::Indonesian: return id;
    case dc4::Language::English:    return en;
    }
    return en;
}

// Selects Help text for the currently displayed Help language (JP / EN / ID).
inline const char* dc1_help_tr(Dc1HelpLang lang, const char* jp, const char* en, const char* id) {
    switch (lang) {
    case Dc1HelpLang::Jp: return jp;
    case Dc1HelpLang::Id: return id;
    case Dc1HelpLang::En: return en;
    }
    return en;
}

// Policy across all D.C.1 minigames:
// - Raw Japanese: Japanese UI & Japanese Help only (no toggle).
// - English patch: English UI & English Help only (no toggle).
// - Indonesian patch: Indonesian UI, and Help menu has 2-language ID / EN toggle!
inline bool dc1_help_has_toggle(bool /*has_native_jp*/ = false) {
    return dc1_help_is_indo_patch();
}

inline Dc1HelpLang dc1_help_initial_lang(bool /*has_native_jp*/ = false) {
    switch (dc4::get_language()) {
    case dc4::Language::Indonesian: return Dc1HelpLang::Id;
    case dc4::Language::English:    return Dc1HelpLang::En;
    case dc4::Language::Japanese:   return Dc1HelpLang::Jp;
    }
    return Dc1HelpLang::En;
}

inline Dc1HelpLang dc1_help_toggle_lang(Dc1HelpLang cur, bool /*has_native_jp*/ = false) {
    if (dc1_help_is_indo_patch()) {
        return (cur == Dc1HelpLang::Id) ? Dc1HelpLang::En : Dc1HelpLang::Id;
    }
    return dc1_help_initial_lang();
}

inline const char* dc1_help_margin_label() {
    return dc1_tr("\xE9\x81\x8A\xE3\x81\xB3\xE6\x96\xB9", "HELP", "BANTUAN"); // 遊び方
}

inline const char* dc1_help_pause_label() {
    return dc1_tr("\xE9\x81\x8A\xE3\x81\xB3\xE6\x96\xB9", "HOW TO PLAY", "CARA MAIN (ID / EN)"); // 遊び方
}

inline const char* dc1_help_toggle_label(Dc1HelpLang cur) {
    return (cur == Dc1HelpLang::Id) ? "ENGLISH" : "INDONESIA";
}

inline const char* dc1_help_close_label(Dc1HelpLang cur, bool return_to_play) {
    switch (cur) {
    case Dc1HelpLang::Jp:
        return return_to_play
            ? "\xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0\xE3\x81\xAB\xE6\x88\xBB\xE3\x82\x8B" // ゲームに戻る
            : "\xE9\x96\x89\xE3\x81\x98\xE3\x82\x8B"; // 閉じる
    case Dc1HelpLang::Id:
        return return_to_play ? "KEMBALI" : "TUTUP";
    case Dc1HelpLang::En:
        return return_to_play ? "BACK TO GAME" : "CLOSE";
    }
    return "CLOSE";
}

inline const char* dc1_help_next_label(Dc1HelpLang cur, int page) {
    switch (cur) {
    case Dc1HelpLang::Jp:
        return page == 0 ? "\xE6\xAC\xA1\xE3\x81\xB8 >>" : "<< \xE5\x89\x8D\xE3\x81\xB8"; // 次へ >> / << 前へ
    case Dc1HelpLang::Id:
        return page == 0 ? "LANJUT >>" : "<< SEBELUM";
    case Dc1HelpLang::En:
        return page == 0 ? "NEXT >>" : "<< PREV";
    }
    return "NEXT >>";
}

// Common localized UI button & overlay strings shared across all D.C.1 minigames
inline const char* dc1_ui_pause_btn()    { return dc1_tr("\xE3\x83\x9D\xE3\x83\xBC\xE3\x82\xBA", "PAUSE", "JEDA"); } // ポーズ
inline const char* dc1_ui_paused()       { return dc1_tr("\xE3\x83\x9D\xE3\x83\xBC\xE3\x82\xBA", "PAUSED", "JEDA"); } // ポーズ
inline const char* dc1_ui_resume()       { return dc1_tr("\xE5\x86\x8D\xE9\x96\x8B", "RESUME", "LANJUT"); } // 再開
inline const char* dc1_ui_restart()      { return dc1_tr("\xE3\x82\x84\xE3\x82\x8A\xE7\x9B\xB4\xE3\x81\x99", "RESTART GAME", "ULANGI"); } // やり直す
inline const char* dc1_ui_return_title() { return dc1_tr("\xE3\x82\xBF\xE3\x82\xA4\xE3\x83\x88\xE3\x83\xAB\xE3\x81\xB8", "RETURN TO TITLE", "KE JUDUL"); } // タイトルへ
inline const char* dc1_ui_exit()         { return dc1_tr("\xE7\xB5\x82\xE4\xBA\x86", "EXIT MINIGAME", "KELUAR"); } // 終了
inline const char* dc1_ui_back()         { return dc1_tr("\xE6\x88\xBB\xE3\x82\x8B", "BACK", "KEMBALI"); } // 戻る
inline const char* dc1_ui_retry()        { return dc1_tr("\xE3\x83\xAA\xE3\x83\x88\xE3\x83\xA9\xE3\x82\xA4", "RETRY", "COBA LAGI"); } // リトライ
inline const char* dc1_ui_title()        { return dc1_tr("\xE3\x82\xBF\xE3\x82\xA4\xE3\x83\x88\xE3\x83\xAB", "TITLE", "JUDUL"); } // タイトル
inline const char* dc1_ui_skip()         { return dc1_tr("\xE3\x82\xB9\xE3\x82\xAD\xE3\x83\x83\xE3\x83\x97", "SKIP", "LEWATI"); } // スキップ
inline const char* dc1_ui_start()        { return dc1_tr("\xE3\x82\xB9\xE3\x82\xBF\xE3\x83\xBC\xE3\x83\x88", "START", "MULAI"); } // スタート
inline const char* dc1_ui_next()         { return dc1_tr("\xE6\xAC\xA1\xE3\x81\xB8", "NEXT", "LANJUT"); } // 次へ
inline const char* dc1_ui_play_again()   { return dc1_tr("\xE3\x82\x82\xE3\x81\x86\xE4\xB8\x80\xE5\xBA\xA6", "PLAY AGAIN", "MAIN LAGI"); } // もう一度
inline const char* dc1_ui_exit_story()   { return dc1_tr("\xE6\x9C\xAC\xE7\xB7\xA8\xE3\x81\xB8\xE6\x88\xBB\xE3\x82\x8B", "EXIT TO STORY", "KEMBALI KE CERITA"); } // 本編へ戻る

} // namespace dc4scene
