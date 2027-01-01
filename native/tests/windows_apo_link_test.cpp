#include "../windows/linked_output.hpp"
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
void linear_response(ljeq::AdvancedProfile p){
    p.first.count=5;
    for(unsigned i=1;i<p.first.count;++i)p.first.bands[i].enabled=0;
    p.first.preamp_db=-8;
    p.first.bands[0]={1000.,0.,1.,.85,LJEQ_BELL,1};
    check(!ljeq::linear_phase_compatible(p,32000,2)&&!ljeq::linear_phase_compatible(p,48000,1),
          "FIR needs a supported stereo mix");
    p.domain=LJEQ_EQ_MS;
    check(!ljeq::linear_phase_compatible(p,48000,2),"split banks keep their own filters");
    p.domain=0;
    p.dynamic[0]=ljeq::default_dynamic_band();
    p.dynamic[0].enabled=1;
    check(!ljeq::linear_phase_compatible(p,48000,2),"dynamic bank is not static");
    p.dynamic={};
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        p.first.bands[0].gain_db=0;
        const auto delay=ljeq::linear_phase_delay(rate);
        const auto flat=ljeq::linear_phase_impulse(p,rate,{},0);
        const auto null=ljeq::linear_phase_impulse(p,rate,{true,0},0);
        check(flat.size()==2*delay+1&&null.size()==flat.size()&&
              std::abs(flat[delay]-std::pow(10.,-8./20.))<1.e-6,"centred FIR and preamp");
        check(std::all_of(null.begin(),null.end(),[](float x){return x==0;}),"flat FIR Delta null");
        p.first.bands[0].gain_db=6;
        for(const auto options:{ljeq::MonitorOptions{},ljeq::MonitorOptions{true,2}}){
            const auto h=ljeq::linear_phase_impulse(p,rate,options,0);
            check(h.size()==flat.size(),"FIR length");
            double at_centre=0;
            for(unsigned i=0;i<h.size();++i){
                check(h[i]==h[2*delay-i]&&std::isfinite(h[i]),"exact FIR symmetry");
                at_centre+=h[i]*std::cos(2*std::numbers::pi*1000*(double(i)-delay)/rate);
            }
            const double dry=std::pow(10.,(-8.-options.match_db)/20.);
            check(std::abs(at_centre-dry*(std::pow(10.,6./20.)-(options.delta?1.:0.)))<.001,
                  "measured 1 kHz gain and matched Delta");
        }
    }
}
}
int main() try {
    {
        // Temporary files and synthetic endpoint observations only. The
        // publication worker and the profile renderer are the Studio code.
        TempConfig box;
        const auto config=box.path/L"config.txt",profile=box.path/L"LJ-EQ-Studio.txt";
        write(config,"# preserve custom filters\r\n");
        studio_ui::DefaultReading m;
        m.guid="{00000000-1111-2222-3333-A44444444444}";
        m.id=L"{0.0.0.00000000}.{00000000-1111-2222-3333-a44444444444}";
        m.rate=48000;m.channels=2;m.endpoint_ready=true;
        m.status=E_FAIL; // meter unavailable while a playback path exists
        m.effect=studio_ui::EndpointEffect::enabled;
        m.external=studio_ui::LinkedStage::post_mix;
        m.native=ljeq::deployment::NativePresence::absent_in_inspected_slots;
        const auto header=std::string(ljeq::system_profile_header);
        studio_ui::LinkedOutput route(box.path);
        check(route.observe(m,1)&&!route.ready(m)&&!std::filesystem::exists(profile),"no automatic hook");
        check(route.connect(m)&&route.ready(m),"link one installed endpoint");
        ljeq::AdvancedProfile p{};
        check(ljeq_defaults(&p.first,sizeof(p.first))==LJEQ_OK,"defaults");
        ljeq::EditorModel model;
        check(model.bind(m.rate,p.first)&&model.new_flat_layout(LJEQ_MAX_BANDS),"create bank");
        p.first=model.draft();p.first.preamp_db=-2.5;
        auto verify=[&](const studio_ui::LinkedBinding& dest){return dest.matches(m);};
        auto wait=[&](auto condition,const char* label){
            auto until=std::chrono::steady_clock::now()+std::chrono::seconds(3);
            while(!condition()&&std::chrono::steady_clock::now()<until)
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            check(condition(),label);
        };
        auto wait_store=[&]{
            wait([&]{return std::wstring_view(route.status(m,false))==L"Curva enviada";},"stored profile");
        };
        for(unsigned i=0;i<31;++i){
            auto& band=p.first.bands[i];band.enabled=1;band.gain_db=i%2?4.5:-7.25;
            check(route.submit(m,p,10+i,verify),"band update");
        }
        wait_store();
        const auto content=read(profile);
        check(content==studio_ui::LinkedBinding(m).render(p)&&
              content.find("Device: "+m.guid+"\r\nStage: post-mix")!=content.npos&&
              content.find("Stage: pre-mix")==content.npos&&content.find("Filter 31: ON")!=content.npos&&
              content.find("Preamp: -")!=content.npos,"one stage, all bands and boost headroom");
        {
            namespace files=studio_ui::linear_file;
            linear_response(p);
            const auto a=box.path/files::names[0],b=box.path/files::names[1];
            const auto root=read(config);
            auto submit_fir=[&](const auto& curve,ljeq::MonitorOptions options={}){
                check(route.submit(m,curve,41,verify,options,true),"submit linear phase");
                wait([&]{return route.settled();},"settle linear phase");
            };
            submit_fir(p);
            const auto active=read(profile),first=read(a);
            check(route.linear_active()&&route.needs_restore()&&!route.confirm_plain()&&
                  active.ends_with(studio_ui::ApoLink::monitor_marker)&&
                  active.find("If: sampleRate == 48000")!=active.npos&&
                  active.find("Convolution: LJ-EQ-Studio-FIR-A.wav")!=active.npos&&
                  active.find("Else:\r\nChannel: all\r\n")!=active.npos&&files::owned(first)&&
                  !std::filesystem::exists(b),"verified temporary FIR with normal fallback");
            submit_fir(p);
            check(read(profile)==active&&!std::filesystem::exists(b),"identical FIR needs no next file");
            submit_fir(p,{true,2});
            const auto other=read(profile),second=read(b);
            check(other.find("Convolution: LJ-EQ-Studio-FIR-B.wav")!=other.npos&&
                  read(a)==first&&files::owned(second)&&first!=second,"rotate to inactive slot for Delta");
            auto edited=p;edited.first.bands[0].gain_db=3;
            check(route.submit(m,edited,41,[](const auto&){return false;},{},true),"queue stale device");
            wait([&]{return route.settled();},"reject stale device");
            check(route.failed()&&read(a)==first&&read(b)==second&&read(profile)==other,
                  "endpoint guard precedes both writes");
            submit_fir(edited);
            check(route.linear_active()&&files::owned(read(a))&&read(a)!=first&&read(b)==second,
                  "further edits reuse the two slots");
            const auto last=read(profile);
            {
                // Permit writes but deny replacement. A failed rename must
                // leave the inactive slot untouched and usable on retry.
                const HANDLE held=CreateFileW(b.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,
                    nullptr,OPEN_EXISTING,0,nullptr);
                check(held!=INVALID_HANDLE_VALUE,"hold inactive impulse");
                const bool changed=files::prepare(b,first,false);
                CloseHandle(held);
                check(!changed&&read(b)==second&&read(profile)==last,"failed FIR commit preserves both files");
                check(files::prepare(b,first,false)&&read(b)==first,"retry uses the intact slot");
                check(!files::prepare(b,std::string_view(first).substr(0,first.size()-1),false)&&read(b)==first,
                      "a partial impulse cannot replace a verified slot");
            }
            write(b,"unrelated audio");
            submit_fir(p);
            check(route.observe(m,41)&&route.failed()&&read(b)=="unrelated audio"&&read(profile)==last,
                  "first tick reports a failed FIR without changing the active or unrelated file");
            check(route.submit(m,p,41,verify)&&route.confirm_plain()&&!route.needs_restore()&&
                  !route.linear_active()&&read(profile)==content&&read(config)==root,
                  "IIR return can run immediately even while FIR retries are throttled");
            write(profile,active);
            studio_ui::LinkedOutput restarted(box.path);
            check(restarted.observe(m,41)&&restarted.needs_restore()&&restarted.submit(m,p,41,verify,{},true)&&
                  restarted.confirm_plain()&&!restarted.linear_active()&&read(profile)==content,
                  "startup removes interrupted FIR before resuming a listening option");
            edited.first.bypass=1;
            submit_fir(edited);
            check(route.confirm_plain()&&!route.linear_active()&&read(profile)==studio_ui::LinkedBinding(m).render(edited),
                  "bypass cannot leave FIR latency behind");
            submit_fir(p);
            const auto before_disconnect=read(profile);
            check(route.linear_active()&&route.needs_restore(),"FIR active before disconnect");
            {
                struct ReadLock {
                    HANDLE h;
                    ~ReadLock(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
                } held{CreateFileW(profile.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr)};
                check(held.h!=INVALID_HANDLE_VALUE,"block neutral profile replacement");
                route.suspend();
                route.suspend(); // consecutive ticks with no monitor
                wait([&]{return route.settled();},"blocked cleanup settles");
                check(route.failed()&&route.needs_restore()&&!route.confirm_plain()&&read(profile)==before_disconnect,
                      "failed disconnect cleanup must not authorize exit with FIR still present");
            }
            auto moved=m;moved.rate=96000;
            check(route.observe(moved,42)&&route.ready(moved)&&route.needs_restore(),
                  "binding a new format alone cannot confirm cleanup");
            check(route.submit(moved,p,42,[&](const auto& dest){return dest.matches(moved);})&&
                  route.confirm_plain()&&!route.needs_restore()&&read(profile)==studio_ui::LinkedBinding(moved).render(p),
                  "verified replacement on the new format retires the old FIR");
            check(route.observe(m,43)&&route.ready(m),"return to original mix");
            submit_fir(p);
            check(route.linear_active(),"reactivate FIR before clean disconnect");
            route.suspend();
            check(route.confirm_plain()&&!route.needs_restore()&&read(profile)==header,
                  "verified neutral cleanup is sufficient without a live binding");
            check(route.observe(m,44)&&route.ready(m),"reconnect after cleanup");
        }
        const ljeq::MonitorOptions listen{true,0};
        check(route.submit(m,p,42,verify,listen),"delta");
        wait([&]{return route.settled()&&read(profile).find("LJDL")!=std::string::npos;},"delta published");
        check(read(profile)==studio_ui::LinkedBinding(m).render(p,listen)&&!route.failed(),"delta text");
        check(route.needs_restore()&&!route.confirm_plain(),"Delta cannot authorize stopping the monitor");
        check(route.submit(m,p,43,[](const auto&){return false;})&&!route.confirm_plain()&&route.needs_restore(),
              "failed restoration leaves the monitor running");
        check(read(profile)==studio_ui::LinkedBinding(m).render(p,listen),"failed guard preserved the existing file");
        check(route.submit(m,p,43,verify)&&route.confirm_plain()&&!route.needs_restore()&&read(profile)==content,
              "restore and read back the plain curve before stopping for the internal signal");
        check(route.submit(m,p,44,verify,{false,3}),"level match");
        wait([&]{return route.settled()&&read(profile)!=content&&read(profile).find("LJDL")==std::string::npos;},"level match published");
        check(read(profile)==studio_ui::LinkedBinding(m).render(p,{false,3}),"level match text");
        check(route.needs_restore()&&route.submit(m,p,46,verify)&&route.confirm_plain(),"remove temporary A/B trim");
        wait([&]{return route.settled()&&read(profile)==content;},"plain curve restored");
        check(route.submit(m,p,47,verify,{true,2})&&route.submit(m,p,48,verify)&&route.confirm_plain()&&
              !route.needs_restore()&&read(profile)==content,"last plain write wins over pending Delta plus A/B");
        for(const auto test:{listen,ljeq::MonitorOptions{false,3}}){
            write(profile,studio_ui::LinkedBinding(m).render(p,test));
            studio_ui::LinkedOutput restarted(box.path);
            check(restarted.observe(m,100)&&restarted.needs_restore(),"reopen detects temporary audio");
            check(restarted.submit(m,p,101,verify,test)&&restarted.confirm_plain()&&!restarted.needs_restore(),
                  "a new audition cannot bypass recovery on startup");
            check(read(profile)==content,"recovered file contains no residual Delta or gain trim");
        }
        p.first.bypass=1;
        check(route.submit(m,p,50,verify),"bypass");wait_store();
        check(read(profile).find("Filter ")==std::string::npos,"bypass clears filters");
        p.first.bypass=0;
        auto rejected=m;
        rejected.alternate=true;check(!route.submit(rejected,p,51,verify),"alternate output is meter only");
        rejected=m;rejected.rate=96000;check(!route.submit(rejected,p,52,verify),"mix change");
        rejected=m;rejected.guid[1]='9';check(!route.submit(rejected,p,53,verify),"guid mismatch");
        rejected=m;rejected.cable=true;check(!route.submit(rejected,p,54,verify),"virtual output");
        rejected=m;rejected.effect=studio_ui::EndpointEffect::disabled;
        check(!route.submit(rejected,p,55,verify),"effects disabled");
        rejected=m;rejected.native=ljeq::deployment::NativePresence::unknown;
        check(!route.submit(rejected,p,56,verify),"unknown FX inventory");
        const auto unchanged=read(profile);
        check(route.submit(m,p,57,[](const auto&){return false;}),"queued edit before revocation");
        wait([&]{return std::wstring_view(route.status(m,false))==L"Error de escritura";},"worker guard rejected update");
        check(read(profile)==unchanged,"denied write never published");
        m.external=studio_ui::LinkedStage::pre_mix;
        check(route.observe(m,60)&&route.submit(m,p,61,verify),"same output stage switch");
        wait_store();
        check(read(profile).find("Stage: pre-mix")!=std::string::npos,"pre-mix only");
        rejected=m;rejected.native=ljeq::deployment::NativePresence::present;
        route.observe(rejected,80);
        check(!route.ready(rejected)&&!route.submit(rejected,p,81,verify),"native registration blocks external writer");
        wait([&]{return read(profile)==header;},"clear stale curve on handoff");
        check(route.observe(m,90)&&route.submit(m,p,91,verify),"recover existing link");
        wait_store();
        check(route.prepare_native()&&read(profile)==header,"verified neutral file before native trial");
        const auto original=read(config);
        studio_ui::NativeFallback fallback;
        auto resume=[&](const studio_ui::DefaultReading& output){return fallback.observe(output,true,true,true);};
        m.effects_checked_at=100;
        check(!fallback.observe(m,false,true,true)&&!fallback.observe(m,true,false,true)&&
              !fallback.observe(m,true,true,false),"no recovery without consent, fault and a stopped native writer");
        m.effects_checked_at=200;
        check(!resume(m)&&!resume(m),"two meter packets from one FX scan are not independent");
        auto changed=m;
        changed.effects_checked_at=300;changed.native=ljeq::deployment::NativePresence::unknown;
        check(!resume(changed),"unknown FX inventory discards candidate");
        m.effects_checked_at=400;rejected.effects_checked_at=450;
        check(!resume(m)&&!resume(rejected),"native effect still present");
        m.effects_checked_at=500;
        check(!resume(m),"new candidate after native registration");
        changed=m;changed.effects_checked_at=600;changed.external=studio_ui::LinkedStage::post_mix;
        check(!resume(changed),"stage change requires a fresh pair");
        changed.effects_checked_at=700;changed.rate=96000;
        check(!resume(changed),"format change requires a fresh pair");
        changed.effects_checked_at=800;changed.guid[1]='2';changed.id[18]=L'2';
        check(changed.linked_output()&&!resume(changed),"valid but different physical endpoint");
        changed.effects_checked_at=900;changed.alternate=true;
        check(!resume(changed),"never resume on an application-specific output");
        m.effects_checked_at=1000;
        check(!resume(m)&&read(profile)==header,"profile stays neutral during output checks");
        m.effects_checked_at=1100;
        check(resume(m)&&route.observe(m,95)&&route.ready(m)&&route.submit(m,p,96,verify),
              "stopped native writer returns to the verified previous link");
        wait_store();
        check(read(profile)==studio_ui::LinkedBinding(m).render(p)&&read(config)==original,
              "one external curve after handoff without modifying the root");
        check(route.prepare_native()&&read(profile)==header,"a new trial retires the fallback curve again");
        write(config,"# removed by the user\r\n");
        m.effects_checked_at=1200;
        check(!resume(m),"one-shot recovery does not retain old observations");
        m.effects_checked_at=1300;
        check(resume(m)&&route.observe(m,99)&&!route.ready(m)&&!route.submit(m,p,99,verify)&&
              read(config)=="# removed by the user\r\n"&&read(profile)==header,"never restore a removed link");
        route.suspend();
        write(config,original+"Include: LJ-EQ-Studio.txt\r\n");
        check(route.observe(m,100)&&!route.ready(m)&&!route.connect(m),"refuse duplicate stage");
        write(config,original);
        studio_ui::LinkedOutput startup(box.path);
        check(startup.observe(m,105)&&startup.ready(m),"previous connection automatically restored");
        check(read(config)==original,"reopening never rewrites the root");
        std::filesystem::remove(profile);
        studio_ui::LinkedOutput recovery(box.path);
        check(recovery.observe(m,110)&&recovery.ready(m)&&read(profile)==header&&read(config)==original,
              "repair only a missing file when the exact Studio hook is intact");
        write(profile,"unrelated settings");
        studio_ui::LinkedOutput unrelated(box.path);
        check(unrelated.observe(m,115)&&!unrelated.ready(m)&&!unrelated.connect(m)&&read(profile)=="unrelated settings",
              "recovery does not claim a foreign file");
    }
    TempConfig config;
    const auto root=config.path/L"config.txt",profile=config.path/L"LJ-EQ-Studio.txt";
    const std::string original="Preamp: -1 dB\r\n# existing settings";
    write(root,original);
    studio_ui::ApoLink link(config.path);
    link.discover();check(!link.linked()&&read(root)==original,"discovery only reads");
    check(link.prepare_native_handoff()&&!link.linked()&&read(root)==original&&!std::filesystem::exists(profile),"handoff never creates an external link");
    check(link.connect_existing(),"explicit link to existing installation");
    check(read(config.path/L"config.LJ-EQ-before-link.bak")==original,"root backup before link");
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
