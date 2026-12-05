#include "../windows/profile_dialog.hpp"
#include <iostream>
#include <stdexcept>
using namespace studio_ui;
void check(bool ok){if(!ok)throw std::runtime_error("profile recovery regression");}
int main(){
    wchar_t root[MAX_PATH]{},name[MAX_PATH]{};
    check(GetTempPathW(MAX_PATH,root)&&GetTempFileNameW(root,L"LJQ",0,name));
    check(DeleteFileW(name)&&CreateDirectoryW(name,nullptr));
    const std::filesystem::path dir(name),path=dir/L"session.ljeq";
    struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code ec;std::filesystem::remove_all(p,ec);}} cleanup{dir};
    ljeq_settings_v1 a{},b{},out{};unsigned selected=0;
    check(ljeq_defaults(&a,sizeof(a))==LJEQ_OK);b=a;b.bands[3].gain_db=24;
    const auto first=ljeq::ProfileCodec::encode(a,0,48000),second=ljeq::ProfileCodec::encode(b,3,48000);
    check(recover_profile(path,48000,out,selected)==Recovery::missing);
    check(save_profile_protected(path,first,48000));
    check(save_profile_protected(path,second,48000));
    check(recover_profile(path,48000,out,selected)==Recovery::primary&&selected==3&&out.bands[3].gain_db==24);
    check(!save_profile_protected(path,"invalid",48000));
    check(save_profile(path,"truncated"));
    check(recover_profile(path,48000,out,selected)==Recovery::backup&&selected==0&&out.bands[3].gain_db==0);
    check(save_profile_protected(path,second,48000));
    std::string raw;
    check(read_profile_bytes(profile_backup(path),raw)&&raw==first);
    bool archived=false;for(const auto& f:std::filesystem::directory_iterator(dir)){
        if(f.path().filename().wstring().find(L".damaged-")!=std::wstring::npos&&read_profile_bytes(f.path(),raw)&&raw=="truncated")archived=true;
    }
    check(archived);
    // A blocked backup replacement must leave the primary unchanged.
    HANDLE h=CreateFileW(profile_backup(path).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(h!=INVALID_HANDLE_VALUE);const bool saved=save_profile_protected(path,first,48000);CloseHandle(h);check(!saved);
    check(read_profile_bytes(path,raw)&&raw==second);
    check(save_profile(path,"bad")&&save_profile(profile_backup(path),"unknown format"));
    check(recover_profile(path,48000,out,selected)==Recovery::unavailable);
    check(!save_profile_protected(path,first,48000)&&read_profile_bytes(path,raw)&&raw=="bad");
    std::cout<<"OK: previous version, recovery, damaged-file preservation, failed writes and unknown formats\n";
}
