#pragma once
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <ljeq/advanced_profile.hpp>
namespace studio_ui {
inline std::filesystem::path profiles_directory(){
    PWSTR path=nullptr;if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&path)))return {};
    std::filesystem::path dir(path);CoTaskMemFree(path);dir/=L"LJ-EQ";dir/=L"Profiles";
    std::error_code ec;std::filesystem::create_directories(dir,ec);if(ec)return {};return dir;
}
inline std::filesystem::path choose_profile(HWND owner,bool save){
    const auto dir=profiles_directory();std::array<wchar_t,4096> name{};
    if(save)wcscpy_s(name.data(),name.size(),L"Mi sonido.ljeq");
    OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=owner;
    dialog.lpstrFilter=L"Perfiles LJ-EQ (*.ljeq)\0*.ljeq\0\0";dialog.lpstrFile=name.data();dialog.nMaxFile=static_cast<DWORD>(name.size());
    dialog.lpstrDefExt=L"ljeq";dialog.lpstrInitialDir=dir.empty()?nullptr:dir.c_str();
    dialog.lpstrTitle=save?L"Guardar perfil de ecualización":L"Mis perfiles / Importar perfil LJ-EQ";
    dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(save?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(!(save?GetSaveFileNameW(&dialog):GetOpenFileNameW(&dialog)))return {};
    return std::filesystem::path(name.data());
}
inline bool save_profile(const std::filesystem::path& path,std::string_view raw){
    if(path.empty()||raw.empty()||raw.size()>ljeq::AdvancedProfileCodec::max_bytes)return false;
    // Same-directory temporary file; do not truncate the previous profile.
    wchar_t temp[MAX_PATH]{};const auto dir=path.parent_path();
    if(dir.empty()||!GetTempFileNameW(dir.c_str(),L"LJQ",0,temp))return false;
    HANDLE f=CreateFileW(temp,GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    bool ok=false;if(f!=INVALID_HANDLE_VALUE){DWORD bytes=0;ok=WriteFile(f,raw.data(),static_cast<DWORD>(raw.size()),&bytes,nullptr)&&bytes==raw.size()&&FlushFileBuffers(f);CloseHandle(f);}
    if(ok)ok=MoveFileExW(temp,path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
    if(!ok)DeleteFileW(temp);return ok;
}
inline bool read_profile_bytes(const std::filesystem::path& path,std::string& raw){
    std::error_code ec;if(!std::filesystem::is_regular_file(path,ec)||ec)return false;
    std::ifstream in(path,std::ios::binary);if(!in)return false;
    std::array<char,ljeq::AdvancedProfileCodec::max_bytes+1> bytes{};in.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    if(in.bad()||in.gcount()<=0||in.gcount()>static_cast<std::streamsize>(ljeq::AdvancedProfileCodec::max_bytes))return false;
    raw.assign(bytes.data(),static_cast<std::size_t>(in.gcount()));return true;
}
inline bool load_advanced_profile(const std::filesystem::path& path,unsigned rate,ljeq::AdvancedProfile& profile){
    std::string raw;return read_profile_bytes(path,raw)&&ljeq::AdvancedProfileCodec::decode(raw,rate,profile);
}
// Legacy callers must never silently reduce a valid split file to one domain.
inline bool load_profile(const std::filesystem::path& path,unsigned rate,ljeq_settings_v1& settings,unsigned& selected){
    std::string raw;return read_profile_bytes(path,raw)&&ljeq::ProfileCodec::decode(raw,rate,settings,selected);
}
inline std::filesystem::path profile_backup(std::filesystem::path p){p+=L".bak";return p;}
enum class Recovery { primary, backup, missing, unavailable, incompatible };
inline Recovery recover_advanced_profile(const std::filesystem::path& path,unsigned rate,ljeq::AdvancedProfile& profile){
    if(load_advanced_profile(path,rate,profile))return Recovery::primary;
    const auto backup=profile_backup(path);
    if(load_advanced_profile(backup,rate,profile))return Recovery::backup;
    auto missing=[](const std::filesystem::path& p){
        if(GetFileAttributesW(p.c_str())!=INVALID_FILE_ATTRIBUTES)return false;
        const auto e=GetLastError();return e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND;
    };
    return missing(path)&&missing(backup)?Recovery::missing:Recovery::unavailable;
}
inline Recovery recover_profile(const std::filesystem::path& path,unsigned rate,ljeq_settings_v1& settings,unsigned& selected){
    ljeq::AdvancedProfile p{};
    const auto result=recover_advanced_profile(path,rate,p);
    if(result==Recovery::primary||result==Recovery::backup){
        if(p.domain||p.has_dynamic())return Recovery::incompatible;
        settings=p.first;selected=p.first_selected;
    }
    return result;
}
// All Studio writes go through this validated, single-writer save. The previous
// good version is atomically copied before replacing the primary. Never promote
// corrupt data into the recovery copy or silently destroy an unknown format.
inline bool save_profile_protected(const std::filesystem::path& path,std::string_view raw,unsigned rate,bool allow_session_mode_change=false){
    ljeq::AdvancedProfile incoming{},previous_profile{};
    if(path.empty()||!ljeq::AdvancedProfileCodec::decode(raw,rate,incoming))return false;
    const auto backup=profile_backup(path);
    std::string previous;
    if(!allow_session_mode_change&&!incoming.has_dynamic()&&load_advanced_profile(backup,rate,previous_profile)&&previous_profile.has_dynamic())return false;
    if(!allow_session_mode_change&&!incoming.domain&&load_advanced_profile(backup,rate,previous_profile)&&previous_profile.domain)return false;
    if(read_profile_bytes(path,previous)&&ljeq::AdvancedProfileCodec::decode(previous,rate,previous_profile)){
        if(!allow_session_mode_change&&((previous_profile.domain&&!incoming.domain)||(previous_profile.has_dynamic()&&!incoming.has_dynamic())))return false; // prevent legacy downgrade
        // Repeated autosaves of an unchanged primary must not rotate away
        // the previous distinct recovery point. Repair a missing/invalid
        // backup using the existing path instead of treating it as healthy.
        if(previous==raw&&load_advanced_profile(backup,rate,previous_profile))return true;
        if(!save_profile(backup,previous))return false;
    }else{
        const auto attributes=GetFileAttributesW(path.c_str());
        if(attributes!=INVALID_FILE_ATTRIBUTES){
            // Preserve unreadable/unsupported bytes verbatim in a distinct file.
            // Refuse the overwrite if preservation fails.
            if(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))return false;
            auto damaged=path;damaged+=L".damaged-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
            if(!CopyFileW(path.c_str(),damaged.c_str(),TRUE))return false;
        }else{
            const auto e=GetLastError();if(e!=ERROR_FILE_NOT_FOUND&&e!=ERROR_PATH_NOT_FOUND)return false;
        }
        // Keep an existing valid backup untouched during recovery.
        if(load_advanced_profile(backup,rate,previous_profile)){
            if(!allow_session_mode_change&&previous_profile.domain&&!incoming.domain)return false;
        }else{
            const auto attr=GetFileAttributesW(backup.c_str());
            if(attr!=INVALID_FILE_ATTRIBUTES)return false; // preserve unknown backup
            const auto e=GetLastError();if(e!=ERROR_FILE_NOT_FOUND&&e!=ERROR_PATH_NOT_FOUND)return false;
            if(!save_profile(backup,raw))return false;
        }
    }
    return save_profile(path,raw);
}
}
