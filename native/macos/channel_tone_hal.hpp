#pragma once
#include <CoreAudio/CoreAudio.h>
#include "channel_tone.hpp"
#include <atomic>
#include <cstdint>
#include <cstring>
namespace ljeq::macos {
// Only the selected physical slot receives the generated tone. No tap,
// capture, device property changes, or automatic volume adjustment.
class ChannelToneHal {
    ChannelTone tone;
    unsigned channels=0,slot=0;
    bool planar=false;
    std::atomic<bool> halt{false},fault{false},finished{false};
    std::atomic<std::uint64_t> count{0};
    void silence(AudioBufferList* out)noexcept{
        if(!out||out->mNumberBuffers>6)return;
        for(unsigned i=0;i<out->mNumberBuffers;++i){
            auto& b=out->mBuffers[i];
            if(b.mData&&b.mDataByteSize<=8192*6*sizeof(float))std::memset(b.mData,0,b.mDataByteSize);
        }
    }
public:
    bool prepare(unsigned rate,unsigned n,unsigned selected,bool split,bool bass)noexcept{
        if(channels||!tone.prepare(rate,n,selected,bass))return false;
        channels=n;slot=selected;planar=split;return true;
    }
    void stop()noexcept{halt.store(true,std::memory_order_release);}
    bool failed()const noexcept{return fault.load(std::memory_order_acquire);}
    bool done()const noexcept{return finished.load(std::memory_order_acquire);}
    std::uint64_t frames()const noexcept{return count.load(std::memory_order_acquire);}
    void process(AudioBufferList* out)noexcept{
        silence(out);
        if(halt.load(std::memory_order_acquire)||failed()||done())return;
        if(!channels||!out||out->mNumberBuffers!=(planar?channels:1)){
            fault.store(true,std::memory_order_release);return;
        }
        unsigned n=0;const unsigned per=planar?1:channels,stride=per*sizeof(float);
        for(unsigned i=0;i<out->mNumberBuffers;++i){
            const auto& b=out->mBuffers[i];
            const unsigned f=b.mDataByteSize/stride;
            if(!b.mData||b.mNumberChannels!=per||b.mDataByteSize%stride||
               reinterpret_cast<std::uintptr_t>(b.mData)%alignof(float)||!f||f>8192||(i&&n!=f)){
                fault.store(true,std::memory_order_release);return;
            }
            n=f;
            for(unsigned j=0;j<i;++j){
                const auto& a=out->mBuffers[j];
                const auto x=reinterpret_cast<std::uintptr_t>(a.mData),y=reinterpret_cast<std::uintptr_t>(b.mData);
                if(x<=y?y-x<a.mDataByteSize:x-y<b.mDataByteSize){fault.store(true,std::memory_order_release);return;}
            }
        }
        auto* dst=static_cast<float*>(out->mBuffers[planar?slot:0].mData);
        for(unsigned i=0;i<n;++i){
            if(halt.load(std::memory_order_relaxed))break;
            dst[planar?i:i*channels+slot]=tone.next();
        }
        count.store(tone.emitted_frames(),std::memory_order_release);
        if(tone.done())finished.store(true,std::memory_order_release);
    }
    static OSStatus io_proc(AudioDeviceID,const AudioTimeStamp*,const AudioBufferList*,const AudioTimeStamp*,AudioBufferList* out,const AudioTimeStamp*,void* context)noexcept{
        if(!context)return kAudioHardwareIllegalOperationError;
        static_cast<ChannelToneHal*>(context)->process(out);return noErr;
    }
};
}
