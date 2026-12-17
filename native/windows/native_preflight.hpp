#pragma once
#include <string>
#include <string_view>
#include <ostream>
#include <windows.h>
namespace ljeq::windows {
struct NativePreflightReport {
    int code=2;
    bool lab_candidate=false; // read-only readiness, never proof of playback
    std::wstring endpoint,detail;
};
// Read-only, off the real-time and UI threads. Own COM apartment.
// Code 0 only means the profile store was readable, not playback readiness.
// Code 5 invalidates stale endpoint/format evidence, including failed CAPX reads.
NativePreflightReport inspect_native_audio();
// Separate inventory of active render endpoints. No stream initialization,
// default-device change, CAPX write or admission to native processing.
int inspect_render_candidates(std::wostream& out);
enum class PreflightMode { inspect_default, lab_ready, list_render, list_topology, invalid };
inline PreflightMode preflight_mode(int argc,std::string_view option={}) noexcept {
    if(argc==1)return PreflightMode::inspect_default;
    if(argc!=2)return PreflightMode::invalid;
    if(option=="--lab-ready")return PreflightMode::lab_ready;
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
