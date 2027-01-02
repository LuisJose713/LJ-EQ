#include "../windows/profile_dialog.hpp"
#include "../windows/autoeq.hpp"
#include "../windows/device_profile.hpp"
#include <iostream>
#include <stdexcept>
using namespace studio_ui;
#include <source_location>
void check(bool ok,const std::source_location& where=std::source_location::current()){
    if(!ok){std::cerr<<"Profile recovery regression at line "<<where.line()<<std::endl;throw std::runtime_error("profile recovery regression");}
}
int main(){
    wchar_t root[MAX_PATH]{},name[MAX_PATH]{};
    check(GetTempPathW(MAX_PATH,root)&&GetTempFileNameW(root,L"LJQ",0,name));
    check(DeleteFileW(name)&&CreateDirectoryW(name,nullptr));
    const std::filesystem::path dir(name),path=dir/L"session.ljeq";
    struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code ec;std::filesystem::remove_all(p,ec);}} cleanup{dir};
    {
        // A complete GraphicEQ can exceed the stricter Studio profile limit.
        const auto file=dir/L"graphic.txt";
        std::string points="GraphicEQ: ";
        for(unsigned i=1000;i<2024;++i)points+=std::to_string(i)+" -4.000; ";
        check(points.size()>ljeq::AdvancedProfileCodec::max_bytes&&points.size()<ljeq::autoeq_max_bytes);
        points.resize(ljeq::autoeq_max_bytes,' ');
        {std::ofstream f(file,std::ios::binary);f<<points;}
        std::string bytes;
        check(!read_profile_bytes(file,bytes)&&read_autoeq_bytes(file,bytes)&&bytes==points);
        ljeq::AutoEqCurve curve{};
        check(ljeq::import_autoeq_curve(bytes,48000,curve).error==ljeq::CalibrationError::ok&&
              curve.graphic&&curve.source_count==1024&&curve.settings.preamp_db==-4);
        {std::ofstream f(file,std::ios::binary|std::ios::app);f<<' ';}
        check(!read_autoeq_bytes(file,bytes)&&bytes==points);
    }
    ljeq_settings_v1 a{},b{},out{};unsigned selected=0;
    check(ljeq_defaults(&a,sizeof(a))==LJEQ_OK);b=a;b.bands[3].gain_db=24;
    const auto first=ljeq::ProfileCodec::encode(a,0,48000),second=ljeq::ProfileCodec::encode(b,3,48000);
    {
        const auto local=dir/L"checked.ljeq";
        ljeq::AdvancedProfile profile{};profile.first=b;profile.first.count=31;
        profile.first.bands[30].gain_db=-9;
        const auto saved=ljeq::AdvancedProfileCodec::encode_for_storage(profile,48000);
        check(!saved.empty()&&save_profile_protected(local,first,48000)&&save_profile_protected(local,saved,48000));
        check(recover_profile(local,48000,out,selected)==Recovery::primary&&out.count==31&&out.bands[30].gain_db==-9);
        const auto truncated=saved.substr(0,saved.rfind(';'));
        check(save_profile(local,truncated));
        check(recover_profile(local,48000,out,selected)==Recovery::backup&&out.count==a.count);
        check(save_profile_protected(local,saved,48000));
        std::string retained;
        check(read_profile_bytes(profile_backup(local),retained)&&retained==first);
        check(read_profile_bytes(dir/L"checked.ljeq.damaged-recovery",retained)&&retained==truncated);
    }
    check(recover_profile(path,48000,out,selected)==Recovery::missing);
    check(save_profile_protected(path,first,48000));
    check(save_profile_protected(path,second,48000));
    check(recover_profile(path,48000,out,selected)==Recovery::primary&&selected==3&&out.bands[3].gain_db==24);
    // A repeated save of identical settings must keep the prior distinct
    // version, otherwise a damaged primary would recover the same revision.
    for(unsigned i=0;i<3;++i)check(save_profile_protected(path,second,48000));
    std::string unchanged_backup;
    check(read_profile_bytes(profile_backup(path),unchanged_backup)&&unchanged_backup==first);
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
    const auto count_files=[&](){return std::distance(std::filesystem::directory_iterator(dir),std::filesystem::directory_iterator{});};
    const auto count_before=count_files();
    for(unsigned i=0;i<10;++i)check(!save_profile_protected(path,first,48000)&&read_profile_bytes(path,raw)&&raw=="bad");
    check(count_files()==count_before);
    const auto huge=dir/L"huge.ljeq";
    {std::ofstream f(huge,std::ios::binary);f<<std::string(ljeq::AdvancedProfileCodec::max_bytes+1,'x');}
    const auto huge_count=count_files();
    check(!save_profile_protected(huge,first,48000)&&count_files()==huge_count);
    check(std::filesystem::file_size(huge)==ljeq::AdvancedProfileCodec::max_bytes+1);
    // Recovery from an interrupted write that left no primary bytes.
    const auto interrupted=dir/L"interrupted.ljeq",copy=profile_backup(interrupted);
    check(save_profile_protected(interrupted,first,48000));
    {std::ofstream f(interrupted,std::ios::binary|std::ios::trunc);check(f.good());}
    check(recover_profile(interrupted,48000,out,selected)==Recovery::backup);
    check(save_profile_protected(interrupted,second,48000));
    check(read_profile_bytes(interrupted,raw)&&raw==second);
    check(read_profile_bytes(copy,raw)&&raw==first);
    // A healthy primary does not authorize silently discarding an unknown
    // backup. Keep each payload once, even across retries.
    const auto archive=std::filesystem::path(copy.wstring()+L".damaged-recovery");
    const std::string future="LJEQ-DYNAMIC/99|future document";
    check(save_profile(copy,future)&&save_profile_protected(interrupted,first,48000));
    check(read_profile_bytes(archive,raw)&&raw==future);
    check(read_profile_bytes(copy,raw)&&raw==second);
    const auto before_retry=count_files();
    for(unsigned i=0;i<3;++i){
        check(save_profile(copy,"another damaged backup"));
        check(save_profile_protected(interrupted,first,48000));
        check(read_profile_bytes(copy,raw)&&raw==first);
    }
    check(count_files()==before_retry+1&&read_profile_bytes(archive,raw)&&raw==future);
    // Fail closed when the backup cannot be preserved.
    {std::ofstream f(copy,std::ios::binary);f<<std::string(ljeq::AdvancedProfileCodec::max_bytes+1,'b');}
    check(!save_profile_protected(interrupted,second,48000));
    check(read_profile_bytes(interrupted,raw)&&raw==first);
    check(std::filesystem::file_size(copy)==ljeq::AdvancedProfileCodec::max_bytes+1);
    // A split primary must not be downgraded to a legacy backup by old UI.
    const auto stereo_path=dir/L"stereo.ljeq";
    ljeq::AdvancedProfile p{};p.domain=LJEQ_EQ_LR;p.first=a;p.second=b;p.active=1;p.second_selected=3;
    const auto stereo1=ljeq::AdvancedProfileCodec::encode(p,48000);
    check(!stereo1.empty()&&save_profile_protected(stereo_path,first,48000));
    check(save_profile_protected(stereo_path,stereo1,48000));
    const auto prior=out;const auto prior_selected=selected;
    check(recover_profile(stereo_path,48000,out,selected)==Recovery::incompatible);
    check(out.count==prior.count&&out.bands[3].gain_db==prior.bands[3].gain_db&&selected==prior_selected);
    check(!save_profile_protected(stereo_path,first,48000));
    p.domain=LJEQ_EQ_MS;p.second.preamp_db=-8;
    const auto stereo2=ljeq::AdvancedProfileCodec::encode(p,48000);
    check(save_profile_protected(stereo_path,stereo2,48000));
    ljeq::AdvancedProfile restored{};
    check(recover_advanced_profile(stereo_path,48000,restored)==Recovery::primary&&restored.domain==LJEQ_EQ_MS);
    check(restored.second.preamp_db==-8&&restored.second.bands[3].gain_db==24);
    check(save_profile(stereo_path,"truncated"));
    check(recover_advanced_profile(stereo_path,48000,restored)==Recovery::backup&&restored.domain==LJEQ_EQ_LR);
    check(recover_profile(stereo_path,48000,out,selected)==Recovery::incompatible);
    check(!save_profile_protected(stereo_path,first,48000));
    check(save_profile_protected(stereo_path,stereo2,48000));
    check(read_profile_bytes(profile_backup(stereo_path),raw)&&raw==stereo1);
    check(read_profile_bytes(stereo_path,raw)&&raw==stereo2);
    {
        const auto session=dir/L"drag-checkpoint.ljeq";
        const auto pending=checkpoint_path(session);
        ljeq::AdvancedProfile draft{},restored{};draft.first=b;draft.locks[0]=8;
        check(save_profile_protected(session,first,48000));
        check(checkpoint_session(session,draft,48000));
        check(recover_session(session,48000,restored)==Recovery::backup&&restored.locks[0]==8&&restored.first.bands[3].gain_db==24);
        check(recover_advanced_profile(session,48000,restored)==Recovery::primary&&!restored.has_locks());
        draft.first.bands[3].gain_db=-4;
        check(checkpoint_session(session,draft,48000)&&recover_session(session,48000,restored)==Recovery::backup&&restored.first.bands[3].gain_db==-4);
        check(save_profile_protected(session,second,48000));
        check(recover_session(session,48000,restored)==Recovery::primary&&restored.first.bands[3].gain_db==24);
        discard_checkpoint(session);check(!std::filesystem::exists(pending));
        check(save_profile(pending,"foreign")&&!checkpoint_session(session,draft,48000));
        discard_checkpoint(session);std::string intact;
        check(read_profile_bytes(pending,intact)&&intact=="foreign"&&recover_session(session,48000,restored)==Recovery::primary);
        const auto fresh=dir/L"drag-checkpoint.ljeq.voice";
        check(checkpoint_session(fresh,draft,48000)&&recover_session(fresh,48000,restored)==Recovery::backup);
        std::string corrupt;check(read_profile_bytes(checkpoint_path(fresh),corrupt));
        corrupt[corrupt.size()/2]^=1;check(save_profile(checkpoint_path(fresh),corrupt));
        check(recover_session(fresh,48000,restored)==Recovery::missing);
    }
    // Exact case-insensitive GUID identity, no name collisions or path traversal.
    const auto d1=device_profile_path(path,"{ABCDEF01-1234-5678-9ABC-DEF012345678}");
    const auto d2=device_profile_path(path,"{ABCDEF02-1234-5678-9ABC-DEF012345678}");
    check(!d1.empty()&&!d2.empty()&&d1!=d2&&d1!=path&&d1.parent_path()==dir);
    check(d1==device_profile_path(path,"{abcdef01-1234-5678-9abc-def012345678}"));
    check(device_profile_path(path,"../invalid").empty()&&device_profile_path({},"{abcdef01-1234-5678-9abc-def012345678}").empty());
    check(save_profile_protected(d1,first,48000)&&save_profile_protected(d2,second,48000));
    check(recover_profile(d1,48000,out,selected)==Recovery::primary&&out.bands[3].gain_db==0);
    check(recover_profile(d2,48000,out,selected)==Recovery::primary&&out.bands[3].gain_db==24);
    check(save_profile(d1,"damaged")&&recover_profile(d1,48000,out,selected)==Recovery::backup&&out.bands[3].gain_db==0);
    check(recover_profile(d2,48000,out,selected)==Recovery::primary&&out.bands[3].gain_db==24);
    // Automatic lookup is read-only, including when using a backup.
    constexpr std::string_view g1="{abcdef01-1234-5678-9abc-def012345678}",g2="{abcdef02-1234-5678-9abc-def012345678}";
    constexpr std::string_view missing_guid="{abcdef03-1234-5678-9abc-def012345678}";
    check(device_profile_path(path,g2,0)==d2&&device_profile_path(path,g2,4).empty());
    ljeq::AdvancedProfile per_mode{};
    for(unsigned mode=1;mode<4;++mode){
        const auto file=device_profile_path(path,g2,mode);
        check(file!=d2&&file!=device_profile_path(path,g1,mode));
        check(read_automatic_device_profile(path,g2,48000,2,per_mode,mode)==Recovery::missing);
        per_mode.first=a;per_mode.first.bands[3].gain_db=-double(mode);per_mode.locks[0]=1u<<mode;
        check(save_profile_protected(file,ljeq::AdvancedProfileCodec::encode_for_storage(per_mode,48000),48000));
    }
    for(unsigned mode=1;mode<4;++mode){
        check(read_automatic_device_profile(path,g2,48000,2,per_mode,mode)==Recovery::primary);
        check(per_mode.first.bands[3].gain_db==-double(mode)&&per_mode.locks[0]==(1u<<mode));
    }
    const auto before_automatic=count_files();
    ljeq::AdvancedProfile automatic{};
    check(read_automatic_device_profile(path,g2,48000,2,automatic)==Recovery::primary&&automatic.first.bands[3].gain_db==24);
    check(read_automatic_device_profile(path,missing_guid,48000,2,automatic)==Recovery::missing&&automatic.first.bands[3].gain_db==24);
    check(read_automatic_device_profile(path,"../invalid",48000,2,automatic)==Recovery::unavailable&&automatic.first.bands[3].gain_db==24);
    check(read_automatic_device_profile(path,g1,48000,2,automatic)==Recovery::backup&&automatic.first.bands[3].gain_db==0);
    check(read_profile_bytes(d1,raw)&&raw=="damaged"&&count_files()==before_automatic);
    check(save_profile_protected(d2,stereo2,48000,true));
    check(read_automatic_device_profile(path,g2,48000,1,automatic)==Recovery::incompatible&&automatic.domain==0);
    check(read_automatic_device_profile(path,g2,48000,2,automatic)==Recovery::primary&&automatic.domain==LJEQ_EQ_MS);
    automatic.dynamic[10]=ljeq::default_dynamic_band(42.);
    automatic.dynamic[10].enabled=1;
    const auto complete=ljeq::AdvancedProfileCodec::encode_for_storage(automatic,48000);
    check(!complete.empty()&&save_profile_protected(d2,complete,48000,true));
    automatic={};
    check(read_automatic_device_profile(path,g2,48000,2,automatic)==Recovery::primary);
    check(automatic.domain==LJEQ_EQ_MS&&automatic.dynamic_enabled()&&automatic.dynamic[10].hz==42.);
    check(read_automatic_device_profile(path,g2,48000,1,automatic)==Recovery::incompatible);
    AutomaticDeviceProfileGate gate;
    check(!gate.observe(false,true,d1,0)&&!gate.observe(false,true,d1,1000));
    check(!gate.observe(true,true,d1,1000)&&!gate.observe(true,true,d1,1499));
    check(gate.observe(true,true,d1,1500)&&!gate.observe(true,true,d1,5000));
    check(!gate.observe(true,false,{},5100)&&!gate.observe(true,true,d1,6000));
    check(!gate.observe(true,true,d2,6100)&&!gate.observe(true,false,d2,6500));
    check(!gate.observe(true,true,d2,6700)&&!gate.observe(true,true,d2,7199));
    check(gate.observe(true,true,d2,7200)&&!gate.observe(true,true,d2,8000));
    check(!gate.observe(true,true,d1,8100)&&gate.observe(true,true,d1,8600));
    check(!gate.observe(false,true,d1,9000)&&!gate.observe(true,true,d1,9100)&&gate.observe(true,true,d1,9600));
    // Independent preference: missing/invalid files never opt in.
    check(!automatic_device_preference(path));
    check(save_automatic_device_preference(path,true)&&automatic_device_preference(path));
    check(save_automatic_device_preference(path,false)&&!automatic_device_preference(path));
    check(save_profile(automatic_device_preference_path(path),"invalid")&&!automatic_device_preference(path));
    check(!save_automatic_device_preference({},true));
    gate.reset();
    check(!gate.observe(true,true,d1,0)&&!gate.resolved(d1));
    gate.keep_current(d1);
    check(gate.resolved(d1)&&!gate.observe(true,true,d1,1000));
    check(!gate.observe(true,true,d2,1100));gate.suspend();
    check(!gate.observe(true,true,d2,2000)&&gate.observe(true,true,d2,2500)&&gate.resolved(d2));
    // Rapid A -> B -> A must not reload A or apply a half-settled B.
    gate.reset();
    gate.keep_current(d1);
    check(!gate.observe(true,true,d2,100));
    check(!gate.observe(true,true,d1,350)&&gate.resolved(d1));
    check(!gate.observe(true,true,d2,400));
    check(!gate.observe(true,true,d2,899));
    check(gate.observe(true,true,d2,900)&&gate.resolved(d2));
    // A discontinuous clock cannot shortcut the settling window.
    check(!gate.observe(true,true,d1,2000));
    check(!gate.observe(true,true,d1,1000));
    check(!gate.observe(true,true,d1,1499));
    check(gate.observe(true,true,d1,1500));
    // Explicitly retaining the curve supersedes a pending automatic lookup.
    check(!gate.observe(true,true,d2,1600));
    gate.keep_current(d2);
    check(gate.resolved(d2)&&!gate.observe(true,true,d2,3000));
    std::cout<<"OK: profile recovery, isolated read-only device lookup and automatic selection policy\n";
}
