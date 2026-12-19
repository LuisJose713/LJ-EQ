#pragma once
#include <ljeq/playback_headroom.hpp>
#include <algorithm>
#include <memory>

namespace ljeq {
// The UI owns lifetime and is the sole producer. Start before launching the
// WASAPI worker and stop only after both render and analysis have joined.
class CablePlayback {
    std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> engine{nullptr,ljeq_destroy};
    uint64_t requested_revision=0;
    unsigned stream_rate=0;
    double trim_db=0;
    bool split=false,rejected=false;

    static ljeq_playback_v1 pack(const AdvancedProfile& p) noexcept {
        ljeq_playback_v1 v{};
        v.struct_size=sizeof(v);v.domain=p.domain;v.first=p.first;v.second=p.second;
        std::copy(p.dynamic.begin(),p.dynamic.end(),v.dynamic_bands);
        return v;
    }
public:
    bool start(unsigned rate,unsigned channels,const AdvancedProfile& p) noexcept {
        if(engine)return false;
        auto output=p;
        const auto trim=protect_playback(output,rate);
        auto v=pack(output);
        ljeq_engine* raw=nullptr;
        if(ljeq_create_playback(rate,channels,&v,1,&raw)!=LJEQ_OK)return false;
        engine.reset(raw);
        if(ljeq_configure_limiter(raw,1,-1,100)!=LJEQ_OK||
           ljeq_configure_peak_meter(raw,1)!=LJEQ_OK||
           ljeq_configure_spectrum(raw,2048)!=LJEQ_OK||
           ljeq_configure_loudness(raw,1)!=LJEQ_OK){stop();return false;}
        stream_rate=rate;trim_db=trim;requested_revision=1;split=channels==2;rejected=false;
        return true;
    }
    bool update(const AdvancedProfile& p) noexcept {
        auto output=p;
        const auto trim=protect_playback(output,stream_rate);
        const auto v=pack(output);
        rejected=ljeq_submit_playback(get(),&v,requested_revision+1)!=LJEQ_OK;
        if(!rejected){++requested_revision;trim_db=trim;}
        return !rejected;
    }
    double attenuation_db() const noexcept {return trim_db;}
    void stop() noexcept {engine.reset();stream_rate=0;trim_db=0;requested_revision=0;split=rejected=false;}
    ljeq_engine* get() const noexcept {return engine.get();}
    bool supports_split() const noexcept {return split;}
    bool edit_rejected() const noexcept {return rejected;}
    uint64_t requested() const noexcept {return requested_revision;}
    uint64_t processed() const noexcept {
        uint64_t revision=0;
        if(engine)ljeq_processed_revision(get(),&revision);
        return revision;
    }
};
}
