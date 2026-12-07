#include "arisa32/bgm.h"

#include <cctype>
#include <cstring>

namespace dc4 {

// Generated from DC4.EXE (see bgm.h for the layout).
static const BgmLoop kTable[] = {
    {"001.PCM", 11261, 5368829},
    {"002.PCM", 6721536, 12229120},
    {"003.PCM", 99327, 2826090},
    {"004.PCM", 112640, 3110912},
    {"005.PCM", 18432, 3665920},
    {"006.PCM", 24064, 3281152},
    {"007.PCM", 14336, 2272256},
    {"008.PCM", 22528, 3726848},
    {"009.PCM", 88831, 4198400},
    {"010.PCM", 1126400, 3407872},
    {"011.PCM", 345600, 3277824},
    {"012.PCM", 20480, 3362816},
    {"013.PCM", 24576, 3528704},
    {"014.PCM", 67584, 3654400},
    {"015.PCM", 458752, 3645440},
    {"016.PCM", 19968, 4764160},
    {"017.PCM", 1004544, 3935232},
    {"018.PCM", 740352, 3608576},
    {"019.PCM", 24576, 2446336},
    {"020.PCM", 2108366, 4176529},
    {"021.PCM", 695307, 3554821},
    {"022.PCM", 1214463, 3824339},
    {"023.PCM", 28672, 4452352},
    {"024.PCM", 793599, 3871744},
    {"025.PCM", 16384, 3342336},
    {"026.PCM", 528384, 3356541},
    {"027.PCM", 6144, 3117056},
    {"028.PCM", 24576, 4186355},
    {"029.PCM", 40960, 3376128},
    {"030.PCM", 901120, 5129032},
    {"031.PCM", 959430, 3781632},
    {"032.PCM", 941671, 9250405},
    {"033.PCM", 1401045, 4174848},
    {"034.PCM", 458752, 6701056},
    {"035.PCM", 29696, 4071018},
    {"036.PCM", 35840, 4267296},
    {"037.PCM", 821248, 3563520},
    {"038.PCM", 34816, 5858408},
    {"039.PCM", 30720, 3733556},
    {"040.PCM", 796672, 4260864},
    {"041.PCM", 642048, 3270740},
    {"042.PCM", 717824, 3588096},
};

// Extracted from DSIF.EXE static table at file offset 0xA5718 (VA 0x004A7118).
static const BgmLoop kDsifTable[] = {
    {"001.PCM", 15360, 4150272},
    {"002.PCM", 41983, 3621268},
    {"003.PCM", 42677, 3627580},
    {"004.PCM", 24864, 4218592},
    {"005.PCM", 664552, 3972044},
    {"006.PCM", 35800, 3182264},
    {"007.PCM", 253504, 3631754},
    {"008.PCM", 433962, 4460356},
    {"009.PCM", 26624, 4059136},
    {"010.PCM", 26624, 4589568},
    {"011.PCM", 841372, 3919871},
    {"012.PCM", 43008, 3571712},
    {"013.PCM", 118784, 4118773},
    {"014.PCM", 180851, 4288076},
    {"015.PCM", 40959, 4055039},
    {"016.PCM", 561151, 4481023},
    {"017.PCM", 74752, 4211200},
    {"018.PCM", 634432, 3431936},
    {"019.PCM", 664576, 3869708},
    {"020.PCM", 55705, 3008083},
    {"021.PCM", 338208, 2884736},
    {"022.PCM", 130196, 4398073},
    {"024.PCM", 35840, 5177344},
    {"025.PCM", 480256, 3407119},
    {"027.PCM", 116735, 3114579},
    {"028.PCM", 1439742, 4085874},
    {"029.PCM", 30719, 4292607},
    {"031.PCM", 25600, 3636746},
    {"032.PCM", 1199520, 5149058},
    {"033.PCM", 26459, 4471740},
    {"034.PCM", 139264, 3432448},
    {"035.PCM", 28671, 4752672},
    {"036.PCM", 116608, 4276216},
    {"037.PCM", 671232, 4145664},
    {"038.PCM", 36863, 4152294},
    {"039.PCM", 356352, 4495360},
};

namespace {

bool lookup_bgm_loop(const BgmLoop* table, size_t count, const std::string& name,
                     int* loop_start, int* loop_end) {
    std::string up;
    for (char c : name) up.push_back(char(std::toupper((unsigned char)c)));
    if (up.size() > 4 && up.compare(up.size() - 4, 4, ".PCM") == 0)
        up.resize(up.size() - 4);
    if (up.size() < 3) up = std::string(3 - up.size(), '0') + up;
    up += ".PCM";
    for (size_t i = 0; i < count; ++i) {
        if (std::strcmp(table[i].name, up.c_str()) == 0) {
            if (loop_start) *loop_start = table[i].loop_start;
            if (loop_end) *loop_end = table[i].loop_end;
            return true;
        }
    }
    return false;
}

}  // namespace

const BgmLoop* bgm_loop_table(size_t* count) {
    if (count) *count = sizeof(kTable) / sizeof(kTable[0]);
    return kTable;
}

const BgmLoop* bgm_loop_table_dsif(size_t* count) {
    if (count) *count = sizeof(kDsifTable) / sizeof(kDsifTable[0]);
    return kDsifTable;
}

bool bgm_loop_for(const std::string& name, int* loop_start, int* loop_end) {
    return lookup_bgm_loop(kTable, sizeof(kTable) / sizeof(kTable[0]), name, loop_start, loop_end);
}

bool bgm_loop_for_dsif(const std::string& name, int* loop_start, int* loop_end) {
    return lookup_bgm_loop(kDsifTable, sizeof(kDsifTable) / sizeof(kDsifTable[0]), name, loop_start, loop_end);
}

}  // namespace dc4
