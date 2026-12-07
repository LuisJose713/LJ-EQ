#pragma once
#include "output_identity.hpp"
#include "tap_health.hpp"
namespace ljeq::macos {
// Session-local recovery consent. A different UID is never authorized by
// the previous device's preflight. A new generation must validate its own
// rate, stream, layout and callbacks before muting anything.
class ContinuousRecovery {
    unsigned attempts_=0;
public:
    static constexpr unsigned limit=2;
    static constexpr unsigned wait_ms=8000;
    bool begin(bool consent,TapFault reason,bool closed,bool stopping) noexcept {
        if(!consent||reason!=TapFault::output_changed||!closed||stopping||attempts_>=limit)return false;
        ++attempts_;return true;
    }
    unsigned attempts()const noexcept{return attempts_;}
    static bool accepts(const OutputIdentity& original,const OutputIdentity& candidate)noexcept{
        return original.valid()&&candidate.valid()&&original.channels==2&&candidate.channels==2&&original.uid==candidate.uid;
    }
};
}
