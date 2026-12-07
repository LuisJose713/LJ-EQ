#pragma once
#include <ljeq/hifi_profile.hpp>
#include <filesystem>
#include <atomic>
#include <system_error>
#include <cerrno>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
namespace ljeq::hifi {
// Control thread only. One writer per profile, in an existing trusted
// user-owned directory. No audio-thread disk I/O or device activation.
enum class FileState { missing, valid, blocked };
enum class RecoveryState { primary, backup, missing, blocked };
namespace storage_detail {
namespace fs=std::filesystem;
inline FileState read(const fs::path& path,std::string& out){
    if(path.empty())return FileState::blocked;
    std::array<char,profile_limit+1> bytes{};
#ifdef _WIN32
    HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(f==INVALID_HANDLE_VALUE){const auto e=GetLastError();return e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND?FileState::missing:FileState::blocked;}
    struct Close{HANDLE f;~Close(){CloseHandle(f);}} close{f};
    BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};DWORD n=0;
    if(GetFileType(f)!=FILE_TYPE_DISK||!GetFileInformationByHandle(f,&info)||
       (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
       !GetFileSizeEx(f,&size)||size.QuadPart<=0||size.QuadPart>profile_limit||
       !ReadFile(f,bytes.data(),static_cast<DWORD>(bytes.size()),&n,nullptr)||n!=size.QuadPart)return FileState::blocked;
    out.assign(bytes.data(),n);
#else
    const int f=::open(path.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if(f<0)return errno==ENOENT?FileState::missing:FileState::blocked;
    struct Close{int f;~Close(){::close(f);}} close{f};
    struct stat s{};
    if(::fstat(f,&s)||!S_ISREG(s.st_mode)||s.st_size<=0||static_cast<std::uint64_t>(s.st_size)>profile_limit)return FileState::blocked;
    std::size_t n=0;
    while(n<bytes.size()){
        const auto count=::read(f,bytes.data()+n,bytes.size()-n);
        if(count<0){if(errno==EINTR)continue;return FileState::blocked;}
        if(!count)break;
        n+=static_cast<std::size_t>(count);
    }
    if(n!=static_cast<std::size_t>(s.st_size)||n>profile_limit)return FileState::blocked;
    out.assign(bytes.data(),n);
#endif
    return FileState::valid;
}
inline bool replace(const fs::path& path,std::string_view raw){
    if(path.empty()||path.parent_path().empty()||raw.empty()||raw.size()>profile_limit)return false;
    std::string unused_bytes;
    if(read(path,unused_bytes)==FileState::blocked)return false;
    static std::atomic<std::uint64_t> serial{0};
    for(unsigned attempt=0;attempt<16;++attempt){
#ifdef _WIN32
        const auto temp=path.parent_path()/(L".ljeq-hifi-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(++serial)+L".tmp");
        HANDLE f=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE){const auto e=GetLastError();if(e==ERROR_FILE_EXISTS||e==ERROR_ALREADY_EXISTS)continue;return false;}
        DWORD n=0;
        bool ok=WriteFile(f,raw.data(),static_cast<DWORD>(raw.size()),&n,nullptr)&&n==raw.size()&&FlushFileBuffers(f);
        if(!CloseHandle(f))ok=false;
        if(ok)ok=MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
        if(!ok)DeleteFileW(temp.c_str());
        return ok;
#else
        const auto temp=path.parent_path()/(".ljeq-hifi-"+std::to_string(::getpid())+"-"+std::to_string(++serial)+".tmp");
        const int f=::open(temp.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
        if(f<0){if(errno==EEXIST)continue;return false;}
        std::size_t n=0;bool ok=true;
        while(n<raw.size()){
            const auto count=::write(f,raw.data()+n,raw.size()-n);
            if(count<0&&errno==EINTR)continue;
            if(count<=0){ok=false;break;}
            n+=static_cast<std::size_t>(count);
        }
        if(ok)ok=::fsync(f)==0;
        if(::close(f))ok=false;
        if(ok)ok=::rename(temp.c_str(),path.c_str())==0;
        if(!ok)::unlink(temp.c_str());
        // Best effort directory flush: after rename, replacement already
        // occurred; never report it as rolled back if directory sync fails.
        if(ok){const int d=::open(path.parent_path().c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC);if(d>=0){::fsync(d);::close(d);}}
        return ok;
#endif
    }
    return false;
}
inline FileState validated(const fs::path& path,unsigned rate,std::string& raw,Config& c){
    const auto s=read(path,raw);
    return s==FileState::valid&&!decode_profile(raw,rate,c)?FileState::blocked:s;
}
}
inline std::filesystem::path hifi_backup(std::filesystem::path p){p+=".bak";return p;}
inline RecoveryState recover_hifi_profile(const std::filesystem::path& p,unsigned rate,Config& out){
    std::string raw;Config c{};
    const auto first=storage_detail::validated(p,rate,raw,c);
    if(first==FileState::valid){out=c;return RecoveryState::primary;}
    const auto second=storage_detail::validated(hifi_backup(p),rate,raw,c);
    if(second==FileState::valid){out=c;return RecoveryState::backup;}
    return first==FileState::missing&&second==FileState::missing?RecoveryState::missing:RecoveryState::blocked;
}
// Fail closed on damaged, inaccessible or unknown versions. Recovery can
// read backup without overwriting either file. Explicit user repair/export
// to a new path is required for a blocked original.
inline bool save_hifi_profile(const std::filesystem::path& p,unsigned rate,const Config& c){
    if(p.empty()||p.parent_path().empty())return false;
    std::string incoming,primary,backup;Config existing{};
    if(!encode_profile(c,rate,incoming))return false;
    const auto b=hifi_backup(p);
    const auto first=storage_detail::validated(p,rate,primary,existing);
    const auto second=storage_detail::validated(b,rate,backup,existing);
    if(first==FileState::blocked||second==FileState::blocked)return false;
    if(first==FileState::valid&&primary==incoming&&second==FileState::valid)return true;
    if(first==FileState::valid){if(!storage_detail::replace(b,primary))return false;}
    else if(second==FileState::missing&&!storage_detail::replace(b,incoming))return false;
    return storage_detail::replace(p,incoming);
}
// Capture and persist in one control-thread action. No edits, route changes,
// audio-thread I/O or claims of physical playback. A pending edit may be
// intentionally saved as desired state; callers can demand settled DSP.
enum class SessionSave { saved, unavailable, pending, blocked };
inline SessionSave save_hifi_session(const std::filesystem::path& path,const Engine& engine,
                                     std::uint64_t expected_generation,bool require_settled=true){
    SessionSnapshot session{};
    if(!engine.capture_session(session)||session.generation!=expected_generation)
        return SessionSave::unavailable;
    if(require_settled&&!session.settled)return SessionSave::pending;
    return save_hifi_profile(path,session.rate,session.settings)?SessionSave::saved:SessionSave::blocked;
}
}
