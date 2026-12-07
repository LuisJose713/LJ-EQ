#pragma once
#include <cstdint>
namespace ljeq::macos {
// Control-thread policy only. Silent but valid PCM counts as progress.
// Never retry permission, format or teardown failures automatically.
enum class TapFault { none, stalled, output_changed, invalid_pcm, clock_regressed };
class TapHealth {
    std::uint64_t last_,progress_,frames_=0;
    TapFault fault_=TapFault::none;
public:
    explicit TapHealth(std::uint64_t now):last_(now),progress_(now){}
    TapFault observe(std::uint64_t now,std::uint64_t frames,bool invalid,bool same_output)noexcept{
        if(fault_!=TapFault::none)return fault_;
        if(now<last_||frames<frames_)fault_=TapFault::clock_regressed;
        else if(invalid)fault_=TapFault::invalid_pcm;
        else if(!same_output)fault_=TapFault::output_changed;
        else if(frames>frames_){progress_=now;frames_=frames;}
        else if(now-progress_>=1500)fault_=TapFault::stalled;
        last_=now;return fault_;
    }
};
inline bool retry_tap(TapFault fault,bool teardown_ok,unsigned attempts)noexcept{
    return teardown_ok&&attempts<3&&(fault==TapFault::stalled||fault==TapFault::output_changed);
}
}
