#pragma once
#include <ljeq/analysis_worker.hpp>
namespace ljeq {
// Single lifecycle/control owner; caller supplies PCM. No device I/O.
// Stop only after the PCM producer is quiescent. Analysis joins before unlock.
class StudioSession {
    DirectEffect effect;
    AnalysisWorker worker;
    bool active=false;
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
        auto rc=effect.lock(rate,channels,max_frames,settings);
        if(rc!=LJEQ_OK)return rc;
        rc=effect.configure_peak_meter(1);
        if(rc==LJEQ_OK)rc=effect.configure_spectrum(2048);
        if(rc==LJEQ_OK)rc=effect.configure_loudness(1);
        if(rc!=LJEQ_OK){effect.unlock();return rc;}
        if(!worker.start(effect,true,true)){effect.unlock();return LJEQ_NO_MEMORY;}
        active=true;return LJEQ_OK;
    }
    void stop(){worker.stop();effect.unlock();active=false;}
    int32_t submit(const ljeq_settings_v1& settings) noexcept {return active?effect.submit(settings):LJEQ_INVALID;}
    DirectEffect::Result process(std::span<const float> in,std::span<float> out,unsigned frames) noexcept {
        return active?effect.process(in,out,frames):DirectEffect::Result{LJEQ_INVALID,false};
    }
    Reading read(){
        Reading r{};r.running=active;if(!active)return r;
        r.meter_status=effect.meter(r.meter);r.analysis=worker.snapshot();return r;
    }
};
}
