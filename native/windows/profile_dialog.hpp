#pragma once
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <filesystem>
#include <fstream>
#include <ljeq/profile_codec.hpp>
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
    if(path.empty()||raw.empty()||raw.size()>ljeq::ProfileCodec::max_bytes)return false;
    // Same-directory temporary file; do not truncate the previous profile.
    wchar_t temp[MAX_PATH]{};const auto dir=path.parent_path();
    if(dir.empty()||!GetTempFileNameW(dir.c_str(),L"LJQ",0,temp))return false;
    HANDLE f=CreateFileW(temp,GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    bool ok=false;if(f!=INVALID_HANDLE_VALUE){DWORD bytes=0;ok=WriteFile(f,raw.data(),static_cast<DWORD>(raw.size()),&bytes,nullptr)&&bytes==raw.size()&&FlushFileBuffers(f);CloseHandle(f);}
    if(ok)ok=MoveFileExW(temp,path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
    if(!ok)DeleteFileW(temp);return ok;
}
inline bool load_profile(const std::filesystem::path& path,unsigned rate,ljeq_settings_v1& settings,unsigned& selected){
    std::error_code ec;if(!std::filesystem::is_regular_file(path,ec)||ec)return false;
    std::ifstream in(path,std::ios::binary);if(!in)return false;
    std::array<char,ljeq::ProfileCodec::max_bytes+1> bytes{};in.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
    if(in.bad()||in.gcount()<=0||in.gcount()>static_cast<std::streamsize>(ljeq::ProfileCodec::max_bytes))return false;
    return ljeq::ProfileCodec::decode(std::string_view(bytes.data(),static_cast<std::size_t>(in.gcount())),rate,settings,selected);
}
}
