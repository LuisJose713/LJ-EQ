#pragma once
#include <string>
#include <string_view>
#include <ostream>
#include <ljeq/deployment_gate.hpp>
#include <ljeq/spatial_room.hpp>
#include <windows.h>
namespace ljeq::windows {
enum class UsbStage { blocked, unused, isolated };
struct StreamEqInventory {
    bool available=false;
    unsigned count=0,active=0;
};
struct NativePreflightReport {
    int code=2;
    bool lab_candidate=false; // read-only readiness, never proof of playback
    std::wstring endpoint,detail;
    unsigned rate=0,channels=0;
    deployment::Decision decision=deployment::Decision::inspect_failed;
    bool native_seen=false,external_seen=false;
    // Separate stage results: E_PENDING means not evaluated, not failure.
    HRESULT protection=E_PENDING,activation=E_PENDING,capx=E_PENDING,profile=E_PENDING,guard=E_PENDING,edit=E_PENDING,preview=E_PENDING;
    bool usb_speaker=false;
    HRESULT system_effects=E_PENDING;
    StreamEqInventory stream_eq{};
    RoomMix stored_room{};
    bool stored_bypass=false;
    bool eligible_for_edit_probe() const noexcept {
        return decision==deployment::Decision::candidate_only&&native_seen&&!external_seen&&
            protection==S_OK&&activation==S_OK&&capx==S_OK&&guard==S_OK&&
            (profile==S_OK||profile==S_FALSE)&&!endpoint.empty()&&
            deployment::output_format(rate,channels).supported();
    }
    // The monitor and the asynchronous COM probe sample the default device
    // independently. Even matching endpoint IDs can refer to different mixes.
    bool permits_trial(std::wstring_view current,unsigned hz,unsigned count) const noexcept {
        return code==0&&lab_candidate&&eligible_for_edit_probe()&&edit==S_OK&&
            current==endpoint&&rate==hz&&channels==count;
    }
    // Registration, access and the shared stream report are independent.
    // No stage here attests a signature or confirms processing of PCM.
    UsbStage usb_stage() const noexcept {
        if(!usb_speaker||endpoint.empty()||protection!=S_OK||system_effects!=S_OK||
           !deployment::output_format(rate,channels).supported()||external_seen||!stream_eq.available)
            return UsbStage::blocked;
        if(permits_trial(endpoint,rate,channels)&&stream_eq.count==1&&stream_eq.active==1)
            return UsbStage::isolated;
        // Only a missing private context or a confirmed empty user store
        // is suitable for a new binding. Access denied is never absence.
        const auto missing=HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        const bool clean=(code==3&&(activation==missing||(activation==S_OK&&capx==missing)))||
            (code==0&&activation==S_OK&&capx==S_OK&&profile==S_FALSE);
        if(clean&&!native_seen&&!stream_eq.count&&!stream_eq.active&&
           decision==deployment::Decision::unprovisioned)return UsbStage::unused;
        return UsbStage::blocked;
    }
};
// Report a specific next step without inferring that an effect is running.
// Only show evidence for the current output. Never recommend removing an APO.
inline const wchar_t* trial_status(const NativePreflightReport& r,std::wstring_view current,
                                   unsigned hz,unsigned count,bool monitor_eligible) noexcept {
    using deployment::Decision;
    if(current.empty()||current!=r.endpoint||r.code==5||
       (r.rate&&(r.rate!=hz||r.channels!=count)))
        return L"Cambió la salida o el formato. Actualiza el diagnóstico.";
    if(r.code==2||r.code==1)return L"No se pudo identificar la salida. Actualiza el diagnóstico.";
    if(r.decision==Decision::inspect_failed)return L"Falta verificar el controlador, los efectos o el formato de la salida.";
    if(r.decision==Decision::unsupported_format)return L"La prueba requiere PCM flotante mono o estéreo de 44,1 a 192 kHz.";
    if(!r.native_seen)return r.external_seen?
        L"LJ-EQ no figura en los efectos revisados. Hay referencias a Equalizer APO. Esta salida necesita un paquete firmado compatible con los efectos del fabricante.":
        L"LJ-EQ no figura en los efectos revisados. Se necesita el paquete nativo firmado para esta salida.";
    if(r.protection!=S_OK)return L"No se pudo confirmar la protección de audio de Windows.";
    if(r.decision==Decision::existing_effects||r.external_seen)
        return L"Hay otros efectos junto a LJ-EQ. La prueba aislada queda bloqueada para evitar doble procesamiento.";
    if(r.activation==HRESULT_FROM_WIN32(ERROR_NOT_FOUND))return L"Falta el contexto CAPX de LJ-EQ. Revisa la extensión del dispositivo.";
    if(r.activation==E_ACCESSDENIED)return L"Windows denegó la activación del contexto CAPX de LJ-EQ.";
    if(r.activation!=S_OK)return L"No se pudo activar el contexto CAPX de LJ-EQ para esta salida.";
    if(r.capx==HRESULT_FROM_WIN32(ERROR_NOT_FOUND))return L"El contexto CAPX se activó, pero falta el almacén de usuario de LJ-EQ.";
    if(r.capx==E_ACCESSDENIED)return L"Windows denegó la lectura del perfil CAPX de esta salida.";
    if(r.capx!=S_OK)return L"No se pudo consultar el almacén CAPX de esta salida.";
    if(r.code==4&&r.profile==E_ACCESSDENIED)return L"Windows denegó la lectura de la curva guardada en CAPX.";
    if(r.code==4)return L"El perfil CAPX es ilegible o incompatible con la salida actual.";
    if(r.eligible_for_edit_probe()&&r.edit==E_ACCESSDENIED)
        return L"Windows permite leer el perfil de LJ-EQ, pero deniega el permiso para editarlo. No se aplicaron cambios.";
    if(r.eligible_for_edit_probe()&&r.edit!=S_OK)
        return L"No se pudo confirmar el acceso de edición al perfil de LJ-EQ.";
    if(!r.permits_trial(current,hz,count)||!monitor_eligible)
        return L"No se ha confirmado una salida física con LJ-EQ como único efecto habilitado.";
    return L"Salida apta para una prueba aislada. El procesamiento de audio sigue sin verificar.";
}
// Only the typed, revalidated scan may suggest the separate USB workflow.
// This is guidance, never permission to install or change an effect.
inline std::wstring setup_guidance(const NativePreflightReport& r){
    if(r.permits_trial(r.endpoint,r.rate,r.channels))return {};
    if(r.code==5||r.endpoint.empty()||r.code==1||r.code==2)
        return L"Repite el chequeo con la misma salida activa. El informe no permite elegir un paquete.";
    if(r.usb_stage()==UsbStage::unused)
        return L"Consulta la primera instalación USB en README.md. Verifica el modelo y el par firmado antes de instalar.";
    std::wstring advice=trial_status(r,r.endpoint,r.rate,r.channels,true);
    if(!r.native_seen&&r.decision==deployment::Decision::existing_effects&&!r.usb_speaker)
        advice+=L"\nConserva los efectos del fabricante. Falta verificar la integración con el controlador de esta salida.";
    if(!r.native_seen&&r.activation==HRESULT_FROM_WIN32(ERROR_NOT_FOUND))
        advice+=L"\nFalta el contexto CAPX de LJ-EQ para esta salida.";
    if(!r.native_seen&&r.activation==E_ACCESSDENIED)
        advice+=L"\nWindows denegó el acceso al contexto CAPX. Se desconoce si está instalado.";
    if(!r.native_seen&&r.protection!=S_OK&&r.protection!=E_PENDING)
        advice+=L"\nLa prueba sigue bloqueada por la comprobación de audio protegido. No se cambiaron las protecciones.";
    return advice;
}
// Report only completed stages and never attribute stale evidence to a
// different output. A successful read is not proof of audible processing.
inline std::wstring preflight_stage_summary(const NativePreflightReport& r,std::wstring_view current){
    if(r.code==5||current.empty()||r.endpoint!=current)return {};
    std::wstring result;
    const auto add=[&](const wchar_t* name,HRESULT hr){
        if(hr==E_PENDING)return;
        if(!result.empty())result+=L" | ";
        result+=name;result+=L": ";
        if(hr==S_OK){result+=L"OK";return;}
        if(hr==S_FALSE){result+=L"sin perfil";return;}
        constexpr wchar_t hex[]=L"0123456789ABCDEF";
        result+=L"0x";
        const auto bits=static_cast<unsigned long>(hr);
        for(int shift=28;shift>=0;shift-=4)result+=hex[(bits>>shift)&15];
    };
    add(L"Protección de audio",r.protection);
    add(L"Contexto CAPX",r.activation);
    add(L"Lectura CAPX",r.capx);
    add(L"Perfil",r.profile);
    add(L"Validación aislada",r.guard);
    add(L"Acceso de edición",r.edit);
    add(L"Escucha temporal",r.preview);
    return result;
}
// No changes. Studio, --lab-ready and --usb-state request an edit-capable handle
// and immediately release it. Runs off the real-time and UI threads.
// Code 0 only means the profile store was readable, not playback readiness.
// Code 5 invalidates stale endpoint/format evidence, including failed CAPX reads.
NativePreflightReport inspect_native_audio(bool check_edit_access);
// Separate inventory of active render endpoints. No stream initialization,
// default-device change, CAPX write or admission to native processing.
int inspect_render_candidates(std::wostream& out);
enum class PreflightMode { inspect_default, lab_ready, setup_summary, usb_state, list_render, list_topology, invalid };
inline PreflightMode preflight_mode(int argc,std::string_view option={},std::string_view extra={}) noexcept {
    if(argc==3&&option=="--lab-ready"&&extra=="--summary")return PreflightMode::setup_summary;
    if(argc==1)return PreflightMode::inspect_default;
    if(argc!=2)return PreflightMode::invalid;
    if(option=="--lab-ready")return PreflightMode::lab_ready;
    if(option=="--usb-state")return PreflightMode::usb_state;
    if(option=="--list-render")return PreflightMode::list_render;
    if(option=="--list-topology")return PreflightMode::list_topology;
    return PreflightMode::invalid;
}
// Classify the read-only protected-audio test override query. An absent
// override is normal; an enabled, malformed or unreadable one blocks lab
// admission. This does not prove the current audio process is protected.
inline HRESULT protected_audio_policy_result(LSTATUS status,DWORD bytes,DWORD value) noexcept {
    if(status==ERROR_FILE_NOT_FOUND)return S_OK;
    if(status!=ERROR_SUCCESS)return HRESULT_FROM_WIN32(status);
    if(bytes!=sizeof(DWORD))return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    return value==0?S_OK:HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
}
// Strict read-only lab admission; no foreign stages, exactly one known native
// CLSID, no disabled-system-effects flag and no protected-audio test override.
// Does not prove active DSP.
HRESULT verify_native_lab_endpoint(std::wstring_view endpoint);
}
