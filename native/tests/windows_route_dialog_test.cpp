#include "../windows/route_dialog.hpp"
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
        const ljeq::WaveFormat stereo{ljeq::SampleType::ieee_float,48000,2,32,32,8};
        const ljeq::Endpoint cable{L"capture",L"CABLE Output",ljeq::Flow::capture,stereo,true};
        const ljeq::Endpoint phones{L"phones",L"Audífonos",ljeq::Flow::render,stereo,true};
        auto other=phones;other.id=L"other";other.mix->rate=44100;
        auto input=GetDlgItem(dlg,IDC_ROUTE_INPUT),output=GetDlgItem(dlg,IDC_ROUTE_OUTPUT);
        auto start=GetDlgItem(dlg,IDOK);
        check(input&&output&&start,"missing route controls");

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

        studio_ui::set_endpoints(dlg,IDC_ROUTE_INPUT,route.inputs,EndpointList{{cable}});
        SendMessageW(output,CB_SETCURSEL,1,0);
        SendMessageW(dlg,WM_COMMAND,MAKEWPARAM(IDC_ROUTE_OUTPUT,CBN_SELCHANGE),0);
        check(!IsWindowEnabled(start),"mismatched rates should block start");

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
    studio_ui::RouteDialog route;
    auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_AUDIO_ROUTE),nullptr,test_proc,reinterpret_cast<LPARAM>(&route));
    if(result!=IDOK||route.input.id!=L"capture"||route.output.id!=L"phones")return 1;
    std::cout<<"OK: native device dialog, empty list, format mismatch, refresh and explicit selection\n";
}
