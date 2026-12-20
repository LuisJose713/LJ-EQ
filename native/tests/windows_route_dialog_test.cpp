#include "../windows/route_dialog.hpp"
#include <string_view>
#include "../windows/auto_output.hpp"
#include <iostream>
#include <stdexcept>

namespace {
using studio_ui::live_detail::EndpointList;
constexpr UINT exercise=WM_APP+1;

void check(bool ok,const char* message){
    if(!ok)throw std::runtime_error(message);
}

INT_PTR CALLBACK test_proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        const auto handled=studio_ui::route_proc(dlg,msg,wp,lp);
        PostMessageW(dlg,exercise,0,0);
        return handled;
    }
    if(msg!=exercise)return studio_ui::route_proc(dlg,msg,wp,lp);
    try{
        auto& route=*reinterpret_cast<studio_ui::RouteDialog*>(GetWindowLongPtrW(dlg,DWLP_USER));
        wchar_t label[64]{};
        check(GetDlgItemTextW(dlg,IDC_SYSTEM_DIAG,label,64)>0&&
              std::wstring_view(label)==L"Diagn\u00f3stico","UTF-8 dialog resource");
        check(GetDlgItemTextW(dlg,IDC_SYSTEM_LINK,label,64)>0,"external engine action");
        if(route.apo_installed){
            const auto text=route.apo_upgrade?L"Actualizar v\u00ednculo":L"Vincular APO externo";
            check(std::wstring_view(label)==text,"explicit link or migration label");
            SendMessageW(dlg,WM_COMMAND,IDC_SYSTEM_LINK,0);
            return TRUE;
        }
        check(std::wstring_view(label)==L"Instalar APO externo","no external engine installed");
        const ljeq::WaveFormat stereo{ljeq::SampleType::ieee_float,48000,2,32,32,8};
        const ljeq::Endpoint cable{L"capture",L"CABLE Output",ljeq::Flow::capture,stereo,true};
        const ljeq::Endpoint phones{L"phones",L"Audífonos",ljeq::Flow::render,stereo,true};
        auto other=phones;other.id=L"other";other.mix->rate=44100;
        auto input=GetDlgItem(dlg,IDC_ROUTE_INPUT),output=GetDlgItem(dlg,IDC_ROUTE_OUTPUT);
        auto start=GetDlgItem(dlg,IDOK);
        check(input&&output&&start,"missing route controls");
        check((GetWindowLongPtrW(dlg,GWL_STYLE)&WS_CLIPCHILDREN)!=0,"audio dialog preserves child backgrounds");
        RECT first{},second{},overlap{};
        check(GetWindowRect(input,&first)&&GetWindowRect(output,&second)&&!IntersectRect(&overlap,&first,&second),
              "endpoint selectors remain distinct");

        studio_ui::set_endpoints(dlg,IDC_ROUTE_INPUT,route.inputs,{});
        studio_ui::set_endpoints(dlg,IDC_ROUTE_OUTPUT,route.outputs,EndpointList{{phones,other}});
        SendMessageW(dlg,WM_COMMAND,IDOK,0);
        check(IsWindow(dlg)&&!IsWindowEnabled(start),"empty input must keep the dialog open");
        check(GetWindowTextLengthW(GetDlgItem(dlg,IDC_ROUTE_STATUS))>0,"missing diagnostic");

        auto unsupported=cable;unsupported.mix.reset();
        studio_ui::set_endpoints(dlg,IDC_ROUTE_INPUT,route.inputs,EndpointList{{unsupported}});
        SendMessageW(output,CB_SETCURSEL,0,0);
        SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(IDC_ROUTE_OUTPUT,CBN_SELCHANGE),0);
        check(SendMessageW(input,CB_GETCOUNT,0,0)==1&&!IsWindowEnabled(start),"unsupported device should stay visible");

        auto surround=cable;
        surround.mix=ljeq::WaveFormat{ljeq::SampleType::ieee_float,48000,6,32,32,24,0x60f};
        studio_ui::set_endpoints(dlg,IDC_ROUTE_INPUT,route.inputs,EndpointList{{surround}});
        SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(IDC_ROUTE_INPUT,CBN_SELCHANGE),0);
        check(IsWindowEnabled(start),"5.1 capture to matching stereo output");
        wchar_t status[256]{};
        GetDlgItemTextW(dlg,IDC_ROUTE_STATUS,status,256);
        check(std::wstring_view(status).find(L"5.1")!=std::wstring_view::npos,"5.1 fold is visible");
        SendMessageW(output,CB_SETCURSEL,1,0);
        SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(IDC_ROUTE_OUTPUT,CBN_SELCHANGE),0);
        check(!IsWindowEnabled(start),"5.1 requires matching sample rate");
        studio_ui::set_endpoints(dlg,IDC_ROUTE_INPUT,route.inputs,EndpointList{{cable}});
        SendMessageW(output,CB_SETCURSEL,1,0);
        SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(IDC_ROUTE_OUTPUT,CBN_SELCHANGE),0);
        check(IsWindowEnabled(start),"shared mode permits a converted stereo rate");
        auto mono=other;mono.mix->channels=1;mono.mix->frame_bytes=4;
        studio_ui::set_endpoints(dlg,IDC_ROUTE_OUTPUT,route.outputs,EndpointList{{phones,mono}});
        SendMessageW(output,CB_SETCURSEL,1,0);
        SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(IDC_ROUTE_OUTPUT,CBN_SELCHANGE),0);
        check(!IsWindowEnabled(start),"incompatible channel layouts still block start");

        SendMessageW(output,CB_SETCURSEL,0,0);
        studio_ui::set_endpoints(dlg,IDC_ROUTE_OUTPUT,route.outputs,EndpointList{{other,phones}});
        check(SendMessageW(output,CB_GETCURSEL,0,0)==1,"refresh should preserve endpoint ID");
        SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(IDC_ROUTE_OUTPUT,CBN_SELCHANGE),0);
        check(IsWindowEnabled(start),"valid selection should enable start");
        SendMessageW(dlg,WM_COMMAND,IDOK,0);
    }catch(const std::exception& e){
        std::cerr<<e.what()<<'\n';
        EndDialog(dlg,IDABORT);
    }
    return TRUE;
}
}

int main(){
    try{
        // No host endpoints are changed. Exercise the callback contract,
        // including simultaneous detach/attach and irrelevant notifications.
        using studio_ui::auto_output::Events;
        Microsoft::WRL::ComPtr<Events> events;
        events.Attach(new Events);
        events->OnDefaultDeviceChanged(eCapture,eMultimedia,L"mic");
        events->OnDefaultDeviceChanged(eRender,eCommunications,L"call");
        check(!events->take(),"unrelated defaults are ignored");
        events->OnDeviceStateChanged(L"phones",DEVICE_STATE_UNPLUGGED);
        events->OnDeviceRemoved(L"phones");
        events->OnDeviceAdded(L"bt");
        events->OnDeviceStateChanged(L"bt",DEVICE_STATE_ACTIVE);
        check(events->take()==(Events::changed|Events::arrived)&&!events->take(),"combine hot-plug events");
        events->OnDefaultDeviceChanged(eRender,eConsole,nullptr);
        check(events->take()==Events::changed,"no default output");
        events->OnPropertyValueChanged(L"changed",PKEY_AudioEndpoint_FormFactor);
        check(events->take()==Events::changed,"re-evaluate a changed jack");
        studio_ui::DefaultReading current;
        current.id=L"{0.0.0.00000000}.{00000000-1111-2222-3333-a44444444444}";
        current.guid="{00000000-1111-2222-3333-A44444444444}";
        current.rate=48000;current.channels=2;current.endpoint_ready=true;
        current.native=ljeq::deployment::NativePresence::present;
        current.effect=studio_ui::EndpointEffect::absent;current.isolated_native=true;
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
        for(auto effect:{studio_ui::EndpointEffect::disabled,studio_ui::EndpointEffect::unknown,
                         studio_ui::EndpointEffect::pre_mix,studio_ui::EndpointEffect::post_mix}){
            changed=current;changed.effect=effect;
            check(!binding.matches(changed)&&!changed.native_trial_possible(),"changed external effect");
        }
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
    studio_ui::RouteDialog route;
    auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_AUDIO_ROUTE),nullptr,test_proc,reinterpret_cast<LPARAM>(&route));
    if(result!=IDOK||route.input.id!=L"capture"||route.output.id!=L"phones")return 1;
    for(bool legacy:{false,true}){
        studio_ui::RouteDialog link;
        link.apo_installed=true;link.apo_linked=link.apo_upgrade=legacy;
        const auto action=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_AUDIO_ROUTE),nullptr,test_proc,reinterpret_cast<LPARAM>(&link));
        if(action!=IDC_SYSTEM_LINK)return 1;
    }
    std::cout<<"OK: native device dialog, empty list, format mismatch, refresh and explicit selection\n";
}
