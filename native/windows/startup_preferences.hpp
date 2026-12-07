#pragma once
#include <windows.h>
#include <string>
#include <array>
namespace studio_ui::startup {
inline constexpr wchar_t run_key[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr wchar_t name[]=L"LJ-EQ Studio";
inline constexpr wchar_t prefs_key[]=L"Software\\LJ-EQ\\Studio";
inline constexpr wchar_t configured[]=L"StartupConfigured";
struct Key {HKEY value=nullptr;~Key(){if(value)RegCloseKey(value);}};
inline std::wstring command(){
    std::array<wchar_t,32768> path{};
    const auto n=GetModuleFileNameW(nullptr,path.data(),static_cast<DWORD>(path.size()));
    if(!n||n>=path.size())return {};
    std::wstring result=L"\""+std::wstring(path.data(),n)+L"\" --startup-minimized";
    // Windows Run values are documented as limited to 260 characters.
    return result.size()<260?result:std::wstring{};
}
inline bool enabled()noexcept{
    try{
        const auto wanted=command();if(wanted.empty())return false;
        std::array<wchar_t,260> value{};DWORD bytes=sizeof(value);
        return RegGetValueW(HKEY_CURRENT_USER,run_key,name,RRF_RT_REG_SZ,nullptr,value.data(),&bytes)==ERROR_SUCCESS&&wanted==value.data();
    }catch(...){return false;}
}
inline bool mark_configured()noexcept{
    Key key;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,prefs_key,0,nullptr,0,KEY_SET_VALUE,nullptr,&key.value,nullptr)!=ERROR_SUCCESS)return false;
    const DWORD one=1;
    return RegSetValueExW(key.value,configured,0,REG_DWORD,reinterpret_cast<const BYTE*>(&one),sizeof(one))==ERROR_SUCCESS;
}
inline bool set_enabled(bool on)noexcept{
    try{
        if(on){
            const auto value=command();if(value.empty())return false;
            Key key;
            if(RegCreateKeyExW(HKEY_CURRENT_USER,run_key,0,nullptr,0,KEY_SET_VALUE,nullptr,&key.value,nullptr)!=ERROR_SUCCESS)return false;
            if(RegSetValueExW(key.value,name,0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),static_cast<DWORD>((value.size()+1)*sizeof(wchar_t)))!=ERROR_SUCCESS)return false;
        }else{
            Key key;const auto opened=RegOpenKeyExW(HKEY_CURRENT_USER,run_key,0,KEY_SET_VALUE,&key.value);
            if(opened!=ERROR_FILE_NOT_FOUND){
                if(opened!=ERROR_SUCCESS)return false;
                const auto removed=RegDeleteValueW(key.value,name);
                if(removed!=ERROR_SUCCESS&&removed!=ERROR_FILE_NOT_FOUND)return false;
            }
        }
        return mark_configured();
    }catch(...){return false;}
}
// Enable once on the first normal launch; never keep rewriting a user's
// later decision or Windows Startup Apps approval settings.
inline void initialize()noexcept{
    DWORD flag=0,bytes=sizeof(flag);
    const auto status=RegGetValueW(HKEY_CURRENT_USER,prefs_key,configured,RRF_RT_REG_DWORD,nullptr,&flag,&bytes);
    if(status==ERROR_SUCCESS)return;
    if(status!=ERROR_FILE_NOT_FOUND&&status!=ERROR_PATH_NOT_FOUND)return;
    if(enabled())mark_configured();else set_enabled(true);
}
}
