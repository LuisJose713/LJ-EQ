#pragma once
#include <ljeq/api.h>
#include <span>
#include <cstring>
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace ljeq {
// Single-clock float PCM adapter for a future host effect. One audio consumer,
// one settings producer. Lock/unlock/destruction only with both quiescent.
// No resampling, routing, heap allocation or blocking in process().
class DirectEffect {
    ljeq_engine* engine=nullptr;
    std::uint32_t channels=0,maximum=0;
public:
    DirectEffect()=default;
    DirectEffect(const DirectEffect&)=delete;
    DirectEffect& operator=(const DirectEffect&)=delete;
    ~DirectEffect(){unlock();}
    int32_t lock(uint32_t rate,uint32_t ch,uint32_t max_frames,const ljeq_settings_v1& settings) noexcept {
        if(engine)return LJEQ_BUSY;
        if(!max_frames||max_frames>LJEQ_MAX_BLOCK_FRAMES)return LJEQ_INVALID;
        const auto result=ljeq_create(rate,ch,&settings,&engine);
        if(result==LJEQ_OK){channels=ch;maximum=max_frames;}
        return result;
    }
    void unlock() noexcept {ljeq_destroy(engine);engine=nullptr;channels=maximum=0;}
    int32_t submit(const ljeq_settings_v1& settings) noexcept {return ljeq_submit(engine,&settings);}
    int32_t meter(ljeq_meter_v1& out) noexcept {return ljeq_meter_read(engine,&out,sizeof(out));}
    struct Result {int32_t status;bool silent;};
    // Silent input may have no buffer. Feed zeros through DSP to preserve filter tails.
    // Accept exact alias and overlap via memmove. Invalid input produces silence
    // when the output range is valid; invalid output is left untouched.
    Result process(std::span<const float> input,std::span<float> output,uint32_t frames,bool silent_input=false) noexcept {
        if(!engine||frames>maximum||frames>output.size()/channels)return {LJEQ_INVALID,false};
        const auto n=std::size_t(frames)*channels;
        if(!n)return {LJEQ_OK,true};
        if(!silent_input&&input.size()<n){std::fill_n(output.data(),n,0.f);return {LJEQ_INVALID,true};}
        if(silent_input)std::fill_n(output.data(),n,0.f);
        else if(input.data()!=output.data())std::memmove(output.data(),input.data(),n*sizeof(float));
        const auto status=ljeq_process(engine,output.data(),frames);
        if(status<0)std::fill_n(output.data(),n,0.f);
        const bool silent=std::all_of(output.begin(),output.begin()+n,[](float v){return v==0.f;});
        return {status,silent};
    }
};
}
