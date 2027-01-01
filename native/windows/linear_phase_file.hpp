#pragma once
#include <ljeq/linear_phase.hpp>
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
    std::string bytes;
    bytes.reserve(maximum_bytes);
    const HANDLE file=CreateFileW(path.c_str(),active?GENERIC_READ:GENERIC_READ|GENERIC_WRITE,
        active?FILE_SHARE_READ:0,nullptr,active?OPEN_EXISTING:OPEN_ALWAYS,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file==INVALID_HANDLE_VALUE)return false;
    const bool existing=active||GetLastError()==ERROR_ALREADY_EXISTS;
    struct Close { HANDLE file;~Close(){CloseHandle(file);} } close{file};
    BY_HANDLE_FILE_INFORMATION info{};
    if(GetFileType(file)!=FILE_TYPE_DISK||!GetFileInformationByHandle(file,&info)||
       (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
       info.nNumberOfLinks!=1||info.nFileSizeHigh||info.nFileSizeLow>maximum_bytes)return false;
    DWORD count=0;
    const auto read=[&](DWORD length){
        LARGE_INTEGER zero{};
        bytes.resize(length);
        return SetFilePointerEx(file,zero,nullptr,FILE_BEGIN)&&
            ReadFile(file,bytes.data(),length,&count,nullptr)&&count==length;
    };
    if(existing){
        if(!read(info.nFileSizeLow))return false;
        if(bytes==wanted)return true;
        if(active||!owned(bytes))return false;
    }
    LARGE_INTEGER zero{};
    const auto size=static_cast<DWORD>(wanted.size());
    return SetFilePointerEx(file,zero,nullptr,FILE_BEGIN)&&
           WriteFile(file,wanted.data(),size,&count,nullptr)&&count==size&&
           SetEndOfFile(file)&&FlushFileBuffers(file)&&read(size)&&bytes==wanted;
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
