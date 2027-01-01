#pragma once
#include "live_route.hpp"
#include "studio_message.hpp"
#include <ljeq/room_measurement.hpp>

namespace studio_ui::room_capture {
using namespace live_detail;
using ljeq::RoomResult;

inline std::wstring default_device(IMMDeviceEnumerator* en,EDataFlow flow){
    ComPtr<IMMDevice> device;
    if(FAILED(en->GetDefaultAudioEndpoint(flow,eMultimedia,device.GetAddressOf()))&&
       FAILED(en->GetDefaultAudioEndpoint(flow,eConsole,device.ReleaseAndGetAddressOf())))return {};
    LPWSTR id=nullptr;
    if(!device||FAILED(device->GetId(&id))||!id)return {};
    std::unique_ptr<wchar_t,TaskFree> value(id);
    return value.get();
}

// A measurement owns two short-lived read-only streams. No render client,
// endpoint volume changes, recording files, or permanent analysis threads.
struct Input {
    Stream stream;
    ComPtr<IAudioCaptureClient> capture;
    std::unique_ptr<ljeq::RoomAnalyzer> analyzer=std::make_unique<ljeq::RoomAnalyzer>();
    std::vector<float> samples;
    bool received=false;
    bool open(IMMDeviceEnumerator* en,EDataFlow flow){
        const auto id=default_device(en,flow);
        if(id.empty()||FAILED(inspect(en,id.c_str(),flow,stream))||!stream.info.mix||
           known_virtual(stream.info.name))return false;
        const auto& format=*stream.info.mix;
        if(!analyzer->start(stream.format->nSamplesPerSec,format.channels))return false;
        const DWORD flags=flow==eRender?AUDCLNT_STREAMFLAGS_LOOPBACK:0;
        auto* client=stream.client.Get();
        if(FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,flags,2000000,0,stream.format.get(),nullptr))||
           FAILED(client->GetBufferSize(&stream.capacity))||!stream.capacity||
           stream.capacity>stream.format->nSamplesPerSec||
           FAILED(client->GetService(IID_PPV_ARGS(capture.GetAddressOf()))))return false;
        samples.resize(std::size_t(stream.capacity)*format.channels);
        return true;
    }
    bool drain(){
        const auto& format=*stream.info.mix;
        for(unsigned packet=0;packet<64&&!analyzer->done();++packet){
            UINT32 frames=0;
            if(FAILED(capture->GetNextPacketSize(&frames)))return false;
            if(!frames)break;
            BYTE* data=nullptr;DWORD flags=0;
            if(capture->GetBuffer(&data,&frames,&flags,nullptr,nullptr)!=S_OK)return false;
            bool ok=frames&&frames<=stream.capacity&&(!received||!(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY));
            if(ok){
                auto pcm=std::span(samples).first(std::size_t(frames)*format.channels);
                if(flags&AUDCLNT_BUFFERFLAGS_SILENT)std::fill(pcm.begin(),pcm.end(),0.f);
                else ok=data&&ljeq::decode_wave_pcm(format,{data,std::size_t(frames)*format.frame_bytes},pcm,frames);
            }
            if(FAILED(capture->ReleaseBuffer(frames))||!ok)return false;
            if(!analyzer->push(std::span(samples).first(std::size_t(frames)*format.channels)))return false;
            received=true;
        }
        return true;
    }
};
inline RoomResult measure(std::stop_token token,unsigned rate,const ljeq_settings_v1& current,ljeq::RoomCorrection& result,std::wstring_view expected){
    constexpr auto failed=RoomResult::capture_failed;
    Apartment com;
    StopSignal stop(token);
    ComPtr<IMMDeviceEnumerator> en;
    if(FAILED(com.hr)||!stop.get()||FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,
        IID_PPV_ARGS(en.GetAddressOf()))))return failed;
    Input source,mic;
    if(token.stop_requested()||!source.open(en.Get(),eRender)||source.stream.info.id!=expected||source.stream.format->nSamplesPerSec!=rate||
       token.stop_requested()||!mic.open(en.Get(),eCapture)||token.stop_requested()||
       FAILED(source.stream.start())||FAILED(mic.stream.start()))return failed;
    const auto same_devices=[&]{
        return source.stream.info.id==default_device(en.Get(),eRender)&&mic.stream.info.id==default_device(en.Get(),eCapture);
    };
    const auto start=GetTickCount64();
    auto next_check=start+1000;
    while(!source.analyzer->done()||!mic.analyzer->done()){
        const auto now=GetTickCount64();
        if(now-start>1000*(ljeq::room_seconds+2)||WaitForSingleObject(stop.get(),10)!=WAIT_TIMEOUT||
           !source.drain()||!mic.drain())return failed;
        if(now>=next_check){
            if(!same_devices())return failed;
            next_check=now+1000;
        }
    }
    if(FAILED(mic.stream.stop())||FAILED(source.stream.stop())||!same_devices()||token.stop_requested())return failed;
    return ljeq::room_correction(source.analyzer->powers(),mic.analyzer->powers(),current,rate,result);
}

constexpr auto title=L"Medición de sala";
struct Progress : message_detail::State {
    std::atomic<bool> done{false};
    Progress():message_detail::State{room_capture::title,L"Comparando la salida y el micrófono durante 8 segundos. Mantén la reproducción y evita hablar.",L"Cancelar",nullptr,false}{}
};
inline INT_PTR CALLBACK progress_proc(HWND dialog,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        const auto result=message_detail::proc(dialog,msg,wp,lp);
        if(!SetTimer(dialog,1,100,nullptr))EndDialog(dialog,IDCANCEL);
        return result;
    }
    if(msg==WM_TIMER&&wp==1){
        auto* state=reinterpret_cast<message_detail::State*>(GetWindowLongPtrW(dialog,DWLP_USER));
        if(state&&static_cast<Progress*>(state)->done.load())EndDialog(dialog,IDYES);
        return TRUE;
    }
    if(msg==WM_COMMAND&&LOWORD(wp)==IDOK){EndDialog(dialog,IDCANCEL);return TRUE;}
    if(msg==WM_DESTROY)KillTimer(dialog,1);
    return message_detail::proc(dialog,msg,wp,lp);
}
inline const wchar_t* detail(RoomResult result){
    switch(result){
        case RoomResult::balanced:return L"No se detectaron excesos estables de graves de al menos 3 dB. Se conserva la curva.";
        case RoomResult::incompatible:return L"Usa estéreo con ancho al 100 %, balance centrado y ecualización activa.";
        case RoomResult::clipped:return L"Se detectó saturación. Baja el nivel de reproducción o la ganancia del micrófono y vuelve a medir.";
        case RoomResult::weak:return L"La señal es débil o no coincide con la reproducción. Prueba música con graves y medios variados, sin voces ni ruidos en la sala.";
        case RoomResult::no_slots:return L"No quedan bandas disponibles para corregir. Se conserva la curva.";
        default:return L"No se completó la medición. Comprueba los permisos del micrófono, la reproducción y los dispositivos predeterminados mono o estéreo de 44,1 a 192 kHz.";
    }
}
}

namespace studio_ui {
inline bool measure_room(HWND owner,unsigned rate,const ljeq_settings_v1& current,ljeq_settings_v1& out,std::wstring_view expected){
    using namespace room_capture;
    try{
        if(!ljeq::room_supported(current,rate)){message(owner,title,detail(RoomResult::incompatible));return false;}
        if(message(owner,title,
            L"Reproduce música variada por los altavoces predeterminados a volumen cómodo. Coloca el micrófono predeterminado en la posición de escucha.\r\n\r\n"
            L"Al elegir Medir se compararán el micrófono y la salida durante 8 segundos. No se generan sonidos ni se guardan o envían grabaciones.\r\n\r\n"
            L"Es una estimación relativa que incluye la respuesta del micrófono. No equivale a una calibración con micrófono certificado.",
            L"Medir",L"Cancelar",true)!=IDYES)return false;
        Progress dialog;
        if(!dialog.background)return false;
        ljeq::RoomCorrection proposed{};
        RoomResult status=RoomResult::capture_failed;
        std::jthread worker([&](std::stop_token token){
            try{status=measure(token,rate,current,proposed,expected);}catch(...){status=RoomResult::capture_failed;}
            dialog.done.store(true);
        });
        const auto answer=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_STUDIO_MESSAGE),owner,
            progress_proc,reinterpret_cast<LPARAM>(static_cast<message_detail::State*>(&dialog)));
        worker.request_stop();worker.join();
        if(answer!=IDYES)return false;
        if(status!=RoomResult::ok){message(owner,title,detail(status));return false;}
        std::wstring body=L"Recortes propuestos para los graves respecto de los medios.\r\n";
        for(unsigned i=0;i<proposed.count;++i){
            const auto& b=proposed.cuts[i];
            wchar_t row[100]{};
            swprintf_s(row,L"\r\n%.0f Hz   %+.1f dB   Q %.1f",b.hz,b.gain_db,b.q);
            body+=row;
        }
        body+=L"\r\n\r\nSe usarán bandas neutras o nuevas. Se conserva el preamp. Puedes deshacer con Ctrl+Z.";
        if(message(owner,title,body.c_str(),L"Aplicar",L"Cancelar",true)!=IDYES)return false;
        out=proposed.settings;return true;
    }catch(...){message(owner,title,detail(RoomResult::capture_failed));return false;}
}
}
