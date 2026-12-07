#pragma once
#include "render_bridge.hpp"
#include <ljeq/direct_effect.hpp>
#include <ljeq/advanced_profile.hpp>
#include <array>

namespace ljeq::macos {
// A single, immutable route generation. Prepare off the audio threads,
// then one capture callback, one render callback and one control producer.
// No HAL mutation, resampling, device ownership or original-audio muting.
// A controller must stop both callbacks before destroying this object.
template<std::size_t Channels=2,std::size_t Capacity=16384,std::size_t Prime=512,std::size_t MaxBlock=8192>
class PlaybackPipeline {
    static_assert(Channels==1||Channels==2);
    static_assert(MaxBlock<=LJEQ_MAX_BLOCK_FRAMES);
    DirectEffect dsp;
    RenderBridge<Capacity,Channels,Prime,MaxBlock> bridge;
    std::array<float,MaxBlock*Channels> processed{};
    bool prepared=false;
    // Capture thread sets this before first use; configuration is explicitly
    // quiescent-only, never call configure_dynamic once callbacks start.
    bool started=false;
public:
    int32_t prepare(uint32_t rate,const ljeq_settings_v1& settings) noexcept {
        if(prepared||bridge.fault()!=RenderFault::none)return LJEQ_BUSY;
        if(rate<44100||rate>192000)return LJEQ_INVALID;
        auto rc=dsp.lock(rate,Channels,MaxBlock,settings);
        if(rc!=LJEQ_OK)return rc;
        rc=dsp.enable_latest_control();
        if(rc!=LJEQ_OK){dsp.unlock();return rc;}
        prepared=true;return LJEQ_OK;
    }
    int32_t configure_dynamic(const DynamicBands& bands,unsigned rate) noexcept {
        if(!prepared||started||bridge.fault()!=RenderFault::none)return LJEQ_INVALID;
        for(unsigned i=0;i<bands.size();++i)if(bands[i].struct_size){
            DynamicEq::PreparedBand p{};
            if(!DynamicEq::prepare(rate,i,bands[i],p))return LJEQ_INVALID;
        }
        for(unsigned i=0;i<bands.size();++i){
            const auto band=bands[i].struct_size?bands[i]:default_dynamic_band();
            const auto rc=dsp.configure_dynamic_band(i,band);
            if(rc!=LJEQ_OK){bridge.dsp_failed();return rc;}
        }
        return LJEQ_OK;
    }
    int32_t submit(const ljeq_settings_v1& settings,uint64_t revision) noexcept {
        if(!prepared||bridge.fault()!=RenderFault::none)return LJEQ_INVALID;
        return dsp.submit(settings,revision);
    }
    int32_t submit_split(uint32_t domain,const ljeq_settings_v1& first,const ljeq_settings_v1& second,uint64_t revision) noexcept {
        if(!prepared||Channels!=2||bridge.fault()!=RenderFault::none)return LJEQ_INVALID;
        return dsp.submit_split(domain,first,second,revision);
    }
    int32_t processed_revision(uint64_t& revision) const noexcept {return dsp.processed_revision(revision);}
    bool capture(std::span<const float> input,std::size_t frames,bool silent=false) noexcept {
        if(!prepared||bridge.fault()!=RenderFault::none)return false;
        if(frames>MaxBlock||(!silent&&frames>input.size()/Channels)){bridge.invalid_buffer();return false;}
        if(!frames)return true;
        started=true;
        auto output=std::span(processed).first(frames*Channels);
        auto rc=dsp.process(input,output,static_cast<uint32_t>(frames),silent);
        if(rc.status<0){bridge.dsp_failed();return false;}
        return bridge.push(output,frames);
    }
    bool render(std::span<float> output,std::size_t frames) noexcept {
        if(!prepared){std::fill(output.begin(),output.end(),0.f);return false;}
        return bridge.render(output,frames);
    }
    bool ready() const noexcept{return prepared&&bridge.ready();}
    RenderFault fault() const noexcept{return bridge.fault();}
    void device_lost() noexcept{bridge.device_lost();}
};
}
