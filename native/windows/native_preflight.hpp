#pragma once
#include <string>
#include <string_view>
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
// Strict read-only lab admission; no foreign stages, exactly one known native
// CLSID, and no disabled-system-effects flag. Does not prove active DSP.
HRESULT verify_native_lab_endpoint(std::wstring_view endpoint);
}
