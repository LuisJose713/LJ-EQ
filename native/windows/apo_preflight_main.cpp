#include "native_preflight.hpp"
#include "topology_inventory.hpp"
#include "render_outputs.hpp"
#include <iostream>
#include <string_view>
namespace {
// The setup summary is local only. It never chooses a package or grants
// permission to write to an endpoint on the strength of a signal reading.
void setup_output(std::wstring text){
    DWORD mode=0,written=0;
    const auto console=GetStdHandle(STD_OUTPUT_HANDLE);
    if(GetConsoleMode(console,&mode)&&WriteConsoleW(console,text.data(),static_cast<DWORD>(text.size()),&written,nullptr))return;
    std::wcout<<text;
}
int setup_summary(){
    using namespace ljeq::windows;
    studio_ui::live_detail::Apartment apartment;
    ljeq::outputs::Inventory list;
    if(SUCCEEDED(apartment.hr)){
        studio_ui::render_outputs::Scanner scanner(false);
        list=scanner.read(GetTickCount64());
    }else list.partial=true;
    const auto result=inspect_native_audio(true);
    if(result.code==5||(!result.endpoint.empty()&&!list.primary.empty()&&list.primary!=result.endpoint)){
        setup_output(L"Cambió la salida durante la comprobación. Studio volverá a detectarla al abrirse.\n");
        return 5;
    }
    auto message=ljeq::outputs::summary(list)+L"\n";
    if(!result.endpoint.empty()){
        if(const auto* device=list.find(result.endpoint)){
            message+=L"\nSalida comprobada · "+device->name;
            if(result.rate)message+=L" · "+std::to_wstring(result.rate)+L" Hz · "+std::to_wstring(result.channels)+L" canales";
            message+=L"\n";
        }
        if(const auto* d=ljeq::outputs::preferred(list);d&&d->id!=result.endpoint&&d->activity==ljeq::outputs::Activity::signal)
            message+=L"Hay audio en otra salida. Studio la seguirá para medir la señal. El APO se comprueba en la predeterminada.\n";
    }
    if(!result.permits_trial(result.endpoint,result.rate,result.channels)){
        if(result.external_seen&&!result.native_seen&&result.system_effects==S_OK&&
           result.decision==ljeq::deployment::Decision::existing_effects&&
           ljeq::deployment::output_format(result.rate,result.channels).supported()){
            message+=L"Windows muestra referencias a Equalizer APO. Studio comprobará el vínculo anterior al abrirse.\n"
                L"Si aparece «Falta vincular», usa Audio → Ruta de audio → Vincular. Este modo no requiere instalar otro controlador.\n";
        }else{
            message+=setup_guidance(result)+L"\n";
            message+=L"Abre Audio → Ruta de audio en Studio para consultar la conexión. Esta comprobación no cambia el sonido.\n";
        }
        setup_output(message);
        return result.code==0?6:result.code;
    }
    setup_output(message);
    return 0;
}
}
int main(int argc,char** argv){
    try{
        using namespace ljeq::windows;
        const auto mode=preflight_mode(argc,argc>1?argv[1]:"",argc>2?argv[2]:"");
        if(mode==PreflightMode::setup_summary)return setup_summary();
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
