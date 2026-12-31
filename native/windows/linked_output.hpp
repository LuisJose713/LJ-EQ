#pragma once
#include "apo_link.hpp"
#include "default_output.hpp"
#include <ljeq/playback_headroom.hpp>
#include <optional>

namespace studio_ui {
// A profile belongs to one exact output, mix and stage. Signal levels
// and successes or failures of the loopback meter do not grant permission.
struct LinkedBinding {
    std::wstring id;
    std::string guid;
    unsigned rate,channels;
    LinkedStage stage;
    explicit LinkedBinding(const DefaultReading& m):
        id(m.id),guid(m.guid),rate(m.rate),channels(m.channels),stage(m.external){}
    bool matches(const DefaultReading& m)const noexcept {
        return m.linked_output()&&id==m.id&&guid==m.guid&&rate==m.rate&&
            channels==m.channels&&stage==m.external;
    }
    bool recheck(DefaultOutput& monitor)const {
        auto current=monitor.read();
        if(!matches(current))return false;
        current.refresh_effects();
        return matches(current)&&matches(monitor.read());
    }
    std::string render(const ljeq::AdvancedProfile& profile,const ljeq::MonitorOptions& options={})const {
        const auto where=stage==LinkedStage::pre_mix?ljeq::ApoStage::pre_mix:ljeq::ApoStage::post_mix;
        const double trim=ljeq::playback_attenuation(profile,rate);
        // Delta needs a stereo output. Never leave a partial profile behind.
        auto text=ljeq::monitored_profile(profile,rate,channels,guid,where,trim,options);
        if(text.empty()&&options.delta){
            auto plain=options;plain.delta=false;
            text=ljeq::monitored_profile(profile,rate,channels,guid,where,trim,plain);
        }
        if(!text.empty()&&options!=ljeq::MonitorOptions{})text+=ApoLink::monitor_marker;
        return text;
    }
};

// Return to normal monitoring after an authorized native trial ends. Wait for
// two different FX scans from the monitor, even when minimized. This grants no
// write access: LinkedOutput still requires a managed link and checks the live
// inventory again on the publishing thread. No rescan or wait on the UI thread.
class NativeFallback {
    struct Candidate {
        LinkedBinding output;
        ljeq::deployment::NativePresence native;
        ULONGLONG checked_at;
    };
    std::optional<Candidate> first;
public:
    bool observe(const DefaultReading& m,bool consent,bool failed,bool writer_stopped){
        if(!consent||!failed||!writer_stopped||!m.effects_checked_at||!m.linked_output()){
            first.reset();return false;
        }
        const bool same=first&&first->output.matches(m);
        if(!same){
            first.emplace(Candidate{LinkedBinding(m),m.native,m.effects_checked_at});
            return false;
        }
        if(m.effects_checked_at<=first->checked_at)return false;
        const bool resume=ljeq::deployment::resume_external_after_native_failure(
            consent,failed,writer_stopped,same,first->native,m.native,m.linked_output());
        first.reset();
        return resume;
    }
};

class LinkedOutput {
    ApoLink link;
    std::optional<LinkedBinding> binding;
    ljeq::RecoveryBudget retry;
    ULONGLONG next_scan=0;
    bool pending=false,submitted=false,readable=false,installed=false;
    // Queuing a plain curve does not prove it replaced a temporary one.
    bool temporary=false,last_plain=false;
    bool interrupted=false,repeat=false;
    bool hook_ready()const {
        return binding&&link.linked()&&
            (binding->stage==LinkedStage::post_mix||link.supports_pre_mix());
    }
public:
    LinkedOutput()=default;
    explicit LinkedOutput(std::filesystem::path test_path):link(std::move(test_path)){}
    bool matches(const DefaultReading& m)const {return binding&&binding->matches(m);}
    bool ready(const DefaultReading& m)const {return matches(m)&&hook_ready();}
    void suspend(){
        if(submitted&&link.linked())link.publish(std::string(ljeq::system_profile_header),true);
        interrupted=repeat=temporary=last_plain=pending=submitted=false;binding.reset();retry.reset();next_scan=0;
    }
    bool prepare_native(){
        suspend();
        return link.prepare_native_handoff();
    }
    // Return true when the editor should resubmit its current, complete curve.
    bool observe(const DefaultReading& m,ULONGLONG now){
        if(!m.linked_output()){
            if(binding)suspend();
            return false;
        }
        bool dirty=false;
        if(!matches(m)){
            suspend();
            binding.emplace(m);dirty=true;
        }
        if(now>=next_scan){
            const bool was_ready=hook_ready();
            readable=link.recover_previous_link();installed=link.installed();next_scan=now+4000;
            if(!hook_ready()){
                submitted=pending=false;
                return dirty;
            }
            if(!was_ready){
                retry.reset();dirty=true;
                if(!submitted&&link.interrupted_monitoring())interrupted=temporary=true;
            }
        }
        if(pending){
            const auto state=link.state();
            if(state==ApoLink::WriteState::failed){
                retry.failure(now);dirty=true;pending=false;
            }else if(state==ApoLink::WriteState::applied){
                retry.reset();pending=false;
                if(interrupted&&last_plain){interrupted=temporary=false;dirty|=repeat;repeat=false;}
            }
        }
        return dirty;
    }
    // A missing include is only appended on an explicit connection. Never
    // re-create a link removed by the user during background discovery.
    bool connect(const DefaultReading& m){
        if(!matches(m))return false;
        retry.reset();next_scan=0;
        if(!hook_ready()&&!link.connect_existing())return false;
        return hook_ready();
    }
    // The last write failed or keeps failing: the curve is not reaching Windows.
    bool failed(){return retry.exhausted()||link.state()==ApoLink::WriteState::failed;}
    bool applied(){return submitted&&link.state()==ApoLink::WriteState::applied;}
    bool needs_restore(){
        if(last_plain&&applied())temporary=false;
        return temporary;
    }
    bool confirm_plain(){
        if(!submitted||!last_plain||!link.wait_applied(std::chrono::milliseconds(1500)))return false;
        temporary=interrupted=repeat=false;
        return true;
    }
    // Wait a moment for the last write, used before the window closes.
    bool settled(){
        const auto state=link.state();
        return !pending||state==ApoLink::WriteState::applied||state==ApoLink::WriteState::failed;
    }
    template<class Verify>
    bool submit(const DefaultReading& m,const ljeq::AdvancedProfile& profile,ULONGLONG now,Verify verify,
                const ljeq::MonitorOptions& options={}){
        if(!ready(m)||!retry.allowed(now))return false;
        if(profile.domain&&m.channels!=2){
            if(submitted)link.publish(std::string(ljeq::system_profile_header),true);
            pending=submitted=false;
            return false;
        }
        // After a crash publish a plain, verified curve before any new
        // audition. Keep the marker until the guarded write is acknowledged.
        const auto effective=interrupted?ljeq::MonitorOptions{}:options;
        repeat=interrupted&&effective!=options;
        link.publish_guarded([dest=*binding,profile,effective]{return dest.render(profile,effective);},
            [dest=*binding,verify]{return verify(dest);});
        last_plain=effective==ljeq::MonitorOptions{};
        if(!last_plain)temporary=true;
        submitted=pending=true;
        return true;
    }
    const wchar_t* status(const DefaultReading& m,bool dirty){
        if(!matches(m))return L"Sin conexión";
        if(!readable)return L"Revisa config.txt";
        if(!installed)return L"Sin configuración";
        if(!hook_ready())return L"Falta vincular";
        const auto state=link.state();
        if(state==ApoLink::WriteState::failed||retry.exhausted())return L"Error de escritura";
        if(!submitted||dirty||state!=ApoLink::WriteState::applied)return L"Perfil pendiente";
        return L"Curva enviada";
    }
};
}
