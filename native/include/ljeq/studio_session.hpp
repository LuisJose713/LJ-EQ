#pragma once
#include <ljeq/analysis_worker.hpp>
#include <ljeq/advanced_profile.hpp>
namespace ljeq {
// Single lifecycle/control owner; caller supplies PCM. No device I/O.
// Stop only after the PCM producer is quiescent. Analysis joins before unlock.
class StudioSession {
    DirectEffect effect;
    AnalysisWorker worker;
    bool active=false;
    DynamicBands accepted_dynamic{};
public:
    struct Reading {
        bool running=false;
        int32_t meter_status=LJEQ_INVALID;
        ljeq_meter_v3 meter{};
        AnalysisWorker::Snapshot analysis{};
    };
    bool running() const noexcept {return active;}
    int32_t start(unsigned rate,unsigned channels,unsigned max_frames,const ljeq_settings_v1& settings){
        if(active)return LJEQ_BUSY;
        AdvancedProfile p{};p.first=settings;return start(rate,channels,max_frames,p);
    }
    int32_t start(unsigned rate,unsigned channels,unsigned max_frames,const AdvancedProfile& p){
        if(active)return LJEQ_BUSY;
        if(p.domain&&channels!=2)return LJEQ_INVALID;
        auto rc=p.domain?effect.lock_split(rate,max_frames,p.domain,p.first,p.second):effect.lock(rate,channels,max_frames,p.first);
        if(rc!=LJEQ_OK)return rc;
        accepted_dynamic={};
        for(unsigned i=0;i<p.dynamic.size();++i)if(p.dynamic[i].struct_size){
            rc=effect.configure_dynamic_band(i,p.dynamic[i]);
            if(rc!=LJEQ_OK){effect.unlock();return rc;}
            accepted_dynamic[i]=p.dynamic[i];
        }
        rc=effect.configure_peak_meter(1);
        if(rc==LJEQ_OK)rc=effect.configure_spectrum(2048);
        if(rc==LJEQ_OK)rc=effect.configure_loudness(1);
        if(rc!=LJEQ_OK){effect.unlock();return rc;}
        if(!worker.start(effect,true,true)){effect.unlock();return LJEQ_NO_MEMORY;}
        active=true;return LJEQ_OK;
    }
    void stop(){worker.stop();effect.unlock();active=false;accepted_dynamic={};}
    int32_t submit(const ljeq_settings_v1& settings) noexcept {return active?effect.submit(settings):LJEQ_INVALID;}
    int32_t submit(const AdvancedProfile& p) noexcept {
        if(!active)return LJEQ_INVALID;
        // Retry only remaining slots on BUSY. Missing slots disable an old band.
        for(unsigned i=0;i<p.dynamic.size();++i){
            const auto& b=p.dynamic[i];if(same_dynamic_band(b,accepted_dynamic[i]))continue;
            const auto value=b.struct_size?b:default_dynamic_band();
            const auto rc=effect.submit_dynamic_band(i,value);if(rc!=LJEQ_OK)return rc;
            accepted_dynamic[i]=b;
        }
        return p.domain?effect.submit_split(p.domain,p.first,p.second):effect.submit(p.first);
    }
    DirectEffect::Result process(std::span<const float> in,std::span<float> out,unsigned frames) noexcept {
        return active?effect.process(in,out,frames):DirectEffect::Result{LJEQ_INVALID,false};
    }
    Reading read(){
        Reading r{};r.running=active;if(!active)return r;
        r.meter_status=effect.meter(r.meter);r.analysis=worker.snapshot();return r;
    }
};
}
