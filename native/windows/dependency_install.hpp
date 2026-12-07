#pragma once
#include "build_version.hpp"
#include <windows.h>
#include <wincrypt.h>
#include <shellapi.h>
#include <shlobj.h>
#include <filesystem>
#include <array>
#include <iterator>
#include <string>
namespace studio_ui {
// The installed helper is version-pinned. Never elevate a downloaded script
// or a script next to a portable executable.
class DependencyInstall {
    HANDLE process=nullptr,script=nullptr;
    void release() noexcept {
        if(process)CloseHandle(process);
        if(script&&script!=INVALID_HANDLE_VALUE)CloseHandle(script);
        process=script=nullptr;
    }
    static bool pin_matches(HANDLE file) noexcept {
        LARGE_INTEGER size{};if(!GetFileSizeEx(file,&size)||size.QuadPart<=0||size.QuadPart>65536)return false;
        HCRYPTPROV provider=0;HCRYPTHASH hash=0;
        if(!CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT))return false;
        bool ok=CryptCreateHash(provider,CALG_SHA_256,0,0,&hash)!=FALSE;
        std::array<BYTE,4096> chunk{};LONGLONG remaining=size.QuadPart;
        while(ok&&remaining>0){
            const DWORD requested=static_cast<DWORD>(remaining>4096?4096:remaining);
            DWORD n=0;ok=ReadFile(file,chunk.data(),requested,&n,nullptr)&&n==requested&&CryptHashData(hash,chunk.data(),n,0);
            remaining-=n;
        }
        std::array<BYTE,32> digest{};DWORD count=32;
        if(ok)ok=CryptGetHashParam(hash,HP_HASHVAL,digest.data(),&count,0)&&count==32;
        if(hash)CryptDestroyHash(hash);CryptReleaseContext(provider,0);
        constexpr char hex[]="0123456789abcdef";
        constexpr char expected[]=LJEQ_EXTERNAL_HELPER_SHA256;
        static_assert(sizeof(expected)==65);
        for(unsigned i=0;ok&&i<digest.size();++i)ok=expected[i*2]==hex[digest[i]>>4]&&expected[i*2+1]==hex[digest[i]&15];
        return ok;
    }
    static std::filesystem::path installed_helper(){
        PWSTR raw=nullptr;
        if(SHGetKnownFolderPath(FOLDERID_ProgramFilesX64,0,nullptr,&raw)!=S_OK||!raw)return {};
        std::filesystem::path root(raw);CoTaskMemFree(raw);
        const auto dir=root/L"LJ-EQ Studio";
        const auto attr=GetFileAttributesW(dir.c_str());
        if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY)||(attr&FILE_ATTRIBUTE_REPARSE_POINT))return {};
        wchar_t exe[32768]{};
        const auto n=GetModuleFileNameW(nullptr,exe,static_cast<DWORD>(std::size(exe)));
        if(!n||n>=std::size(exe))return {};
        const auto actual=std::filesystem::path(exe).parent_path();
        if(CompareStringOrdinal(actual.c_str(),-1,dir.c_str(),-1,TRUE)!=CSTR_EQUAL)return {};
        return dir/L"install-external-apo.ps1";
    }
public:
    enum class State {idle,running,success,failed,unavailable,cancelled};
    State state=State::idle;
    DependencyInstall()=default;
    DependencyInstall(const DependencyInstall&)=delete;
    DependencyInstall& operator=(const DependencyInstall&)=delete;
    ~DependencyInstall(){release();}
    bool running()const noexcept{return process!=nullptr;}
    bool start(HWND owner){
        if(running())return false;
        release();state=State::unavailable;
        const auto helper=installed_helper();if(helper.empty())return false;
        script=CreateFileW(helper.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(script==INVALID_HANDLE_VALUE){release();return false;}
        BY_HANDLE_FILE_INFORMATION info{};
        if(GetFileType(script)!=FILE_TYPE_DISK||!GetFileInformationByHandle(script,&info)||
            (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||!pin_matches(script)){release();return false;}
        wchar_t system[32768]{};
        const auto n=GetSystemDirectoryW(system,static_cast<UINT>(std::size(system)));
        if(!n||n>=std::size(system)){release();return false;}
        const auto powershell=std::filesystem::path(system)/L"WindowsPowerShell"/L"v1.0"/L"powershell.exe";
        const auto params=std::wstring(L"-NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File \"")+helper.wstring()+L"\"";
        SHELLEXECUTEINFOW launch{};launch.cbSize=sizeof(launch);launch.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC;
        launch.hwnd=owner;launch.lpVerb=L"runas";launch.lpFile=powershell.c_str();launch.lpParameters=params.c_str();launch.nShow=SW_SHOWNORMAL;
        if(!ShellExecuteExW(&launch)||!launch.hProcess){
            state=GetLastError()==ERROR_CANCELLED?State::cancelled:State::failed;release();return false;
        }
        process=launch.hProcess;state=State::running;return true;
    }
    bool poll()noexcept{
        if(!process)return false;
        const auto wait=WaitForSingleObject(process,0);
        if(wait==WAIT_TIMEOUT)return false;
        DWORD code=1;
        state=wait==WAIT_OBJECT_0&&GetExitCodeProcess(process,&code)&&code==0?State::success:State::failed;
        release();return true;
    }
};
}
