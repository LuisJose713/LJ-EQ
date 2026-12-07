#pragma once
#include <CoreAudio/CoreAudio.h>
#include "hifi_render_adapter.hpp"
#include "device_stereo_source.hpp"
#include <atomic>
#include <array>
#include <cstring>
#include <cstdint>
#include <cmath>

namespace ljeq::macos {
// HAL callback adapter only. The route owner must establish and verify the
// device, stream, clock, and mapping before registering this IOProc, and
// stop/detach the IOProc before destroying this object.
class HiFiHalRender {
    HiFiRenderAdapter dsp;
    std::array<float,8192*2> source{};
    std::array<float,8192*6> physical_source{};
    std::array<float,8192*6> rendered{};
    unsigned maximum=0,outputs=0,inputs=0,ramp_frames=0;
    bool input_planar=false,output_planar=false,diagnostic_only=false;
    std::atomic<bool> halted{false},fault{false},source_rejected{false};
    std::atomic<std::uint64_t> frames_{0},signal_frames_{0};
    static bool planar(const AudioStreamBasicDescription& f) noexcept {
        return (f.mFormatFlags&kAudioFormatFlagIsNonInterleaved)!=0;
    }
    static bool format(const AudioStreamBasicDescription& f,unsigned channels,unsigned rate) noexcept {
        const auto flags=kAudioFormatFlagsNativeFloatPacked|(planar(f)?kAudioFormatFlagIsNonInterleaved:0);
        return channels>=2&&channels<=6&&rate>=44100&&rate<=192000&&
            f.mFormatID==kAudioFormatLinearPCM&&f.mFormatFlags==flags&&
            f.mSampleRate==rate&&f.mChannelsPerFrame==channels&&f.mBitsPerChannel==32&&
            f.mFramesPerPacket==1&&f.mBytesPerFrame==sizeof(float)*(planar(f)?1:channels)&&
            f.mBytesPerPacket==f.mBytesPerFrame;
    }
    unsigned block_frames(const AudioBufferList* list,unsigned channels,bool split)const noexcept{
        if(!list||list->mNumberBuffers!=(split?channels:1))return 0;
        const unsigned per=split?1:channels,stride=per*sizeof(float);
        unsigned n=0;
        for(unsigned i=0;i<list->mNumberBuffers;++i){
            const auto& b=list->mBuffers[i];
            if(!b.mData||b.mNumberChannels!=per||b.mDataByteSize%stride||
               reinterpret_cast<std::uintptr_t>(b.mData)%alignof(float))return 0;
            const unsigned count=b.mDataByteSize/stride;
            if(!count||count>maximum||(i&&count!=n))return 0;
            n=count;
        }
        return n;
    }
    static bool distinct(const AudioBufferList& list)noexcept{
        for(unsigned i=0;i<list.mNumberBuffers;++i)for(unsigned j=0;j<i;++j){
            const auto& a=list.mBuffers[i];const auto& b=list.mBuffers[j];
            const auto x=reinterpret_cast<std::uintptr_t>(a.mData),y=reinterpret_cast<std::uintptr_t>(b.mData);
            if(x<=y?y-x<a.mDataByteSize:x-y<b.mDataByteSize)return false;
        }
        return true;
    }
    void silence(AudioBufferList* out)const noexcept{
        if(!out||out->mNumberBuffers>6)return;
        for(unsigned i=0;i<out->mNumberBuffers;++i){
            auto& b=out->mBuffers[i];
            if(b.mData&&b.mDataByteSize<=maximum*6*sizeof(float))std::memset(b.mData,0,b.mDataByteSize);
        }
    }
    bool reject(AudioBufferList* out)noexcept{
        silence(out);fault.store(true,std::memory_order_release);return false;
    }
public:
    bool prepare(const AudioStreamBasicDescription& in,const AudioStreamBasicDescription& out,
                 unsigned max_frames,const hifi::Config& config,const HiFiOutputPlan& plan,bool silent_diagnostic=false){
        if(maximum||!max_frames||max_frames>8192||
           (in.mChannelsPerFrame!=2&&in.mChannelsPerFrame!=plan.physical_channels)||
           !format(in,in.mChannelsPerFrame,plan.rate)||!format(out,plan.physical_channels,plan.rate)||
           !dsp.prepare(config,plan))return false;
        maximum=max_frames;outputs=plan.physical_channels;inputs=in.mChannelsPerFrame;ramp_frames=plan.rate/20;
        input_planar=planar(in);output_planar=planar(out);diagnostic_only=silent_diagnostic;return true;
    }
    void stop()noexcept{halted.store(true,std::memory_order_release);}
    bool failed()const noexcept{return fault.load(std::memory_order_acquire);}
    bool rejected_source()const noexcept{return source_rejected.load(std::memory_order_acquire);}
    std::uint64_t frames()const noexcept{return frames_.load(std::memory_order_acquire);}
    std::uint64_t signal_frames()const noexcept{return signal_frames_.load(std::memory_order_acquire);}
    bool submit_eq(const hifi::EqSettings& eq,std::uint64_t rev)noexcept{
        return !failed()&&!halted.load(std::memory_order_acquire)&&dsp.submit_eq(eq,rev);
    }
    std::uint64_t processed_revision()const noexcept{return dsp.processed_revision();}
    bool read_meter(hifi::MeterReading& reading)const noexcept{return dsp.read_meter(reading);}
    bool process(const AudioBufferList* in,AudioBufferList* out)noexcept{
        if(!maximum||failed()||halted.load(std::memory_order_acquire)){silence(out);return false;}
        const auto n=block_frames(in,inputs,input_planar);
        if(!n||block_frames(out,outputs,output_planar)!=n||
           !distinct(*in)||!distinct(*out))return reject(out);
        // Copy input first, even for interleaved PCM: HAL input/output ranges
        // may overlap. The engine always receives distinct owned buffers.
        if(input_planar){
            for(unsigned c=0;c<inputs;++c){
                const auto* channel=static_cast<const float*>(in->mBuffers[c].mData);
                for(unsigned i=0;i<n;++i)physical_source[i*inputs+c]=channel[i];
            }
        }else std::memcpy(physical_source.data(),in->mBuffers[0].mData,n*inputs*sizeof(float));
        if(!extract_stereo(std::span(physical_source).first(n*inputs),inputs,n,std::span(source).first(n*2))){
            source_rejected.store(true,std::memory_order_release);return reject(out);
        }
        silence(out);
        const auto samples=std::span(source).first(n*2);
        auto result=std::span(rendered).first(n*outputs);
        if(!std::all_of(samples.begin(),samples.end(),[](float v){return std::isfinite(v);})||
           !dsp.process(samples,result,n)||
           !std::all_of(result.begin(),result.end(),[](float v){return std::isfinite(v);}))return reject(out);
        if(halted.load(std::memory_order_acquire))return false;
        if(std::any_of(samples.begin(),samples.end(),[](float v){return std::abs(v)>0.00001f;}))signal_frames_.fetch_add(n,std::memory_order_relaxed);
        // Diagnostic generations are immutable and never copy DSP samples to HAL.
        if(diagnostic_only){frames_.fetch_add(n,std::memory_order_release);return true;}
        // Fade-in for the opt-in audible validation route. The DSP's linked
        // output protection remains upstream and is not bypassed.
        const auto offset=frames_.load(std::memory_order_relaxed);
        if(offset<ramp_frames)for(unsigned i=0;i<n;++i){
            const auto gain=static_cast<float>(std::min(1.,double(offset+i)/ramp_frames));
            for(unsigned c=0;c<outputs;++c)result[i*outputs+c]*=gain;
        }
        if(output_planar){
            for(unsigned ch=0;ch<outputs;++ch){
                auto* dest=static_cast<float*>(out->mBuffers[ch].mData);
                for(unsigned i=0;i<n;++i)dest[i]=result[i*outputs+ch];
            }
        }else std::memcpy(out->mBuffers[0].mData,result.data(),result.size_bytes());
        frames_.fetch_add(n,std::memory_order_release);return true;
    }
    static OSStatus io_proc(AudioDeviceID,const AudioTimeStamp*,const AudioBufferList* in,
        const AudioTimeStamp*,AudioBufferList* out,const AudioTimeStamp*,void* context)noexcept{
        if(!context)return kAudioHardwareIllegalOperationError;
        auto& self=*static_cast<HiFiHalRender*>(context);
        self.process(in,out);return noErr;
    }
};
}
