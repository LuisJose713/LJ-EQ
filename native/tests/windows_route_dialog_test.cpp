#include "../windows/default_output.hpp"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool ok,const char* message){
    if(!ok)throw std::runtime_error(message);
}
}
int main(){
    try{
        studio_ui::DefaultReading current;
        current.id=L"{0.0.0.00000000}.{00000000-1111-2222-3333-a44444444444}";
        current.guid="{00000000-1111-2222-3333-A44444444444}";
        current.rate=48000;current.channels=2;current.endpoint_ready=true;
        current.native=ljeq::deployment::NativePresence::present;
        current.effect=studio_ui::EndpointEffect::enabled;current.isolated_native=true;
        const studio_ui::NativeScanBinding binding(current);
        current.status=E_FAIL; // A loopback error alone doesn't change playback.
        check(binding.matches(current)&&current.native_trial_possible(),"meter error preserves native session");
        auto changed=current;
        changed.rate=96000;check(!binding.matches(changed),"expire old format on same endpoint");
        changed=current;changed.channels=1;check(!binding.matches(changed),"expire channel change");
        changed=current;changed.guid.clear();check(!binding.matches(changed)&&!changed.native_trial_possible(),"missing endpoint GUID");
        changed=current;changed.guid[1]='1';check(!changed.native_trial_possible(),"other output's registry inventory");
        changed=current;changed.id[3]=L'1';check(!changed.native_trial_possible(),"capture endpoint");
        changed=current;changed.isolated_native=false;check(!binding.matches(changed)&&!changed.native_trial_possible(),"mixed effects");
        changed=current;changed.native=ljeq::deployment::NativePresence::unknown;
        check(!binding.matches(changed)&&!changed.native_trial_possible(),"unknown inventory");
        for(auto effect:{studio_ui::EndpointEffect::disabled,studio_ui::EndpointEffect::unknown}){
            changed=current;changed.effect=effect;
            check(!binding.matches(changed)&&!changed.native_trial_possible(),"changed external effect");
        }
        changed=current;changed.cable=true;
        check(!binding.matches(changed)&&!changed.native_trial_possible(),"virtual output");
        changed=current;changed.endpoint_ready=false;
        check(!binding.matches(changed)&&!changed.native_trial_possible(),"missing mix");
        using studio_ui::live_detail::StopSignal;
        using studio_ui::live_detail::Event;
        std::stop_source source;
        StopSignal signal(source.get_token());
        check(signal.get()&&WaitForSingleObject(signal.get(),0)==WAIT_TIMEOUT,"stop event starts clear");
        Event capture,render;
        check(capture.value&&render.value,"test stream events");
        check(SetEvent(capture.value)&&SetEvent(render.value),"signal both stream events");
        check(source.request_stop(),"request cancellation");
        const HANDLE handles[]={signal.get(),capture.value,render.value};
        check(WaitForMultipleObjects(3,handles,FALSE,0)==WAIT_OBJECT_0,"stop wins over both audio events");
        check(WaitForSingleObject(signal.get(),0)==WAIT_OBJECT_0,"stop remains signaled");
        StopSignal already_stopped(source.get_token());
        check(already_stopped.get()&&WaitForSingleObject(already_stopped.get(),0)==WAIT_OBJECT_0,"pre-cancelled token signals on registration");
        std::stop_source concurrent;
        StopSignal wake(concurrent.get_token());
        std::jthread stopper([&]{concurrent.request_stop();});
        check(wake.get()&&WaitForSingleObject(wake.get(),5000)==WAIT_OBJECT_0,"cross-thread cancellation wakes wait");
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    return 0;
}
