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
        changed.alternate=true;
        check(!binding.matches(changed)&&!changed.native_trial_possible(),"an application output cannot inherit default CAPX permission");
        check(!studio_ui::NativeScanBinding(changed).matches(current),"an alternate scan cannot become default permission");
        changed=current;
        using studio_ui::render_outputs::form_factor;
        using ljeq::outputs::Kind;
        check(form_factor(Speakers)==Kind::speakers&&form_factor(Headphones)==Kind::phones&&
              form_factor(Headset)==Kind::headset&&form_factor(DigitalAudioDisplayDevice)==Kind::display&&
              form_factor(SPDIF)==Kind::digital&&form_factor(UnknownFormFactor)==Kind::unknown,
              "Windows output form factors");
        Microsoft::WRL::ComPtr<studio_ui::render_outputs::Changes> events;
        events.Attach(new studio_ui::render_outputs::Changes);
        check(events->dirty.exchange(false),"initial render scan");
        events->OnDefaultDeviceChanged(eCapture,eMultimedia,L"mic");
        check(!events->dirty.load(),"capture default does not switch render monitor");
        events->OnDefaultDeviceChanged(eRender,eMultimedia,nullptr);
        check(events->dirty.exchange(false),"no default event triggers discovery");
        events->OnDeviceAdded(L"headset");
        check(events->dirty.exchange(false),"connected output");
        events->OnDeviceStateChanged(L"headset",DEVICE_STATE_UNPLUGGED);
        check(events->dirty.exchange(false),"unplugged output");
        events->OnDeviceRemoved(L"headset");
        check(events->dirty.exchange(false),"removed output");
        events->OnPropertyValueChanged(L"headset",PKEY_AudioEndpoint_FormFactor);
        check(events->dirty.exchange(false),"driver changed device type");
        {
            // Smoke-test the real read-only collection and subscription
            // lifecycle. Hosted Windows runners can have no audio service.
            studio_ui::live_detail::Apartment apartment;
            check(SUCCEEDED(apartment.hr),"initialize discovery apartment");
            studio_ui::render_outputs::Scanner scanner(true);
            auto list=scanner.read(GetTickCount64());
            ljeq::outputs::FollowPlayback follow;
            follow.update(list,GetTickCount64());
            for(const auto& device:list.devices)
                check(!device.id.empty()&&list.find(device.id)==&device,"unique render endpoint identity");
            check(list.selected.empty()||list.find(list.selected),"monitor must belong to the current inventory");
            check(list.partial||list.primary.empty()||list.find(list.primary),"default must belong to a complete inventory");
        }
        changed.rate=96000;check(!binding.matches(changed),"expire old format on same endpoint");
        changed=current;changed.channels=1;check(!binding.matches(changed),"expire channel change");
        changed=current;changed.guid.clear();check(!binding.matches(changed)&&!changed.native_trial_possible(),"missing endpoint GUID");
        changed=current;changed.guid[1]='1';check(!changed.native_trial_possible(),"other output's registry inventory");
        changed=current;changed.id[3]=L'1';check(!changed.native_trial_possible(),"capture endpoint");
        changed=current;changed.external=studio_ui::LinkedStage::post_mix;
        check(!changed.native_trial_possible()&&!changed.linked_output(),"conflicting route evidence admits neither engine");
        changed.native=ljeq::deployment::NativePresence::absent_in_inspected_slots;
        check(!changed.native_trial_possible()&&!changed.linked_output(),"stale native isolation is not permission to publish");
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
