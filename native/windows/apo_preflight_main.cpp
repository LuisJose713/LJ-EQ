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
        const bool lab=mode==PreflightMode::lab_ready;
        const auto r=ljeq::windows::inspect_native_audio(lab);
        std::wcout<<r.detail;
        return r.code==0&&lab&&!r.permits_trial(r.endpoint,r.rate,r.channels)?6:r.code;
    }catch(...){std::wcerr<<L"Preflight aborted. No changes made.\n";return 2;}
}
