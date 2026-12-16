#pragma once
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <filesystem>
#include <string>
#include <vector>
#include <algorithm>
#include <ljeq/effect_registry.hpp>

namespace studio_ui {
// UI-side controller. The elevated helper independently revalidates the
// endpoint and transaction. No polling beyond the existing monitor tick.
class AutoDeviceEnroll {
    HANDLE process=nullptr;
    std::vector<std::string> attempted;
    static std::filesystem::path helper_path(){
        PWSTR pf=nullptr;
        if(FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFilesX64,0,nullptr,&pf))||!pf)return {};
        const auto dir=std::filesystem::path(pf)/L"LJ-EQ Studio";CoTaskMemFree(pf);
        wchar_t exe[32768]{};
        const auto count=GetModuleFileNameW(nullptr,exe,32768);
        if(!count||count>=32768||CompareStringOrdinal(std::filesystem::path(exe).parent_path().c_str(),-1,dir.c_str(),-1,TRUE)!=CSTR_EQUAL)return {};
        const auto attr=GetFileAttributesW(dir.c_str());
        if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY)||(attr&FILE_ATTRIBUTE_REPARSE_POINT))return {};
        const auto path=dir/L"ljeq_apo_device_enroll.exe";
        const auto file=GetFileAttributesW(path.c_str());
        if(file==INVALID_FILE_ATTRIBUTES||(file&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return {};
        return path;
    }
public:
    enum class State{idle,running,registered,cancelled,unavailable,failed};
    State state=State::idle;
    DWORD exit_code=0;
    std::string target;
    AutoDeviceEnroll()=default;
    AutoDeviceEnroll(const AutoDeviceEnroll&)=delete;
    AutoDeviceEnroll& operator=(const AutoDeviceEnroll&)=delete;
    ~AutoDeviceEnroll(){if(process)CloseHandle(process);}
    bool running()const noexcept{return process!=nullptr;}
    bool tried(const std::string& guid)const{
        return attempted.size()>=64||std::find(attempted.begin(),attempted.end(),guid)!=attempted.end();
    }
    void retry(const std::string& guid){
        if(!running())attempted.erase(std::remove(attempted.begin(),attempted.end(),guid),attempted.end());
    }
    bool start(HWND owner,const std::string& guid){
        if(running()||tried(guid))return false;
        const std::wstring wide(guid.begin(),guid.end());
        if(!ljeq::effects::guid_text(wide))return false;
        attempted.push_back(guid);target=guid;exit_code=0;state=State::unavailable;
        const auto path=helper_path();if(path.empty())return false;
        const auto dir=path.parent_path();
        SHELLEXECUTEINFOW launch{};launch.cbSize=sizeof(launch);
        launch.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC;
        launch.hwnd=owner;launch.lpVerb=L"runas";launch.lpFile=path.c_str();
        launch.lpParameters=wide.c_str();launch.lpDirectory=dir.c_str();launch.nShow=SW_HIDE;
        if(!ShellExecuteExW(&launch)||!launch.hProcess){
            exit_code=GetLastError();state=exit_code==ERROR_CANCELLED?State::cancelled:State::failed;return false;
        }
        process=launch.hProcess;state=State::running;return true;
    }
    bool poll()noexcept{
        if(!process)return false;
        const auto wait=WaitForSingleObject(process,0);
        if(wait==WAIT_TIMEOUT)return false;
        exit_code=1;
        state=wait==WAIT_OBJECT_0&&GetExitCodeProcess(process,&exit_code)&&exit_code==0?State::registered:State::failed;
        CloseHandle(process);process=nullptr;return true;
    }
    const wchar_t* status()const noexcept{
        switch(state){
        case State::running:return L"Preparando salida · autorización de Windows";
        case State::registered:return L"Registro completado · vuelve a abrir la reproducción si es necesario";
        case State::cancelled:return L"Autorización cancelada · reintenta en Audio";
        case State::unavailable:return L"Registro automático requiere Studio instalado";
        case State::failed:return L"Registro automático no disponible · revisa Audio";
        default:return L"Sin intento";
        }
    }
};
}
