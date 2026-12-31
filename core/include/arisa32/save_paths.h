#pragma once
#include "arisa32/mesopcode.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cctype>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>

namespace dc4 {
inline constexpr int kDcpcManualSaveCount = 48;

void migrate_dcpc_saves(const std::filesystem::path& data, const std::filesystem::path& target,
                        const std::filesystem::path& internal = {});

inline std::string save_lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c){return char(std::tolower(c));});
    return value;
}
inline bool is_classic_dc2_version(uint32_t version) {
    return version == 0x9969 || version == 0x5F69 || version == 0x9C69 || version == 0x3B69;
}
inline std::string native_save_prefix(uint32_t version) {
    if (version == kDcpcMesVersion) return "dcpc";
    if (is_dcws_version(version)) return "DCWS";
    if (is_dcsv_version(version)) return "DCSV";
    if (is_dcas_version(version)) return "DCAS";
    if (version == 0x5F69) return "dc2ty";
    if (version == 0x9969) return "DC2PC";
    if (version == 0x9C69) return "DC2FL";
    if (version == 0x3B69) return "DC2SC";
    if (version == 0x9D72) return "DC2DM";
    if (version == 0xAAB6) return "DC4";
    if (version == 0xABB6) return "DC4PHDL";
    if ((version & 0xFFFF) == kDalSegnoMesVersion) return "DSAO";
    if ((version & 0xFFFF) == kDalSegnoAllAgeMesVersion) return "DST";
    if (is_dalsegno_if_version(version)) return "DSIF";
    if (is_dc3pp_version(version)) return "DC3PP";
    if (is_dc3wy_version(version)) return "DC3WY";
    if (is_dc3dd_version(version)) return "DC3DD";
    return "";
}
inline bool dalsegno_save_name_matches(const std::string& filename, uint32_t version) {
    if (!is_dalsegno_version(version)) return true;
    const auto name = save_lower(filename);
    for (auto edition : {kDalSegnoMesVersion, kDalSegnoAllAgeMesVersion, kDalSegnoInFutureMesVersion}) {
        const auto prefix = save_lower(native_save_prefix(edition));
        if (name.size() > prefix.size() && name.compare(0, prefix.size(), prefix) == 0 &&
            std::isdigit(static_cast<unsigned char>(name[prefix.size()])))
            return edition == (version & 0xFFFF);
    }
    return true;
}
inline bool dc3_save_name_matches(const std::string& filename, uint32_t version) {
    if (!is_dc3_version(version)) return true;
    const auto name = save_lower(filename);
    for (auto edition : {kDc3PpMesVersion, kDc3WyMesVersion, kDc3DdMesVersion}) {
        const auto prefix = save_lower(native_save_prefix(edition));
        if (name.size() > prefix.size() && name.compare(0, prefix.size(), prefix) == 0 &&
            std::isdigit(static_cast<unsigned char>(name[prefix.size()])))
            return edition == (version & 0xFFFF);
    }
    return true;
}
// DC2PC/TY/FL have quick 00, latest-copy 01, then three regular rows on page 1
// and five rows per later page, with an eight-record page stride.
inline int native_save_number(uint32_t version,int logical) {
    if(is_dc1_version(version))return logical+1;
    if(version==0x9D72 || is_dc3pp_version(version))return logical==0 ? 1 : logical+3;
    if(!is_classic_dc2_version(version))return logical+2;
    if(logical==0)return 0;
    return logical<=3?logical+1:8+((logical-4)/5)*8+(logical-4)%5;
}
// Logical zero is quicksave, 1..100 are ordinary slots. Reserved records,
// companions and system.dat never count as a regular slot.
inline int save_slot_number(const std::string& filename, uint32_t version) {
    const auto name=save_lower(filename), prefix=save_lower(native_save_prefix(version));
    if(name=="quicksave.dc4sav") return 0;
    const bool legacy=name.rfind("slot",0)==0 && name.size()>11 && name.substr(name.size()-7)==".dc4sav";
    const bool native=!prefix.empty() && name.rfind(prefix,0)==0 && name.size()>=prefix.size()+6 && name.substr(name.size()-4)==".dat";
    if(!legacy && !native) return -1;
    const auto digits=name.substr(legacy?4:prefix.size(),name.size()-(legacy?11:prefix.size()+4));
    if(digits.empty() || digits.size()>3 || !std::all_of(digits.begin(),digits.end(),[](unsigned char c){return std::isdigit(c)!=0;})) return -1;
    int logical=std::stoi(digits);
    if(native && is_dc1_version(version)) {
        return digits.size()==2 && logical>=1 && logical<=kDcpcManualSaveCount+1 ? logical-1 : -1;
    } else if(native && is_classic_dc2_version(version)) {
        const int physical=logical;
        if(physical==0)return 0;
        if(physical>=2 && physical<=4)logical=physical-1;
        else if(physical>=8 && physical%8<=4)logical=4+(physical/8-1)*5+physical%8;
        else return -1;
    } else if(native && (version==0x9D72 || is_dc3pp_version(version))) {
        if(logical==1)return 0;
        if(logical<4)return -1;
        logical-=3;
    } else if(native)logical-=2;
    const int max_slots = (is_dalsegno_version(version) || is_dc3wy_version(version) || is_dc3dd_version(version)) ? 97 : 100;
    return logical>=0 && logical<=max_slots ? logical : -1;
}
inline std::filesystem::path save_named_target(const std::filesystem::path& directory, const std::string& filename) {
    std::error_code ec;
    for(std::filesystem::directory_iterator i(directory,ec),end;!ec&&i!=end;i.increment(ec))
        if(i->is_regular_file(ec)&&save_lower(i->path().filename().string())==save_lower(filename))return i->path();
    return directory/filename;
}
inline std::filesystem::path save_target(const std::filesystem::path& directory, uint32_t version, int logical) {
    const auto prefix=native_save_prefix(version);
    if(prefix.empty() || (is_dc1_version(version) && logical>kDcpcManualSaveCount))
        return save_named_target(directory, logical==0?"quicksave.dc4sav":"slot"+std::to_string(logical)+".dc4sav");
    std::ostringstream out;
    out<<prefix<<std::setw(2)<<std::setfill('0')<<native_save_number(version,logical)<<".dat";
    return save_named_target(directory, out.str());
}
inline std::filesystem::path resolve_save(const std::filesystem::path& directory, uint32_t version, int logical) {
    const auto target=save_target(directory,version,logical);std::error_code ec;
    if(std::filesystem::is_regular_file(target,ec))return target;
    const auto legacy=directory/(logical==0?"quicksave.dc4sav":"slot"+std::to_string(logical)+".dc4sav");
    return std::filesystem::is_regular_file(legacy,ec)?legacy:target;
}
inline int64_t dc2ty_save_minute(const std::filesystem::path& path, std::filesystem::file_time_type modified) {
    const auto fallback = std::chrono::duration_cast<std::chrono::minutes>(
        (modified - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now()).time_since_epoch()).count();
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    const auto file_size = in.tellg();
    if (file_size != 0x2944 && file_size != 0x292C) return fallback;
    std::array<unsigned char,4> header{};
    in.seekg(0); in.read(reinterpret_cast<char*>(header.data()),header.size());
    if (header != std::array<unsigned char,4>{1,0,0,0}) return fallback;
    std::array<unsigned char,5> fields{};
    in.seekg(0x1389); in.read(reinterpret_cast<char*>(fields.data()),fields.size());
    if (!in) return fallback;
    std::tm date{};
    date.tm_mon = int(fields[0])-1; date.tm_mday = fields[1];
    date.tm_hour = fields[2]; date.tm_min = fields[3]; date.tm_year = 100+fields[4]; date.tm_isdst = -1;
    const auto expected = date;
    const auto stamp = std::mktime(&date);
    if (stamp == std::time_t(-1) || date.tm_year != expected.tm_year || date.tm_mon != expected.tm_mon ||
        date.tm_mday != expected.tm_mday || date.tm_hour != expected.tm_hour || date.tm_min != expected.tm_min) return fallback;
    return int64_t(stamp)/60;
}
inline std::filesystem::path latest_save(const std::filesystem::path& directory, uint32_t version) {
    std::array<std::filesystem::path,101> native{},legacy{};
    std::error_code ec;
    if(is_dc1_version(version)) {
        const auto copy = save_target(directory, version, 0);
        if(std::filesystem::is_regular_file(copy, ec)) return copy;
        ec.clear();
    }
    const auto ds_latest_name = (is_dalsegno_version(version) || is_dc3wy_version(version) || is_dc3dd_version(version))
        ? save_lower(native_save_prefix(version)) + "00.dat" : "";
    for(std::filesystem::directory_iterator i(directory,ec),end;!ec&&i!=end;i.increment(ec)) {
        if(!i->is_regular_file(ec))continue;
        const auto filename=i->path().filename().string();
        const int slot=save_slot_number(filename,version);
        if(slot<1 && !(version==0x9969 && save_lower(filename)=="dc2pc01.dat") &&
           !(version==0x5F69 && save_lower(filename)=="dc2ty01.dat") &&
           !(version==0x9C69 && save_lower(filename)=="dc2fl01.dat") &&
           !(version==0x3B69 && save_lower(filename)=="dc2sc01.dat") &&
           !(version==0x9D72 && save_lower(filename)=="dc2dm03.dat") &&
           !(is_dc3pp_version(version) && save_lower(filename)=="dc3pp03.dat") &&
           (ds_latest_name.empty() || save_lower(filename)!=ds_latest_name))continue;
        if(slot<1) {native[0]=i->path();continue;}
        (save_lower(i->path().extension().string())==".dat"?native:legacy)[slot]=i->path();
    }
    std::filesystem::path result;auto latest=std::filesystem::file_time_type::min();
    int64_t latest_minute=0;
    for(int i=0;i<=100;++i) {const auto& path=native[i].empty()?legacy[i]:native[i];if(path.empty())continue;
        const auto time=std::filesystem::last_write_time(path,ec);
        if(ec){ec.clear();continue;}
        const bool use_embedded_minute = version == 0x5F69 || version == 0x9C69 || version == 0x3B69;
        const auto minute = use_embedded_minute ? dc2ty_save_minute(path, time) : 0;
        const bool newer = use_embedded_minute && minute != latest_minute ? minute > latest_minute : time > latest;
        if(result.empty()||newer){result=path;latest=time;latest_minute=minute;}}
    return result;
}
inline std::filesystem::path auto_save_target(const std::filesystem::path& directory, uint32_t version) {
    if(is_dc1_version(version)) return save_named_target(directory, native_save_prefix(version) + "00.dat");
    if(version==0x9D72) return save_named_target(directory, "DC2DM02.dat");
    if(is_dc3pp_version(version)) return save_named_target(directory, "DC3PP02.dat");
    if(is_dalsegno_version(version) || is_dc3_version(version)) return save_named_target(directory, native_save_prefix(version) + "01.dat");
    return directory/"autosave.dc4sav";
}
inline std::filesystem::path auto_save(const std::filesystem::path& directory, uint32_t version) {
    const auto native=auto_save_target(directory,version), legacy=directory/"autosave.dc4sav";
    std::error_code ec;
    return std::filesystem::is_regular_file(native,ec) || !std::filesystem::is_regular_file(legacy,ec) ? native : legacy;
}
} // namespace dc4
