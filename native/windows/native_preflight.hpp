#pragma once
#include <string>
namespace ljeq::windows {
struct NativePreflightReport {
    int code=2;
    std::wstring endpoint,detail;
};
// Read-only, off the real-time and UI threads. Own COM apartment.
// Code 0 only means the profile store was readable, not playback readiness.
NativePreflightReport inspect_native_audio();
}
