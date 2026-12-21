#include "arisa32/system_menu.h"
#include "arisa32/resource.h"
#include "arisa32/mem_safe.h"
#include "arisa32/names.h"
#include "arisa32/dc2dm_music_titles.h"
#include "dc2pc_music.h"
#include "dc2ty_music.h"
#include "dc2fl_music.h"
#include <algorithm>
#include <array>
#include <unordered_map>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <random>
#include <sstream>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace dc4ui {
namespace {
using Action = SystemMenuAction;
using Type = SystemMenuActionType;
using Page = SystemMenuPage;
using Command = dc4::MesCommand;
using Opcode = dc4::Opcode;
constexpr int W = 1280, H = 720;
constexpr size_t FrameBytes = size_t(W) * H * 4;
int sw(uint16_t word) { return int(int16_t(word)); }
std::string key(std::string name) {
    for (char& c : name) c = c == '\\' ? '/' : char(std::tolower(static_cast<unsigned char>(c)));
    for (const char* ext : {".mes", ".crx", ".pcm", ".mpg"})
        if (name.size() >= 4 && name.compare(name.size() - 4, 4, ext) == 0) name.resize(name.size() - 4);
    return name;
}
int dc2ty_scene_header(const std::string& name) {
    if (name=="hyd_0611_a1_avn" || name=="set_0214_f1_214" ||
        name=="ty_mhr01_d1_mhr" || name=="ty_myu01_d1_myu") return 1;
    if (name=="hyd_xxxx_end" || name=="set_xxxx_f1_com" ||
        name=="ty_mhr25_d1_mhr" || name=="ty_myu09_d1_myu") return 2;
    const auto number=[&](size_t at,size_t count) {
        int value=0;
        if (at+count>name.size()) return 0;
        for (size_t i=at;i<at+count;++i) {
            if (name[i]<'0' || name[i]>'9') return 0;
            value=value*10+name[i]-'0';
        }
        return value;
    };
    // Native replay headers follow story chronology, including flashbacks and year boundaries.
    if (name.rfind("hyd_b_",0)==0) {
        constexpr int dates[]={1208,1208,1211,1213,1216,1216,1218,1219,1222,1223,
            107,108,108,108,108,109,109,117,117,118,123,125,216,216,217,303,307,312,318};
        const int chapter=number(6,3);
        return chapter>=1 && chapter<=29 ? dates[chapter-1] : 0;
    }
    if (name.rfind("ty_mhr",0)==0) {
        constexpr int dates[]={1,907,914,917,922,924,925,1003,1007,1013,1015,1015,
            1024,1103,1202,1217,1221,1222,1224,1231,119,122,124,204,2};
        const int chapter=number(6,2);
        return chapter>=1 && chapter<=25 ? dates[chapter-1] : 0;
    }
    if (name.rfind("ty_myu",0)==0) {
        const int chapter=number(6,2);
        return chapter>=1 && chapter<=8 ? 619+chapter : 0;
    }
    if (name.rfind("hyd_",0)==0 || name.rfind("set_",0)==0) {
        if (name.size()>=4 && name.compare(name.size()-4,4,"_214")==0) return 214;
        const int date=number(4,4),month=date/100,day=date%100;
        if (month>=1 && month<=12 && day>=1 && day<=31) return date;
    }
    return 0;
}
bool safe_name(const std::string& name) {
    return !name.empty() && name.size() < 512 && name.front() != '/' &&
           name.find(':') == std::string::npos && name.find("..") == std::string::npos &&
           name.find('\0') == std::string::npos;
}
std::string resolve(const std::string& root, const std::string& name) {
    std::filesystem::path path(root);
    for (const auto& part : std::filesystem::path(name)) {
        std::string found = dc4::find_file_ci(path.string(), part.string());
        path /= found.empty() ? part.string() : found;
    }
    return path.string();
}
enum class MenuTag : uint16_t {
    Unknown = 0,

    Return,
    MainMenu,
    ReturnCheck,
    ReturnMain,
    Cancel,
    ReturnPopup,
    Close,
    Init,
    Yes,
    No,

    Title,
    Extras,
    Config,
    Option,
    CgMode,
    SceneMode,
    MusicMode,

    StartGame,
    Prologue,
    DcRoute,
    AlfineRoute,
    Quit,
    MenuTitleTag,
    Save,
    Load,
    QuickLoad,

    DefaultParts,
    Full,
    Win,
    WinSet,

    SelectMovie,
    Movie01,
    Movie02,
    Movie03,

    Play,
    LegacyPlay,
    AllPlayMode,
    Next,
    Back,
    Stop,
    AllOn,
    AllOff,

    SelStatUp,
    SelStatDown,
};

MenuTag resolve_menu_tag(std::string_view tag) {
    static const std::unordered_map<std::string_view, MenuTag> table = {
        {"return",        MenuTag::Return},
        {"rmain",         MenuTag::MainMenu},
        {"retchk",        MenuTag::ReturnCheck},
        {"ret_main",      MenuTag::ReturnMain},
        {"cancel",        MenuTag::Cancel},
        {"ret_pop",       MenuTag::ReturnPopup},
        {"close",         MenuTag::Close},
        {"init",          MenuTag::Init},
        {"yes",           MenuTag::Yes},
        {"no",            MenuTag::No},
        {"title",         MenuTag::Title},
        {"extra",         MenuTag::Extras},
        {"config",        MenuTag::Config},
        {":option",       MenuTag::Option},
        {"cgmode",        MenuTag::CgMode},
        {"scemode",       MenuTag::SceneMode},
        {"musmode",       MenuTag::MusicMode},
        {"start",         MenuTag::StartGame},
        {"sce_start",     MenuTag::StartGame},
        {"prologue",      MenuTag::Prologue},
        {"dc",            MenuTag::DcRoute},
        {"alfine",        MenuTag::AlfineRoute},
        {"end",           MenuTag::Quit},
        {"gomenu05",      MenuTag::Quit},
        {"gomenu04",      MenuTag::MenuTitleTag},
        {"menutitle",     MenuTag::MenuTitleTag},
        {"gomenu01",      MenuTag::Save},
        {"load",          MenuTag::Load},
        {"gomenu02",      MenuTag::Load},
        {"qload",         MenuTag::QuickLoad},
        {"defaultparts",  MenuTag::DefaultParts},
        {"full",          MenuTag::Full},
        {"win",           MenuTag::Win},
        {"win_set",       MenuTag::WinSet},
        {"selmovie",      MenuTag::SelectMovie},
        {"movie01",       MenuTag::Movie01},
        {"movie02",       MenuTag::Movie02},
        {"movie03",       MenuTag::Movie03},
        {"play",          MenuTag::Play},
        {"rplay",         MenuTag::LegacyPlay},
        {"all_play_mode", MenuTag::AllPlayMode},
        {"next",          MenuTag::Next},
        {"back",          MenuTag::Back},
        {"stop",          MenuTag::Stop},
        {"allon",         MenuTag::AllOn},
        {"alloff",        MenuTag::AllOff},
        {"sel_statup",    MenuTag::SelStatUp},
        {"sel_statdown",  MenuTag::SelStatDown},
    };
    const auto it = table.find(tag);
    return it != table.end() ? it->second : MenuTag::Unknown;
}
struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
struct Chip { std::string image; Rect src, dst; int state = 99, control = -1; bool window_opacity = false; };
struct Widget {
    Rect hit;
    std::string tag;
    bool enabled = true;
    int slider_bank = -1, slider_index = 0, slider_count = 0, slider_left = 0, slider_right = 0;
    std::vector<int> slider_stops;
    bool vertical = false;
    std::string slider_image;
    int thumb_position = -1;
    bool filled_slider = false;
    std::string voice;
};
struct Caption {
    int x, y, size, control = -1, state = 99;
    std::string text;
    int max_width = 0;
    std::u16string unicode;
    int line_spacing = 0;
    bool dc2dm_preview = false, translated = false, animated = false;
    bool dc2ty_reset_prompt = false;
    size_t preview_count = 0, preview_revealed = 0;
    uint64_t preview_elapsed_ms = 0;
    bool dc2ty_scene = false, dc2ty_scene_title = false;
};
bool dc2dm_preview_translation(std::u16string* text) {
    size_t latin = 0, japanese = 0;
    bool underscores = false;
    for (char16_t ch : *text) {
        if ((ch >= u'A' && ch <= u'Z') || (ch >= u'a' && ch <= u'z') ||
            (ch >= 0xFF21 && ch <= 0xFF3A) || (ch >= 0xFF41 && ch <= 0xFF5A)) ++latin;
        if ((ch >= 0x3040 && ch <= 0x30FA) || (ch >= 0x3400 && ch <= 0x9FFF) ||
            (ch >= 0xFF66 && ch <= 0xFF9F)) ++japanese;
        if (ch == u'_' || ch == 0xFF3F) underscores = true;
    }
    if (!latin || (japanese && (!underscores || latin <= japanese))) return false;
    for (auto& ch : *text) {
        if (ch >= 0xFF01 && ch <= 0xFF5E) ch -= 0xFEE0;
        switch (ch) {
        case u'_': case u'\u30fb': ch = u' '; break;
        case u'\u3001': ch = u','; break;
        case u'\u3002': ch = u'.'; break;
        case u'\u2010': case u'\u2015': case u'\u2212': case u'\u30fc': ch = u'-'; break;
        case u'\u2018': case u'\u2019': ch = u'\''; break;
        case u'\u201c': case u'\u201d': ch = u'"'; break;
        default: break;
        }
    }
    return true;
}
struct MenuProfile {
    dc4::MesProfileId id;
    int canvas_width, canvas_height;
    int progress_first, progress_end;
    const char* title_entry;
    const char* extras_entry;
    const char* config_script;
    const char* config_entry;
};
constexpr MenuProfile ModernMenu{
    dc4::MesProfileId::Modern, 1280, 720, 100, 150, "main", "ex_main", "config", "menu1"};
constexpr MenuProfile DC2PCMenu{
    dc4::MesProfileId::DC2PC, 800, 600, 0, 23, "", "extra", "option", "init_menu"};
constexpr MenuProfile DC2TYMenu{
    dc4::MesProfileId::DC2TY, 800, 600, 0, 5, "main", "extra", "option", "init_menu"};
constexpr MenuProfile DC2FLMenu{
    dc4::MesProfileId::DC2FL, 800, 600, 0, 20, "main", "extra", "option", "init_menu"};
constexpr MenuProfile DC2SCMenu{
    dc4::MesProfileId::DC2SC, 800, 600, 0, 20, "main", "extra", "option", "menu0"};
constexpr MenuProfile DC2DMMenu{
    dc4::MesProfileId::ClassicDM, 1024, 576, 0, 23, "start_main", "ex_main", "option", "menu1"};
struct Script {
    bool dc2pc = false;
    bool dc2ty = false;
    bool dc2fl = false;
    bool dc2sc = false;
    bool dc2dm = false;
    uint32_t version = 0;
    std::vector<Command> code;
    std::map<std::string, size_t> labels;
};
void blit(const dc4scene::Image& image, const Rect& src, const Rect& dst, std::vector<uint8_t>* frame, int alpha = 255) {
    if (!image.valid() || src.w <= 0 || src.h <= 0 || dst.w <= 0 || dst.h <= 0) return;
    for (int y = std::max(dst.y, 0); y < std::min(dst.y + dst.h, H); ++y) {
        int sy = src.y + int(int64_t(y - dst.y) * src.h / dst.h);
        if (sy < 0 || sy >= image.h) continue;
        for (int x = std::max(dst.x, 0); x < std::min(dst.x + dst.w, W); ++x) {
            int sx = src.x + int(int64_t(x - dst.x) * src.w / dst.w);
            if (sx < 0 || sx >= image.w) continue;
            const uint8_t* s = &image.rgba[(size_t(sy) * image.w + sx) * 4];
            uint8_t* d = &(*frame)[(size_t(y) * W + x) * 4];
            int a = s[3] * alpha / 255;
            for (int c = 0; c < 3; ++c) d[c] = uint8_t((s[c] * a + d[c] * (255 - a)) / 255);
            d[3] = 255;
        }
    }
}
} // namespace
} // namespace dc4ui

void dc4scene::fit_gallery_image(const Image& image, int width, int height, std::vector<uint8_t>* frame) {
    if (width == image.w && height == image.h) {
        *frame = image.rgba;
        for (size_t i = 0; i < frame->size(); i += 4) {
            auto* pixel = frame->data() + i;
            const int alpha = pixel[3];
            if (alpha == 255) continue;
            for (int channel = 0; channel < 3; ++channel)
                pixel[channel] = uint8_t((pixel[channel] * alpha + 127) / 255);
            pixel[3] = 255;
        }
        return;
    }
    frame->assign(size_t(width)*height*4, 0);
    for (size_t i=3; i<frame->size(); i+=4) (*frame)[i]=255;
    const double scale=std::min(double(width)/image.w,double(height)/image.h);
    const int w=std::max(1,int(std::lround(image.w*scale)));
    const int h=std::max(1,int(std::lround(image.h*scale)));
    const int left=(width-w)/2, top=(height-h)/2;
    for (int y=0; y<h; ++y) {
        const double sy=std::clamp((y+0.5)*image.h/h-0.5,0.0,double(image.h-1));
        const int y0=int(sy), y1=std::min(y0+1,image.h-1);
        const double fy=sy-y0;
        for (int x=0; x<w; ++x) {
            const double sx=std::clamp((x+0.5)*image.w/w-0.5,0.0,double(image.w-1));
            const int x0=int(sx), x1=std::min(x0+1,image.w-1);
            const double fx=sx-x0;
            const auto* a=&image.rgba[(size_t(y0)*image.w+x0)*4];
            const auto* b=&image.rgba[(size_t(y0)*image.w+x1)*4];
            const auto* c=&image.rgba[(size_t(y1)*image.w+x0)*4];
            const auto* d=&image.rgba[(size_t(y1)*image.w+x1)*4];
            auto* out=&(*frame)[(size_t(y+top)*width+x+left)*4];
            for (int channel=0; channel<3; ++channel) {
                const double upper=a[channel]*a[3]*(1-fx)+b[channel]*b[3]*fx;
                const double lower=c[channel]*c[3]*(1-fx)+d[channel]*d[3]*fx;
                out[channel]=uint8_t(std::lround((upper*(1-fy)+lower*fy)/255));
            }
        }
    }
}

namespace dc4ui {
namespace {
using dc4scene::fit_gallery_image;
struct DC2PCGalleryRows {
    std::string source;
    int width=0, source_width=0, source_height=0, offset_x=0;
    std::vector<uint16_t> rgba;
};
void dc2pc_gallery_bitmap(const dc4scene::Image& image, int width, int height,
                         int offset_x, int offset_y, std::vector<uint8_t>* frame,
                         DC2PCGalleryRows* cached_rows=nullptr) {
    frame->assign(size_t(width)*height*4, 0);
    for (size_t i=3; i<frame->size(); i+=4) (*frame)[i]=255;
    const int viewport_width=height*4/3, left=(width-viewport_width)/2;
    DC2PCGalleryRows temporary;
    auto& rows=cached_rows ? *cached_rows : temporary;
    if (rows.source!=image.name || rows.width!=viewport_width || rows.source_width!=image.w ||
        rows.source_height!=image.h || rows.offset_x!=offset_x) {
        struct Column { int first=-1, second=0, weight=0; };
        std::vector<Column> columns(viewport_width);
        for (int x=0; x<viewport_width; ++x) {
            const double sx=(x+0.5)*800/viewport_width-0.5-offset_x;
            if (sx < -0.5 || sx >= image.w-0.5) continue;
            const double cx=std::clamp(sx,0.0,double(image.w-1));
            const int x0=int(cx);
            columns[x]={x0,std::min(x0+1,image.w-1),int(std::lround((cx-x0)*256))};
        }
        rows.rgba.assign(size_t(viewport_width)*image.h*4,0);
        for (int y=0; y<image.h; ++y) for (int x=0; x<viewport_width; ++x) {
            const auto column=columns[x];
            auto* out=&rows.rgba[(size_t(y)*viewport_width+x)*4];
            out[3]=255*256;
            if (column.first<0) continue;
            const auto* a=&image.rgba[(size_t(y)*image.w+column.first)*4];
            const auto* b=&image.rgba[(size_t(y)*image.w+column.second)*4];
            for (int c=0; c<3; ++c)
                out[c]=uint16_t((a[c]*a[3]*(256-column.weight)+b[c]*b[3]*column.weight+127)/255);
        }
        rows.source=image.name; rows.width=viewport_width;
        rows.source_width=image.w; rows.source_height=image.h; rows.offset_x=offset_x;
    }
    // Keep horizontal samples in Q8: vertical pans change only the row indices,
    // without rounding the authored offset to a physical display pixel.
    for (int y=0; y<height; ++y) {
        const double sy=(y+0.5)*600/height-0.5-offset_y;
        if (sy < -0.5 || sy >= image.h-0.5) continue;
        const double cy=std::clamp(sy,0.0,double(image.h-1));
        const int y0=int(cy), y1=std::min(y0+1,image.h-1);
        const int weight=int(std::lround((cy-y0)*256));
        const auto* a=&rows.rgba[size_t(y0)*viewport_width*4];
        const auto* b=&rows.rgba[size_t(y1)*viewport_width*4];
        auto* out=&(*frame)[(size_t(y)*width+left)*4];
        for (int c=0; c<viewport_width*4; ++c)
            out[c]=uint8_t((a[c]*(256-weight)+b[c]*weight+32768)>>16);
    }
}
}

struct SystemMenu::Impl {
    // dc2pc selects the shared 800x600 control layout; dc2ty/dc2fl/dc2sc own game identity.
    bool dc2pc = false;
    bool dc2ty = false;
    bool dc2fl = false;
    bool dc2sc = false;
    bool dc2dm = false;
    bool sc_bgm_scroll_drag = false;
    std::string sc_story_entry = "main";
    const MenuProfile* profile = &ModernMenu;
    std::string title_script = "title_00";
    bool title_intro = false, story_select = false;
    uint32_t title_intro_elapsed = 0;
    mutable dc4scene::Image title_trail;
    mutable int title_trail_step = -1;
    int story_selected = -1;
    int story_focus = -1;
    bool story_keyboard_focus = false;
    uint32_t story_elapsed = 0, story_duration = 0;
    std::vector<uint8_t> story_outgoing;
    uint32_t title_transition_ms() const { return 640u >> std::clamp(get(99,12),0,3); }
    uint32_t title_pan_ms() const {
        const unsigned speed=2u<<std::clamp(get(99,12),0,3);
        return (600u+speed-1)/speed*17u;
    }
    uint32_t title_intro_ms() const { return 3255u + title_pan_ms() + 2u*title_transition_ms(); }
    const dc4scene::Image* title_pan_image(const std::string& name,uint32_t elapsed) const {
        const auto* source=image(name);
        if (!source || !source->valid() || source->w!=800 || source->h<1200) return source;
        const int speed=2<<std::clamp(get(99,12),0,3), motion_steps=(600+speed-1)/speed;
        const int target=std::min(motion_steps+15,int(elapsed/17));
        if (title_trail.name!=name || title_trail_step>target || title_trail_step<0) {
            title_trail={}; title_trail.name=name; title_trail.w=800; title_trail.h=600;
            title_trail.rgba.assign(source->rgba.begin(),source->rgba.begin()+800*600*4);
            title_trail_step=0;
        }
        while(title_trail_step<target) {
            ++title_trail_step;
            const int y=std::min(600,title_trail_step*speed);
            const auto* next=source->rgba.data()+size_t(y)*800*4;
            for(size_t i=0;i<title_trail.rgba.size();++i)
                title_trail.rgba[i]=title_trail_step==motion_steps+15 ? next[i] :
                    uint8_t((title_trail.rgba[i]*14+next[i]*2)/16);
        }
        return &title_trail;
    }
    Rect destination(Rect r) const {
        const int width = profile->canvas_width, height = profile->canvas_height;
        const int scaled_width = width * H / height;
        return {(W-scaled_width)/2 + r.x*H/height, r.y*H/height, r.w*H/height, r.h*H/height};
    }
    int input_x(int x) const { return (x-(W-profile->canvas_width*H/profile->canvas_height)/2)*profile->canvas_height/H; }
    int input_y(int y) const { return y*profile->canvas_height/H; }
    std::string data, last_error, script_name, background;
    std::string replay_menu = "sce_asa";
    int replay_page = 0, replay_route = 0;
    ConfirmDialog confirm;
    std::string pending_tag;
    Page page = Page::Title, config_return = Page::Title;
    bool ready = false, in_game = false, latest = false, quick = false, automatic = false;
    bool profile_loaded = false, native_settings_imported = false;
    std::map<std::pair<int, int>, int> vars;
    std::set<std::string> seen_cg, seen_music, seen_scene;
    std::map<std::string, Script> scripts;
    mutable std::map<std::string, dc4scene::Image> images;
    std::map<int, std::string> sheets;
    std::vector<std::string> bgm_names, cg_names, scene_names;
    std::vector<int> dc2dm_music_ids;
    std::vector<Widget> widgets;
    std::vector<Chip> chips;
    std::vector<Caption> captions;
    std::vector<Chip> music_underlay;
    std::vector<Widget> music_underlay_widgets;
    bool dc4_profile = false;
    uint8_t dc4_endings = 0;
    uint32_t dc4_unverified_progress = 0;
    bool dc4_profile_requires_save = false;
    dc4scene::SakuraSystem sakura;
    std::string sakura_sheet;
    dc4scene::FairyLightSystem fairy_lights;
    uint32_t sakura_random = 1;
    bool visual_effects_enabled = true;
    std::function<void()> confirmation_changed;
    int confirmation_index(ConfirmKind kind) const {
        if (!dc4_profile) return -1;
        switch (kind) {
        case ConfirmKind::Quit: return 0;
        case ConfirmKind::SceneJump: return 1;
        case ConfirmKind::Title: return 4;
        case ConfirmKind::ReplayExit: return 6;
        case ConfirmKind::Save:
        case ConfirmKind::Overwrite:
        case ConfirmKind::QuickSave: return 7;
        case ConfirmKind::Load:
        case ConfirmKind::QuickLoad: return 8;
        case ConfirmKind::ResetSettings: return 10;
        case ConfirmKind::SceneReplay: return 13;
        default: return -1;
        }
    }
    std::array<Chip, 3> list_back;
    std::vector<Rect> list_rects;
    std::map<int, std::array<Chip, 3>> list_titles;
    struct LegacyItem { Chip chip; std::string tag; std::vector<Caption> captions; };
    std::map<int, LegacyItem> legacy_items;
    std::vector<int> legacy_rows;
    size_t catalogue_chips = 0, catalogue_captions = 0;
    bool catalogue_drawn = false;
    std::set<int> playlist;
    int music_top = 0, music_selected = -1;
    int dc2dm_music_volume = 25, dc2dm_music_enabled = 1;
    int pressed = -1;
    int thumb_grab = 0;
    bool held = false, gallery_view = false, movie_menu = false;
    std::vector<int> gallery_variants;
    size_t gallery_variant = 0;
    struct GalleryEffect {
        int type = -1, frames = 0, ordinal = 0;
        std::string mask;
        int x = 0, y = 0, target_x = 0, target_y = 0;
        bool pan = false;
    };
    std::map<int, GalleryEffect> gallery_effects;
    GalleryEffect gallery_effect;
    uint32_t gallery_elapsed = 0, gallery_duration = 0;
    mutable std::vector<uint8_t> gallery_menu_frame;
    mutable dc4scene::Image gallery_canvas, gallery_previous_canvas;
    std::string gallery_previous;
    std::vector<uint8_t> gallery_outgoing;
    int gallery_x = 0, gallery_y = 0, gallery_previous_x = 0, gallery_previous_y = 0;
    bool gallery_pan_pending = false, gallery_pan_active = false;
    uint32_t gallery_pan_elapsed = 0;
    std::set<std::string> dc2pc_gallery_images;
    mutable std::vector<uint8_t> dc2pc_gallery_blend;
    mutable DC2PCGalleryRows dc2pc_gallery_rows;
    mutable int dc2pc_blend_step = -1, dc2pc_blend_speed = -1;
    std::mt19937 random{std::random_device{}()};

    Impl() { defaults(false); }
    void defaults(bool initialize_progress = true) {
        const std::pair<int, int> defaults[] = {
            {5,1},{7,80},{8,80},{9,100},{10,1},{11,80},{12,5},{14,1},{15,1},
            {26,8},{27,8},{28,1},{29,12},{30,0},{180,1},{181,1},{190,1},{194,6},
            {200,1},{203,1},{206,50},{207,100},{208,0},{209,1},{210,1},{213,1},{225,100},
            {245,-1},{246,-1},{253,-1},{254,-1}
        };
        for (auto v : defaults) vars[{99, v.first}] = v.second;
        if (dc4_profile) { vars[{99, 30}] = 1; vars[{99, 191}] = 1; }
        if (dc4_profile) for (int i = 0; i < 20; ++i) vars[{93,i}] = 0;
        vars[{100,49}] = 80;
        for (int i = 0; i < 51; ++i) { vars[{94,i}] = 100; vars[{95,i}] = 1; }
        if (initialize_progress && !dc4_profile && !dc2pc && !dc2dm)
            for (int i = 100; i <= 119; ++i) vars[{100, i}] = 1;
        if (dc2dm) {
            for (const auto& value : {std::pair<int,int>{7,25},{8,25},{9,29},{11,8},{12,1}})
                vars[{99,value.first}] = value.second;
            vars[{100,49}] = 0;
        }
    }
    int get(int b, int i) const {
        if (dc2dm && b==10 && i>=0 && i<=20) b=100;
        if ((dc2pc || dc2dm) && b >= 200 && b < 210) {
            if (i < 0 || i >= 97) return 0;
            uint32_t bits = 0;
            for (int n = 0; n < 4; ++n) bits = (bits << 8) | uint8_t(get(b-200,i+n));
            return bits <= INT32_MAX ? int(bits) : int(int64_t(bits)-0x100000000LL);
        }
        if ((dc2pc || dc2dm) && b == 100 && i >= 100) return 0;
        if (b == 99 && i == 4) return get(99,1);
        if (!dc2ty && !dc2fl && !dc2sc && b == 99 && i == 20) return latest;
        if (b == 99 && i == 21) return quick;
        if (b == 99 && i == 22) return automatic;
        if (dc4_profile && b == 100 && i >= 101 && i <= 108)
            return (dc4_endings >> (i - 101)) & 1;
        auto at = vars.find({b,i});
        if (at == vars.end()) {
            if (b == 94) return 100;
            if (b == 95) return 1;
            return 0;
        }
        if (dc4_profile && b == 100) {
            if ((i == 100 || i == 109) && dc4_endings != 255) return 0;
            if (i == 112 && (dc4_endings & 15) != 15) return 0;
        }
        return at->second;
    }
    void normalize_dc4_progress() {
        if (!dc4_profile) return;
        for (int i = 100; i < 120; ++i) {
            const int value=get(100,i);
            dc4_profile_requires_save=vars[{100,i}]!=value||dc4_profile_requires_save;
            vars[{100,i}]=value;
        }
    }
    void put(int b, int i, int value) {
        if (dc2dm && b==10 && i>=0 && i<=20) b=100;
        if ((dc2pc || dc2dm) && b >= 200 && b < 210) {
            if (i < 0 || i >= 97) return;
            for (int n=0;n<4;++n) put(b-200,i+n,(uint32_t(value) >> (24-8*n)) & 255);
            return;
        }
        if (b < 0 || b > 100 || i < 0 || i > 4095) return;
        if ((dc2pc || dc2dm) && b < 10) {
            if (i >= 100) return;
            value=std::clamp(value,0,255);
        }
        if ((dc2pc || dc2dm) && b == 100 && i >= 100) return;
        vars[{b,i}] = value;
        if ((b==94 || b==95) && i==50) for(int character=0;character<18;++character)vars[{b,character}]=value;
        if (!dc2dm && !dc2ty && !dc2fl && !dc2sc && b == 100 && i == 49) vars[{99,11}] = value;
        if (!dc2dm && !dc2ty && !dc2fl && !dc2sc && b == 99 && i == 11) vars[{100,49}] = value;
    }
    dc4scene::Image* image(const std::string& raw) const {
        std::string name = key(raw);
        if (!name.empty() && name.front() == '*') {
            int id = -1; try { id = std::stoi(name.substr(1)); } catch (...) {}
            if (id < 0 || size_t(id) >= cg_names.size()) return nullptr;
            name = key(cg_names[size_t(id)]);
        }
        if (!safe_name(name)) return nullptr;
        auto found = images.find(name);
        if (found != images.end()) return &found->second;
        dc4scene::Image result;
        std::vector<uint8_t> bytes;
        dc4::CrxInfo info;
        std::string path = resolve(data + "/GRP", name + ".crx");
        if (!dc4::read_asset(path, &bytes)) {
            if (name == "system/titlechip01") dc4::read_asset(resolve(data + "/GRP", "system/titlechip.crx"), &bytes);
            else if (name == "system/exchip") dc4::read_asset(resolve(data + "/GRP", "system/extrachip.crx"), &bytes);
        }
        if (!bytes.empty() && dc4::crx_decode(bytes.data(), bytes.size(), &result.rgba, &info)) {
            result.w = info.width; result.h = info.height; result.name = name;
        }
        return &images.emplace(name, std::move(result)).first->second;
    }
    Script* script(const std::string& raw) {
        std::string name = key(raw);
        auto found = scripts.find(name);
        if (found != scripts.end()) return &found->second;
        if (!safe_name(name)) return nullptr;
        dc4::MesFile mes;
        if (!mes.load_file(resolve(data + "/MES", name + ".mes"), &last_error)) return nullptr;
        Script result;
        result.version = mes.version;
        result.dc2pc = mes.dialect == dc4::MesDialect::ClassicDC2 && mes.version == 0x9969;
        result.dc2ty = mes.dialect == dc4::MesDialect::ClassicDC2 && mes.version == 0x5F69;
        result.dc2fl = mes.dialect == dc4::MesDialect::ClassicDC2 &&
                       (mes.version == 0x9C69 || mes.version == 0x6C69);
        result.dc2sc = mes.dialect == dc4::MesDialect::ClassicDC2 && mes.version == 0x3B69;
        result.dc2pc = result.dc2pc || result.dc2ty || result.dc2fl || result.dc2sc;
        result.dc2dm = mes.dialect == dc4::MesDialect::ClassicDM;
        dc4::MesStream stream(mes); Command c;
        while (stream.next(&c) && c.op) {
            c = dc4::mes_engine_command(c);
            if (c.opcode() == Opcode::LABEL) result.labels.emplace(c.str, result.code.size());
            result.code.push_back(c);
        }
        return &scripts.emplace(name, std::move(result)).first->second;
    }
    bool names() {
        std::vector<uint8_t> b;
        if (!dc4::read_asset(resolve(data, "GRP/NAMES.DAT"), &b) &&
            !dc4::read_asset(resolve(data, "DAT/names.dat"), &b) &&
            !dc4::read_asset(resolve(data, "DAT/NAMES.DAT"), &b)) return false;
        if (b.size() < 4) return false;
        dc4::GameNames result;
        if (!dc4::decode_game_names(b,&result)) return false;
        bgm_names=std::move(result.bgm); cg_names=std::move(result.cg); scene_names=std::move(result.scenes);
        return true;
    }
    void gallery_route(const Script& source, int selected) {
        gallery_effects.clear();
        if ((!dc4_profile && !dc2dm && !dc2pc) || !source.labels.count("cg_next")) return;
        std::vector<int> route;
        for (size_t i = 0; i < source.code.size(); ++i) {
            const auto& c = source.code[i];
            if (c.opcode() != Opcode::BACKGROUND || c.str.empty() || c.str.front() != '*') continue;
            int id = -1;
            try { id = std::stoi(c.str.substr(1)); } catch (...) { continue; }
            if (id < 0 || size_t(id) >= cg_names.size() || (!dc2pc && get(97,id) <= 0) ||
                std::find(route.begin(),route.end(),id) != route.end()) continue;
            GalleryEffect effect;
            for (size_t j = i+1; j < source.code.size() && source.code[j].opcode() != Opcode::LABEL; ++j) {
                if ((dc2dm || dc2pc) && source.code[j].opcode() == Opcode::ASSIGN &&
                    source.code[j].words[0] == 3 && source.code[j].words[1] == (dc2pc ? 2 : 4))
                    effect.ordinal = source.code[j].words[2];
                if (source.code[j].opcode() != Opcode::JUMP) continue;
                const auto label = source.labels.find(source.code[j].str);
                if (label == source.labels.end()) break;
                for (size_t k = label->second+1; k < source.code.size() && source.code[k].opcode() != Opcode::LABEL; ++k) {
                    const auto& draw = source.code[k];
                    if (dc2pc && draw.raw_op == 0x62) {
                        if (draw.words[2] == 1) {
                            effect.x=sw(draw.words[0]); effect.y=sw(draw.words[1]);
                        } else if (draw.words[2] == 0) {
                            effect.target_x=sw(draw.words[0]); effect.target_y=sw(draw.words[1]);
                            effect.pan=true;
                        }
                    }
                    if (draw.opcode() == Opcode::LOAD_SLOT && draw.p1 == 21) effect.mask = draw.str;
                    if (draw.opcode() == Opcode::TRANSITION && (draw.p1 == 0 || draw.p1 == 1 || draw.p1 == 21)) {
                        effect.type = draw.p1;
                        effect.frames = draw.p1 == 21 ? draw.p2*12 : (draw.p2+1)*20;
                        if (!dc2pc) break;
                    }
                }
                break;
            }
            route.push_back(id);
            gallery_effects.emplace(id,std::move(effect));
        }
        if (dc2pc) {
            std::map<int,int> ordinals, successors;
            for (const auto& entry : gallery_effects) ordinals.emplace(entry.second.ordinal,entry.first);
            const size_t begin=source.labels.at("cg_next")+1;
            for (size_t i=begin; i+2<source.code.size() && source.code[i].opcode()!=Opcode::LABEL; ++i) {
                const auto& compare=source.code[i];
                const auto& jump=source.code[i+2];
                if (compare.opcode()!=Opcode::COMPARE || compare.words[0]!=3 || compare.words[1]!=2 ||
                    compare.words[3]!=0 || jump.opcode()!=Opcode::JUMP || jump.str.rfind("cg",0)!=0) continue;
                const auto current=ordinals.find(compare.words[2]);
                if (current==ordinals.end()) continue;
                try {
                    const int next=std::stoi(jump.str.substr(2));
                    if (gallery_effects.count(next)) successors.emplace(current->second,next);
                } catch (...) { continue; }
            }
            // cg_other has four authored cycles; thumbnail groups are not cycles.
            route.clear();
            std::set<int> visited;
            for (int id=selected; gallery_effects.count(id) && visited.insert(id).second;) {
                if (get(97,id)>0) route.push_back(id);
                const auto next=successors.find(id);
                if (next==successors.end()) break;
                id=next->second;
            }
        }
        const auto start = std::find(route.begin(),route.end(),selected);
        if (start == route.end()) { gallery_effects.clear(); return; }
        gallery_variant = size_t(start-route.begin());
        gallery_variants = std::move(route);
    }
    void show_gallery(size_t index, bool entering = false) {
        const int id = gallery_variants[index];
        const std::string next = "*"+std::to_string(id);
        const auto* next_image = image(next);
        if (!next_image || !next_image->valid()) return;
        gallery_previous = (dc2dm || dc2pc) && !entering ? background : std::string{};
        if (dc2pc) {
            const std::string current_name=key(cg_names[size_t(id)]);
            std::string previous_name;
            if (!gallery_previous.empty()) {
                const int previous_id=gallery_variants[gallery_variant];
                previous_name=key(cg_names[size_t(previous_id)]);
            }
            dc2pc_gallery_images.insert(current_name);
            for (auto it=dc2pc_gallery_images.begin(); it!=dc2pc_gallery_images.end();) {
                if (*it!=current_name && *it!=previous_name) {
                    images.erase(*it); it=dc2pc_gallery_images.erase(it);
                } else ++it;
            }
            gallery_previous_x=gallery_x; gallery_previous_y=gallery_y;
            gallery_canvas={};
            gallery_pan_active=gallery_pan_pending=false;
            gallery_pan_elapsed=0;
        }
        gallery_previous_canvas = {};
        gallery_variant = index;
        background = next;
        gallery_view = true;
        gallery_duration = gallery_elapsed = 0;
        gallery_outgoing.clear();
        const auto effect = gallery_effects.find(id);
        if (effect == gallery_effects.end()) return;
        put(99,100,id);
        gallery_effect = effect->second;
        if (dc2dm) put(3,4,gallery_effect.ordinal);
        if (dc2pc) {
            put(3,2,gallery_effect.ordinal);
            gallery_x=gallery_effect.x; gallery_y=gallery_effect.y;
            gallery_pan_pending=gallery_effect.pan;
        }
        if (!get(99,10) || gallery_effect.frames <= 0) return;
        if (dc2dm || dc2pc) {
            gallery_duration = 640u >> std::clamp(get(99,12),0,3);
            if (entering) gallery_outgoing = std::move(gallery_menu_frame);
            return;
        }
        int frames = gallery_effect.frames;
        if (gallery_effect.type != 21) {
            const int speed = std::clamp(get(99,12),0,11);
            if (speed < 5) frames += int(double(frames/2)/5*(5-speed));
            if (speed > 5) frames -= int(double(frames/2)/6*(speed-5));
        }
        gallery_duration = uint32_t((frames*1000+59)/60);
        if (!gallery_effect.mask.empty()) image(gallery_effect.mask);
        // PC captures the gallery on entry; subsequent full-CG reveals start on black.
        if (entering) gallery_outgoing = std::move(gallery_menu_frame);
    }
    void draw_gallery_transition(std::vector<uint8_t>* frame, int width=W, int height=H) const {
        if (!gallery_duration || !get(99,10)) return;
        const double t = double(gallery_elapsed)/gallery_duration;
        const auto* mask = gallery_effect.type == 21 ? image(gallery_effect.mask) : nullptr;
        const int threshold = int(std::lround(255-510*t));
        const int fade = int(std::lround(255*(1-t)));
        if (dc2pc) {
            const int speed=std::clamp(get(99,12),0,3);
            const int steps=std::min(int(gallery_elapsed/40)+1,16>>speed);
            if (dc2pc_blend_step!=steps || dc2pc_blend_speed!=speed) {
                const int weight=std::array<int,4>{3,6,8,10}[speed];
                dc2pc_gallery_blend.resize(65536);
                // The native fade blends back into its previous framebuffer every 40ms.
                for (int old=0; old<256; ++old) for (int target=0; target<256; ++target) {
                    int value=old;
                    for (int n=0; n<steps; ++n) value=((16-weight)*value+weight*target)/16;
                    dc2pc_gallery_blend[size_t(old)*256+target]=uint8_t(value);
                }
                dc2pc_blend_step=steps; dc2pc_blend_speed=speed;
            }
        }
        const dc4scene::Image* previous = nullptr;
        if ((dc2dm || dc2pc) && !gallery_previous.empty()) {
            const auto* source = image(gallery_previous);
            if (source && source->valid()) {
                auto& canvas = gallery_previous_canvas;
                if (canvas.name != gallery_previous || canvas.w != width || canvas.h != height) {
                    if (dc2pc) dc2pc_gallery_bitmap(*source,width,height,gallery_previous_x,gallery_previous_y,&canvas.rgba);
                    else fit_gallery_image(*source,width,height,&canvas.rgba);
                    canvas.name=gallery_previous; canvas.w=width; canvas.h=height;
                }
                previous = &canvas;
            }
        }
        for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
            const int menu_x=x*W/width, menu_y=y*H/height;
            int alpha = fade;
            if (mask && mask->valid()) {
                const size_t sample = (size_t(std::min(menu_y,mask->h-1))*mask->w+std::min(menu_x,mask->w-1))*4;
                alpha = std::clamp(int(mask->rgba[sample+2])+threshold,0,255);
            }
            const size_t pixel = (size_t(y)*width+x)*4;
            for (int c = 0; c < 3; ++c) {
                const int old = previous ? previous->rgba[pixel+c] :
                    (gallery_outgoing.size() == FrameBytes ? gallery_outgoing[(size_t(menu_y)*W+menu_x)*4+c] : 0);
                if (dc2pc) (*frame)[pixel+c]=dc2pc_gallery_blend[size_t(old)*256+(*frame)[pixel+c]];
                else (*frame)[pixel+c] = uint8_t((old*alpha+(*frame)[pixel+c]*(255-alpha))/255);
            }
        }
    }
    void progress_vars() {
        for (size_t i = 0; i < cg_names.size(); ++i) {
            std::string k = key(cg_names[i]);
            if (get(97, int(i)) > 0) seen_cg.insert(k);
            if (seen_cg.count(k)) put(97, int(i), 1);
        }
        for (size_t i = 0; i < scene_names.size(); ++i) {
            std::string k = key(scene_names[i]);
            if (get(98, int(i)) > 0) seen_scene.insert(k);
            if (seen_scene.count(k)) put(98, int(i), 1);
        }
        for (size_t i = 0; i < bgm_names.size(); ++i) {
            std::string k = key(bgm_names[i]);
            if (get(96, int(i)) > 0) seen_music.insert(k);
            if (seen_music.count(k)) put(96, int(i), 1);
        }
    }
    void clear_layout() { widgets.clear(); chips.clear(); captions.clear(); list_rects.clear(); list_titles.clear(); legacy_items.clear(); legacy_rows.clear(); catalogue_drawn=false; }
    void update_preview(Caption& caption, uint32_t elapsed_ms) const {
        if (!caption.animated || !caption.preview_count) return;
        const size_t count = caption.preview_count;
        const int inverse = 11-std::clamp(get(99,26),0,11);
        const uint64_t interval = inverse <= 3 ? 30 : (inverse-3)*17;
        const size_t batch = inverse == 0 ? 1 : inverse <= 3 ? 4-inverse : 1;
        // Native type 12 reuses its raw glyph counter for the 100ms hold ticks,
        // including the final reveal batch's overshoot and direct slider edits.
        const size_t hold_limit = count+(20-std::clamp(get(99,29),0,20))*5+2;
        const auto hold_ticks = [&](size_t revealed) {
            return revealed < hold_limit ? hold_limit-revealed : size_t(1);
        };
        const size_t last_count = inverse == 0 ? count : (count+batch-1)/batch*batch;
        const uint64_t reveal_time = inverse == 0 ? (count > 1 ? 30 : 0) :
            ((count+batch-1)/batch-1)*interval;
        const uint64_t cycle_time = reveal_time+hold_ticks(last_count)*100;
        caption.preview_elapsed_ms += elapsed_ms;
        while (true) {
            if (caption.preview_revealed < count) {
                const size_t needed = inverse == 0 ? 1 : (count-caption.preview_revealed+batch-1)/batch;
                const size_t ticks = size_t(std::min<uint64_t>(needed,caption.preview_elapsed_ms/interval));
                if (!ticks) return;
                caption.preview_elapsed_ms -= ticks*interval;
                caption.preview_revealed = inverse == 0 ? count : caption.preview_revealed+ticks*batch;
                if (ticks < needed) return;
            } else {
                const size_t needed = hold_ticks(caption.preview_revealed);
                const size_t ticks = size_t(std::min<uint64_t>(needed,caption.preview_elapsed_ms/100));
                if (!ticks) return;
                caption.preview_elapsed_ms -= ticks*100;
                caption.preview_revealed += ticks;
                if (ticks < needed) return;
                caption.preview_revealed = batch;
                caption.preview_elapsed_ms %= cycle_time;
            }
        }
    }
    int hit(int x,int y) const {
        for (int i = int(widgets.size()) - 1; i >= 0; --i)
            if (widgets[size_t(i)].enabled && widgets[size_t(i)].hit.has(x, y))
                return i;
        return -1;
    }
    bool resolve_chip(Chip& chip, int hover, bool down) const {
        if (chip.control < 0) return true;
        if (size_t(chip.control) >= widgets.size()) return false;
        int state = chip.control == hover ? (down && (!held || pressed == chip.control) ? 2 : 1) : 99;
        // DC2TY replay slots supply normal/hover artwork, including while held.
        if (dc2ty && page == Page::Scenes && state == 2 &&
            std::find(legacy_rows.begin(),legacy_rows.end(),chip.control) != legacy_rows.end())
            state = 1;
        // DC2PC catalogue rows keep hover artwork while pressed.
        if (dc2pc && !dc2ty && (page == Page::Music || page == Page::Scenes) && state == 2 &&
            std::find(legacy_rows.begin(),legacy_rows.end(),chip.control) != legacy_rows.end())
            state = 1;
        const auto& widget = widgets[size_t(chip.control)];
        if (widget.filled_slider && chip.dst.x == widget.slider_left && chip.dst.h == 16 &&
            chip.dst.w >= widget.slider_right-widget.slider_left) {
            if (chip.state == 2) {
                const int count = std::max(1,widget.slider_count-1);
                const int value = std::clamp(get(widget.slider_bank,widget.slider_index),0,count);
                chip.src.w = chip.dst.w = std::min(chip.src.w,2+value*(widget.slider_right-widget.slider_left)/count);
            } else if (chip.state != 99) return false;
        } else if (dc2pc && chip.state >= 22 && chip.state <= 26) {
            if (widget.slider_bank < 0 || widget.slider_count < 2) return false;
            const int val = std::clamp(get(widget.slider_bank,widget.slider_index),0,widget.slider_count-1);
            if (chip.state == 22) {
                chip.src.w = chip.dst.w = std::clamp(widget.slider_left+val*(widget.slider_right-widget.slider_left)/(widget.slider_count-1)-chip.dst.x,0,chip.src.w);
            } else if (chip.state == 23) {
                chip.dst.x += val*(widget.slider_right-widget.slider_left)/(widget.slider_count-1);
            } else {
                if (widget.slider_stops.size() < size_t(widget.slider_count+1)) return false;
                const bool active = hover == chip.control;
                if ((chip.state == 25 && !active) || (chip.state == 26 && active)) return false;
                const int left = chip.state == 24 ? widget.slider_stops.front() : widget.slider_stops[size_t(val)];
                const int right = chip.state == 24 ? widget.slider_stops.back() : widget.slider_stops[size_t(val+1)];
                chip.src.x += left-chip.dst.x; chip.dst.x = left;
                chip.src.w = chip.dst.w = right-left;
            }
        } else if (chip.state == 6 || chip.state == 8 || chip.state == 10) {
            if (widget.slider_bank < 0) return false;
            const bool active = hover == chip.control;
            if ((chip.state == 6 && active) || (chip.state == 8 && !active) || chip.state == 10) return false;
            const int count = std::max(widget.slider_count-1,1);
            const int val = std::clamp(get(widget.slider_bank,widget.slider_index),0,count);
            chip.dst.x = widget.slider_left+val*(widget.slider_right-widget.slider_left)/count-chip.dst.w/2;
        } else if (chip.state != state) return false;
        return true;
    }
    struct RunState {
        Script* source;
        size_t pc = 0;
        bool action;
        int transfer_depth;
        int control = -1, list_id = -1;
        bool expect_tag = false, running = true;
        std::string entry;
        Command pending;
        Action output;
        void finish(Action value) {
            output = std::move(value);
            running = false;
        }
    };
    void skip_scope(RunState& context, int scope) {
        while (context.pc < context.source->code.size()) {
            const auto& marker = context.source->code[context.pc++];
            if (marker.opcode() == Opcode::SCOPE && marker.p2 == scope)
                return;
        }
    }
    void menu_stop(Opcode, RunState& context, const Command&) { context.finish(context.output); }

    void menu_yield_menu(Opcode, RunState& context, const Command& c) {
        if (context.source->dc2pc || context.source->dc2dm) {
            context.finish(context.output);
            return;
        }
    }

    void menu_scope(Opcode, RunState& context, const Command& c) {
        if (c.p1 == 0)
            skip_scope(context, c.p2);
    }

    void menu_compare(Opcode, RunState& context, const Command& c) {
        const auto& w = c.words;
        int left = get(w[0], w[1]), right = sw(w[2]), op = w[3];
        if (op & 0x80) {
            right = get(w[2] >> 8, w[2] & 255);
            op &= 127;
        }
        bool yes = false;
        switch (op) {
        case 0:
            yes = left == right;
            break;
        case 1:
            yes = left != right;
            break;
        case 2:
            yes = left > right;
            break;
        case 3:
            yes = left < right;
            break;
        case 4:
            yes = left >= right;
            break;
        case 5:
            yes = left <= right;
            break;
        }
        if (context.pc < context.source->code.size() &&
            context.source->code[context.pc].opcode() == Opcode::SCOPE_MARKER) {
            int scope = context.source->code[context.pc++].p1;
            if (!yes)
                skip_scope(context, scope);
        }
    }

    void menu_assign(Opcode, RunState&, const Command& c) {
        const auto& w = c.words;
        int value = sw(w[2]);
        if (w[3] == 1)
            value += get(w[0], w[1]);
        else if (w[3] == 2)
            value = get(w[0], w[1]) - value;
        put(w[0], w[1], value);
    }

    void menu_copy(Opcode, RunState&, const Command& c) {
        const auto& w = c.words;
        put(w[0], w[1], get(w[2], w[3]));
    }

    void menu_sum(Opcode, RunState& context, const Command& c) {
        const auto& w = c.words;
        int sum = 0;
        while (context.pc < context.source->code.size()) {
            const auto& term = context.source->code[context.pc++];
            if (term.opcode() == Opcode::SCOPE_MARKER)
                break;
            sum += get(term.words[0], term.words[1]);
        }
        put(w[0], w[1], sum);
    }

    void menu_add(Opcode, RunState&, const Command& c) {
        const auto& w = c.words;
        put(w[0], w[1], get(w[0], w[1]) + get(w[2], w[3]));
    }

    void menu_sheet(Opcode opcode, RunState& context, const Command& c) {
        if (dc4_profile && opcode == Opcode::LOAD_SLOT && c.p1 == 28) {
            sheets[28] = c.str;
            image(c.str);
            return;
        }
        if ((c.p1 != 0 || (context.source->dc2dm && opcode == Opcode::LOAD_SHEET)) && c.p1 != 28) {
            sheets[c.p1 + (opcode == Opcode::LOAD_SHEET ? (context.source->dc2dm ? 21 : 37) : 0)] = c.str;
            image(c.str);
        }
    }

    void menu_effect(Opcode, RunState&, const Command& c) {
        if (!dc4_profile || c.p1 == 7 || c.p1 == 16) return;
        if (c.p1 == 13 && c.p2 % 10 != 0 && image("SYSTEM/EFFYOUSEI")) {
            if (fairy_lights.active && fairy_lights.parameter == c.p2) return;
            sakura = {};
            sakura_sheet.clear();
            fairy_lights = {};
            fairy_lights.active = true;
            fairy_lights.parameter = c.p2;
            fairy_lights.initialize(sakura_random);
            return;
        }
        fairy_lights = {};
        const auto sheet = sheets.find(28);
        if ((c.p1 == 1 || c.p1 == 9 || c.p1 == 11) && c.p2 % 10 != 0 &&
            sheet != sheets.end() && image(sheet->second)) {
            if (sakura.active && sakura.type == c.p1 && sakura.parameter == c.p2 &&
                sakura_sheet == sheet->second) return;
            sakura = {};
            sakura.active = true;
            sakura.type = c.p1;
            sakura.parameter = c.p2;
            sakura_sheet = sheet->second;
            sakura.initialize(sakura_random);
        } else {
            sakura = {};
            sakura_sheet.clear();
        }
    }

    void menu_background(Opcode, RunState& context, const Command& c) {
        if (context.source->dc2pc) {
            chips.clear();
            if (page == Page::Config || dc2sc) captions.clear();
        }
        background = c.str;
        image(background);
        if (!c.str.empty() && c.str.front() == '*') {
            gallery_view = true;
            context.finish(context.output);
        }
    }

    void menu_legacy_sheet(Opcode opcode, RunState& context, const Command& c) {
        if (context.source->dc2pc) {
            sheets[dc4::opcode_byte(opcode) - dc4::opcode_byte(Opcode::LEGACY_SHEET_1) + 6] =
                c.str;
            image(c.str);
        }
    }

    void menu_clear(Opcode, RunState& context, const Command& c) {
        if (c.p1 == 0) {
            if (context.source->dc2pc) {
                legacy_items.clear(); legacy_rows.clear();
                // A new native layout needs its own artwork boundary. Music
                // and replay catalogues have different numbers of base chips.
                catalogue_drawn = false;
                // Config popups clear hit targets but retain the underlying native pixels.
                const bool preserve_config = page == Page::Config;
                if (preserve_config) {
                    std::vector<Chip> retained;
                    retained.reserve(chips.size());
                    for (auto chip : chips) if (resolve_chip(chip,-1,false)) {
                        chip.control = -1;
                        retained.push_back(std::move(chip));
                    }
                    chips = std::move(retained);
                } else {
                    chips.erase(std::remove_if(chips.begin(),chips.end(),
                                               [](const Chip& chip) { return chip.control >= 0; }),
                                chips.end());
                }
                captions.erase(std::remove_if(captions.begin(), captions.end(),
                                             [&](const Caption& caption) {
                                                 return caption.control >= 0 &&
                                                     (!preserve_config || (caption.state >= 0 && caption.state != 99));
                                             }),
                               captions.end());
                if (preserve_config) for (auto& caption : captions) caption.control = -1;
                widgets.clear();
            } else
                clear_layout();
            context.control = -1;
            context.expect_tag = false;
        }
    }

    void menu_end_control(Opcode, RunState& context, const Command& c) {
        if (c.p1 == 0) {
            context.control = -1;
            context.expect_tag = false;
        }
    }

    void menu_control(Opcode, RunState& context, const Command& c) {
        const auto& w = c.words;
        widgets.push_back(
            {{sw(w[0]), sw(w[1]), sw(w[2]) - sw(w[0]), sw(w[3]) - sw(w[1])}, "", true});
        context.control = int(widgets.size()) - 1;
        context.expect_tag = true;
        if (context.source->dc2pc &&
            (page==Page::Music || page==Page::Scenes)) {
            // List slots have no immediate target; later jumps execute normally.
            if (context.pc >= context.source->code.size() || context.source->code[context.pc].opcode()!=Opcode::JUMP) {
                legacy_rows.push_back(context.control);
                context.expect_tag = false;
            }
        }
    }

    void menu_target(Opcode, RunState& context, const Command& c) {
        if (context.expect_tag && context.control >= 0) {
            widgets[size_t(context.control)].tag = c.str;
            widgets[size_t(context.control)].enabled = !c.str.empty();
            context.expect_tag = false;
        } else {
            auto at = context.source->labels.find(c.str);
            if (at != context.source->labels.end()) {
                context.pc = at->second;
                context.control = -1;
            }
        }
    }

    void menu_chip_position(Opcode, RunState& context, const Command& c) { context.pending = c; }

    void menu_chip(Opcode, RunState& context, const Command& c) {
        const auto& w = c.words;
        if (context.pending.opcode() == Opcode::END)
            return;
        if (context.source->dc2pc && context.pending.opcode() == Opcode::LIST_RECT) {
            // raw55 owns the vertical catalogue scrollbar. The following
            // raw52 is its redraw rectangle, not a sprite-sheet chip.
            const bool music_scroll = dc2pc && !dc2ty && page == Page::Music;
            if (page != Page::Scenes && !music_scroll) { context.pending = Command{}; return; }
            const auto& p = context.pending.words;
            const Rect bounds{sw(p[0]),sw(p[1]),sw(p[2])-sw(p[0]),sw(p[3])-sw(p[1])};
            // DC2TY hides the track beyond x=800; centring a wider thumb must not expose it.
            if (bounds.w<=0 || bounds.h<=0 || bounds.x>=profile->canvas_width ||
                bounds.y>=profile->canvas_height || bounds.x+bounds.w<=0 || bounds.y+bounds.h<=0) {
                context.pending = Command{};
                return;
            }
            Widget widget{bounds,"#catalogue:scroll",true};
            widget.slider_bank = music_scroll ? 3 : 206;
            widget.slider_index = music_scroll ? 25 : 80;
            widget.slider_left = widget.hit.y;
            widget.slider_right = widget.hit.y + widget.hit.h - widget.hit.w;
            widget.vertical = true;
            widget.slider_image = sheets[music_scroll ? 6 : 8];
            widgets.push_back(std::move(widget));
            context.pending = Command{};
            return;
        }
        int chip_state = sw(w[3]);
        if(context.source->dc2pc && context.control>=0 && context.pending.opcode()==Opcode::BUTTON_POSITION && chip_state==20) {
            auto& widget=widgets[size_t(context.control)];
            widget.slider_bank=uint16_t(context.pending.words[1]-context.pending.words[3]); widget.slider_index=w[0];
            widget.slider_count=uint16_t(context.pending.words[0]-context.pending.words[2]);
            widget.slider_left=sw(context.pending.words[0]); widget.slider_right=sw(context.pending.words[1]);
            context.pending = Command{};
            return;
        }
        if(context.source->dc2pc && context.control>=0 && context.pending.opcode()==Opcode::BUTTON_POSITION && chip_state==21) {
            auto& widget=widgets[size_t(context.control)];
            widget.slider_stops={widget.slider_left,sw(context.pending.words[0]),sw(context.pending.words[1]),
                sw(uint16_t(context.pending.words[0]-context.pending.words[2])),
                sw(uint16_t(context.pending.words[1]-context.pending.words[3]))};
            context.pending = Command{};
            return;
        }
        if (context.pending.opcode() == Opcode::LEGACY_LIST_ITEM) {
            const auto& p = context.pending.words;
            legacy_items[context.list_id].chip = {sheets[w[2]],
                {sw(p[2]), sw(p[3]), sw(w[0])-sw(p[2]), sw(w[1])-sw(p[3])}, {}, 99, -1};
            context.pending = Command{};
            return;
        }
        const bool window_opacity = dc2dm && context.source->dc2dm && page == Page::Config && (w[2] & 0x80);
        const int sheet = window_opacity ? w[2] & 0x3F : w[2];
        Chip chip{sheets[sheet],
                  {sw(context.pending.words[2]), sw(context.pending.words[3]), w[0], w[1]},
                  {sw(context.pending.words[0]), sw(context.pending.words[1]), w[0], w[1]},
                  chip_state,
                   context.control, window_opacity};
        if (context.source->dc2pc && context.pending.opcode() == Opcode::CHIP_POSITION) {
            chip.src.w -= chip.src.x;
            chip.src.h -= chip.src.y;
            chip.dst.w = chip.src.w;
            chip.dst.h = chip.src.h;
        }
        if (context.pending.opcode() == Opcode::BUTTON_POSITION && context.control >= 0) {
            auto& widget = widgets[size_t(context.control)];
            if (chip_state == 5) {
                widget.slider_bank = context.pending.words[3];
                widget.slider_index = w[0];
                widget.slider_count = context.pending.words[2];
                widget.slider_left = sw(context.pending.words[0]);
                widget.slider_right = sw(context.pending.words[1]);
            } else if (context.source->dc2dm && chip_state == 6 && w[0] == 2 && w[1] == 16) {
                widget.filled_slider = true;
            } else if (context.source->dc2pc && chip_state>=22 && chip_state<=26)
                chips.push_back(chip);
            else if (chip_state == 6 || chip_state == 8 || chip_state == 10)
                chips.push_back(chip);
            else if (chip_state == 99 || chip_state == 1 || chip_state == 2)
                chips.push_back(chip);
        } else if (context.pending.opcode() == Opcode::CHIP_POSITION) {
            chip.control = -1;
            chips.push_back(chip);

        } else if (context.pending.opcode() == Opcode::LIST_BACKGROUND_POSITION && chip_state >= 0)
            list_back[chip_state == 99 ? 0 : std::min(chip_state, 2)] = chip;
        else if (context.pending.opcode() == Opcode::LIST_TITLE_POSITION && context.list_id >= 0 &&
                 (chip_state == 99 || chip_state == 1 || chip_state == 2))
            list_titles[context.list_id][chip_state == 99 ? 0 : chip_state] = chip;
        context.pending = Command{};
    }

    void menu_list_rect(Opcode, RunState& context, const Command& c) {
        if (context.source->dc2pc) { context.pending = c; return; }
        const auto& w = c.words;
        list_rects.push_back({sw(w[0]), sw(w[1]), sw(w[2]) - sw(w[0]), sw(w[3]) - sw(w[1])});
    }

    void menu_list_id(Opcode, RunState& context, const Command& c) {
        const auto& w = c.words;
        context.list_id = w[0];
        context.pending = Command{};
    }

    void menu_legacy_list_item(Opcode, RunState& context, const Command& c) {
        context.list_id = c.words[0];
        context.pending = c;
        context.expect_tag = false;
    }
    void menu_choice(Opcode, RunState& context, const Command& c) {
        if (context.source->dc2pc && context.list_id >= 0)
            legacy_items[context.list_id].tag = c.str;
    }
    void menu_bgm(Opcode, RunState& context, const Command& c) {
        if (!context.action || (!context.source->dc2pc && !context.source->dc2dm)) return;
        const int id = c.words[0];
        if (id == 255) context.output = {Type::StopMusic};
        else if (id >= 0 && size_t(id) < bgm_names.size()) {
            put(100,26,c.words[1] < 2 ? 0 : 1);
            if ((dc2ty || dc2sc) && page == Page::Music) put(99,250,0);
            context.output = {Type::PlayMusic,id,bgm_names[size_t(id)]};
        }
    }

    void menu_stop_bgm(Opcode, RunState& context, const Command&) {
        if (context.action && context.source->dc2sc)
            context.output = {Type::StopMusic};
    }

    void menu_caption(Opcode opcode, RunState& context, const Command& c) {
        const auto& w = c.words;
        if (context.pc < context.source->code.size()) {
            const auto& text = context.source->code[context.pc++];
            if(context.source->dc2pc && opcode==Opcode::CONTROL_CAPTION && context.list_id>=0) {
                legacy_items[context.list_id].captions.push_back(
                    {sw(w[0]),sw(w[1]),16,-1,-1,text.str});
                return;
            }
            if (dc2dm && context.source->dc2dm && page == Page::Config && opcode == Opcode::CAPTION) {
                // raw67's third word is newline spacing; the glyph cell is 22px.
                Caption caption{sw(w[0]),sw(w[1]),22,-1,99,text.str};
                caption.line_spacing = w[2];
                caption.dc2dm_preview = true;
                caption.unicode = dc4scene::sjis_to_utf16(text.str);
                caption.translated = dc2dm_preview_translation(&caption.unicode);
                caption.preview_count = std::count_if(caption.unicode.begin(),caption.unicode.end(),
                    [](char16_t ch) { return ch != u'\n' && ch != u'\r'; });
                const int inverse = 11-std::clamp(get(99,26),0,11);
                caption.preview_revealed = inverse >= 1 && inverse <= 3 ? 4-inverse : 1;
                if (context.pc < context.source->code.size()) {
                    const auto& effect = context.source->code[context.pc];
                    caption.animated = effect.raw_op == 0x5B && effect.words[0] == 0x110C;
                }
                captions.push_back(std::move(caption));
                return;
            }
            if ((dc2ty || dc2sc) && page == Page::Config && opcode == Opcode::CAPTION &&
                w[0] == 290 && w[1] == 266 && w[3] == 7) {
                auto label = dc4scene::sjis_to_utf16(text.str);
                for (auto& ch : label) {
                    if (ch >= 0xFF01 && ch <= 0xFF5E) ch -= 0xFEE0;
                    if (ch == 0x3000) ch = u' ';
                }
                const bool translated = label == u"Reset Config?";
                if (translated || label == u"初期化しますか？" || label == u"初期化しますか?") {
                    // raw60 supplies line spacing; the native reset label uses 28px, palette 7, no shadow.
                    Caption caption{sw(w[0]),sw(w[1]),28,-1,99,text.str};
                    caption.dc2ty_reset_prompt = true;
                    caption.translated = translated;
                    caption.unicode = translated ? std::move(label) : dc4scene::sjis_to_utf16(text.str);
                    captions.push_back(std::move(caption));
                    return;
                }
            }
            Caption cap{sw(w[0]), sw(w[1]), opcode == Opcode::CAPTION ? int(w[2]) : (dc2sc ? 16 : 20),
                        opcode == Opcode::CONTROL_CAPTION ? context.control : -1,
                        opcode == Opcode::CONTROL_CAPTION ? int(w[3]) : 99, text.str};
            if (dc2sc && page == Page::Music && opcode == Opcode::CAPTION) {
                captions.clear();
                cap.x = std::max(cap.x, 76);
                cap.size = 16;
                cap.max_width = 338;
            }
            if (dc2sc && page == Page::Scenes && opcode == Opcode::CONTROL_CAPTION) {
                cap.dc2ty_scene = true;
                cap.dc2ty_scene_title = true;
                cap.max_width = 160;
            }
            captions.push_back(std::move(cap));
        }
    }

    void menu_entry(Opcode, RunState& context, const Command& c) { context.entry = c.str; }

    void menu_transfer(Opcode, RunState& context, const Command& c) {
        const std::string dest = key(c.str);
        if (dc2sc) {
            if (dest == "title_01" || dest == "title_main") {
                story_select = false;
                page = context.entry == "extra" ? Page::Extras : Page::Title;
                context.finish(run("title_01", page == Page::Extras ? "extra" : "menu0", false,
                                   context.transfer_depth + 1));
                return;
            }
            if (dest == "story_select") {
                story_select = true;
                script_name = "story_select";
                sc_story_entry = "main";
                put(8, 0, 0);
                context.finish(run("story_select", "main", false, context.transfer_depth + 1));
                return;
            }
            if (dest == "option") {
                if (page != Page::Config) config_return = page;
                page = Page::Config;
                context.finish(run("option", "menu0", context.action, context.transfer_depth + 1));
                return;
            }
            if (dest == "scr_bgm") {
                story_select = false;
                page = Page::Music;
                script_name = "scr_bgm";
                context.finish(run("scr_bgm", "", false, context.transfer_depth + 1));
                return;
            }
            if (dest == "cg_mode" || dest.rfind("cg_mode_", 0) == 0) {
                story_select = false;
                page = Page::Gallery;
                const std::string target = dest == "cg_mode" ? "cg_mode_otm" : dest;
                script_name = target;
                context.finish(run(target, "", false, context.transfer_depth + 1));
                return;
            }
            if (dest.rfind("af_", 0) == 0 || dest.rfind("dm_", 0) == 0 ||
                dest.rfind("haru_", 0) == 0 || dest.rfind("kun_", 0) == 0) {
                story_select = false;
                page = Page::Scenes;
                script_name = dest;
                context.finish(run(dest, "", false, context.transfer_depth + 1));
                return;
            }
            if (dest == "load") { context.finish({Type::Load}); return; }
            if (dest == "save") { context.finish({Type::Save}); return; }
            story_select = false;
            context.finish({page == Page::Scenes ? Type::StartScene : Type::NewGame,
                            -1, c.str, context.entry});
            return;
        }
        if (dc2fl) {
            if (dest == "main") {
                story_select = false;
                page = context.entry == "extra" ? Page::Extras : Page::Title;
                context.finish(run(dest, page == Page::Extras ? "extra" : "main", false,
                                   context.transfer_depth + 1));
                return;
            }
            if (dest == "sce_sel" || dest == "sce_sel01" || dest == "sce_sel02" || dest == "sce_sel03") {
                story_select = true;
                script_name = dest;
                if (dest != "sce_sel") put(3, 0, 0);
                context.finish(run(dest, "main", false, context.transfer_depth + 1));
                return;
            }
            if (dest == "option") {
                if (page != Page::Config) config_return = page;
                page = Page::Config;
                context.finish(run(dest, context.entry, context.action, context.transfer_depth + 1));
                return;
            }
            if (dest.rfind("cg_", 0) == 0 || dest.rfind("sce_", 0) == 0 || dest == "music") {
                story_select = false;
                page = dest == "music" ? Page::Music : dest.rfind("cg_", 0) == 0 ? Page::Gallery : Page::Scenes;
                context.finish(run(dest, context.entry, false, context.transfer_depth + 1));
                return;
            }
            if (dest == "load") { context.finish({Type::Load}); return; }
            if (dest == "save") { context.finish({Type::Save}); return; }
            story_select = false;
            context.finish({page == Page::Scenes ? Type::StartScene : Type::NewGame,
                            -1, c.str, context.entry});
            return;
        }
        if (dc2ty && dest == "main") {
            page = context.entry == "extra" ? Page::Extras : Page::Title;
            context.finish(run(dest, page == Page::Extras ? "extra" : "main", false,
                               context.transfer_depth + 1));
            return;
        }
        if (context.source->dc2dm) {
            if (dest == "load" || dest == "save") {
                context.finish({dest == "load" ? Type::Load : Type::Save});
                return;
            }
            if (dest == "main") {
                page = context.entry == "ex_main" || context.entry == "rex" ? Page::Extras : Page::Title;
            } else if (dest == "option") {
                if (page != Page::Config) config_return = page;
                page = Page::Config;
            } else if (dest == "cgmode" || dest.rfind("cg_", 0) == 0) {
                page = Page::Gallery;
            } else if (dest == "scemode" || dest.rfind("sce_", 0) == 0) {
                page = Page::Scenes;
            } else if (dest == "music") {
                page = Page::Music;
            } else {
                context.finish({page == Page::Scenes ? Type::StartScene : Type::NewGame,
                                -1, c.str, context.entry, dest == "minigame" ? 19 : 0});
                return;
            }
            context.finish(run(dest, context.entry, context.action, context.transfer_depth + 1));
            return;
        }
        if (context.source->dc2pc) {
            if (dest.rfind("title_", 0) == 0) {
                page = context.entry == "rextra" ? Page::Extras : Page::Title;
                title_script = dest;
                context.finish(
                    run(dest, context.entry, context.action, context.transfer_depth + 1));
                return;
            }
            if (dest == "option") {
                if (page != Page::Config) config_return = page;
                page = Page::Config;
                context.finish(
                    run(dest, context.entry, context.action, context.transfer_depth + 1));
                return;
            }
            if (dest.rfind("cg_",0)==0 || (dest.rfind("sce_",0)==0 && dest!="sce_select") || dest=="music" || dest=="interview") {
                page = dest=="interview" ? Page::Interview : dest=="music" ? Page::Music : dest.rfind("cg_",0)==0 ? Page::Gallery : Page::Scenes;
                context.finish(run(dest,context.entry,false,context.transfer_depth+1));
                return;
            }
            if (dest == "load") {
                context.finish({Type::Load});
                return;
            }
            if (dest == "save") {
                context.finish({Type::Save});
                return;
            }
            context.finish({page == Page::Scenes ? Type::StartScene : Type::NewGame,
                            -1, c.str, context.entry});
            return;
        }
        if (dest.rfind("cg_", 0) == 0 || dest.rfind("sce_", 0) == 0) {
            page = dest.rfind("cg_", 0) == 0 ? Page::Gallery : Page::Scenes;
            context.finish(run(dest, context.entry, context.action, context.transfer_depth + 1));
            return;
        }
        if (dest == "main") {
            page = Page::Extras;
            context.finish(run("main", "ex_main", false, context.transfer_depth + 1));
            return;
        }
        if (dest.rfind("dc4_", 0) == 0) {
            context.finish({Type::StartScene, -1, c.str, context.entry});
            return;
        }
        if (dest == "save") {
            context.finish({Type::Save});
            return;
        }
        if (dest == "load") {
            context.finish({Type::Load});
            return;
        }
        context.finish(context.output);
    }

    void menu_voice(Opcode, RunState& context, const Command& c) {
        if (context.source->dc2dm && c.raw_op == 0x3E) {
            if (context.control >= 0)
                widgets[size_t(context.control)].voice = c.str;
            return;
        }
        if ((context.source->dc2ty || context.source->dc2fl || context.source->dc2sc) && c.raw_op == 0x3D) {
            if (context.control >= 0) widgets[size_t(context.control)].voice = c.str;
            return;
        }
        // DC2PC raw 3D attaches a sound to the preceding button. It is not
        // immediate VOICE (raw 36); playing it while rebuilding a destination
        // page cuts into the host's actual entry announcement.
        if (context.source->dc2pc && (c.raw_op == 0x3D || c.str == "-")) return;
        if (context.action)
            context.output = {Type::PlayVoice, -1, c.str, {}};
    }

    void menu_playlist(Opcode, RunState& context, const Command& c) {
        if (context.source->dc2dm && c.p1 == 213) {
            dc2dm_music_layout();
            context.finish(context.output);
            return;
        }
        if (c.p1 == 202)
            put(3, 0, playlist.count(music_top + c.p2) ? 1 : 0);
    }

    void dispatch_menu_opcode(Opcode opcode, RunState& context, const Command& c) {
        using Handler = void (Impl::*)(Opcode, RunState&, const Command&);
        static const auto handlers = [] {
            std::array<Handler, 256> table{};
            const struct {
                Opcode opcode;
                Handler handler;
            } operations[] = {
                {Opcode::END, &Impl::menu_stop},
                {Opcode::RETURN, &Impl::menu_stop},
                {Opcode::EXIT, &Impl::menu_stop},
                {Opcode::WAIT_INPUT, &Impl::menu_yield_menu},
                {Opcode::SCOPE, &Impl::menu_scope},
                {Opcode::COMPARE, &Impl::menu_compare},
                {Opcode::ASSIGN, &Impl::menu_assign},
                {Opcode::COPY, &Impl::menu_copy},
                {Opcode::SUM, &Impl::menu_sum},
                {Opcode::ADD, &Impl::menu_add},
                {Opcode::LOAD_SLOT, &Impl::menu_sheet},
                {Opcode::LOAD_SHEET, &Impl::menu_sheet},
                {Opcode::EFFECT_SETUP, &Impl::menu_effect},
                {Opcode::BACKGROUND, &Impl::menu_background},
                {Opcode::LEGACY_SHEET_1, &Impl::menu_legacy_sheet},
                {Opcode::LEGACY_SHEET_2, &Impl::menu_legacy_sheet},
                {Opcode::LEGACY_SHEET_3, &Impl::menu_legacy_sheet},
                {Opcode::CLEAR_LAYOUT, &Impl::menu_clear},
                {Opcode::END_CONTROL, &Impl::menu_end_control},
                {Opcode::CONTROL, &Impl::menu_control},
                {Opcode::JUMP, &Impl::menu_target},
                {Opcode::BUTTON_POSITION, &Impl::menu_chip_position},
                {Opcode::LIST_BACKGROUND_POSITION, &Impl::menu_chip_position},
                {Opcode::LIST_TITLE_POSITION, &Impl::menu_chip_position},
                {Opcode::CHIP_POSITION, &Impl::menu_chip_position},
                {Opcode::CHIP, &Impl::menu_chip},
                {Opcode::LIST_RECT, &Impl::menu_list_rect},
                {Opcode::LIST_ID, &Impl::menu_list_id},
                {Opcode::LEGACY_LIST_ITEM, &Impl::menu_legacy_list_item},
                {Opcode::LIST_TAG, &Impl::menu_choice},
                {Opcode::PLAY_BGM_ONCE, &Impl::menu_bgm},
                {Opcode::STOP_BGM, &Impl::menu_stop_bgm},
                {Opcode::CONTROL_CAPTION, &Impl::menu_caption},
                {Opcode::CAPTION, &Impl::menu_caption},
                {Opcode::ENTRY, &Impl::menu_entry},
                {Opcode::TRANSFER, &Impl::menu_transfer},
                {Opcode::TRANSFER_ALT, &Impl::menu_transfer},
                {Opcode::VOICE, &Impl::menu_voice},
                {Opcode::SYSTEM_SERVICE, &Impl::menu_playlist},
            };
            for (const auto& operation : operations)
                table[dc4::opcode_byte(operation.opcode)] = operation.handler;
            return table;
        }();
        if (const auto handler = handlers[dc4::opcode_byte(opcode)])
            (this->*handler)(opcode, context, c);
    }
    Action run(std::string name, std::string label, bool action, int transfer_depth = 0) {
        if (transfer_depth > 8) {
            last_error = "Menu transfer depth exceeded";
            return {};
        }
        Script* source = script(name);
        if (!source)
            return {};
        script_name = key(name);
        RunState context{source, 0, action, transfer_depth};
        if (!label.empty()) {
            if (source->dc2sc) {
                for (const auto& pre : source->code) {
                    if (pre.opcode() == Opcode::LABEL) break;
                    if (pre.opcode() == Opcode::LEGACY_SHEET_1 ||
                        pre.opcode() == Opcode::LEGACY_SHEET_2 ||
                        pre.opcode() == Opcode::LEGACY_SHEET_3) {
                        menu_legacy_sheet(pre.opcode(), context, pre);
                    }
                }
            }
            const auto at = source->labels.find(label);
            if (at == source->labels.end()) {
                last_error = "Missing menu label: " + label;
                return {};
            }
            context.pc = at->second;
        }
        std::map<size_t, int> visits;
        for (size_t budget = 0;
             context.running && context.pc < source->code.size() && budget < 30000; ++budget) {
            const Command c = source->code[context.pc++];
            if (c.opcode() == Opcode::LABEL && ++visits[context.pc] > 3) {
                last_error = "Menu loop without event yield: " + c.str;
                break;
            }
            dispatch_menu_opcode(c.opcode(), context, c);
        }
        if (source->dc2pc && script_name == key(name)) legacy_list_rows();
        return context.output;
    }
    void legacy_list_rows() {
        if (legacy_items.empty() || legacy_rows.empty()) return;
        // Retain the authored controls/artwork and replace only catalogue rows.
        if (!catalogue_drawn) {
            catalogue_chips=chips.size(); catalogue_captions=captions.size(); catalogue_drawn=true;
        } else {
            chips.resize(catalogue_chips); captions.resize(catalogue_captions);
        }
        const int top = std::clamp(page==Page::Music?get(3,25):get(206,80),0,
            std::max(0,int(legacy_items.size())-int(legacy_rows.size())));
        if(page==Page::Music)put(3,25,top);else put(206,80,top);
        put(99,246,top);
        for (auto& widget : widgets) if (widget.vertical)
            widget.slider_count = std::max(1,int(legacy_items.size())-int(legacy_rows.size())+1);
        auto item=legacy_items.begin();
        std::advance(item,top);
        for (size_t row=0;row<legacy_rows.size();++row) {
            const int control=legacy_rows[row];
            if (item==legacy_items.end()) break;
            auto& widget=widgets[size_t(control)];
            widget.tag=item->second.tag;
            widget.enabled=!widget.tag.empty();
            Chip chip=item->second.chip;
            chip.dst=widget.hit; chip.dst.w=chip.src.w; chip.dst.h=chip.src.h;
            const auto name=item->first>=0 && size_t(item->first)<scene_names.size()?
                key(scene_names[size_t(item->first)]):std::string{};
            if (dc2ty && page==Page::Scenes && widget.enabled &&
                (name=="set_0214_f1_214" || name=="ty_myu06_f2_myu")) {
                // The native executable marks these two scenes with the sheet's pink rim.
                chips.push_back({sheets[7],{0,328,232,56},widget.hit,99,control});
                chips.push_back({sheets[7],{0,384,232,56},widget.hit,1,control});
            }
            chips.push_back(chip);
            if (page == Page::Scenes && widget.enabled && item->first >= 0 &&
                size_t(item->first) < scene_names.size()) {
                if (dc2ty) {
                    const int header=dc2ty_scene_header(name);
                    std::ostringstream text;
                    if (header==1) text<<" prologue";
                    else if (header==2) text<<" epilogue";
                    else if (header>=100) text<<std::setw(2)<<header/100<<"\x8c\x8e"
                                              <<std::setw(2)<<header%100<<"\x93\xfa";
                    if (header) {
                        const int x=item->second.captions.empty()?58:item->second.captions.front().x;
                        Caption caption{widget.hit.x+x,widget.hit.y+6,16,control,-1,text.str(),widget.hit.w-x-12};
                        caption.dc2ty_scene=true;
                        captions.push_back(std::move(caption));
                    }
                } else {
                    // DC2PC's replay catalogue uses route_MMDD_section names.
                    // The global list ID points at that same NAMES.DAT entry.
                    const auto underscore = name.find('_');
                    if (underscore != std::string::npos && underscore + 5 < name.size() && name[underscore+5] == '_') {
                        const auto date = name.substr(underscore+1, 4);
                        if (std::all_of(date.begin(), date.end(), [](unsigned char c){return std::isdigit(c);})) {
                            const int month=std::stoi(date.substr(0,2)), day=std::stoi(date.substr(2));
                            if (month>=1 && month<=12 && day>=1 && day<=31) {
                                const std::string text=std::to_string(month)+"\x8c\x8e"+std::to_string(day)+"\x93\xfa";
                                captions.push_back({widget.hit.x+70,widget.hit.y+2,16,control,-1,text,std::max(1,widget.hit.w-74)});
                            }
                        }
                    }
                }
            }
            for(auto caption:item->second.captions) {
                caption.dc2ty_scene=dc2ty && page==Page::Scenes;
                caption.dc2ty_scene_title=caption.dc2ty_scene;
                caption.max_width=std::max(1,widget.hit.w-caption.x-(caption.dc2ty_scene?12:4));
                caption.x+=widget.hit.x;caption.y+=widget.hit.y;
                caption.control=control;
                captions.push_back(std::move(caption));
            }
            ++item;
        }
    }
    int music_count() const { return dc2dm ? int(dc2dm_music_ids.size()) : int(list_titles.size()); }
    int music_max_scroll() const {
        return std::max(0, music_count() - int(list_rects.size()));
    }
    int music_bgm_id(int row) const {
        if (dc2dm) return row >= 0 && size_t(row) < dc2dm_music_ids.size() ? dc2dm_music_ids[size_t(row)] : -1;
        // Modern music.mes rows start at zero; NAMES.DAT reserves BGM 0
        // for the dummy music/000. The catalogue starts with music/001.
        return row + 1;
    }
    bool music_unlocked(int row) const {
        const int id = music_bgm_id(row);
        if (row < 0 || id < 0 || size_t(id) >= bgm_names.size()) return false;
        // DC2DM.EXE's native service 213 (0x414C37) lists and plays every entry
        // in its 73-track table directly without gating rows on bank 96.
        if (dc2dm) return true;
        return list_titles.count(row) && seen_music.count(key(bgm_names[size_t(id)]));
    }
    std::u16string dc2dm_music_title(int row) const {
        const int id = music_bgm_id(row);
        for (const auto& track : Dc2DmMusicTracks)
            if (track.id == id) return track.title;
        return {};
    }
    void dc2dm_music_layout() {
        clear_layout();
        const auto button = [&](const char* tag, Rect hit, Rect source, int pitch, bool selected = false,
                                const char* sheet = "system/music_chip") {
            const int control = int(widgets.size());
            widgets.push_back({hit,tag});
            for (int state = 0; state < 3; ++state) {
                auto src = source;
                src.y += (selected && state == 0 ? 2 : state) * pitch;
                chips.push_back({sheet,src,hit,state == 0 ? 99 : state,control});
            }
        };
        // Service 213 owns these controls; the script supplies only the two atlases.
        button("back",{66,290,92,54},{16,135,92,54},56);
        const bool playing = music_selected >= 0 && !get(3,11);
        button(playing ? "stop" : "play",{168,290,72,50},{120,playing ? 135 : 305,72,50},56);
        button("next",{250,290,90,54},{203,135,90,54},56);
        button("#dm:loop0",{102,373,60,45},{203,306,60,45},47,get(100,26)==0);
        button("#dm:loop1",{173,373,63,45},{273,306,63,45},47,get(100,26)==1);
        button("#dm:loop2",{247,373,60,45},{347,306,60,45},47,get(100,26)==2);
        button("return",{928,498,82,67},{8,362,82,67},69,false,"system/ex_chip");
        for (int row = 0; row < 10; ++row) list_rects.push_back({467,77+row*41,485,34});
        music_top = std::clamp(music_top,0,music_max_scroll());
        for (size_t row = 0; row < list_rects.size(); ++row) {
            const int item = music_top+int(row);
            if (item >= music_count()) break;
            const bool unlocked = music_unlocked(item);
            const int control = int(widgets.size());
            const auto hit = list_rects[row];
            widgets.push_back({hit,"#music:"+std::to_string(item),unlocked});
            chips.push_back({"system/music_chip",{494,88,12,13},{hit.x-27,hit.y+9,12,13}});
            char number[8];
            std::snprintf(number,sizeof(number),"%03d",item+1);
            const std::string digits(number);
            captions.push_back({hit.x-14,hit.y+5,12,-1,99,{},36,
                                std::u16string(digits.begin(),digits.end())});
            captions.push_back({hit.x+39,hit.y+5,12,-1,99,{},hit.w-41,
                                unlocked ? dc2dm_music_title(item) : u"????????"});
        }
        if (music_selected >= 0) {
            char number[12];
            std::snprintf(number,sizeof(number),"%03d : ",music_selected+1);
            const std::string prefix(number);
            captions.push_back({64,203,12,-1,99,{},300,
                                std::u16string(prefix.begin(),prefix.end())+dc2dm_music_title(music_selected)});
        }
        const Rect track{963,90,9,385};
        chips.push_back({"system/music_chip",{436,90,9,385},track});
        const int top = 90+music_top*353/std::max(1,music_max_scroll());
        chips.push_back({"system/music_chip",{424,33,28,32},{953,top,28,32}});
        widgets.push_back({{950,77,34,402},"#music:scroll",true,-2,0,music_max_scroll()+1,90,443});
    }
    void music_rows() {
        if (page != Page::Music || movie_menu || dc2dm)
            return;
        music_top = std::clamp(music_top, 0, music_max_scroll());
        for (size_t i = 0; i < list_rects.size(); ++i) {
            int id = music_top + int(i);
            if (list_titles.find(id) == list_titles.end())
                continue;
            const bool unlocked = music_unlocked(id);
            const Rect r = list_rects[i];
            int control = int(widgets.size());
            widgets.push_back({r, "#music:" + std::to_string(id), unlocked});
            for (int s = 0; s < 3; ++s) {
                Chip back = list_back[size_t(s)];
                back.control = control;
                back.state = s == 0 ? 99 : s;
                back.dst.x += r.x;
                back.dst.y += r.y;
                chips.push_back(back);
                if (unlocked) {
                    Chip title = list_titles[id][size_t(s)];
                    title.control = control;
                    title.state = s == 0 ? 99 : s;
                    title.dst.x += r.x;
                    title.dst.y += r.y;
                    chips.push_back(title);
                }
            }
            if (!unlocked) {
                const Rect title = list_titles[id][0].dst;
                captions.push_back({r.x + title.x, r.y + title.y, 24, -1, 99,
                                    "??????", title.w});
            }
        }
        widgets.push_back({{1072, 216, 40, 384}, "#music:scroll", true, -2, 0, music_max_scroll()+1, 216, 600});
    }
    void movie_back_control() {
        // qmovie leaves the Music page visible but replaces its controls.
        // Keep the authored return button interactive without enabling the
        // music rows, playback controls or volume slider beneath the popup.
        for (size_t i = 0; i < music_underlay_widgets.size(); ++i) {
            const auto& widget = music_underlay_widgets[i];
            if (widget.tag != "return" && widget.tag != "rmain" && widget.tag != "retchk" && widget.tag != "ret_main") continue;
            const int control = int(widgets.size());
            widgets.push_back(widget);
            for (auto chip : music_underlay) if (chip.control == int(i)) {
                chip.control = control;
                chips.push_back(std::move(chip));
            }
        }
    }
    void rebuild(bool music_entry = false) {
        if (!ready || gallery_view)
            return;
        gallery_menu_frame.clear();
        gallery_outgoing.clear();
        gallery_duration = 0;
        held = false;
        pressed = -1;
        put(9, 7, in_game ? 0 : 1);
        put(9, 87, latest ? 0 : 1);
        put(9, 91, 1);
        clear_layout();
        if (dc2ty && story_select) { story_picker(); return; }
        if (dc2fl && story_select) { run(script_name, "main", false); return; }
        if (dc2sc && story_select) { run("story_select", sc_story_entry, false); return; }
        switch (page) {
        case Page::Title:
            // Main selects the authored DC2PC title variant from progression flags.
            run(dc2sc ? "title_01" : "main", dc2sc ? "menu0" : profile->title_entry, false);
            break;
        case Page::Extras:
            run(dc2sc ? "title_01" : dc2pc && !dc2ty && !dc2fl ? title_script : "main",
                dc2sc ? "extra" : dc2pc && !dc2ty && !dc2fl ? "rextra" : profile->extras_entry, false);
            break;
        case Page::Config:
            if (dc2pc) {
                run(profile->config_script, profile->config_entry, false);
            } else {
                put(3, 97, 2);
                run(script(profile->config_script) ? profile->config_script : "option",
                    profile->config_entry, false);
            }
            break;
        case Page::Gallery:
        case Page::Scenes:
            if (dc2sc) run(script_name, "", false);
            else run(script_name, dc2dm && (script_name == "cgmode" || script_name == "scemode") ? "" : "menu", false);
            break;
        case Page::Music:
            if (dc2dm) run("music", "nostopMUSIC", false);
            else if (dc2sc) run("scr_bgm", music_entry ? "" : "main", false);
            else if (dc2pc) run("music", dc2ty && music_entry ? "" : "menu", false);
            else {
                run("music", movie_menu ? "qmovie" : "menu", false);
                if (movie_menu) movie_back_control();
                else music_rows();
            }
            break;
        case Page::Interview:
            run("interview", "menu", false);
            break;
        }
    }
    void story_picker() {
        static const char* routes[]={"hyd","set","mhr","myu"};
        background="system/sce_select_"+std::string(story_selected<0?"back":routes[story_selected]);
        static const Rect hits[]={{552,32,233,113},{552,160,233,113},{552,288,233,113},{552,416,233,113},{610,541,113,33}};
        static const Rect normal[]={{528,8,272,160},{528,136,272,152},{528,248,272,176},{528,368,272,180},{610,541,112,32}};
        static const int source_y[]={0,160,312,488,668};
        static const int selected_y[]={0,160,328,504};
        for (int id=0;id<5;++id)
            widgets.push_back({hits[id],id==4?"#ty:story:back":"#ty:story:"+std::to_string(id),true});
        const auto row=[&](int id) {
            Rect dst=normal[id];
            int x=0,y=source_y[id],hover_x=id==4?112:272;
            if (id<4 && story_selected>=0) {
                if (id==story_selected) {
                    x=544; y=selected_y[id]; hover_x=816;
                    if (id==1) { dst.y=120; dst.h=168; }
                } else x=hover_x=1092+272*story_selected;
            }
            for (int state:{99,1,2})
                chips.push_back({"system/sce_select_chip",{state==99?x:hover_x,y,dst.w,dst.h},dst,state,id});
        };
        for(int id=0;id<5;++id)if(id!=story_selected)row(id);
        if(story_selected>=0)row(story_selected);
    }
    void begin_story_transition() {
        story_elapsed=0;
        story_duration=visual_effects_enabled && get(99,10) ? uint32_t(get(3,35)*get(3,33)) : 0;
        story_outgoing.clear();
        if (!story_duration) return;
        story_outgoing.assign(FrameBytes,0);
        for(size_t i=3;i<story_outgoing.size();i+=4)story_outgoing[i]=255;
        if (auto* back=image(background))
            blit(*back,{0,0,back->w,back->h},destination({0,0,800,600}),&story_outgoing);
        for (const auto& chip:chips) if(chip.control<0 || chip.state==99)
            if(auto* source=image(chip.image))blit(*source,chip.src,destination(chip.dst),&story_outgoing);
    }
    Action play_music(int selected, int direction = 1) {
        const int count = music_count();
        if (!count) return {};
        selected = (selected % count + count) % count;
        for (int n = 0; n < count; ++n) {
            int id = (selected + direction * n + count) % count;
            if (music_unlocked(id) && (dc2dm || !get(100, 21) || playlist.count(id))) {
                music_selected = id;
                put(3, 11, 0);
                put(99, 187, id);
                put(99, 189, 0);
                rebuild();
                return {Type::PlayMusic, id, bgm_names[size_t(music_bgm_id(id))], {}};
            }
        }
        return {};
    }
    Action slider(int id, int x, int y) {
        if (id < 0 || size_t(id) >= widgets.size())
            return {};
        const auto widget = widgets[size_t(id)];
        if (widget.slider_bank == -2) {
            const int maximum = music_max_scroll();
            music_top = std::clamp(int(std::lround(double(y - widget.slider_left) * maximum /
                                   (widget.slider_right - widget.slider_left))), 0, maximum);
            const bool dragging = held;
            rebuild();
            // Layout regeneration must not release an ongoing scrollbar drag.
            held = dragging;
            if (dragging) for (size_t i=0;i<widgets.size();++i)
                if (widgets[i].slider_bank == -2) { pressed=int(i); break; }
            return {};
        }
        if (widget.slider_bank < 0 || widget.slider_right <= widget.slider_left) return {};
        if (widget.vertical) {
            const int maximum = std::max(0,widget.slider_count-1);
            const int position = std::clamp(y-thumb_grab,widget.slider_left,widget.slider_right);
            widgets[size_t(id)].thumb_position=dc2pc && !dc2ty && !dc2fl && page==Page::Music ? -1 : position;
            const int value = std::clamp(int(std::lround(double(position-widget.slider_left)*maximum /
                              (widget.slider_right-widget.slider_left))),0,maximum);
            if (value != get(widget.slider_bank,widget.slider_index)) {
                put(widget.slider_bank,widget.slider_index,value);
                if (dc2fl && page == Page::Music) put(99, 246, value);
                legacy_list_rows();
            }
            return {};
        }
        if(!widget.slider_stops.empty()) {
            int value=0;
            while(value+1<widget.slider_count && size_t(value+1)<widget.slider_stops.size() &&
                  x>=widget.slider_stops[size_t(value+1)])++value;
            put(widget.slider_bank,widget.slider_index,value);
            return {Type::SettingsChanged};
        }
        int max = widget.slider_count - 1;
        int value = std::clamp(int(std::lround(double(x-widget.slider_left)*max /
                        (widget.slider_right-widget.slider_left))),0,std::max(max,0));
        put(widget.slider_bank,widget.slider_index,value);
        if (widget.slider_bank == 3 && widget.slider_index == 41) put(94,get(100,55),value);
        if (page == Page::Music && widget.slider_bank == 99 && widget.slider_index == 189)
            return {Type::SeekMusic,value};
        return {Type::SettingsChanged};
    }
};

SystemMenu::SystemMenu() : p_(std::make_unique<Impl>()) { bind_confirmations(p_->confirm); }
SystemMenu::~SystemMenu() = default;
SystemMenu::SystemMenu(SystemMenu&&) noexcept = default;
SystemMenu& SystemMenu::operator=(SystemMenu&&) noexcept = default;
bool SystemMenu::load(const std::string& data_dir,std::string* error) {
    p_->data = data_dir; p_->scripts.clear(); p_->images.clear(); p_->last_error.clear(); p_->ready = false;
    p_->gallery_canvas = {};
    p_->dc2pc_gallery_images.clear();
    p_->dc2pc_gallery_rows={};
    p_->gallery_pan_active=p_->gallery_pan_pending=false;
    p_->dc4_profile = false; p_->music_underlay.clear(); p_->music_underlay_widgets.clear(); p_->dc2dm_music_ids.clear();
    p_->confirm.load(data_dir);
    p_->dc2pc = false;
    p_->dc2ty = false;
    p_->dc2fl = false;
    p_->dc2sc = false;
    p_->sc_bgm_scroll_drag = false;
    p_->sc_story_entry = "main";
    p_->title_intro = p_->story_select = false;
    p_->profile_loaded = p_->native_settings_imported = false;
    p_->story_duration = 0; p_->story_outgoing.clear();
    p_->dc2dm = false;
    p_->profile = &ModernMenu;
    auto* main = p_->script("main");
    if (main && dc4::is_dalsegno_version(main->version)) {
        if (error) *error = "Dal Segno uses scripted in-game menu flow";
        return false;
    }
    if (main && dc4::is_dc3_version(main->version)) {
        if (error) *error = "D.C. III uses scripted in-game menu flow";
        return false;
    }
    if (main && main->dc2dm) {
        p_->dc2dm = true;
        p_->profile = &DC2DMMenu;
        p_->defaults();
        if (!p_->script("option") || !p_->names()) {
            if (error) *error = p_->last_error.empty() ? "Invalid DC2DM names.dat" : p_->last_error;
            return false;
        }
        for (const auto& track : Dc2DmMusicTracks)
            if (size_t(track.id) < p_->bgm_names.size() &&
                dc4::asset_exists(resolve(data_dir, key(p_->bgm_names[size_t(track.id)]) + ".pcm")))
                p_->dc2dm_music_ids.push_back(track.id);
        p_->progress_vars();
        p_->ready = true;
        p_->last_error.clear();
        open(Page::Title);
        if (error) *error = p_->last_error;
        return p_->last_error.empty();
    }
    if (main && main->dc2pc && (main->dc2ty || main->dc2fl || p_->script("title_00"))) {
        p_->dc2pc = true;
        p_->dc2ty = main->dc2ty;
        p_->dc2fl = main->dc2fl;
        p_->profile = p_->dc2fl ? &DC2FLMenu : p_->dc2ty ? &DC2TYMenu : &DC2PCMenu;
        p_->title_script = (p_->dc2ty || p_->dc2fl) ? "main" : "title_00";
        for(const auto& v : {std::pair<int,int>{7,25},{8,25},{9,29},{11,8},{12,1},{13,0},{16,8},{17,0},{20,1}})
            p_->vars[{99,v.first}]=v.second;
        if (!p_->names()) { if(error)*error="Invalid classic DAT/names.dat"; return false; }
        p_->progress_vars();
        p_->ready = true; p_->last_error.clear();
        open(Page::Title);
        if (error) *error = p_->last_error;
        return p_->last_error.empty();
    }
    if (!main) {
        auto* title01 = p_->script("title_01");
        if (title01 && title01->dc2sc && p_->script("story_select") && p_->script("scr_bgm")) {
            p_->dc2pc = true;
            p_->dc2sc = true;
            p_->profile = &DC2SCMenu;
            p_->title_script = "title_01";
            for (const auto& v : {std::pair<int,int>{7,25},{8,25},{9,29},{10,1},{11,8},{12,1},{13,0},{16,8},{17,1},{20,1}})
                p_->vars[{99,v.first}] = v.second;
            if (!p_->names()) { if (error) *error = "Invalid DC2SC DAT/names.dat"; return false; }
            p_->progress_vars();
            p_->ready = true; p_->last_error.clear();
            open(Page::Title);
            if (error) *error = p_->last_error;
            return p_->last_error.empty();
        }
    }
    for (const char* name : {"main","config","music","cg_asa","sce_asa"}) {
        if (std::string(name) == "config" && !p_->script(name)) {
            if (p_->script("option")) continue;
        }
        if (!p_->script(name)) {
            if (std::string(name) == "cg_asa" || std::string(name) == "sce_asa") continue;
            if (error) *error = p_->last_error; return false;
        }
    }
    if (!p_->names()) { p_->last_error = "Invalid or missing version 7 GRP/NAMES.DAT"; if (error) *error = p_->last_error; return false; }
    // Identify the requested games from their scenario catalogue, not a
    // directory name (all Android games live beneath org.dc4engine).
    p_->dc4_profile = std::any_of(p_->scene_names.begin(), p_->scene_names.end(), [](const std::string& name) {
        const auto scene = key(name);
        return scene == "dc4_kyo20190204a1" || scene == "dc4_sen20181213b" || scene == "dc4_asu20190506c";
    });
    if (p_->dc4_profile) {
        p_->vars[{99, 30}] = 1;
        p_->vars[{99, 191}] = 1;
    } else {
        for (int i = 100; i <= 119; ++i) p_->vars.try_emplace({100,i},1);
    }
    for (const char* name : {"system/titleback02","system/titlechip01","system/configback01","system/configchip01","system/exchip"}) {
        auto* img = p_->image(name);
        if (!img || !img->valid()) {
            p_->last_error = std::string("Missing menu artwork: ") + name; if(error)*error=p_->last_error; return false;
        }
    }
    p_->ready = true; p_->progress_vars(); open(Page::Title); if(error)error->clear(); return true;
}
bool SystemMenu::loaded() const { return p_->ready; }
bool SystemMenu::is_dc2pc() const { return p_->dc2pc && !p_->dc2ty && !p_->dc2fl && !p_->dc2sc; }
bool SystemMenu::is_dc2ty() const { return p_->dc2ty; }
bool SystemMenu::is_dc2fl() const { return p_->dc2fl; }
bool SystemMenu::is_dc2sc() const { return p_->dc2sc; }
std::string SystemMenu::startup_movie() const {
    if (!p_->dc2ty && !p_->dc2fl && !p_->dc2sc) return {};
    const auto* start=p_->script("start");
    if (start) for(const auto& command:start->code)
        if(command.opcode()==Opcode::MOVIE) return command.str;
    return {};
}
void SystemMenu::open_title_intro() {
    open(Page::Title);
    p_->title_intro_elapsed=0;
    p_->title_trail={}; p_->title_trail_step=-1;
    p_->title_intro=(p_->dc2ty || p_->dc2fl || p_->dc2sc) && p_->visual_effects_enabled && p_->get(99,10)!=0;
}
bool SystemMenu::title_intro_active() const { return p_->title_intro; }
bool SystemMenu::title_voice_ready() const {
    return (p_->dc2ty || p_->dc2fl || p_->dc2sc) && (!p_->title_intro || p_->title_intro_elapsed>=p_->title_intro_ms()-600);
}
bool SystemMenu::story_picker_active() const { return p_->story_select; }
SystemMenuPage SystemMenu::page() const { return p_->page; }
bool SystemMenu::gallery_preview_active() const { return p_->ready && p_->gallery_view; }
bool SystemMenu::draw_gallery(int width, int height, std::vector<uint8_t>* frame) const {
    if (!frame || !gallery_preview_active() || (!p_->dc4_profile && !p_->dc2dm && !p_->dc2pc) || width<=0 || height<=0 ||
        width>3840 || height>2160 || int64_t(width)*9!=int64_t(height)*16) return false;
    const auto* source=p_->image(p_->background);
    if (!source || !source->valid()) return false;
    auto& canvas=p_->gallery_canvas;
    if (canvas.name!=p_->background || canvas.w!=width || canvas.h!=height) {
        if (p_->dc2pc) dc2pc_gallery_bitmap(*source,width,height,p_->gallery_x,p_->gallery_y,&canvas.rgba,&p_->dc2pc_gallery_rows);
        else fit_gallery_image(*source,width,height,&canvas.rgba);
        canvas.name=p_->background; canvas.w=width; canvas.h=height;
    }
    *frame=canvas.rgba;
    p_->draw_gallery_transition(frame,width,height);
    return true;
}
void SystemMenu::resume_scenes() {
    cancel_pointer();
    p_->page = Page::Scenes; p_->gallery_view = p_->movie_menu = false;
    p_->gallery_canvas = {};
    p_->dc2pc_gallery_rows={};
    p_->script_name = p_->replay_menu;
    if (p_->dc2pc) {p_->put(3,3,p_->replay_route);p_->put(206,80,p_->replay_page);}
    else {p_->put(3,5,p_->replay_route); p_->put(3,6,p_->replay_page);}
    p_->rebuild();
}
void SystemMenu::open(SystemMenuPage page) {
    p_->confirm.close();p_->pending_tag.clear();cancel_pointer();
    p_->title_intro = p_->story_select = false;
    p_->story_duration = 0; p_->story_outgoing.clear();
    if (page == Page::Title) p_->in_game = false;
    if (page == Page::Config && p_->page != Page::Config) p_->config_return = p_->page;
    if (p_->dc2dm && page == Page::Music && p_->page != Page::Music) {
        p_->dc2dm_music_volume = p_->get(99,7);
        p_->dc2dm_music_enabled = p_->get(99,14);
    }
    if (p_->dc2dm && p_->page == Page::Music && page != Page::Music) {
        p_->put(99,7,p_->dc2dm_music_volume);
        p_->put(99,14,p_->dc2dm_music_enabled);
    }
    p_->page = page; p_->gallery_view = false; p_->movie_menu = false;
    p_->gallery_canvas = {};
    p_->dc2pc_gallery_rows={};
    if (page == Page::Gallery || page == Page::Scenes) {
        if(p_->dc2pc){p_->put(3,3,0);p_->put(206,80,0);}
        if(p_->dc2fl && page == Page::Scenes) p_->put(3,8,0);
        p_->put(3,5,0); p_->put(3,6,0);
        p_->put(3,0,0);
        p_->script_name = page == Page::Gallery
            ? (p_->dc2sc ? "cg_mode_otm" : p_->dc2fl ? "cg_akn" : p_->dc2ty ? "cg_hyd" : p_->dc2pc ? "cg_otome" : p_->dc2dm ? "cgmode" : "cg_asa")
            : (p_->dc2sc ? "af_otm_00" : p_->dc2fl ? "sce_akn" : p_->dc2ty ? "sce_hyd" : p_->dc2pc ? "sce_otome" : p_->dc2dm ? "scemode" : "sce_asa");
    }
    if (page == Page::Music) {
        if (p_->dc2sc) p_->script_name = "scr_bgm";
        p_->put(3,11,p_->music_selected < 0); p_->put(99,179,1);
        if (p_->dc2ty) p_->put(99,250,0);
    }
    p_->rebuild(page == Page::Music);
}
void SystemMenu::set_in_game(bool value) { p_->in_game = value; p_->rebuild(); }
void SystemMenu::set_save_available(bool latest,bool quick,bool automatic) {
    p_->latest=latest; p_->quick=quick; p_->automatic=automatic; p_->rebuild();
}
void SystemMenu::set_config_page(int n) {
    if (confirming()) return;
    if (p_->dc2dm) {
        const int pages[]{0,3,4};
        p_->put(3,17,pages[std::clamp(n,0,2)]);
    } else p_->put(100,54,std::clamp(n,0,6));
    if (p_->page == Page::Config) p_->rebuild();
}
int SystemMenu::config_page() const {
    if (p_->dc2dm) return p_->get(3,17) == 3 ? 1 : p_->get(3,17) == 4 ? 2 : 0;
    return p_->get(100,54);
}
void SystemMenu::pointer_down(int x,int y) {
    if (p_->story_duration) return;
    p_->story_keyboard_focus=false;
    if(confirming()){p_->confirm.pointer_down(x,y);return;}
    x=p_->input_x(x);y=p_->input_y(y);
    p_->held=true; p_->pressed=p_->hit(x,y);
    if (p_->dc2sc && p_->page == Page::Music && x >= 740 && x <= 764 && y >= 158 && y <= 484) {
        p_->sc_bgm_scroll_drag = true;
        const int row = std::clamp(1 + (y - 161) / 16, 1, 19);
        if (row != p_->get(7, 96)) {
            char tag[16];
            std::snprintf(tag, sizeof(tag), "bar_%02d", row);
            p_->run("scr_bgm", tag, true);
        }
        return;
    }
    if(p_->pressed>=0) {
        const auto& widget=p_->widgets[size_t(p_->pressed)];
        if(widget.vertical) {
            const int top=widget.thumb_position>=0?widget.thumb_position:widget.slider_left+
                p_->get(widget.slider_bank,widget.slider_index)*(widget.slider_right-widget.slider_left)/std::max(1,widget.slider_count-1);
            p_->thumb_grab=(y>=top && y<top+widget.hit.w)?y-top:widget.hit.w/2;
            p_->slider(p_->pressed,x,y);
        }
    }
}
Action SystemMenu::pointer_move(int x,int y) {
    p_->story_keyboard_focus=false;
    if(confirming())return {};
    if (p_->sc_bgm_scroll_drag && p_->dc2sc && p_->page == Page::Music) {
        const int iy = p_->input_y(y);
        const int row = std::clamp(1 + (iy - 161) / 16, 1, 19);
        if (row != p_->get(7, 96)) {
            char tag[16];
            std::snprintf(tag, sizeof(tag), "bar_%02d", row);
            p_->run("scr_bgm", tag, true);
        }
        return {};
    }
    if (!p_->held || p_->pressed < 0) return {};
    return p_->slider(p_->pressed,p_->input_x(x),p_->input_y(y));
}
Action SystemMenu::pointer_up(int x,int y) {
    if (p_->title_intro) {
        const bool held=p_->held;
        cancel_pointer();
        if (held) p_->title_intro=false;
        return {};
    }
    if(confirming()){
        const auto result=p_->confirm.pointer_up(x,y);
        if(result==ConfirmResult::None)return {};
        auto tag=std::move(p_->pending_tag);p_->pending_tag.clear();
        return result==ConfirmResult::Yes?activate_confirmed(tag):Action{};
    }
    x=p_->input_x(x); y=p_->input_y(y);
    if (p_->sc_bgm_scroll_drag) {
        cancel_pointer();
        return {};
    }
    if (p_->gallery_view) { const bool held=p_->held; cancel_pointer(); if(held)scroll(1); return {}; }
    int pressed=p_->pressed, hit=p_->hit(x,y); bool held=p_->held;
    if (held && pressed >= 0 && size_t(pressed)<p_->widgets.size() && p_->widgets[size_t(pressed)].slider_bank != -1) {
        const auto voice=p_->widgets[size_t(pressed)].voice;
        const auto tag=p_->widgets[size_t(pressed)].tag;
        auto out=p_->slider(pressed,x,y); cancel_pointer();
        if ((p_->dc2ty || p_->dc2fl || p_->dc2sc) && tag=="voiceMenu") return activate(tag);
        if (p_->dc2dm && !voice.empty()) return {Type::PlayVoice,-1,voice,{}};
        return out;
    }
    std::string tag = held && pressed == hit && hit >= 0 ? p_->widgets[size_t(hit)].tag : "";
    const auto voice = held && pressed == hit && hit >= 0 ? p_->widgets[size_t(hit)].voice : "";
    cancel_pointer();
    if (!tag.empty()) {
        auto out=activate(tag);
        if (p_->dc2dm && !voice.empty() && (out.type==Type::None || out.type==Type::SettingsChanged))
            return {Type::PlayVoice,-1,voice,{}};
        return out;
    }
    if (held && !p_->dc2dm && p_->page == Page::Config && p_->get(100,54) == 3 && y >= 127 && y <= 195) {
        static const struct { int left, right, id; } kCards[] = {
            {34,126,0},{128,220,1},{222,314,2},{316,408,3},{410,502,4},
            {504,596,5},{598,690,6},{692,784,7},{786,878,8},{880,972,10},{974,1066,11}
        };
        for (const auto& card : kCards) {
            if (x >= card.left && x <= card.right && p_->get(100,56) == card.id) {
                return {Type::PlayVoice, -1, system_voice(18), {}};
            }
        }
    }
    return {};
}
void SystemMenu::cancel_pointer() { p_->held=false; p_->pressed=-1; p_->sc_bgm_scroll_drag=false; p_->confirm.cancel_pointer(); }
void SystemMenu::scroll(int delta) {
    if (!delta||confirming()||p_->story_duration) return;
    if (p_->story_select) {
        p_->story_focus=p_->story_focus<0 ? (delta>0?0:4) : (p_->story_focus+(delta>0?1:4))%5;
        p_->story_keyboard_focus=true;
        return;
    }
    if (p_->gallery_view && !p_->gallery_variants.empty()) {
        if (p_->gallery_duration) {
            p_->gallery_duration=0; p_->gallery_outgoing.clear(); return;
        }
        if (p_->dc2pc) {
            if (p_->gallery_pan_active) return;
            if (delta>0 && p_->gallery_pan_pending) {
                p_->gallery_pan_pending=false;
                p_->gallery_pan_active=true;
                p_->gallery_pan_elapsed=0;
                return;
            }
        }
        int n=int(p_->gallery_variants.size());
        const size_t next=size_t((int(p_->gallery_variant)+delta%n+n)%n);
        if(next!=p_->gallery_variant || p_->dc2pc)p_->show_gallery(next);
    } else if (p_->page==Page::Music && !p_->movie_menu) {
        if (p_->dc2sc) {
            const int row = std::clamp(p_->get(7, 96) + delta, 1, 19);
            char tag[16];
            std::snprintf(tag, sizeof(tag), "bar_%02d", row);
            p_->run("scr_bgm", tag, true);
            return;
        }
        if (p_->dc2ty) {
            p_->put(3,8,(p_->get(3,8)+delta%3+3)%3);
            p_->rebuild(); return;
        }
        if(p_->dc2pc) {
            const int next_top = std::clamp(p_->get(3,25)+delta*2,0,std::max(0,int(p_->legacy_items.size())-int(p_->legacy_rows.size())));
            p_->put(3,25,next_top);
            if (p_->dc2fl) p_->put(99,246,next_top);
            p_->rebuild(); return;
        }
        p_->music_top=std::clamp(p_->music_top+delta,0,p_->music_max_scroll()); p_->rebuild();
    } else if (p_->page==Page::Gallery || p_->page==Page::Scenes) {
        if (p_->dc2sc) {
            p_->run(p_->script_name,
                    p_->page == Page::Gallery ? (delta > 0 ? "page2" : "page1") : (delta > 0 ? "next" : "back"),
                    true);
            return;
        }
        if(p_->dc2fl && p_->page==Page::Scenes) {
            p_->run(p_->script_name, delta>0 ? "next" : "back", true);
            return;
        }
        if(p_->dc2pc && p_->page==Page::Scenes) {
            p_->put(206,80,std::clamp(p_->get(206,80)+delta*2,0,std::max(0,int(p_->legacy_items.size())-int(p_->legacy_rows.size()))));
            for(auto& widget:p_->widgets)if(widget.vertical)widget.thumb_position=-1;
            p_->legacy_list_rows();return;
        }
        if(p_->dc2pc && p_->page==Page::Gallery) {
            p_->run(p_->script_name,delta>0?"page++":"page--",true);return;
        }
        const int count=p_->get(3,2)+1;
        p_->put(3,6,(p_->get(3,6)+delta%count+count)%count); p_->rebuild();
    }
}
Action SystemMenu::back() {
    if (p_->story_duration) return {};
    if (p_->title_intro) { p_->title_intro=false; cancel_pointer(); return {}; }
    if (p_->story_select) {
        if (p_->dc2sc) {
            if (p_->sc_story_entry != "main") {
                p_->sc_story_entry = "main";
                p_->rebuild();
                return {Type::StopMusic};
            }
            open(Page::Title);
            return {Type::PlayMusic, -1, title_music(), {}};
        }
        if (p_->dc2fl) {
            if (p_->script_name != "sce_sel") {
                p_->script_name = "sce_sel";
                p_->rebuild();
            } else {
                open(Page::Title);
            }
            return {};
        }
        if (p_->story_selected>=0) { p_->begin_story_transition(); p_->story_selected=-1; p_->rebuild(); }
        else open(Page::Title);
        return {};
    }
    if(confirming())return answer_confirmation(false);
    cancel_pointer();
    if ((p_->dc2fl || p_->dc2sc) && p_->page == Page::Config) {
        for (const auto& widget : p_->widgets) {
            if (widget.tag == "vreturn" || widget.tag == "return2") return activate(widget.tag);
            if (widget.tag == "otm") return activate("menu");
        }
    }
    if (p_->dc2pc && p_->page == Page::Config &&
        std::any_of(p_->widgets.begin(),p_->widgets.end(),[](const Widget& widget) { return widget.tag == "init"; }))
        return activate("menu");
    if(p_->gallery_view) {
        p_->gallery_view=false; p_->gallery_canvas={}; p_->gallery_previous_canvas={};
        p_->dc2pc_gallery_rows={};
        p_->gallery_previous.clear(); p_->gallery_outgoing.clear(); p_->gallery_duration=0;
        p_->gallery_pan_pending=p_->gallery_pan_active=false;
        if (p_->dc2sc) p_->run(p_->script_name, "main", false);
        else if (p_->dc2dm || p_->dc2pc) p_->run(p_->script_name,"page_chk",true);
        else p_->rebuild();
        return {};
    }
    if(p_->movie_menu) {
        p_->put(3, 24, 0);
        p_->movie_menu = false;
        p_->rebuild();
        return {};
    }
    if(p_->page==Page::Config) {
        if(p_->in_game) return {Type::Back};
        open(p_->config_return); return {};
    }
    if(p_->page==Page::Title) return activate("end");
    if(p_->dc2pc && (p_->page==Page::Scenes || p_->page==Page::Gallery ||
                    p_->page==Page::Music || p_->page==Page::Interview))
        return activate("return");
    if(p_->page==Page::Extras) open(Page::Title); else open(Page::Extras);
    return {};
}
Action SystemMenu::activate(const std::string& tag) {
    if (confirming()) return {};
    if (p_->title_intro) { p_->title_intro=false; p_->rebuild(); return {}; }
    const MenuTag menu_tag = resolve_menu_tag(tag);
    if (p_->dc2pc && (p_->page == Page::Scenes || (p_->dc2fl && p_->page == Page::Music)) &&
        (menu_tag == MenuTag::SelStatUp || menu_tag == MenuTag::SelStatDown)) {
        cancel_pointer();
        scroll(menu_tag == MenuTag::SelStatUp ? -1 : 1);
        return {};
    }
    ConfirmKind kind = ConfirmKind::Count;
    switch (menu_tag) {
    case MenuTag::Prologue:
        kind = ConfirmKind::NewGame;
        break;
    case MenuTag::StartGame:
        if (!p_->dc2ty && !p_->dc2fl && !p_->dc2sc && (!p_->dc2dm || p_->page != Page::Title || p_->get(100, 1) == 0))
            kind = ConfirmKind::NewGame;
        break;
    case MenuTag::DcRoute:
        if (!p_->dc2pc && !p_->get(100, 100)) return {};
        kind = ConfirmKind::NewGame;
        break;
    case MenuTag::Quit:
        kind = ConfirmKind::Quit;
        break;
    case MenuTag::MenuTitleTag:
        if (p_->in_game) kind = ConfirmKind::Title;
        break;
    case MenuTag::QuickLoad:
        if (p_->latest) kind = ConfirmKind::Load;
        break;
    case MenuTag::DefaultParts:
        if (p_->page == Page::Config) kind = ConfirmKind::ResetSettings;
        break;
    case MenuTag::Init:
        if (p_->page == Page::Config && !p_->dc2pc) kind = ConfirmKind::ResetSettings;
        break;
    case MenuTag::Movie01:
    case MenuTag::Movie02:
    case MenuTag::Movie03:
        if (p_->page == Page::Music) kind = ConfirmKind::Movie;
        break;
    default:
        if (p_->page == Page::Scenes && tag.size() > 3 && tag.rfind("sce", 0) == 0 &&
            std::isdigit(static_cast<unsigned char>(tag[3]))) {
            if (p_->dc2pc) {
                // Authored list items use global unlock IDs and local action tags.
                bool unlocked = false;
                for (const auto& item : p_->legacy_items)
                    if (item.second.tag == tag && p_->get(98, item.first) > 0) unlocked = true;
                if (!unlocked) return {};
            } else {
                int id = -1;
                try { id = std::stoi(tag.substr(3)); } catch (...) {}
                if (id < 0 || p_->get(98, id) <= 0) return {};
            }
            kind = ConfirmKind::SceneReplay;
        }
        break;
    }
    if (kind != ConfirmKind::Count) {
        p_->confirm.set_language(dc4::get_language());
        if (p_->confirm.open(kind)) {
            cancel_pointer();
            p_->pending_tag = tag;
            return {};
        }
    }
    return activate_confirmed(tag);
}
bool SystemMenu::confirming()const{return p_->confirm.active();}
void SystemMenu::bind_confirmations(ConfirmDialog& dialog) {
    auto* state = p_.get();
    dialog.set_preferences([state](ConfirmKind kind) {
        const int index = state->confirmation_index(kind);
        return index < 0 ? -1 : (state->get(93,index) != 0 ? 1 : 0);
    }, [state](ConfirmKind kind) {
        const int index = state->confirmation_index(kind);
        if (index < 0) return;
        state->put(93,index,1);
        // CONFIG groups the two native reset prompts under one switch.
        if (kind == ConfirmKind::ResetSettings) state->put(93,9,1);
        if (state->confirmation_changed) state->confirmation_changed();
    });
}
void SystemMenu::set_confirmation_changed_callback(std::function<void()> callback) {
    p_->confirmation_changed = std::move(callback);
}
Action SystemMenu::answer_confirmation(bool yes){
    if(!confirming())return {};
    p_->confirm.answer(yes);auto tag=std::move(p_->pending_tag);p_->pending_tag.clear();
    return yes?activate_confirmed(tag):Action{};
}
bool SystemMenu::activate_dc2ty(const std::string& tag, Action& out) {
    const MenuTag menu_tag = resolve_menu_tag(tag);
    if (menu_tag == MenuTag::StartGame) {
        p_->put(3, 33, 1); p_->put(3, 34, 3); p_->put(3, 35, 1000);
        p_->begin_story_transition();
        p_->story_focus = -1; p_->story_keyboard_focus = false;
        p_->story_select = true; p_->story_selected = -1; p_->rebuild();
        out = {Type::PlayVoice, -1, system_voice(7), {}};
        return true;
    }
    if (p_->story_select && tag == "#ty:story:accept") {
        out = p_->story_focus < 0 ? Action{}
            : activate_confirmed(p_->story_focus == 4 ? "#ty:story:back" : "#ty:story:" + std::to_string(p_->story_focus));
        return true;
    }
    if (p_->story_select && tag == "#ty:story:back") {
        open(Page::Title);
        out = {};
        return true;
    }
    if (p_->story_select && tag.size() == 11 && tag.rfind("#ty:story:", 0) == 0) {
        const int route = tag.back() - '0';
        if (route < 0 || route > 3) { out = {}; return true; }
        if (p_->story_selected != route) {
            p_->begin_story_transition();
            p_->story_selected = route;
            p_->rebuild();
            out = {};
            return true;
        }
        static const char* stories[] = {"hyd_0611_a1_avn", "set_0214_f1_214", "ty_mhr01_d1_mhr", "ty_myu01_d1_myu"};
        p_->put(3, 32, route);
        p_->story_select = false;
        out = {Type::NewGame, -1, stories[route], {}, 24 + route};
        return true;
    }
    if (menu_tag == MenuTag::Load) { out = {Type::Load, -1, {}, {}, 8}; return true; }
    if (tag == "cg") { open(Page::Gallery); out = {}; return true; }
    if (tag == "scene") { open(Page::Scenes); out = {}; return true; }
    if (tag == "bgm") { open(Page::Music); out = {}; return true; }
    return false;
}

bool SystemMenu::activate_dc2fl(const std::string& tag, Action& out) {
    const MenuTag menu_tag = resolve_menu_tag(tag);
    if (p_->page == Page::Title && menu_tag == MenuTag::StartGame) {
        p_->story_select = true;
        p_->script_name = "sce_sel";
        p_->put(3, 0, 0);
        p_->rebuild();
        out = {Type::PlayVoice, -1, system_voice(7), {}};
        return true;
    }
    if (p_->story_select && menu_tag == MenuTag::Return) {
        if (p_->script_name != "sce_sel") {
            p_->script_name = "sce_sel";
            p_->rebuild();
        } else {
            open(Page::Title);
        }
        out = {};
        return true;
    }
    if (menu_tag == MenuTag::Load) { out = {Type::Load, -1, {}, {}, 8}; return true; }
    if (tag == "cg") { open(Page::Gallery); out = {}; return true; }
    if (tag == "scene") { open(Page::Scenes); out = {}; return true; }
    if (tag == "bgm") { open(Page::Music); out = {}; return true; }
    return false;
}

void SystemMenu::open_dc2sc_gallery_thumb(const std::string& tag) {
    auto* source = p_->script(p_->script_name);
    if (!source) return;
    const auto at = source->labels.find(tag);
    if (at == source->labels.end()) return;
    p_->gallery_variants.clear();
    std::set<int> seen;
    for (size_t i = at->second; i < source->code.size(); ++i) {
        const auto& c = source->code[i];
        if (i > at->second && c.opcode() == Opcode::LABEL) break;
        if (c.opcode() != Opcode::BACKGROUND || c.str.size() < 2 || c.str.front() != '*') continue;
        int id = -1;
        try { id = std::stoi(c.str.substr(1)); } catch (...) {}
        if (id >= 0 && p_->get(97, id) > 0 && seen.insert(id).second)
            p_->gallery_variants.push_back(id);
    }
    if (p_->gallery_variants.empty()) return;
    p_->gallery_variant = 0;
    p_->gallery_route(*source, p_->gallery_variants.front());
    p_->show_gallery(p_->gallery_variant, true);
    cancel_pointer();
}

bool SystemMenu::activate_dc2sc(const std::string& tag, Action& out) {
    const MenuTag menu_tag = resolve_menu_tag(tag);
    if (p_->page == Page::Title && menu_tag == MenuTag::StartGame) {
        p_->story_select = true;
        p_->script_name = "story_select";
        p_->sc_story_entry = "main";
        p_->put(8, 0, 0);
        p_->rebuild();
        out = {Type::PlayVoice, -1, system_voice(7), {}};
        return true;
    }
    if (p_->story_select) {
        if (tag == "return_title") {
            open(Page::Title);
            out = {Type::PlayMusic, -1, title_music(), {}};
            return true;
        }
        if (tag == "return_main") {
            p_->sc_story_entry = "main";
            p_->rebuild();
            out = {Type::StopMusic};
            return true;
        }
        if (tag == "after_story" || tag == "geki_story" || tag == "ultimate_story") {
            std::string button_voice;
            for (const auto& widget : p_->widgets)
                if (widget.tag == tag) { button_voice = widget.voice; break; }
            p_->sc_story_entry = tag;
            p_->put(8, 0, 0);
            p_->rebuild();
            out = button_voice.empty() ? Action{} : Action{Type::PlayVoice, -1, button_voice, {}};
            return true;
        }
        if (tag == "read_after" || tag == "read_geki" || tag == "read_ultimate") {
            out = p_->run("story_select", tag, true);
            if (out.type == Type::NewGame) {
                p_->story_select = false;
                out.voice_event = 24;
            }
            return true;
        }
        out = p_->run("story_select", tag, true);
        return true;
    }
    if (p_->page == Page::Gallery && tag.size() > 2 && tag.rfind("cg", 0) == 0 &&
        std::isdigit(static_cast<unsigned char>(tag[2]))) {
        open_dc2sc_gallery_thumb(tag);
        out = {};
        return true;
    }
    if (p_->page == Page::Scenes && tag.size() == 2 &&
        std::isdigit(static_cast<unsigned char>(tag[0])) &&
        std::isdigit(static_cast<unsigned char>(tag[1]))) {
        p_->replay_menu = p_->script_name;
        p_->replay_page = 0;
        p_->replay_route = 0;
        out = p_->run(p_->script_name, tag, true);
        return true;
    }
    if (menu_tag == MenuTag::Load) { out = {Type::Load, -1, {}, {}, 8}; return true; }
    if (tag == "cg") { open(Page::Gallery); out = {}; return true; }
    if (tag == "scene") { open(Page::Scenes); out = {}; return true; }
    if (tag == "bgm") { open(Page::Music); out = {}; return true; }
    return false;
}

bool SystemMenu::activate_dc2dm(const std::string& tag, Action& out) {
    if (p_->page == Page::Music && tag.rfind("#dm:loop", 0) == 0 && tag.size() == 9) {
        const int mode = tag.back() - '0';
        if (mode >= 0 && mode <= 2) { p_->put(100, 26, mode); p_->rebuild(); }
        out = {};
        return true;
    }
    switch (resolve_menu_tag(tag)) {
    case MenuTag::StartGame: out = {Type::NewGame, -1, "SCESELECT", {}}; return true;
    case MenuTag::Load: out = {Type::Load}; return true;
    case MenuTag::QuickLoad: out = p_->latest ? Action{Type::LatestLoad} : Action{}; return true;
    case MenuTag::Quit: out = {Type::Quit}; return true;
    case MenuTag::Config:
    case MenuTag::Option: open(Page::Config); out = {}; return true;
    case MenuTag::Extras: open(Page::Extras); out = {}; return true;
    case MenuTag::MainMenu: open(Page::Title); out = {}; return true;
    case MenuTag::Return:
    case MenuTag::ReturnCheck: out = back(); return true;
    case MenuTag::CgMode: open(Page::Gallery); out = {}; return true;
    case MenuTag::SceneMode: open(Page::Scenes); out = {}; return true;
    case MenuTag::MusicMode: open(Page::Music); out = {}; return true;
    default: return false;
    }
}

void SystemMenu::open_dc2pc_gallery_thumb(const std::string& tag) {
    int first = -1;
    try { first = std::stoi(tag.substr(2)); } catch (...) {}
    auto* source = p_->script(p_->script_name);
    if (first < 0 || !source) return;
    int end = int(p_->cg_names.size());
    int last = first - 1;
    for (size_t i = 1; i < source->code.size(); ++i) {
        const auto& c = source->code[i];
        if (c.opcode() == Opcode::BACKGROUND && c.str.size() > 1 && c.str.front() == '*') {
            try { last = std::max(last, std::stoi(c.str.substr(1))); } catch (...) {}
        }
        if (source->code[i - 1].opcode() != Opcode::CONTROL || c.opcode() != Opcode::JUMP ||
            c.str.size() < 3 || c.str.rfind("cg", 0) != 0 || !std::isdigit(static_cast<unsigned char>(c.str[2])))
            continue;
        int next = std::stoi(c.str.substr(2));
        if (next > first) end = std::min(end, next);
    }
    end = std::min(end, last + 1);
    p_->gallery_variants.clear();
    for (int i = first; i < end; ++i)
        if (p_->get(97, i) > 0) p_->gallery_variants.push_back(i);
    if (p_->gallery_variants.empty()) return;
    p_->gallery_variant = 0;
    p_->gallery_route(*source, p_->gallery_variants.front());
    p_->show_gallery(p_->gallery_variant, true);
    cancel_pointer();
}

Action SystemMenu::activate_dc2pc(const std::string& tag) {
    const MenuTag menu_tag = resolve_menu_tag(tag);
    switch (menu_tag) {
    case MenuTag::Load: return {Type::Load};
    case MenuTag::Quit: return {Type::Quit};
    case MenuTag::Config:
    case MenuTag::Option: open(Page::Config); return {};
    case MenuTag::MainMenu: open(Page::Title); return {};
    case MenuTag::Return:
        if (p_->page == Page::Config) return back();
        break;
    case MenuTag::Extras: open(Page::Extras); return {};
    case MenuTag::Full:
    case MenuTag::Win:
        p_->put(99, 1, menu_tag == MenuTag::Full);
        p_->rebuild();
        return {Type::SettingsChanged};
    default:
        break;
    }

    if (p_->page == Page::Gallery && tag.size() > 2 && tag.rfind("cg", 0) == 0 &&
        std::isdigit(static_cast<unsigned char>(tag[2]))) {
        open_dc2pc_gallery_thumb(tag);
        return {};
    }

    const auto before = p_->vars;
    std::string button_voice;
    if (p_->dc2ty || p_->dc2fl || p_->dc2sc) {
        for (const auto& widget : p_->widgets)
            if (widget.tag == tag) { button_voice = widget.voice; break; }
    }
    if (!p_->dc2ty && !p_->dc2sc && p_->page == Page::Music) {
        if (tag.rfind("music", 0) == 0 && tag.size() > 5) {
            int id = -1;
            try { id = std::stoi(tag.substr(5)); } catch (...) {}
            if (id < 0) return {};
            p_->music_selected = id;
            p_->put(99, 253, id);
            p_->put(3, 5, id);
            return p_->run("music", "play_list", true);
        }
        if (menu_tag == MenuTag::Play || menu_tag == MenuTag::LegacyPlay || menu_tag == MenuTag::AllPlayMode)
            p_->put(3, 5, std::max(0, p_->music_selected));
        if (menu_tag == MenuTag::AllPlayMode || menu_tag == MenuTag::Next) {
            if (menu_tag == MenuTag::Next)
                p_->music_selected = (std::max(0, p_->music_selected) + 1) % std::max(1, int(p_->legacy_items.size()));
            p_->put(3, 5, std::max(0, p_->music_selected));
            p_->put(99, 253, p_->get(3, 5));
            p_->put(3, 6, 3);
            return p_->run("music", "play_list", true);
        }
    }

    if (p_->page == Page::Scenes && tag.rfind("sce", 0) == 0) {
        p_->replay_menu = p_->script_name;
        p_->replay_page = p_->get(206, 80);
        p_->replay_route = p_->get(3, 3);
    }

    auto out = p_->run(p_->script_name, tag, true);
    if (out.type == Type::NewGame && !p_->dc2ty && !p_->dc2fl && !p_->dc2sc)
        out.voice_event = tag == "dc" ? 20 : tag == "alfine" ? 21 : 7;
    if (p_->page == Page::Config && before != p_->vars && out.type == Type::None)
        out.type = Type::SettingsChanged;
    if (!button_voice.empty() && (out.type == Type::None || out.type == Type::SettingsChanged))
        out = {Type::PlayVoice, -1, button_voice, {}};
    return out;
}

void SystemMenu::open_modern_gallery_thumb(const std::string& tag) {
    int first = -1;
    try { first = std::stoi(tag.substr(2)); } catch (...) {}
    auto* s = p_->script(p_->script_name);
    if (first < 0 || !s) return;
    int end = int(p_->cg_names.size());
    // A thumbnail starts at cgN; its sum block lists every variant until
    // the next thumbnail's cgN target in the same script.
    for (const auto& c : s->code) {
        if (c.opcode() == Opcode::JUMP && c.str.rfind("cg", 0) == 0 && c.str.size() > 2 &&
            std::isdigit(static_cast<unsigned char>(c.str[2]))) {
            int next = std::stoi(c.str.substr(2));
            if (next > first) end = std::min(end, next);
        }
    }
    // Restrict to the exact sum preceding this thumbnail, when present.
    for (size_t i = 1; i < s->code.size(); ++i) {
        if (s->code[i].opcode() != Opcode::JUMP || s->code[i].str != tag
                || s->code[i - 1].opcode() != Opcode::CONTROL) continue;
        std::vector<int> indexes;
        size_t begin = i > 60 ? i - 60 : 0;
        for (size_t j = i; j > begin; --j) {
            const auto& c = s->code[j - 1];
            if (c.opcode() == Opcode::SUM && c.words[0] == 3) break;
            if (c.opcode() == Opcode::SUM && c.words[0] == 97) indexes.push_back(c.words[1]);
        }
        if (!indexes.empty()) end = *std::max_element(indexes.begin(), indexes.end()) + 1;
        break;
    }
    p_->gallery_variants.clear();
    for (int i = first; i < end && size_t(i) < p_->cg_names.size(); ++i)
        if (p_->get(97, i) > 0) p_->gallery_variants.push_back(i);
    if (p_->gallery_variants.empty()) return;
    p_->gallery_variant = 0;
    p_->gallery_route(*s, p_->gallery_variants.front());
    p_->show_gallery(p_->gallery_variant, true);
    cancel_pointer();
}

Action SystemMenu::activate_modern(const std::string& tag) {
    const MenuTag menu_tag = resolve_menu_tag(tag);
    if (menu_tag == MenuTag::ReturnMain ||
        (p_->movie_menu && (menu_tag == MenuTag::Return || menu_tag == MenuTag::MainMenu || menu_tag == MenuTag::ReturnCheck))) {
        p_->put(3, 24, 0);
        p_->movie_menu = false;
        p_->rebuild();
        return {};
    }

    switch (menu_tag) {
    case MenuTag::Return:
    case MenuTag::MainMenu:
    case MenuTag::ReturnCheck: return back();
    case MenuTag::Prologue: return {Type::NewGame, -1, "DC4_SEN20181213B", {}};
    case MenuTag::StartGame: return {Type::NewGame, -1, "DC4_KYO20190204A1", {}};
    case MenuTag::DcRoute: return p_->get(100, 100) ? Action{Type::NewGame, -1, "DC4_DC99990101A", {}} : Action{};
    case MenuTag::Load: return {Type::Load};
    case MenuTag::QuickLoad: return p_->latest ? Action{Type::LatestLoad} : Action{};
    case MenuTag::Save: return p_->in_game ? Action{Type::Save} : Action{};
    case MenuTag::Quit: return {Type::Quit};
    case MenuTag::Extras: open(Page::Extras); return {};
    case MenuTag::Config: open(Page::Config); return {};
    case MenuTag::MenuTitleTag: p_->in_game = false; open(Page::Title); return {Type::Title};
    case MenuTag::CgMode: open(Page::Gallery); return {};
    case MenuTag::SceneMode: open(Page::Scenes); return {};
    case MenuTag::MusicMode: open(Page::Music); return {};
    case MenuTag::SelectMovie:
        if (p_->page == Page::Music) {
            p_->music_underlay = p_->chips;
            p_->music_underlay_widgets = p_->widgets;
            p_->put(3, 24, 1);
            p_->movie_menu = true;
            p_->rebuild();
            return {};
        }
        break;
    case MenuTag::Movie01: if (p_->page == Page::Music) return {Type::PlayMovie, 0, "DC4_OP1.MPG", {}}; break;
    case MenuTag::Movie02: if (p_->page == Page::Music) return {Type::PlayMovie, 1, "DC4_OP2.MPG", {}}; break;
    case MenuTag::Movie03: if (p_->page == Page::Music) return {Type::PlayMovie, 2, "DC4_OP3.MPG", {}}; break;
    case MenuTag::Play: if (p_->page == Page::Music) return p_->play_music(std::max(0, p_->music_selected)); break;
    case MenuTag::Next:
        if (p_->page == Page::Music)
            return p_->play_music(p_->get(100, 26) == 2 ? int(p_->random() % std::max(1, p_->music_count()))
                                                         : p_->music_selected + 1);
        break;
    case MenuTag::Back: if (p_->page == Page::Music) return p_->play_music(p_->music_selected - 1, -1); break;
    case MenuTag::Stop:
        if (p_->page == Page::Music) { p_->put(3, 11, 1); p_->rebuild(); return {Type::StopMusic}; }
        break;
    case MenuTag::AllOn:
        if (p_->page == Page::Music) {
            for (const auto& title : p_->list_titles) p_->playlist.insert(title.first);
            p_->put(100, 21, 1); p_->rebuild();
            return {};
        }
        break;
    case MenuTag::AllOff:
        if (p_->page == Page::Music) { p_->playlist.clear(); p_->put(100, 21, 0); p_->rebuild(); return {}; }
        break;
    case MenuTag::DefaultParts:
    case MenuTag::Init:
        if (p_->page == Page::Config) {
            int pg = p_->get(100, 54);
            p_->defaults();
            p_->put(100, 54, pg);
            p_->rebuild();
            return {Type::SettingsChanged};
        }
        break;
    case MenuTag::WinSet:
        if (p_->page == Page::Config) {
            p_->put(99, 1, !p_->get(99, 1));
            p_->rebuild();
            return {Type::SettingsChanged};
        }
        break;
    default:
        break;
    }

    if (p_->page == Page::Music) {
        if (tag.rfind("#music:", 0) == 0) {
            int id = -1;
            try { id = std::stoi(tag.substr(7)); } catch (...) {}
            return id >= 0 ? p_->play_music(id) : Action{};
        }
        if (tag.rfind("flag", 0) == 0) {
            int id = -1;
            try { id = p_->music_top + std::stoi(tag.substr(4)) - 1; } catch (...) {}
            if (id >= 0) {
                if (p_->playlist.count(id)) p_->playlist.erase(id);
                else p_->playlist.insert(id);
                p_->rebuild();
            }
            return {};
        }
    }

    if (p_->page == Page::Gallery && tag.rfind("cg", 0) == 0 && tag.size() > 2 &&
        std::isdigit(static_cast<unsigned char>(tag[2]))) {
        open_modern_gallery_thumb(tag);
        return {};
    }

    const auto before = p_->vars;
    if (p_->page == Page::Scenes && tag.rfind("sce", 0) == 0 && tag.size() > 3 &&
        std::isdigit(static_cast<unsigned char>(tag[3]))) {
        int id = std::stoi(tag.substr(3));
        if (p_->get(98, id) <= 0) return {};
        p_->replay_menu = p_->script_name;
        p_->replay_page = p_->get(3, 6);
        p_->replay_route = p_->get(3, 5);
    }
    p_->put(9, 91, 1);
    auto out = p_->run(p_->script_name, tag, true);
    if (p_->page == Page::Music) p_->music_rows();
    if (out.type == Type::StartScene) return out;
    if (p_->page == Page::Config && p_->vars != before && out.type == Type::None)
        out.type = Type::SettingsChanged;
    return out;
}

Action SystemMenu::activate_confirmed(const std::string& tag) {
    if (tag.empty() || p_->story_duration) return {};
    Action out{};
    if (p_->dc2ty && activate_dc2ty(tag, out)) return out;
    if (p_->dc2fl && activate_dc2fl(tag, out)) return out;
    if (p_->dc2sc && activate_dc2sc(tag, out)) return out;
    if (p_->dc2dm && activate_dc2dm(tag, out)) return out;
    if (p_->dc2pc) return activate_dc2pc(tag);
    return activate_modern(tag);
}

void SystemMenu::update(uint32_t elapsed_ms) {
    if (p_->story_duration) {
        p_->story_elapsed=uint32_t(std::min<uint64_t>(uint64_t(p_->story_elapsed)+elapsed_ms,p_->story_duration));
        if (p_->story_elapsed==p_->story_duration || !p_->visual_effects_enabled || !p_->get(99,10)) {
            p_->story_duration=0; p_->story_outgoing.clear();
        }
    }
    if (p_->title_intro) {
        p_->title_intro_elapsed=uint32_t(std::min<uint64_t>(uint64_t(p_->title_intro_elapsed)+elapsed_ms,p_->title_intro_ms()));
        if (p_->title_intro_elapsed>=p_->title_intro_ms() || !p_->visual_effects_enabled || !p_->get(99,10))
            p_->title_intro=false;
    }
    if (p_->gallery_duration) {
        p_->gallery_elapsed=uint32_t(std::min<uint64_t>(uint64_t(p_->gallery_elapsed)+elapsed_ms,p_->gallery_duration));
        if (p_->gallery_elapsed==p_->gallery_duration || !p_->get(99,10)) {
            p_->gallery_duration=0;
            p_->gallery_outgoing.clear();
        }
    }
    if (p_->dc2pc && p_->gallery_view && p_->gallery_pan_active) {
        const uint64_t elapsed=uint64_t(p_->gallery_pan_elapsed)+elapsed_ms;
        const int step=2<<std::clamp(p_->get(99,12),0,3);
        const int distance=int(std::min<uint64_t>(elapsed/17*step,65536));
        p_->gallery_pan_elapsed=uint32_t(elapsed%17);
        const int dx=p_->gallery_effect.target_x-p_->gallery_x;
        const int dy=p_->gallery_effect.target_y-p_->gallery_y;
        p_->gallery_x+=std::clamp(dx,-distance,distance);
        p_->gallery_y+=std::clamp(dy,-distance,distance);
        if (distance) p_->gallery_canvas.name.clear();
        if (p_->gallery_x==p_->gallery_effect.target_x && p_->gallery_y==p_->gallery_effect.target_y)
            p_->gallery_pan_active=false;
    }
    if (p_->visual_effects_enabled && p_->get(99,10) != 0) {
        p_->sakura.update(elapsed_ms, p_->sakura_random);
        p_->fairy_lights.update(elapsed_ms, p_->sakura_random);
    }
    if (p_->dc2dm && p_->page == Page::Config)
        for (auto& caption : p_->captions) p_->update_preview(caption,elapsed_ms);
}

void SystemMenu::set_visual_effects_enabled(bool enabled) { p_->visual_effects_enabled = enabled; }

Action SystemMenu::music_finished() {
    if (p_->dc2sc) {
        if (p_->page != Page::Music || p_->get(7, 94) != 2) return {};
        p_->put(99, 250, 1);
        p_->put(7, 93, 0);
        return p_->run("scr_bgm", "all_loop_main", true);
    }
    if (!p_->dc2ty) return activate("next");
    if (p_->page != Page::Music || p_->get(3,7)) return {};
    if (p_->get(3,6) == 3) {
        p_->put(99,250,1);
        return p_->run("music","all_play_chk",true);
    }
    return {};
}

void SystemMenu::draw(int mx,int my,bool down,const dc4scene::FontRenderer& font,std::vector<uint8_t>* frame) const {
    if(!frame)return;
    if (p_->title_intro) {
        frame->assign(FrameBytes,0);
        for(size_t i=3;i<frame->size();i+=4)(*frame)[i]=255;
        const uint32_t elapsed=p_->title_intro_elapsed, transition=p_->title_transition_ms();
        const uint32_t pan_start=1600+transition, pan_end=pan_start+p_->title_pan_ms();
        const uint32_t sharp_start=pan_end+255+800;
        const Rect viewport=p_->destination({0,0,800,600});
        if (p_->dc2sc) {
            auto sc_bg=[&](const char* name,int y,int alpha=255) {
                if (auto* source=p_->image(name)) blit(*source,{0,y,800,600},viewport,frame,alpha);
            };
            if (elapsed<800) sc_bg("system/title_daytime_bg00",0);
            else if (elapsed<800+transition) {
                sc_bg("system/title_daytime_bg00",0);
                sc_bg("system/title_daytime_bg01",0,int((elapsed-800)*255/transition));
            } else if (elapsed<sharp_start) {
                if (elapsed<=pan_start) sc_bg("system/title_daytime_bg01",0);
                else if(const auto* pan=p_->title_pan_image("system/title_daytime_bg01",elapsed-pan_start))
                    blit(*pan,{0,0,800,600},viewport,frame);
            } else {
                sc_bg("system/title_daytime_bg02",0);
                sc_bg("system/title_daytime_bg04",0,std::min(255,int((elapsed-sharp_start)*255/transition)));
            }
            return;
        }
        if (p_->dc2fl) {
            auto fl_bg=[&](const char* name,int y,int alpha=255) {
                if (auto* source=p_->image(name)) blit(*source,{0,y,800,600},viewport,frame,alpha);
            };
            if (elapsed<800) fl_bg("system/title_back00",0);
            else if (elapsed<800+transition) {
                fl_bg("system/title_back00",0);
                fl_bg("system/title_back01",0,int((elapsed-800)*255/transition));
            } else if (elapsed<sharp_start) {
                if (elapsed<=pan_start) fl_bg("system/title_back01",0);
                else if(const auto* pan=p_->title_pan_image("system/title_back01",elapsed-pan_start))
                    blit(*pan,{0,0,800,600},viewport,frame);
            } else {
                fl_bg("system/title_back02",0);
                fl_bg("system/title_back03",0,std::min(255,int((elapsed-sharp_start)*255/transition)));
            }
            return;
        }
        const std::string prefix=p_->get(100,0)?"system/title_dback":"system/title_rback";
        auto background=[&](const char* variant,int y,int alpha=255) {
            if (auto* source=p_->image(prefix+variant)) blit(*source,{0,y,800,600},viewport,frame,alpha);
        };
        if (elapsed<800) background("01",0);
        else if (elapsed<800+transition) {
            background("01",0);
            background("00",0,int((elapsed-800)*255/transition));
        } else if (elapsed<sharp_start) {
            if (elapsed<=pan_start) background("00",0);
            else if(const auto* pan=p_->title_pan_image(prefix+"00",elapsed-pan_start))
                blit(*pan,{0,0,800,600},viewport,frame);
        } else {
            background("02",0);
            if (elapsed>sharp_start) {
                if (auto* logo=p_->image("system/title_chip"))
                    blit(*logo,{0,330,448,166},p_->destination({0,0,448,166}),frame,
                         std::min(255,int((elapsed-sharp_start)*255/transition)));
            }
        }
        return;
    }
    if ((p_->dc2dm || p_->dc2pc) && draw_gallery(W,H,frame)) return;
    frame->assign(FrameBytes,0);for(size_t i=3;i<frame->size();i+=4)(*frame)[i]=255;
    if(auto* back=p_->image(p_->background)) {
        Rect src{0,0,back->w,back->h};
        Rect dst=p_->destination({0,0,p_->profile->canvas_width,p_->profile->canvas_height});
        if(p_->gallery_view && back->valid()) {
            const double scale=std::min(double(dst.w)/back->w,double(dst.h)/back->h);
            const int width=std::max(1,int(std::lround(back->w*scale)));
            const int height=std::max(1,int(std::lround(back->h*scale)));
            dst={dst.x+(dst.w-width)/2,dst.y+(dst.h-height)/2,width,height};
        }
        blit(*back,src,dst,frame);
    }
    if(p_->gallery_view){p_->draw_gallery_transition(frame);return;}
    if (p_->visual_effects_enabled && p_->get(99,10) != 0) {
        if (p_->sakura.active)
            if (auto* sheet = p_->image(p_->sakura_sheet)) p_->sakura.draw(*frame, *sheet);
        if (p_->fairy_lights.active)
            if (auto* sheet = p_->image("SYSTEM/EFFYOUSEI")) p_->fairy_lights.draw(*frame, *sheet);
    }
    int hover=confirming()?-1:p_->hit(p_->input_x(mx),p_->input_y(my));
    if (p_->story_select && p_->story_keyboard_focus) hover=p_->story_focus;
    auto state_for=[&](int control) {
        if(control<0)return 99;
        if(control==hover) return down && (!p_->held || p_->pressed==control) ? 2 : 1;
        return 99;
    };
    auto render_chip=[&](Chip chip,bool underlay) {
        if(chip.control>=0) {
            if(underlay) { if(chip.state!=99)return;chip.control=-1; }
        }
        if (!p_->resolve_chip(chip,hover,down)) return;
        const int alpha = chip.window_opacity ? (16-std::clamp(p_->get(99,11),0,14))*255/16 : 255;
        if(auto* img=p_->image(chip.image))blit(*img,chip.src,p_->destination(chip.dst),frame,alpha);
    };
    if(p_->movie_menu)for(const auto& chip:p_->music_underlay)render_chip(chip,true);
    for(const auto& chip:p_->chips)render_chip(chip,false);
    if(p_->dc2pc) for (const auto& widget : p_->widgets) if (widget.vertical) {
        const int count=std::max(1,widget.slider_count-1);
        const int value=std::clamp(p_->get(widget.slider_bank,widget.slider_index),0,count);
        if (p_->dc2fl && p_->page == Page::Music) {
            // DC2FL Music scrollbar is 16px wide (raw55: x=742..758); thumb is 16x16 at (72,216) in music_chip.
            const int top = widget.thumb_position >= 0 ? widget.thumb_position
                : widget.slider_left + value * (widget.slider_right - widget.slider_left) / count;
            if (auto* img = p_->image(widget.slider_image))
                blit(*img, {72, 216, 16, 16}, p_->destination({widget.hit.x, top, 16, 16}), frame);
            continue;
        }
        if (!p_->dc2ty && p_->page == Page::Music) {
            // The native Music thumb is a 16px chip, offset four pixels from raw55's hit rectangle.
            const int top=widget.slider_left+value*(widget.slider_right-widget.slider_left)/count;
            if(auto* img=p_->image(widget.slider_image))
                blit(*img,{72,216,16,16},p_->destination({widget.hit.x+4,top,16,16}),frame);
            continue;
        }
        // The native catalogue sheet ends with the circular thumb above its
        // arrow buttons. Keep that original artwork and centre it on raw55.
        if(auto* img=p_->image(widget.slider_image)) {
            const int size=24, inset=(widget.hit.w-size)/2;
            const int top=widget.thumb_position>=0?widget.thumb_position:
                widget.slider_left+value*(widget.slider_right-widget.slider_left)/count;
            const Rect knob{widget.hit.x+inset,top+inset,size,size};
            blit(*img,{img->w-size,0,size,size},p_->destination(knob),frame);
        }
    }
    for(const auto& c:p_->captions) {
        if(c.control>=0 && c.state>=0 && state_for(c.control)!=c.state)continue;
        if (c.dc2ty_scene) {
            std::string line=dc4::translate_ui(c.text);
            for(size_t at=line.find("@s");at!=std::string::npos;at=line.find("@s"))line.erase(at,2);
            auto text=dc4scene::sjis_to_utf16(line);
            bool latin=false, japanese=false;
            for(char16_t ch:text) {
                latin|=(ch>=u'A' && ch<=u'Z') || (ch>=u'a' && ch<=u'z') ||
                       (ch>=0xFF21 && ch<=0xFF3A) || (ch>=0xFF41 && ch<=0xFF5A);
                japanese|=(ch>=0x3040 && ch<=0x30FF) || (ch>=0x3400 && ch<=0x9FFF);
            }
            const bool proportional=c.dc2ty_scene_title && latin && !japanese;
            int size=line.size()>18?14:16;
            if(proportional) {
                for(auto& ch:text) {
                    if(ch>=0xFF01 && ch<=0xFF5E)ch-=0xFEE0;
                    if(ch==0x3000)ch=u' ';
                }
                size=16;
                while(size>14 && font.text_width(text,size,false,false)>c.max_width-2)--size;
                if(font.text_width(text,size,false,false)>c.max_width-2) {
                    while(!text.empty() && font.text_width(text+u"...",size,false,false)>c.max_width-2)
                        text.pop_back();
                    while(!text.empty() && text.back()==u' ')text.pop_back();
                    text+=u"...";
                }
            }
            const float scale=float(H)/p_->profile->canvas_height;
            const auto dst=p_->destination({c.x-1,c.y-1,std::max(1,c.max_width+1),size+3});
            dc4scene::Image label;
            label.w=dst.w; label.h=dst.h;
            label.rgba.assign(size_t(label.w)*label.h*4,0);
            // start.mes sets palette 14 to (0,77,165); native replay adds a one-pixel white outline.
            for (int dy=-1;dy<=1;++dy) for (int dx=-1;dx<=1;++dx) if (dx || dy)
                font.rasterize_line(text,1+dx,size-1+dy,&label.rgba,label.w,label.h,
                                    size,0xFFFFFF,false,0,!proportional,0,0,scale,false);
            font.rasterize_line(text,1,size-1,&label.rgba,label.w,label.h,
                                size,0x004DA5,false,0,!proportional,0,0,scale,false);
            blit(label,{0,0,label.w,label.h},dst,frame);
            continue;
        }
        if (c.dc2ty_reset_prompt) {
            const float scale = float(H)/p_->profile->canvas_height;
            if (!c.translated) {
                const auto point = p_->destination({c.x,c.y+24,0,0});
                font.rasterize_line(c.unicode,point.x,point.y,frame,W,H,c.size*scale,
                                    0xFFFFFF,false,0,false,0,0,1,false);
                continue;
            }
            dc4scene::Image label;
            label.w = int(256*scale); label.h = int(64*scale);
            Rect ink;
            bool fitted = false;
            for (int size = c.size; size >= 18; --size) {
                label.rgba.assign(size_t(label.w)*label.h*4,0);
                font.rasterize_line(c.unicode,4,int(40*scale),&label.rgba,label.w,label.h,
                                    size*scale,0xFFFFFF,false,0,false,0,0,1,false);
                int left=label.w,top=label.h,right=0,bottom=0;
                for (int y=0;y<label.h;++y) for (int x=0;x<label.w;++x) {
                    if (!label.rgba[(size_t(y)*label.w+x)*4+3]) continue;
                    left=std::min(left,x); top=std::min(top,y);
                    right=std::max(right,x+1); bottom=std::max(bottom,y+1);
                }
                ink={left,top,right-left,bottom-top};
                if (ink.w>0 && ink.h>0 && ink.w<=216*scale && ink.h<=28*scale &&
                    font.text_width(c.unicode,size*scale)<=216*scale) {
                    fitted = true;
                    break;
                }
            }
            if (fitted) {
                // The PC translation patch centers cropped glyph ink at (400,278).
                const auto center=p_->destination({400,278,0,0});
                blit(label,ink,{center.x-ink.w/2,center.y-ink.h/2,ink.w,ink.h},frame);
            } else {
                const auto point=p_->destination({c.x,c.y+24,0,0});
                font.rasterize_line(c.unicode,point.x,point.y,frame,W,H,c.size*scale,
                                    0xFFFFFF,false,0,false,0,0,1,false);
            }
            continue;
        }
        if (c.dc2dm_preview) {
            dc4scene::Image preview;
            preview.w = p_->profile->canvas_width;
            const auto lines = std::count(c.unicode.begin(),c.unicode.end(),u'\n');
            preview.h = int(std::min<int64_t>(p_->profile->canvas_height,
                (int64_t(lines)*c.line_spacing+33)/4*4));
            const auto dst = p_->destination({0,c.y-4,preview.w,preview.h});
            const bool proportional = font.is_pretendard_jp_bold();
            const bool output_text = proportional || (c.translated && font.is_ms_gothic());
            const float output_scale = output_text ? float(H)/p_->profile->canvas_height : 1;
            if (output_text) { preview.w = dst.w; preview.h = dst.h; }
            preview.rgba.assign(size_t(preview.w)*preview.h*4,0);
            size_t visible = c.animated ? std::min(c.preview_count,c.preview_revealed) : c.preview_count;
            std::u16string line;
            int baseline = 22;
            const auto draw_line = [&] {
                font.rasterize_line(line,c.x,baseline,&preview.rgba,preview.w,preview.h,
                                    22,0xFFFFFF,false,0,!proportional,proportional ? 0 : -1,
                                    c.translated && !proportional ? 22*15.0f/19 : 0,output_scale);
            };
            for (char16_t ch : c.unicode) {
                if (ch == u'\r') continue;
                if (ch == u'\n') {
                    draw_line(); line.clear(); baseline += c.line_spacing;
                } else {
                    if (!visible) break;
                    line.push_back(ch); --visible;
                }
            }
            draw_line();
            blit(preview,{0,0,preview.w,preview.h},dst,frame);
            continue;
        }
        if (!c.unicode.empty()) {
            const auto point=p_->destination({c.x,c.y+c.size,0,0});
            const float size=float(c.size)*H/p_->profile->canvas_height;
            font.rasterize_line(c.unicode,point.x,point.y,frame,W,H,size,0xFFFFFF,false,0xDD5489);
            continue;
        }
        std::string line=c.text;
        for(size_t at=line.find("@s");at!=std::string::npos;at=line.find("@s"))line.erase(at,2);
        line = dc4::translate_ui(line);
        std::istringstream lines(line);int y=c.y+c.size;
        while(std::getline(lines,line)) {
            line = dc4::translate_ui(line);
            const auto point=p_->destination({c.x,y,0,0});
            auto text=dc4scene::sjis_to_utf16(line);
            float size=float(c.size)*H/p_->profile->canvas_height;
            if(c.max_width>0) {
                const int width=c.max_width*H/p_->profile->canvas_height;
                const float min_size = (p_->dc2sc && p_->page == Page::Music) ? 13.0f : 16.0f;
                while(size>min_size && font.text_width(text,size)>width)--size;
                if(font.text_width(text,size)>width) {
                    while(!text.empty() && font.text_width(text+u"...",size)>width)text.pop_back();
                    text+=u"...";
                }
            }
            font.rasterize_line(text,point.x,point.y,frame,W,H,size);
            y+=c.size+4;
        }
    }
    if (p_->dc2pc && !p_->dc2ty && !p_->dc2fl && !p_->dc2sc && p_->page == Page::Music) {
        const int selected = p_->get(3,5);
        if (selected >= 0 && size_t(selected) < Dc2PcMusicTitles.size()) {
            // Native title text is clipped to (96,100)..(428,118), with a one-pixel shadow.
            const auto dst = p_->destination({96,100,332,18});
            dc4scene::Image title;
            title.w = dst.w; title.h = dst.h;
            title.rgba.assign(size_t(title.w)*title.h*4,0);
            const float scale = float(H)/p_->profile->canvas_height;
            const auto text = Dc2PcMusicTitles[size_t(selected)];
            font.rasterize_line(text,5,17,&title.rgba,title.w,title.h,
                                16,0,false,0,false,0,0,scale,false);
            font.rasterize_line(text,4,16,&title.rgba,title.w,title.h,
                                16,0xFFFFFF,false,0,false,0,0,scale,false);
            blit(title,{0,0,title.w,title.h},dst,frame);
        }
    }
    if (p_->dc2ty && p_->page == Page::Music) {
        const int selected = p_->get(3,5);
        if (selected >= 0 && size_t(selected) < Dc2TyMusicTitles.size()) {
            // Native title text is clipped to (56,98)..(428,116), with a one-pixel shadow.
            const auto dst = p_->destination({56,98,372,18});
            dc4scene::Image title;
            title.w = dst.w; title.h = dst.h;
            title.rgba.assign(size_t(title.w)*title.h*4,0);
            const float scale = float(H)/p_->profile->canvas_height;
            const auto text = Dc2TyMusicTitles[size_t(selected)];
            font.rasterize_line(text,25,15,&title.rgba,title.w,title.h,
                                16,0,false,0,false,0,0,scale,false);
            font.rasterize_line(text,24,14,&title.rgba,title.w,title.h,
                                16,0xFFFFFF,false,0,false,0,0,scale,false);
            blit(title,{0,0,title.w,title.h},dst,frame);
        }
    }
    if (p_->dc2fl && p_->page == Page::Music) {
        const int selected = p_->get(3,5);
        if (selected >= 0 && size_t(selected) < Dc2FlMusicTitles.size()) {
            const auto dst = p_->destination({56,98,372,18});
            dc4scene::Image title;
            title.w = dst.w; title.h = dst.h;
            title.rgba.assign(size_t(title.w)*title.h*4,0);
            const float scale = float(H)/p_->profile->canvas_height;
            const auto text = Dc2FlMusicTitles[size_t(selected)];
            font.rasterize_line(text,13,15,&title.rgba,title.w,title.h,
                                16,0,false,0,false,0,0,scale,false);
            font.rasterize_line(text,12,14,&title.rgba,title.w,title.h,
                                16,0xFFFFFF,false,0,false,0,0,scale,false);
            blit(title,{0,0,title.w,title.h},dst,frame);
        }
    }
    if(p_->page==Page::Music && !p_->movie_menu && !p_->dc2pc && !p_->dc2dm) {
        // Scroll thumb supplied by MUSICCHIP (0x74 state -1).
        if(auto* img=p_->image("system/musicchip"))blit(*img,{902,30,24,23},{1072,266+p_->music_top*267/std::max(1,p_->music_max_scroll()),24,23},frame);
    }
    if(!p_->ready) font.rasterize_line(dc4::translate_ui(u"Menu data could not be loaded"),50,80,frame,W,H,28);
    p_->confirm.draw(mx,my,down,font,frame);
    if (p_->story_duration && p_->story_outgoing.size()==frame->size()) {
        const int alpha=int(uint64_t(p_->story_elapsed)*255/p_->story_duration);
        for(size_t i=0;i<frame->size();++i)
            (*frame)[i]=uint8_t(((*frame)[i]*alpha+p_->story_outgoing[i]*(255-alpha))/255);
    }
    if((p_->dc4_profile || p_->dc2dm || p_->dc2pc) && p_->page==Page::Gallery && !confirming())p_->gallery_menu_frame=*frame;
}

SystemConfig SystemMenu::config() const {
    SystemConfig c;auto v=[&](int i){return p_->get(99,i);};
    c.master_volume=std::clamp(v(225),0,100);c.music_volume=std::clamp(v(7),0,100);
    c.se_volume=std::clamp(v(8),0,100);c.voice_volume=std::clamp(v(9),0,100);c.movie_volume=std::clamp(v(207),0,100);
    c.master_enabled=v(203)!=0;c.music_enabled=v(14)!=0;c.se_enabled=v(15)!=0;c.voice_enabled=v(5)!=0;
    c.movie_enabled=v(200)!=0;c.duck_music_for_voice=v(190)!=0;
    c.text_speed=v(26);c.auto_speed=v(27);c.auto_wait=v(29);c.window_opacity=std::clamp(p_->get(100,49),0,100);
    c.skip_unread=v(30)!=0;c.stop_skip_at_choice=v(210)!=0;c.stop_auto_at_choice=v(209)!=0;
    c.wait_for_voice=v(28)!=0;c.stop_voice_on_advance=v(208)!=0;c.fullscreen=v(1)!=0;c.effects=v(10);c.effect_speed=v(12);
    for(int i=0;i<51;++i){c.character_volume[size_t(i)]=std::clamp(p_->get(94,i),0,100);c.character_muted[size_t(i)]=(p_->get(95,i)==2);}
    if(p_->dc2pc) {
        c.music_volume=std::clamp(v(7)*100/29,0,100);c.se_volume=std::clamp(v(8)*100/29,0,100);
        c.voice_volume=std::clamp(v(9)*100/29,0,100);c.window_opacity=std::clamp(v(11)*100/15,0,100);
        c.text_speed=(v(13)==1 || v(13)==3)?11:std::clamp(v(12)*11/3,0,11);c.effect_speed=v(16);
        if (p_->dc2ty || p_->dc2fl || p_->dc2sc) for(int actor=0;actor<16;++actor)c.character_muted[size_t(actor)]=p_->get(100,60+actor)!=0;
    }
    if(p_->dc2dm) {
        c.music_volume=std::clamp(v(7)*100/29,0,100);c.se_volume=std::clamp(v(8)*100/29,0,100);
        c.voice_volume=std::clamp(v(9)*100/29,0,100);c.window_opacity=(16-std::clamp(v(11),0,14))*100/16;
        c.skip_unread = v(30) == 0;
        c.wait_for_voice = v(28) == 0;
        for(size_t i=0;i<c.character_muted.size();++i)c.character_muted[i]=p_->get(95,int(i))==0;
    }
    if (p_->dc4_profile) {
        c.skip_unread = v(30) == 0;
        c.skip_fast = v(191) == 0;
    }
    return c;
}
int SystemMenu::page_voice_event() const {
    switch (p_->page) {
    case Page::Title: return 2;
    case Page::Extras: return 10;
    case Page::Config: return 14;
    case Page::Gallery: return 15;
    case Page::Music: return 16;
    case Page::Scenes: return 17;
    case Page::Interview: return p_->dc2pc ? 19 : 0;
    }
    return 0;
}
int SystemMenu::page_voice_event(SystemMenuPage previous) const {
    if ((p_->dc2ty || p_->dc2fl || p_->dc2sc) && (p_->page == Page::Title || previous == Page::Config ||
        (p_->page == Page::Extras && previous != Page::Title))) return 0;
    if (p_->dc2dm && (p_->page == Page::Title || previous == Page::Config ||
        (p_->page == Page::Extras && previous != Page::Title))) return 0;
    return page_voice_event();
}
std::string SystemMenu::system_voice(int event_id) const {
    if (event_id <= 0) return {};
    if (p_->dc2sc) {
        static const char* actors[]={"otm","yme","mnt","kko","nnk","anz","akn","mya",
                                     "myk","wtr","sgn","skr","yzu","hiv","mik","hrm"};
        const int actor=p_->get(100,10);
        if (actor<0 || actor>=16) return {};
        int event=0;
        switch(event_id) {
        case 1: case 2: event=2; break;
        case 7: event=3; break;
        case 8: case 13: event=8; break;
        case 10: event=9; break;
        case 14: event=13; break;
        case 15: event=11; break;
        case 16: event=12; break;
        case 17: event=10; break;
        case 18: event=16; break;
        case 22: event=14; break;
        case 23: event=15; break;
        case 24: event=7; break;
        default: return {};
        }
        char buffer[64];
        if (actor == 15) std::snprintf(buffer,sizeof(buffer),"VOICE/sys/sys_hrm%d",event);
        else std::snprintf(buffer,sizeof(buffer),"VOICE/sys/%s_sys%d",actors[actor],event);
        return buffer;
    }
    if (p_->dc2fl) {
        static const char* actors[]={"otm","yme","mnt","kko","nnk","anz","akn","mya","myk","erk","ais","mhr","wtr","sgn","skr","hrm"};
        const int actor=p_->get(100,56);
        if (actor<0 || actor>=16) return {};
        int event=0;
        switch(event_id) {
        case 1: case 2: event=2; break;
        case 7: event=3; break;
        case 8: case 13: event=8; break;
        case 10: event=9; break;
        case 14: event=13; break;
        case 15: event=11; break;
        case 16: event=12; break;
        case 17: event=10; break;
        case 18: event=16; break;
        case 22: event=14; break;
        case 23: event=15; break;
        default: return {};
        }
        char buffer[64];
        std::snprintf(buffer,sizeof(buffer),"VOICE/system/%s_sys%d",actors[actor],event);
        return buffer;
    }
    if (p_->dc2ty) {
        static const char* actors[]={"otm","yme","kko","anz","akn","mhr","myk","yki","mik","myu","skr","sgn","wtr","kmk","mki","hrm"};
        const int actor=p_->get(100,56);
        if (actor<0 || actor>=16) return {};
        int event=0;
        switch(event_id) {
        case 1: case 2: event=2; break;
        case 7: event=3; break;
        case 8: event=4; break;
        case 10: event=5; break;
        case 14: event=11; break;
        case 15: event=6; break;
        case 16: event=7; break;
        case 17: event=8; break;
        case 18: event=13; break;
        case 22: event=9; break;
        case 23: event=10; break;
        case 24: case 25: case 26: case 27: event=event_id-9; break;
        default: return {};
        }
        char buffer[64];
        std::snprintf(buffer,sizeof(buffer),"VOICE/sys/sys_%s_%02d",actors[actor],event);
        return buffer;
    }
    if (p_->dc2dm) {
        // Host events differ from DM_SYS numbers. Back has no announcement;
        // bank100[56] == 3 is the native Nothing choice, not a random actor.
        int event = 0;
        switch (event_id) {
        case 2: event = 2; break;
        case 7: event = 3; break;
        case 8: case 13: event = 7; break;
        case 10: event = 8; break;
        case 14: event = 13; break;
        case 15: event = 10; break;
        case 16: event = 11; break;
        case 17: event = 9; break;
        case 18: event = 16; break;
        case 19: event = 12; break; // Mini Game
        case 20: event = 20; break; // Quit
        case 21: event = 21; break;
        case 22: event = 14; break; // Save accepted
        case 23: event = 15; break; // Load accepted
        }
        int actor = p_->get(100,56);
        if (!event || actor < 0 || actor > 2) return {};
        char name[64];
        std::snprintf(name,sizeof(name),"VOICE/DM_SYS/DM_SYS%02d%c",event,'A'+actor);
        return name;
    }
    if(p_->dc2pc) {
        static const char* actors[]={"otm","yme","mnt","kko","nnk","anz","akn","mya","myk","erk","ais","mhr","wtr","sgn","skr","hrm"};
        int id=p_->get(100,56);if(id<0 || id>=16)id=int(p_->random()%16);
        // Native host events to the authored DC2PC system-voice events.
        int event=0;
        switch(event_id){case 2:event=2;break;case 7:event=3;break;case 8:case 13:event=4;break;case 10:event=5;break;case 14:event=10;break;case 15:event=6;break;case 16:event=7;break;case 17:event=8;break;case 19:event=9;break;case 20:event=11;break;case 21:event=12;break;}
        if(!event)return {};
        char buffer[64];std::snprintf(buffer,sizeof(buffer),"VOICE/sys/sys_%s_%02d",actors[id],event);
        return buffer;
    }
    int actor_idx = p_->get(100, 56);
    static const char* kActors[] = {
        "ASA", "NIN", "SOR", "HYR", "SII", "MIU", "TIY", "SGN", "KAN", "", "KTR", "CHE"
    };
    if (actor_idx == 50 || actor_idx < 0 || actor_idx >= 12 || strlen(kActors[actor_idx]) == 0) {
        static const int kValid[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11};
        actor_idx = kValid[size_t(p_->random() % 11)];
    }
    const char* actor = kActors[actor_idx];
    char buf[64];
    std::snprintf(buf, sizeof(buf), "VOICE\\SYSTEM\\SYSTEM_%s%03d", actor, event_id);
    return std::string(buf);
}
std::string SystemMenu::title_music() const {
    if (p_->dc2sc && p_->story_select) {
        if (p_->sc_story_entry == "main") return {};
        int bgm_id = -1;
        if (p_->sc_story_entry == "after_story") bgm_id = 54;
        else if (p_->sc_story_entry == "geki_story") bgm_id = 57;
        else if (p_->sc_story_entry == "ultimate_story") bgm_id = 56;
        if (bgm_id >= 0 && size_t(bgm_id) < p_->bgm_names.size())
            return key(p_->bgm_names[size_t(bgm_id)]) + ".pcm";
    }
    if(p_->dc2pc || p_->dc2dm) {
        auto* source=p_->script(p_->dc2dm ? "main" : p_->title_script);
        if(source)for(const auto& c:source->code)
            if(c.opcode()==Opcode::PLAY_BGM_ONCE && c.words[0]<p_->bgm_names.size())
                return key(p_->bgm_names[c.words[0]])+".pcm";
        return {};
    }
    return "music/001.pcm";
}
std::string SystemMenu::scene_ui_script() const { return p_->dc2pc || p_->dc2dm ? "start.mes" : "win_size.mes"; }
bool SystemMenu::is_dc2dm() const { return p_->dc2dm; }
int SystemMenu::variable(int b,int i)const{return p_->get(b,i);}
void SystemMenu::set_variable(int b,int i,int value){
    p_->put(b,i,value);
    if(p_->dc4_profile && b==100 && i>=101 && i<=108) {
        const uint8_t bit=uint8_t(1u<<(i-101));
        p_->dc4_endings=value>0?uint8_t(p_->dc4_endings|bit):uint8_t(p_->dc4_endings&~bit);
    }
    p_->rebuild();
}
void SystemMenu::initialize_scene(dc4scene::SceneRunner& scene,bool replay) const {
    for(int bank:{97,98,100}) {
        const int count=bank==97?int(p_->cg_names.size()):bank==98?int(p_->scene_names.size()):150;
        for(int i=0;i<count;++i)scene.set_variable(uint16_t(bank),uint16_t(i),p_->get(bank,i));
    }
    // scemode.mes sets this before selecting a chapter. Story scripts use it
    // to bypass normal-story setup and return through SCE_END after a replay.
    scene.set_variable(9,7,replay?1:0);
    if(p_->dc2pc) {
        scene.set_variable(3,30,replay?1:0);
        scene.set_variable(99,12,p_->get(99,12));
        scene.set_variable(99,20,p_->get(99,20));
        if (p_->dc2ty || p_->dc2fl || p_->dc2sc) {
            scene.set_variable(3,32,p_->get(3,32));
            for(int actor=0;actor<16;++actor)
                scene.set_variable(100,uint16_t(60+actor),p_->get(100,60+actor));
        }
    }
}
void SystemMenu::restore_scene_progress(dc4scene::SceneRunner& scene) const {
    if (p_->dc2dm || p_->dc2ty || p_->dc2fl || p_->dc2sc) {
        for (int i = 0; i < 100; ++i)
            scene.set_variable(100, uint16_t(i), i<p_->profile->progress_end ? std::max(scene.variable(100,uint16_t(i)),p_->get(100,i)) : p_->get(100,i));
        return;
    }
    if (!p_->dc4_profile) return;
    // Route completions are global; loading an older slot must not roll them back.
    for (int i = 100; i < 150; ++i)
        scene.set_variable(100,uint16_t(i),p_->get(100,i));
}
bool SystemMenu::save_profile(const std::string& path,std::string* error)const {
    if(p_->dc4_profile) {
        std::ifstream previous(path,std::ios::binary);std::string header;std::getline(previous,header);previous.close();
        if(!header.empty() && header.back()=='\r')header.pop_back();
        if(header=="DC4ENGINE_PROFILE 1") {
            const std::string backup=path+".v1-backup";std::error_code ec;
            if(!std::filesystem::exists(backup,ec) && !std::filesystem::copy_file(path,backup,ec)){
                if(error)*error="Cannot back up legacy emulator profile";return false;
            }
        }
    }
    const std::string temporary=path+".tmp";
    std::ofstream out(temporary,std::ios::binary|std::ios::trunc);
    if(!out){if(error)*error="Cannot create emulator profile";return false;}
    out<<"DC4ENGINE_PROFILE "<<(p_->dc4_profile?2:1)<<'\n';
    if(p_->dc4_profile)out<<"e "<<unsigned(p_->dc4_endings)<<' '<<p_->dc4_unverified_progress<<'\n';
    for(const auto& pair:p_->vars) {
        int b=pair.first.first,i=pair.first.second;
        const int value=p_->dc4_profile && b==100 && i>=100 && i<120?p_->get(b,i):pair.second;
        if(b==93||b==94||b==95||b==99||b==100)out<<"v "<<b<<' '<<i<<' '<<value<<'\n';
    }
    for(const auto& s:p_->seen_cg)out<<"c "<<std::quoted(s)<<'\n';
    for(const auto& s:p_->seen_music)out<<"m "<<std::quoted(s)<<'\n';
    for(const auto& s:p_->seen_scene)out<<"s "<<std::quoted(s)<<'\n';
    for(int id:p_->playlist)out<<"p "<<id<<'\n';
    out.flush();if(!out){if(error)*error="Cannot write emulator profile";return false;}out.close();
    bool replaced=false;
#ifdef _WIN32
    replaced=MoveFileExA(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    std::error_code ec;std::filesystem::rename(temporary,path,ec);replaced=!ec;
#endif
    if(!replaced){if(error)*error="Cannot replace emulator profile";return false;}p_->dc4_profile_requires_save=false;if(error)error->clear();return true;
}
bool SystemMenu::save_system_dat(const std::string& path, std::string* error) const {
    if (!p_->dc2ty) {
        if (error) *error = "Native system.dat export is only supported for DC2TY";
        return false;
    }
    constexpr size_t kDc2tySystemSize = 0x738;
    std::vector<uint8_t> bytes(kDc2tySystemSize, 0);
    std::vector<uint8_t> existing;
    if (dc4::read_asset(path, &existing) && existing.size() == kDc2tySystemSize) {
        bytes = std::move(existing);
    } else {
        // Fresh DC2TY PC system.dat header defaults (0x00..0x47).
        static constexpr uint8_t kDefaults[0x48] = {
            0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x08,0x00,0x00,0x00, 0x08,0x00,0x00,0x00,
            0x01,0x00,0x00,0x00, 0x01,0x00,0x00,0x00, 0x01,0x00,0x00,0x00, 0x01,0x00,0x00,0x00,
            0x00,0x00,0x00,0x00, 0x01,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x19,0x00,0x00,0x00,
            0x01,0x00,0x00,0x00, 0x19,0x00,0x00,0x00, 0x01,0x00,0x00,0x00, 0x1D,0x00,0x00,0x00,
            0x01,0x00,0x00,0x00, 0x01,0x00,0x00,0x00
        };
        std::memcpy(bytes.data(), kDefaults, sizeof(kDefaults));
    }
    auto write_u32 = [&](size_t offset, uint32_t value) {
        bytes[offset]     = uint8_t(value & 0xFF);
        bytes[offset + 1] = uint8_t((value >> 8) & 0xFF);
        bytes[offset + 2] = uint8_t((value >> 16) & 0xFF);
        bytes[offset + 3] = uint8_t((value >> 24) & 0xFF);
    };
    static const struct { int index; size_t offset; int maximum; } kSettings[] = {
        {5,0x40,1},{6,0x44,255},{7,0x2C,29},{8,0x34,29},{9,0x3C,29},
        {10,0x10,1},{11,0x08,15},{12,0x18,3},{13,0x04,3},{14,0x24,1},
        {15,0x30,1},{16,0x0C,1000000},{17,0x20,1},{18,0x14,255},{20,0x1C,1}
    };
    for (const auto& setting : kSettings) {
        write_u32(setting.offset, uint32_t(std::clamp(p_->get(99, setting.index), 0, setting.maximum)));
    }
    for (int i = 0; i < 100; ++i) {
        const int max_val = i < 5 ? 1 : (i == 56 ? 15 : 255);
        bytes[0x70 + size_t(i)] = uint8_t(std::clamp(p_->get(100, i), 0, max_val));
    }
    for (int i = 0; i < 512; ++i) bytes[0xD4 + size_t(i)] = p_->get(97, i) > 0 ? 1 : 0;
    for (int i = 0; i < 1024; ++i) bytes[0x2D4 + size_t(i)] = p_->get(98, i) > 0 ? 1 : 0;
    for (int i = 0; i < 100; ++i) bytes[0x6D4 + size_t(i)] = p_->get(96, i) > 0 ? 1 : 0;

    const std::string temporary = path + ".tmp";
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    if (!out) { if (error) *error = "Cannot create DC2TY system.dat"; return false; }
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    out.flush();
    if (!out) { if (error) *error = "Cannot write DC2TY system.dat"; return false; }
    out.close();
    bool replaced = false;
#ifdef _WIN32
    replaced = MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code ec; std::filesystem::rename(temporary, path, ec); replaced = !ec;
#endif
    if (!replaced) { if (error) *error = "Cannot replace DC2TY system.dat"; return false; }
    if (error) error->clear();
    return true;
}
bool SystemMenu::profile_requires_save()const{return p_->dc4_profile_requires_save;}
bool SystemMenu::load_system_dat(const std::string& path, std::string* error) {
    if (p_->dc2sc) {
        std::vector<uint8_t> bytes;
        if (!dc4::read_asset(path,&bytes) || bytes.size()!=0x928) {
            if (error) *error="Unsupported or truncated DC2SC system data";
            return false;
        }
        for(size_t i=0xD8;i<0x928;++i)if(bytes[i]>1) {
            if(error)*error="Invalid DC2SC catalogue flag";
            return false;
        }
        if(bytes[0x70+10]>=16) {
            if(error)*error="Invalid DC2SC system voice selection";
            return false;
        }
        static const struct { int index, offset; uint32_t maximum; } settings[]={
            {5,0x40,1},{6,0x44,255},{7,0x2C,29},{8,0x34,29},{9,0x3C,29},
            {10,0x10,1},{11,0x08,15},{12,0x18,3},{13,0x04,3},{14,0x24,1},
            {15,0x30,1},{16,0x0C,1000000},{17,0x20,1},{18,0x14,255},{20,0x1C,1}
        };
        const auto setting_value=[&](int offset) {
            return uint32_t(bytes[offset]) | uint32_t(bytes[offset+1])<<8 |
                   uint32_t(bytes[offset+2])<<16 | uint32_t(bytes[offset+3])<<24;
        };
        for(const auto& setting:settings)if(setting_value(setting.offset)>setting.maximum) {
            if(error)*error="Invalid DC2SC system setting";
            return false;
        }
        for(int i=0;i<10;++i)
            p_->put(100,i,std::max(p_->get(100,i),int(bytes[0x70+i])));
        if (!p_->profile_loaded && !p_->native_settings_imported) {
            for(int i=10;i<100;++i)p_->put(100,i,bytes[0x70+i]);
            for(const auto& setting:settings)p_->put(99,setting.index,int(setting_value(setting.offset)));
        }
        p_->native_settings_imported = true;
        const auto catalogue=[&](int bank,size_t offset,int count,const auto& names,auto& seen) {
            for(int i=0;i<count;++i)if(bytes[offset+i]) {
                p_->put(bank,i,1);
                if(size_t(i)<names.size())seen.insert(key(names[size_t(i)]));
            }
        };
        catalogue(97,0xD8,std::min(546,int(p_->cg_names.size())),p_->cg_names,p_->seen_cg);
        catalogue(98,0x4D8,std::min(342,int(p_->scene_names.size())),p_->scene_names,p_->seen_scene);
        catalogue(96,0x8D8,std::min(60,int(p_->bgm_names.size())),p_->bgm_names,p_->seen_music);
        p_->progress_vars();
        if (p_->ready) p_->rebuild();
        if (error) error->clear();
        return true;
    }
    if (p_->dc2fl) {
        std::vector<uint8_t> bytes;
        if (!dc4::read_asset(path,&bytes) || bytes.size()!=0x7F0) {
            if (error) *error="Unsupported or truncated DC2FL system data";
            return false;
        }
        for(size_t i=0xD4;i<0x7F0;++i)if(bytes[i]>1) {
            if(error)*error="Invalid DC2FL catalogue flag";
            return false;
        }
        if(bytes[0x70+56]>=16) {
            if(error)*error="Invalid DC2FL system voice selection";
            return false;
        }
        static const struct { int index, offset; uint32_t maximum; } settings[]={
            {5,0x40,1},{6,0x44,255},{7,0x2C,29},{8,0x34,29},{9,0x3C,29},
            {10,0x10,1},{11,0x08,15},{12,0x18,3},{13,0x04,3},{14,0x24,1},
            {15,0x30,1},{16,0x0C,1000000},{17,0x20,1},{18,0x14,255},{20,0x1C,1}
        };
        const auto setting_value=[&](int offset) {
            return uint32_t(bytes[offset]) | uint32_t(bytes[offset+1])<<8 |
                   uint32_t(bytes[offset+2])<<16 | uint32_t(bytes[offset+3])<<24;
        };
        for(const auto& setting:settings)if(setting_value(setting.offset)>setting.maximum) {
            if(error)*error="Invalid DC2FL system setting";
            return false;
        }
        for(int i=0;i<20;++i)
            p_->put(100,i,std::max(p_->get(100,i),int(bytes[0x70+i])));
        if (!p_->profile_loaded && !p_->native_settings_imported) {
            for(int i=20;i<100;++i)p_->put(100,i,bytes[0x70+i]);
            for(const auto& setting:settings)p_->put(99,setting.index,int(setting_value(setting.offset)));
        }
        p_->native_settings_imported = true;
        const auto catalogue=[&](int bank,size_t offset,int count,const auto& names,auto& seen) {
            for(int i=0;i<count;++i)if(bytes[offset+i]) {
                p_->put(bank,i,1);
                if(size_t(i)<names.size())seen.insert(key(names[size_t(i)]));
            }
        };
        catalogue(97,0xD8,std::min(597,int(p_->cg_names.size())),p_->cg_names,p_->seen_cg);
        catalogue(98,0x358,std::min(360,int(p_->scene_names.size())),p_->scene_names,p_->seen_scene);
        p_->progress_vars();
        if (p_->ready) p_->rebuild();
        if (error) error->clear();
        return true;
    }
    if (p_->dc2ty) {
        std::vector<uint8_t> bytes;
        if (!dc4::read_asset(path,&bytes) || bytes.size()!=0x738) {
            if (error) *error="Unsupported or truncated DC2TY system data";
            return false;
        }
        for(size_t i=0xD4;i<0x738;++i)if(bytes[i]>1) {
            if(error)*error="Invalid DC2TY catalogue flag";
            return false;
        }
        for(int i=0;i<5;++i)if(bytes[0x70+i]>1) {
            if(error)*error="Invalid DC2TY route-clear flag";
            return false;
        }
        if(bytes[0x70+56]>=16) {
            if(error)*error="Invalid DC2TY system voice selection";
            return false;
        }
        static const struct { int index, offset; uint32_t maximum; } settings[]={
            {5,0x40,1},{6,0x44,255},{7,0x2C,29},{8,0x34,29},{9,0x3C,29},
            {10,0x10,1},{11,0x08,15},{12,0x18,3},{13,0x04,3},{14,0x24,1},
            {15,0x30,1},{16,0x0C,1000000},{17,0x20,1},{18,0x14,255},{20,0x1C,1}
        };
        const auto setting_value=[&](int offset) {
            return uint32_t(bytes[offset]) | uint32_t(bytes[offset+1])<<8 |
                   uint32_t(bytes[offset+2])<<16 | uint32_t(bytes[offset+3])<<24;
        };
        for(const auto& setting:settings)if(setting_value(setting.offset)>setting.maximum) {
            if(error)*error="Invalid DC2TY system setting";
            return false;
        }
        for(int i=0;i<5;++i)
            p_->put(100,i,std::max(p_->get(100,i),int(bytes[0x70+i])));
        if (!p_->profile_loaded && !p_->native_settings_imported) {
            for(int i=5;i<100;++i)p_->put(100,i,bytes[0x70+i]);
            for(const auto& setting:settings)p_->put(99,setting.index,int(setting_value(setting.offset)));
        }
        p_->native_settings_imported = true;
        const auto catalogue=[&](int bank,size_t offset,int count,const auto& names,auto& seen) {
            for(int i=0;i<count;++i)if(bytes[offset+i]) {
                p_->put(bank,i,1);
                if(size_t(i)<names.size())seen.insert(key(names[size_t(i)]));
            }
        };
        catalogue(97,0xD4,512,p_->cg_names,p_->seen_cg);
        catalogue(98,0x2D4,1024,p_->scene_names,p_->seen_scene);
        catalogue(96,0x6D4,100,p_->bgm_names,p_->seen_music);
        p_->progress_vars(); p_->rebuild();
        if(error)error->clear();
        return true;
    }
    if (p_->dc2pc) {
        std::error_code ec;
        const auto size = std::filesystem::file_size(path, ec);
        if (!ec && (size < 0xCF4 || size > 32 * 1024 * 1024)) {
            if (error) *error = "Unsupported or truncated DC2PC system data";
            return false;
        }
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "Cannot open system.dat";
        return false;
    }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (p_->dc2dm) {
        // DC2DM stores catalogue flags as bits, following the 100-byte global bank.
        if (data.size() != 0x3D64 || data[0xE5] > 1 || data[0xE6] > 1) {
            if (error) *error = "Unsupported or truncated DC2DM system data";
            return false;
        }
        for (int i = 0; i < 100; ++i)
            p_->vars[{100,i}] = i<23 ? std::max(p_->get(100,i), int(data[0xE4+i])) : int(data[0xE4+i]);
        const auto catalogue = [&](int bank, size_t offset, int count,
                                   const std::vector<std::string>& names, std::set<std::string>& seen) {
            for (int i = 0; i < count; ++i)
                if (data[offset+i/8] & (1 << (i%8))) {
                    p_->vars[{bank,i}] = 1;
                    if(size_t(i)<names.size())seen.insert(key(names[i]));
                }
        };
        catalogue(96, 0x148, 400, p_->bgm_names, p_->seen_music);
        catalogue(97, 0x17A, 1200, p_->cg_names, p_->seen_cg);
        catalogue(98, 0x210, 650, p_->scene_names, p_->seen_scene);
        p_->progress_vars(); p_->rebuild();
        if (error) error->clear();
        return true;
    }
    if (p_->dc2pc) {
        // DC2PC's native system block (619CD0) is independent of the newer
        // Circus layout. The detected MES profile supplies game identity;
        // native files need no text signature or exact file length.
        if (data.size() < 0xCF4 || data.size() > 32 * 1024 * 1024) {
            if (error) *error = "Unsupported or truncated DC2PC system data";
            return false;
        }
        // Catalogue bytes are native boolean flags. Validate before merging
        // anything, so an unrelated/corrupt file cannot unlock random routes.
        for (size_t at = 0xD8; at < 0xCF4; ++at) {
            if (data[at] > 1) {
                if (error) *error = "Unsupported DC2PC system data layout";
                return false;
            }
        }
        for (int i = 0; i < 23; ++i) if (data[0x74+i] > 1) {
            if (error) *error = "Invalid DC2PC route-clear flags";
            return false;
        }
        for (int i = 0; i < 100; ++i)
            p_->vars[{100,i}] = std::max(p_->get(100,i), int(data[0x74+i]));
        const auto catalogue = [&](int bank, size_t offset, int count,
                                   const std::vector<std::string>& names,
                                   std::set<std::string>& seen) {
            for (int i = 0; i < count; ++i) {
                const int value = data[offset+i];
                p_->vars[{bank,i}] = std::max(p_->get(bank,i), value);
                if (value && size_t(i) < names.size()) seen.insert(key(names[i]));
            }
        };
        catalogue(97, 0xD8, 1500, p_->cg_names, p_->seen_cg);
        catalogue(98, 0x6B4, 1500, p_->scene_names, p_->seen_scene);
        // Host BGM flags use 96; native bank 95 must not replace voice settings.
        catalogue(96, 0xC90, 100, p_->bgm_names, p_->seen_music);
        p_->progress_vars(); p_->rebuild();
        if (error) error->clear();
        return true;
    }
    if (data.size() < 0x4B80) {
        if (error) *error = "system.dat too small";
        return false;
    }
    if (p_->dc4_profile) {
        for (int i = 100; i < 120; ++i)
            if (data[0xD8+i] > 1) {
                if (error) *error = "Invalid DC4 native completion flag";
                return false;
            }
        for (int i = 101; i <= 108; ++i)
            if (data[0xD8+i]) p_->dc4_endings |= uint8_t(1u << (i-101));
    }
    // Bank 100: offset 0x00D8, size 150
    if (data.size() >= 0x00D8 + 150) {
        for (int i = 0; i < 150; ++i) {
            uint8_t val = data[0x00D8 + i];
            if (val > p_->vars[{100, i}]) p_->vars[{100, i}] = val;
        }
    }
    // Bank 96 (BGM): offset 0x0180, size 400
    if (data.size() >= 0x0180 + 400) {
        for (int i = 0; i < 400; ++i) {
            uint8_t val = data[0x0180 + i];
            if (val > p_->vars[{96, i}]) p_->vars[{96, i}] = val;
            if (val > 0 && size_t(i) < p_->bgm_names.size()) {
                p_->seen_music.insert(key(p_->bgm_names[i]));
            }
        }
    }
    // Bank 97 (CG gallery): offset 0x0310, size 1200
    if (data.size() >= 0x0310 + 1200) {
        for (int i = 0; i < 1200; ++i) {
            uint8_t val = data[0x0310 + i];
            if (val > p_->vars[{97, i}]) p_->vars[{97, i}] = val;
            if (val > 0 && size_t(i) < p_->cg_names.size()) {
                p_->seen_cg.insert(key(p_->cg_names[i]));
            }
        }
    }
    // Bank 98 (Scenario mode): offset 0x07C0, size 650
    if (data.size() >= 0x07C0 + 650) {
        for (int i = 0; i < 650; ++i) {
            uint8_t val = data[0x07C0 + i];
            if (val > p_->vars[{98, i}]) p_->vars[{98, i}] = val;
            if (val > 0 && size_t(i) < p_->scene_names.size()) {
                p_->seen_scene.insert(key(p_->scene_names[i]));
            }
        }
    }
    // Bank 93: offset 0x44E8, 20 32-bit ints
    if (data.size() >= 0x44E8 + 20 * 4) {
        for (int i = 0; i < 20; ++i) {
            uint32_t val = uint32_t(data[0x44E8 + i*4]) |
                          (uint32_t(data[0x44E8 + i*4 + 1]) << 8) |
                          (uint32_t(data[0x44E8 + i*4 + 2]) << 16) |
                          (uint32_t(data[0x44E8 + i*4 + 3]) << 24);
            p_->vars[{93, i}] = int32_t(val);
        }
    }
    for (int i = 0; i < 51; ++i) {
        if (p_->vars.find({94, i}) == p_->vars.end()) p_->vars[{94, i}] = 100;
        if (p_->vars.find({95, i}) == p_->vars.end() || p_->vars[{95, i}] == 0) p_->vars[{95, i}] = 1;
    }
    p_->normalize_dc4_progress();
    p_->progress_vars();
    p_->rebuild();
    if (error) error->clear();
    return true;
}

bool SystemMenu::load_profile(const std::string& path,std::string* error) {
    std::error_code size_error;
    const auto bytes=std::filesystem::file_size(path,size_error);
    if(!size_error && bytes>32*1024*1024){if(error)*error="Emulator profile exceeds byte limit";return false;}
    std::ifstream in(path,std::ios::binary);if(!in){if(error)*error="Cannot open emulator profile";return false;}
    std::string header;std::getline(in,header);
    if(!header.empty() && header.back()=='\r')header.pop_back();
    const bool verified_profile=header=="DC4ENGINE_PROFILE 2";
    if(header!="DC4ENGINE_PROFILE 1" && !verified_profile){
        in.close();
        if (load_system_dat(path, error)) return true;
        if(error)*error="Unsupported emulator profile";
        return false;
    }
    auto vars=p_->vars;std::set<std::string> cg=p_->seen_cg,music=p_->seen_music,scene=p_->seen_scene;std::set<int> playlist=p_->playlist;
    std::map<int,int> imported_progress;
    std::set<std::string> imported_scenes;
    uint32_t imported_endings=0,unverified_progress=0;
    bool ending_record=false;
    std::string line;size_t lines=0;
    while(std::getline(in,line)) {
        if(++lines>120000||line.size()>4096){if(error)*error="Emulator profile exceeds limits";return false;}
        std::istringstream row(line);char type=0;row>>type;
        if(type=='v'){
            int b,i,value;
            if(!(row>>b>>i>>value)||b<93||b>100||i<0||i>4095||std::abs(int64_t(value))>1000000){if(error)*error="Invalid profile variable";return false;}
            const bool progress=b==100 && i>=p_->profile->progress_first && i<p_->profile->progress_end;
            if(p_->dc4_profile && b==100 && i>=100 && i<120) {
                if(value<0 || value>1 || imported_progress.count(i)){if(error)*error="Invalid DC4 completion flag";return false;}
                imported_progress[i]=value;
                continue;
            }
            vars[{b,i}]=progress?std::max(vars[{b,i}],value):value;
        }
        else if(type=='c'||type=='m'||type=='s'){std::string s;if(!(row>>std::quoted(s))||!safe_name(s)){if(error)*error="Invalid profile asset";return false;}(type=='c'?cg:type=='m'?music:scene).insert(key(s));if(type=='s')imported_scenes.insert(key(s));}
        else if(type=='p'){int id;if(!(row>>id)||id<0||id>1000){if(error)*error="Invalid playlist entry";return false;}playlist.insert(id);}
        else if(type=='e'){
            if(!verified_profile || ending_record || !(row>>imported_endings>>unverified_progress) || imported_endings>255 || unverified_progress>0xFFFFF){if(error)*error="Invalid ending verification record";return false;}
            std::string extra;if(row>>extra){if(error)*error="Invalid ending verification record";return false;}
            ending_record=true;
        }
        else if(type){if(error)*error="Unknown profile record";return false;}
    }
    if(!in.eof()){if(error)*error="Cannot read complete emulator profile";return false;}
    if(verified_profile && !ending_record){if(error)*error="Missing ending verification record";return false;}
    if(p_->dc4_profile) {
        if(!verified_profile) {
            bool polluted=imported_progress[111]>0;
            for(int i=113;i<120;++i)polluted=imported_progress[i]>0||polluted;
            uint32_t candidates=0;
            for(int i=100;i<120;++i)if(imported_progress[i]>0)candidates|=1u<<(i-100);
            imported_endings=(candidates>>1)&255;
            const char* endings[]={"dc4_nin20190503b","dc4_sor20190504a","dc4_hiy20190430b","dc4_sii20190507c",
                "dc4_miu20190331c","dc4_tiy20190405d","dc4_asa20200406a","dc4_asu20190506b"};
            if(dc4::asset_exists(resolve(p_->data,"MES/dc4_asa20190513c.mes")))endings[6]="dc4_asa20190513c";
            for(int i=0;i<8;++i) {
                if(!(imported_endings&(1u<<i)) || imported_scenes.count(endings[i]))continue;
                if(((candidates>>1)&255)==255)polluted=true;
                imported_endings&=~(1u<<i);
                unverified_progress|=1u<<(i+1);
                imported_progress[101+i]=0;
            }
            if(polluted) {
                imported_endings=0;
                for(int i=0;i<8;++i) {
                    if(!(candidates&(1u<<(i+1))))continue;
                    const auto* source=p_->script(endings[i]);
                    if(!source)continue;
                    bool awarded=false;
                    for(const auto& command:source->code) {
                        if(command.opcode()==Opcode::ASSIGN && command.words[0]==100 && command.words[1]==101+i &&
                            command.words[2]==1 && command.words[3]==0)awarded=true;
                        if(awarded && command.opcode()==Opcode::TRANSFER) {
                            const auto target=key(command.str);
                            if(target!="ed" && target!="sce_end" && imported_scenes.count(target))imported_endings|=1u<<i;
                            break;
                        }
                    }
                }
                unverified_progress=candidates&~(imported_endings<<1);
                imported_progress.clear();
                if(imported_endings && (candidates&(1u<<10)))imported_progress[110]=1;
                if((imported_endings&15)==15 && (candidates&(1u<<12)))imported_progress[112]=1;
            }
        }
        for(const auto& entry:imported_progress)
            vars[{100,entry.first}]=std::max(vars[{100,entry.first}],entry.second);
        p_->dc4_endings|=uint8_t(imported_endings);
        p_->dc4_unverified_progress|=unverified_progress;
    }
    for (int i = 0; i < 51; ++i) {
        if (vars.find({94, i}) == vars.end()) vars[{94, i}] = 100;
        if (vars.find({95, i}) == vars.end() || vars[{95, i}] == 0) vars[{95, i}] = 1;
    }
    for (int i = 100; !p_->dc2pc && !p_->dc2dm && !p_->dc4_profile && i <= 119; ++i) {
        if (vars.find({100, i}) == vars.end() || vars[{100, i}] == 0) vars[{100, i}] = 1;
    }
    p_->vars=std::move(vars);p_->seen_cg=std::move(cg);p_->seen_music=std::move(music);p_->seen_scene=std::move(scene);p_->playlist=std::move(playlist);
    p_->profile_loaded = true;
    p_->dc4_profile_requires_save=p_->dc4_profile && !verified_profile;
    p_->normalize_dc4_progress();
    p_->progress_vars();p_->rebuild();if(error)error->clear();return true;
}
void SystemMenu::mark_cg_seen(const std::string& asset){if(safe_name(key(asset))&&p_->seen_cg.insert(key(asset)).second)p_->progress_vars();}
void SystemMenu::mark_music_seen(const std::string& asset){if(safe_name(key(asset))&&p_->seen_music.insert(key(asset)).second)p_->progress_vars();}
void SystemMenu::mark_scene_seen(const std::string& script,const std::string& label){
    bool changed=false;
    if(safe_name(key(script))){changed=p_->seen_scene.insert(key(script)).second;if(!label.empty())changed=p_->seen_scene.insert(key(script)+"#"+label).second||changed;}
    if(changed)p_->progress_vars();
}
bool SystemMenu::cg_seen(const std::string& asset)const{return p_->seen_cg.count(key(asset))!=0;}
bool SystemMenu::music_seen(const std::string& asset)const{return p_->seen_music.count(key(asset))!=0;}
bool SystemMenu::scene_seen(const std::string& script,const std::string& label)const{return p_->seen_scene.count(key(script)+(label.empty()?"":"#"+label))!=0;}
void SystemMenu::observe(const Command& command,const std::string& script){
    const auto c=dc4::mes_engine_command(command);
    const auto opcode=c.opcode();
    if(opcode == Opcode::BACKGROUND){std::string name=key(c.str);if(std::find_if(p_->cg_names.begin(),p_->cg_names.end(),[&](const std::string& s){return key(s)==name;})!=p_->cg_names.end())mark_cg_seen(name);}
    if((opcode == Opcode::PLAY_BGM_ONCE || opcode == Opcode::PLAY_BGM) && c.words[0]<p_->bgm_names.size())mark_music_seen(p_->bgm_names[c.words[0]]);
    if(!script.empty()&&((c.kind==dc4::CmdKind::Text && opcode!=Opcode::SPEAKER) || opcode==Opcode::CHECKPOINT))mark_scene_seen(script);
}
bool SystemMenu::sync_progress(const dc4scene::SceneRunner& scene){
    bool changed=false;
    const uint32_t awards=scene.dc4_progress_awards();
    if(p_->dc4_profile) {
        const uint8_t endings=p_->dc4_endings|uint8_t((awards>>1)&255);
        changed=endings!=p_->dc4_endings;
        p_->dc4_endings=endings;
        changed=(p_->dc4_unverified_progress&awards)!=0||changed;
        p_->dc4_unverified_progress&=~awards;
    }
    for(size_t i=0;i<p_->cg_names.size();++i)if(scene.variable(97,uint16_t(i))>0)changed=p_->seen_cg.insert(key(p_->cg_names[i])).second||changed;
    for(size_t i=0;i<p_->scene_names.size();++i)if(scene.variable(98,uint16_t(i))>0)changed=p_->seen_scene.insert(key(p_->scene_names[i])).second||changed;
    for(int i=p_->profile->progress_first;i<p_->profile->progress_end;++i){
        if(p_->dc4_profile && i>=100 && i<120 && !(awards&(1u<<(i-100))))continue;
        int value=scene.variable(100,uint16_t(i));if(value>p_->vars[{100,i}]){p_->put(100,i,value);changed=true;}
    }
    p_->normalize_dc4_progress();
    if(changed)p_->progress_vars();return changed;
}
void SystemMenu::set_music_position(int percent){p_->put(99,189,std::clamp(percent,0,100));}
std::vector<SystemMenu::Control> SystemMenu::controls()const {
    if (p_->title_intro || p_->story_duration) return {};
    std::vector<Control> result;for(const auto& w:p_->widgets){const auto r=p_->destination(w.hit);result.push_back({r.x,r.y,r.w,r.h,w.tag,w.enabled});}return result;
}
std::string SystemMenu::error()const{return p_->last_error;}
} // namespace dc4ui
