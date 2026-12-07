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
public:
    uint64_t submit(std::string_view raw){
        AdvancedProfile profile{};
        // Dynamic profiles are not yet supported by this route. Reject
        // explicitly instead of silently dropping advanced filters.
        if(raw.empty()||raw.size()>16384||!AdvancedProfileCodec::decode(raw,48000,profile)||profile.has_dynamic())return 0;
        std::lock_guard lock(mutex);
        if(revision==std::numeric_limits<uint64_t>::max())return 0;
        latest.assign(raw);return ++revision;
    }
    bool next(uint64_t after,std::string& raw,uint64_t& rev){
        std::lock_guard lock(mutex);
        if(revision<=after)return false;
        raw=latest;rev=revision;return true;
    }
};
}
