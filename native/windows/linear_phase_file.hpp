#pragma once
#include <ljeq/linear_phase.hpp>
#include "profile_dialog.hpp"
#include <bit>
#include <cstring>
#include <filesystem>
#include <span>
#include <windows.h>

namespace studio_ui::linear_file {
inline constexpr std::string_view names[]{"LJ-EQ-Studio-FIR-A.wav","LJ-EQ-Studio-FIR-B.wav"};
inline constexpr std::string_view marker="# LJ-EQ Studio linear phase v1\r\n";
inline constexpr unsigned sample_offset=56;
inline constexpr unsigned maximum_bytes=sample_offset+(2*ljeq::linear_phase_delay(192000)+1)*4+16;

// Mono float WAV, used for both linked channels. Keep the private ownership
// and integrity chunk *after* the audio so readers can skip it.
inline std::string wave(unsigned rate,std::span<const float> impulse){
    if(rate<44100||rate>192000||impulse.size()!=2*ljeq::linear_phase_delay(rate)+1)return {};
    static_assert(sizeof(float)==4&&std::endian::native==std::endian::little);
    std::string out;
    const auto bytes=static_cast<uint32_t>(impulse.size_bytes());
    out.reserve(sample_offset+bytes+16);
    const auto u32=[&](uint32_t n){out.append(reinterpret_cast<const char*>(&n),4);};
    out+="RIFF";u32(sample_offset+bytes+8);out+="WAVEfmt ";u32(16);
    u32(3u|(1u<<16));u32(rate);u32(rate*4);u32(4u|(32u<<16));
    out+="fact";u32(4);u32(bytes/4);out+="data";u32(bytes);
    out.append(reinterpret_cast<const char*>(impulse.data()),bytes);
    out+="LJEQ";u32(8);out+="FIR1";u32(ljeq::AdvancedProfileCodec::checksum(out));
    return out;
}
inline bool owned(std::string_view data){
    if(data.size()<=sample_offset+16||data.size()>maximum_bytes||!data.starts_with("RIFF")||
       data.substr(8,8)!="WAVEfmt "||data.substr(48,4)!="data"||
       data.substr(data.size()-16,4)!="LJEQ"||data.substr(data.size()-8,4)!="FIR1")return false;
    const auto u32=[&](size_t pos){uint32_t n;std::memcpy(&n,data.data()+pos,4);return n;};
    const auto rate=u32(24),bytes=u32(52);
    return rate>=44100&&rate<=192000&&bytes==4*(2*ljeq::linear_phase_delay(rate)+1)&&
        sample_offset+bytes+16==data.size()&&u32(4)==data.size()-8&&
        u32(data.size()-4)==ljeq::AdvancedProfileCodec::checksum(data.substr(0,data.size()-4));
}

// Only the *inactive* file may be prepared. A complete readback is required
// before the separate atomic profile replacement can name this impulse.
// Even on failed publication the currently playing file is untouched.
inline bool prepare(const std::filesystem::path& path,std::string_view wanted,bool active){
    if(!owned(wanted))return false;
    std::string bytes;
    bytes.reserve(maximum_bytes);
    // Never truncate a slot in place. An interrupted write would leave a
    // damaged ownership tag and permanently block the next edit.
    const HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,
                                  nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    const bool existing=file!=INVALID_HANDLE_VALUE;
    if(!existing&&(active||GetLastError()!=ERROR_FILE_NOT_FOUND))return false;
    struct Close {HANDLE h;~Close(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}} close{file};
    if(existing){
        BY_HANDLE_FILE_INFORMATION info{};
        if(GetFileType(file)!=FILE_TYPE_DISK||!GetFileInformationByHandle(file,&info)||
           (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
           info.nNumberOfLinks!=1||info.nFileSizeHigh||info.nFileSizeLow>maximum_bytes)return false;
        bytes.resize(info.nFileSizeLow);
        DWORD count=0;
        if(!ReadFile(file,bytes.data(),info.nFileSizeLow,&count,nullptr)||count!=info.nFileSizeLow)return false;
        if(bytes==wanted)return true;
        if(active||!owned(bytes))return false;
    }
    // Verify the staged data through its original handle before committing.
    // If the slot was missing, never overwrite a file that appeared meanwhile.
    bytes.resize(wanted.size());
    // Windows cannot replace an open destination. Deny changes to the
    // verified old file until immediately before the same-directory rename.
    const auto unlock=[&]() noexcept {
        if(!existing)return true;
        close.h=INVALID_HANDLE_VALUE;
        return CloseHandle(file)!=FALSE;
    };
    return save_bounded_bytes<maximum_bytes>(path,wanted,existing,unlock,std::span<char>(bytes));
}
inline bool stage(const std::filesystem::path& dir,std::string_view previous,
                  std::string& profile,std::string_view impulse){
    const auto pos=profile.find(names[0]);
    if(pos==profile.npos||!owned(impulse))return false;
    const auto attr=GetFileAttributesW(dir.c_str());
    if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY)||(attr&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    // Reuse an unchanged active wave. Otherwise use the other fixed slot,
    // never growing the number of files during continuous edits.
    for(bool active:{true,false})for(const auto name:names){
        if((previous.find(name)!=previous.npos)!=active)continue;
        if(!prepare(dir/name,impulse,active))continue;
        profile.replace(pos,names[0].size(),name);
        return true;
    }
    return false;
}
}
