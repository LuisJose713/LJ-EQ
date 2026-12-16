// Restricted Equalizer APO 1.4.2 endpoint enrollment candidate.
// Interoperability data: mirror/equalizerapo DeviceAPOInfo.cpp and
// helpers/RegistryHelper.h. This is not an APO DLL/driver installer.
#include <windows.h>
#include <ktmw32.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl/client.h>
#include <array>
#include <string>
#include <string_view>
#include <filesystem>
#include <ljeq/effect_registry.hpp>
#include <ljeq/deployment_gate.hpp>

namespace {
using Microsoft::WRL::ComPtr;
struct Key {HKEY h=nullptr;~Key(){if(h)RegCloseKey(h);}};
struct Transaction {
    HANDLE h=CreateTransaction(nullptr,nullptr,0,0,0,0,nullptr);
    bool committed=false;
    ~Transaction(){if(h!=INVALID_HANDLE_VALUE){if(!committed)RollbackTransaction(h);CloseHandle(h);}}
};
constexpr wchar_t post[]=L"{EC1CC9CE-FAED-4822-828A-82A81A6F018F}";
constexpr wchar_t mode[]=L"{C18E2F7E-933D-4965-B7D1-1EEF228D2AF3}\0";
constexpr wchar_t mode_key[]=L"{d3993a3f-99c2-4402-b5ec-a92a0367664b},7";
constexpr wchar_t disabled_key[]=L"{1da5d803-d492-4edd-8c23-e0c0ffee7f0e},5";
constexpr wchar_t fx_prefix[]=L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d},";
constexpr wchar_t render_root[]=L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Render\\";
constexpr wchar_t apo_root[]=L"SOFTWARE\\EqualizerAPO";
constexpr REGSAM view=KEY_WOW64_64KEY;
enum Result {success=0,invalid=10,not_default=11,unsupported=12,conflict=13,access=14,transaction_failed=15};
bool equal(std::wstring_view a,std::wstring_view b){
    return a.size()==b.size()&&CompareStringOrdinal(a.data(),static_cast<int>(a.size()),b.data(),static_cast<int>(b.size()),TRUE)==CSTR_EQUAL;
}
bool absent(HKEY h,const wchar_t* name){
    return RegQueryValueExW(h,name,nullptr,nullptr,nullptr,nullptr)==ERROR_FILE_NOT_FOUND;
}
bool text_value(HKEY h,const wchar_t* name,std::wstring& value){
    std::array<wchar_t,2048> buf{};DWORD size=sizeof(buf);
    if(RegGetValueW(h,nullptr,name,RRF_RT_REG_SZ,nullptr,buf.data(),&size)!=ERROR_SUCCESS||
       size<sizeof(wchar_t)||size>sizeof(buf)||size%sizeof(wchar_t))return false;
    if(buf[size/sizeof(wchar_t)-1]!=0)return false;
    value.assign(buf.data(),size/sizeof(wchar_t)-1);
    return value.find(L'\0')==value.npos;
}
bool put(HKEY h,const wchar_t* name,const wchar_t* value){
    const auto bytes=static_cast<DWORD>((wcslen(value)+1)*sizeof(wchar_t));
    return RegSetValueExW(h,name,0,REG_SZ,reinterpret_cast<const BYTE*>(value),bytes)==ERROR_SUCCESS;
}
bool current_output(const std::wstring& guid){
    ComPtr<IMMDeviceEnumerator> en;ComPtr<IMMDevice> dev;
    if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(en.GetAddressOf()))))return false;
    if(FAILED(en->GetDefaultAudioEndpoint(eRender,eMultimedia,dev.GetAddressOf()))&&
       FAILED(en->GetDefaultAudioEndpoint(eRender,eConsole,dev.ReleaseAndGetAddressOf())))return false;
    if(!dev)return false;
    DWORD state=0;if(FAILED(dev->GetState(&state))||state!=DEVICE_STATE_ACTIVE)return false;
    LPWSTR id=nullptr;if(FAILED(dev->GetId(&id))||!id)return false;
    const bool match=equal(id,std::wstring(L"{0.0.0.00000000}.")+guid);CoTaskMemFree(id);
    if(!match)return false;
    ComPtr<IAudioClient> client;
    if(FAILED(dev->Activate(__uuidof(IAudioClient),CLSCTX_INPROC_SERVER,nullptr,reinterpret_cast<void**>(client.GetAddressOf()))))return false;
    WAVEFORMATEX* fmt=nullptr;if(FAILED(client->GetMixFormat(&fmt))||!fmt)return false;
    const bool supported=ljeq::deployment::output_format(fmt->nSamplesPerSec,fmt->nChannels).supported();
    CoTaskMemFree(fmt);return supported;
}
bool engine_installed(){
    Key root,cls,registration;
    if(RegOpenKeyExW(HKEY_LOCAL_MACHINE,apo_root,0,KEY_QUERY_VALUE|view,&root.h)!=ERROR_SUCCESS)return false;
    std::wstring version,path,dll;
    if(!text_value(root.h,L"Start Menu Folder",version)||version!=L"Equalizer APO 1.4.2"||
       !text_value(root.h,L"InstallPath",path))return false;
    PWSTR pf=nullptr;if(FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFilesX64,0,nullptr,&pf))||!pf)return false;
    const auto expected=std::filesystem::path(pf)/L"EqualizerAPO"/L"EqualizerAPO.dll";CoTaskMemFree(pf);
    if(!equal((std::filesystem::path(path)/L"EqualizerAPO.dll").wstring(),expected.wstring()))return false;
    const auto attr=GetFileAttributesW(expected.c_str());
    if(attr==INVALID_FILE_ATTRIBUTES||(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return false;
    const auto class_key=std::wstring(L"SOFTWARE\\Classes\\CLSID\\")+post+L"\\InprocServer32";
    const auto reg_key=std::wstring(L"SOFTWARE\\Classes\\AudioEngine\\AudioProcessingObjects\\")+post;
    if(RegOpenKeyExW(HKEY_LOCAL_MACHINE,class_key.c_str(),0,KEY_QUERY_VALUE|view,&cls.h)!=ERROR_SUCCESS||
       RegOpenKeyExW(HKEY_LOCAL_MACHINE,reg_key.c_str(),0,KEY_QUERY_VALUE|view,&registration.h)!=ERROR_SUCCESS)return false;
    return text_value(cls.h,nullptr,dll)&&equal(dll,expected.wstring());
}
int enroll(const std::wstring& guid){
    if(!ljeq::effects::guid_text(guid))return invalid;
    if(!current_output(guid))return not_default;
    if(!engine_installed())return unsupported;
    Transaction tx;if(tx.h==INVALID_HANDLE_VALUE)return transaction_failed;
    const auto fxpath=std::wstring(render_root)+guid+L"\\FxProperties";
    const auto childpath=std::wstring(apo_root)+L"\\Child APOs\\"+guid;
    {
        Key fx,child;
        // Require a readable existing FX store. Never take ownership or
        // weaken its ACL; an unsupported store is a manual-review case.
        if(RegOpenKeyTransactedW(HKEY_LOCAL_MACHINE,fxpath.c_str(),0,KEY_QUERY_VALUE|KEY_SET_VALUE|view,&fx.h,tx.h,nullptr)!=ERROR_SUCCESS)return access;
        // No replacing OEM, native, composite or other equalizer slots.
        for(const auto slot:ljeq::effects::slots){
            const auto name=std::wstring(fx_prefix)+std::to_wstring(slot.id);
            if(!absent(fx.h,name.c_str()))return conflict;
        }
        DWORD flag=0,size=sizeof(flag);
        const auto rc=RegGetValueW(fx.h,nullptr,disabled_key,RRF_RT_REG_DWORD,nullptr,&flag,&size);
        if(rc!=ERROR_FILE_NOT_FOUND&&(rc!=ERROR_SUCCESS||flag!=0))return conflict;
        // Do not rewrite any existing processing-mode policy.
        if(!absent(fx.h,mode_key))return conflict;
        DWORD disposition=0;
        if(RegCreateKeyTransactedW(HKEY_LOCAL_MACHINE,childpath.c_str(),0,nullptr,REG_OPTION_NON_VOLATILE,
            KEY_QUERY_VALUE|KEY_SET_VALUE|view,nullptr,&child.h,&disposition,tx.h,nullptr)!=ERROR_SUCCESS)return access;
        if(disposition!=REG_CREATED_NEW_KEY)return conflict;
        // Equalizer APO 1.4.2 undo metadata: original legacy slots absent.
        for(const unsigned slot:{1u,2u,5u,6u,7u}){
            const auto name=std::wstring(fx_prefix)+std::to_wstring(slot);
            if(!put(child.h,name.c_str(),L"!VALUE"))return transaction_failed;
        }
        if(!put(child.h,L"PreMixChild",L"")||!put(child.h,L"PostMixChild",L"")||
           !put(child.h,L"AllowSilentBufferModification",L"false")||
           !put(child.h,L"DisableAutomaticAdjustment",L"true")||!put(child.h,L"Version",L"2"))return transaction_failed;
        // Only post-mix EFX. No double application, no global protection
        // changes, no microphone, no service restart, no driver registration.
        if(RegSetValueExW(fx.h,mode_key,0,REG_MULTI_SZ,reinterpret_cast<const BYTE*>(mode),sizeof(mode))!=ERROR_SUCCESS||
           !put(fx.h,(std::wstring(fx_prefix)+L"7").c_str(),post))return transaction_failed;
        if(!current_output(guid))return not_default;
    }
    if(!CommitTransaction(tx.h))return transaction_failed;
    tx.committed=true;return success;
}
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,LPWSTR,int){
    int count=0;auto args=CommandLineToArgvW(GetCommandLineW(),&count);
    if(!args)return invalid;
    std::wstring guid;
    if(count==2)guid=args[1];
    LocalFree(args);
    if(!ljeq::effects::guid_text(guid))return invalid;
    const auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(hr))return unsupported;
    int result=transaction_failed;
    try{result=enroll(guid);}catch(...){}
    CoUninitialize();return result;
}
