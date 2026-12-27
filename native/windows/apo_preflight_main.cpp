#include "native_preflight.hpp"
#include "topology_inventory.hpp"
#include <iostream>
#include <string_view>
int main(int argc,char** argv){
    try{
        using namespace ljeq::windows;
        const auto mode=preflight_mode(argc,argc==2?std::string_view(argv[1]):std::string_view{});
        if(mode==PreflightMode::invalid){std::wcerr<<L"Unknown argument. No changes made.\n";return 64;}
        if(mode==PreflightMode::list_render)return inspect_render_candidates(std::wcout);
        if(mode==PreflightMode::list_topology)return inspect_topology_inventory(std::wcout);
        if(mode==PreflightMode::usb_state){
            // Machine output contains no driver strings, friendly names or
            // arbitrary property values. Diagnostic text is for humans only.
            const auto r=inspect_native_audio(true);
            const auto stage=r.usb_stage();
            if(stage==UsbStage::blocked){
                std::wcerr<<r.detail;
                return 7;
            }
            std::wcout<<L"LJEQ-USB-1|"<<(stage==UsbStage::unused?L"unused":L"isolated")
                      <<L"|"<<r.endpoint<<L"|"<<r.rate<<L"|"<<r.channels<<L"\n";
            return 0;
        }
        const bool lab=mode==PreflightMode::lab_ready;
        const auto r=ljeq::windows::inspect_native_audio(lab);
        std::wcout<<r.detail;
        if(lab&&!r.permits_trial(r.endpoint,r.rate,r.channels)){
            std::wcout<<L"\n"<<setup_guidance(r)<<L"\n";
            return r.code==0?6:r.code;
        }
        return r.code;
    }catch(...){std::wcerr<<L"Preflight aborted. No changes made.\n";return 2;}
}
