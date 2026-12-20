#include "../windows/apo_link.hpp"
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using Path=std::filesystem::path;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
std::string read(const Path& path){
    std::ifstream in(path,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
void write(const Path& path,const std::string& data){
    std::ofstream out(path,std::ios::binary);
    check(bool(out.write(data.data(),data.size())),"write fixture");
}
struct TempConfig {
    Path path=std::filesystem::temp_directory_path()/(L"ljeq-apo-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    TempConfig(){check(std::filesystem::create_directory(path),"create private fixture");}
    ~TempConfig(){std::error_code ec;std::filesystem::remove_all(path,ec);}
};
}
int main() try {
    // Factory example cleanup must preserve both the original backup and
    // any configuration that differs from the known vendor defaults.
    {
        TempConfig stock;
        const auto root=stock.path/L"config.txt",example=stock.path/L"example.txt";
        const auto backup=stock.path/L"config.LJ-EQ-factory-original.txt";
        const auto raw=std::string(ljeq::apo_factory::stock_root);
        const auto demo=ljeq::apo_factory::stock_example();
        write(root,raw);write(example,demo);
        studio_ui::ApoLink defaults(stock.path);
        defaults.discover();check(defaults.factory_defaults(),"recognize stock root and exact example");
        check(defaults.connect_existing(),"link stock root");
        const auto linked=read(root);
        check(defaults.factory_defaults(),"recognize linked stock root");
        check(defaults.neutralize_factory(),"neutralize stock example with backup");
        check(read(backup)==linked&&read(example)==demo,"preserve original root and example");
        const auto cleaned=read(root);
        check(cleaned.starts_with("# Preamp: -6 dB\n# Include: example.txt")&&
              cleaned.ends_with("Include: LJ-EQ-Studio.txt\r\n"),"neutralize only stock preamp and example include");
        defaults.discover();check(defaults.linked()&&!defaults.factory_defaults(),"cleaned root remains linked");
        check(!defaults.neutralize_factory()&&read(root)==cleaned,"cleanup is idempotent");
        write(root,linked+"\nPreamp: -3 dB\n");
        defaults.discover();check(!defaults.factory_defaults()&&!defaults.neutralize_factory(),"do not change custom root");
        write(root,linked);write(example,demo+"\nFilter: ON PK Fc 1000 Hz Gain 3 dB Q 1\n");
        defaults.discover();check(!defaults.factory_defaults()&&!defaults.neutralize_factory()&&read(root)==linked,"do not change custom example");
        write(example,demo);write(backup,"other backup");
        check(!defaults.neutralize_factory()&&read(root)==linked&&read(backup)=="other backup","never overwrite conflicting backup");
    }
    TempConfig config;
    const auto root=config.path/L"config.txt",profile=config.path/L"LJ-EQ-Studio.txt";
    const std::string original="Preamp: -1 dB\r\n# existing settings";
    write(root,original);
    studio_ui::ApoLink link(config.path);
    link.discover();check(!link.linked()&&read(root)==original,"discovery only reads");
    check(link.prepare_native_handoff()&&!link.linked()&&read(root)==original&&!std::filesystem::exists(profile),"handoff never creates an external link");
    check(link.connect_existing(),"explicit link to existing installation");
    check(link.write_access(true)==ERROR_SUCCESS&&link.write_access(false)==ERROR_SUCCESS,"read-only access check");
    const auto hooked=read(root);
    check(hooked.starts_with(original)&&hooked.ends_with("Include: LJ-EQ-Studio.txt\r\n"),"preserve pre-existing settings");
    check(link.connect_existing()&&read(root)==hooked&&link.supports_pre_mix(),"idempotent connection with both stages");
    const std::string old=original+"\r\n# LJ-EQ Studio output\r\nDevice: all\r\nStage: post-mix\r\nInclude: LJ-EQ-Studio.txt\r\n";
    write(root,old);
    check(link.discover()&&link.linked()&&link.needs_pre_mix_upgrade()&&read(root)==old,"discovery preserves legacy hook");
    check(link.connect_existing()&&link.supports_pre_mix()&&!link.needs_pre_mix_upgrade(),"migrate legacy post-mix-only hook");
    const auto migrated=read(root);check(migrated.starts_with(old)&&migrated.find("Stage: pre-mix\r\nInclude: LJ-EQ-Studio.txt")!=migrated.npos,"preserve old root and append pre-mix once");
    check(link.connect_existing()&&read(root)==migrated,"migration is idempotent");
    write(root,hooked);link.discover();
    studio_ui::ApoLink restored(config.path);restored.discover();check(restored.linked(),"discover after restart");
    const auto header=std::string(ljeq::system_profile_header);
    for(unsigned i=0;i<80;++i)link.publish(header+"# edit "+std::to_string(i));
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(link.state()==studio_ui::ApoLink::WriteState::pending&&std::chrono::steady_clock::now()<deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    check(link.state()==studio_ui::ApoLink::WriteState::applied&&read(profile)==header+"# edit 79","latest drag applied");
    link.publish(header+"# priority final edit",true);
    const auto final_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(link.state()==studio_ui::ApoLink::WriteState::pending&&std::chrono::steady_clock::now()<final_deadline)std::this_thread::sleep_for(std::chrono::milliseconds(5));
    check(link.state()==studio_ui::ApoLink::WriteState::applied&&read(profile)==header+"# priority final edit","final edit delivered and read back");
    // A reader without FILE_SHARE_DELETE briefly blocks atomic replacement.
    // Recovery must occur inside the worker, without the GUI retry timer.
    {
        struct ReadLock {
            HANDLE h;
            ~ReadLock(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
        } held{CreateFileW(profile.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr)};
        check(held.h!=INVALID_HANDLE_VALUE,"open transient contention fixture");
        link.publish(header+"# transient contention",true);
        std::this_thread::sleep_for(std::chrono::milliseconds(35));
        CloseHandle(held.h);held.h=INVALID_HANDLE_VALUE;
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        while(link.state()==studio_ui::ApoLink::WriteState::pending&&std::chrono::steady_clock::now()<until)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        check(link.state()==studio_ui::ApoLink::WriteState::applied&&read(profile)==header+"# transient contention",
              "worker recovers temporary file sharing conflict without GUI retry");
    }
    // Force a blocked publication to be superseded by newer edits while
    // its retry window is open. Avoid relying on one fixed sleep interval.
    {
        const auto before=link.diagnostics();
        struct ReadLock {
            HANDLE h;
            ~ReadLock(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
        } held{CreateFileW(profile.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr)};
        check(held.h!=INVALID_HANDLE_VALUE,"open superseded retry fixture");
        const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        unsigned n=0;
        while(link.diagnostics().superseded_retry_cycles==before.superseded_retry_cycles&&
              std::chrono::steady_clock::now()<until){
            link.publish(header+"# superseded contention "+std::to_string(++n),true);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        check(link.diagnostics().superseded_retry_cycles>before.superseded_retry_cycles,"retry supersession reported separately");
        CloseHandle(held.h);held.h=INVALID_HANDLE_VALUE;
        check(link.neutral()&&read(profile)==header,"latest profile recovers after supersession");
        const auto after=link.diagnostics();
        check(after.superseded_retry_cycles<=after.unsuccessful_cycles&&
              after.terminal_write_cycles()+after.superseded_retry_cycles==after.unsuccessful_cycles,
              "failed cycle accounting remains complete");
    }
    // Drain the preceding fallback notification, then keep edits arriving
    // faster than the fallback interval. It must still notify while dragging.
    const auto idle_until=std::chrono::steady_clock::now()+std::chrono::milliseconds(350);
    std::this_thread::sleep_until(idle_until);
    const auto before_notifications=link.notifications();
    const auto drag_until=std::chrono::steady_clock::now()+std::chrono::milliseconds(900);
    unsigned edit=0;
    while(std::chrono::steady_clock::now()<drag_until){
        link.publish(header+"# continuous edit "+std::to_string(++edit));
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
    check(link.notifications()>before_notifications,"fallback watcher notification not starved by continuous edits");
    link.publish(header+"# next edit");
    check(link.neutral()&&read(profile)==header,"neutral wins before a route switch");
    const auto before_verify=link.diagnostics();
    check(before_verify.rewrites>0&&before_verify.notifications>0,"diagnostics count real rewrites and watcher notifications");
    check(before_verify.submitted==before_verify.coalesced+before_verify.rewrites+before_verify.verified_only+before_verify.unsuccessful_cycles,
          "every accepted publication accounted for after drain");
    check(before_verify.max_rewrite_ms>=before_verify.last_rewrite_ms,"peak rewrite duration includes latest");
    check(link.neutral(),"verify unchanged managed profile");
    const auto after_verify=link.diagnostics();
    check(after_verify.verified_only==before_verify.verified_only+1&&after_verify.rewrites==before_verify.rewrites,
          "unchanged recovery check is not a rewrite");
    check(after_verify.last_rewrite_ms==before_verify.last_rewrite_ms&&after_verify.max_rewrite_ms==before_verify.max_rewrite_ms,
          "unchanged verification does not mask actual publication timing");
    write(root,original);
    for(int i=0;i<3;++i)
        check(link.discover()&&!link.linked()&&read(root)==original,"respect a removed include across repeated scans");
    check(link.connect_existing()&&read(root)==hooked,"restore removed hook once");
    write(profile,header+"# external edit");
    link.publish(header);
    const auto restore_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(link.state()==studio_ui::ApoLink::WriteState::pending&&std::chrono::steady_clock::now()<restore_deadline)std::this_thread::sleep_for(std::chrono::milliseconds(5));
    check(link.state()==studio_ui::ApoLink::WriteState::applied&&read(profile)==header,"recover externally changed managed profile");
    // Closing immediately after dragging must deliver the latest complete edit.
    // Use a separate fixture so the original link's idle writer cannot interfere.
    {
        TempConfig closing_config;
        const auto closing_root=closing_config.path/L"config.txt";
        const auto closing_profile=closing_config.path/L"LJ-EQ-Studio.txt";
        write(closing_root,original);
        {
            studio_ui::ApoLink closing_link(closing_config.path);
            check(closing_link.connect_existing(),"connect shutdown fixture");
            for(unsigned i=0;i<80;++i)closing_link.publish(header+"# closing edit "+std::to_string(i));
            closing_link.publish(header+"# final before close",true);
        }
        check(read(closing_profile)==header+"# final before close","shutdown preserves newest queued profile");
    }
    write(profile,header+"# previous session");
    studio_ui::ApoLink direct(config.path);
    check(direct.prepare_native_handoff()&&read(profile)==header&&read(root)==hooked,"direct trial finds the existing link and clears only Studio filters");
    direct.publish(header+"# queued edit");
    check(direct.prepare_native_handoff()&&read(profile)==header,"handoff supersedes queued edits");
    write(profile,"other user's file");
    check(!direct.prepare_native_handoff()&&read(profile)=="other user's file","stale ownership cannot authorize handoff");
    studio_ui::ApoLink conflict(config.path);
    check(!conflict.connect_existing()&&read(profile)=="other user's file"&&read(root)==hooked,"leave unrelated file intact");
    const std::string utf16="\xff\xfe";
    write(profile,header);write(root,utf16);
    check(!direct.prepare_native_handoff()&&read(root)==utf16,"unreadable root blocks handoff");
    check(!conflict.connect()&&read(root)==utf16,"unsupported root encoding stays intact");
    return 0;
}catch(const std::exception& e){
    std::cerr<<"windows_apo_link failed: "<<e.what()<<std::endl;
    return 1;
}catch(...){
    std::cerr<<"windows_apo_link failed: unknown exception"<<std::endl;
    return 1;
}
