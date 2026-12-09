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
// Detect an unresponsive DSP control plane even while audio callbacks continue.
// New UI submissions do not extend the deadline unless processing advances.
class RevisionHealth {
    std::uint64_t last_,progress_,submitted_=0,processed_=0;
    bool pending_=false,failed_=false;
public:
    explicit RevisionHealth(std::uint64_t now):last_(now),progress_(now){}
    bool observe(std::uint64_t now,std::uint64_t submitted,std::uint64_t processed)noexcept{
        if(failed_)return false;
        if(now<last_||submitted<submitted_||processed<processed_||processed>submitted)
            {failed_=true;return false;}
        if(processed==submitted){pending_=false;progress_=now;}
        else if(!pending_||processed>processed_){pending_=true;progress_=now;}
        else if(now-progress_>=2000){failed_=true;return false;}
        last_=now;submitted_=submitted;processed_=processed;return true;
    }
};
// A stop request must not erase an already detected failure or retryable fault.
inline int stopped_route_result(int result) noexcept {
    return result==0||result==3?3:1;
}
// Reject missing, future or stale analysis frames without unsigned addition overflow.
inline bool fresh_analysis_frame(std::uint64_t current,std::uint64_t measured,std::uint32_t rate) noexcept {
    return rate>=44100&&rate<=192000&&measured!=0&&measured<=current&&current-measured<=rate/2;
}
inline bool retry_tap(TapFault fault,bool teardown_ok,unsigned attempts)noexcept{
    return teardown_ok&&attempts<3&&(fault==TapFault::stalled||fault==TapFault::output_changed);
}
}
