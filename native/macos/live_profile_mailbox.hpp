#pragma once
#include <ljeq/advanced_profile.hpp>
#include <mutex>
#include <string>
#include <limits>
namespace ljeq::macos {
// UI producer and HAL control worker only. Never called in PCM callbacks.
class LiveProfileMailbox {
    std::mutex mutex;
    std::string latest;
    uint64_t revision=0;
    DynamicBands initial_dynamic{};
public:
    uint64_t submit(std::string_view raw){
        AdvancedProfile profile{};
        if(raw.empty()||raw.size()>16384||!AdvancedProfileCodec::decode(raw,48000,profile))return 0;
        std::lock_guard lock(mutex);
        if(revision==std::numeric_limits<uint64_t>::max())return 0;
        // Keep the dynamic bank immutable per generation. The DSP's
        // separate dynamic queue has no whole-profile acknowledgement.
        if(revision)for(unsigned i=0;i<initial_dynamic.size();++i)
            if(!same_dynamic_band(initial_dynamic[i],profile.dynamic[i]))return 0;
        latest.assign(raw);
        if(!revision)initial_dynamic=profile.dynamic;
        return ++revision;
    }
    bool next(uint64_t after,std::string& raw,uint64_t& rev){
        std::lock_guard lock(mutex);
        if(revision<=after)return false;
        raw=latest;rev=revision;return true;
    }
};
}
