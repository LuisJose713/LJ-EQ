#pragma once
#include <CoreAudio/CoreAudio.h>
#include <ljeq/direct_effect.hpp>
#include <vector>
#include <cmath>
namespace ljeq::macos {
// Host-owned, preallocated adapter for native Float32 PCM. No device writes.
// One render consumer and one settings producer; configure/stop while quiescent.
class PcmAdapter {
    DirectEffect effect;
    std::vector<float> scratch;
    UInt32 channels=0,maximum=0;
    bool planar=false;
    bool valid(const AudioBufferList& b,UInt32 frames) const noexcept {
        if(b.mNumberBuffers!=(planar?channels:1))return false;
        const auto count=planar?1:channels;
        for(UInt32 i=0;i<b.mNumberBuffers;++i){
            const auto& v=b.mBuffers[i];
            if(v.mNumberChannels!=count||v.mDataByteSize<frames*count*sizeof(float)||
               (frames&&(!v.mData||reinterpret_cast<uintptr_t>(v.mData)%alignof(float))))return false;
        }
        return true;
    }
public:
    int32_t prepare(const AudioStreamBasicDescription& f,UInt32 maxFrames,const ljeq_settings_v1& s){
        if(channels)return LJEQ_BUSY;
        const auto flags=kAudioFormatFlagsNativeFloatPacked;
        const bool split=(f.mFormatFlags&kAudioFormatFlagIsNonInterleaved)!=0;
        if(f.mFormatID!=kAudioFormatLinearPCM||f.mFormatFlags!=(flags|(split?kAudioFormatFlagIsNonInterleaved:0))||
           f.mBitsPerChannel!=32||f.mFramesPerPacket!=1||f.mChannelsPerFrame<1||f.mChannelsPerFrame>2||
           f.mBytesPerFrame!=sizeof(float)*(split?1:f.mChannelsPerFrame)||f.mBytesPerPacket!=f.mBytesPerFrame||
           !std::isfinite(f.mSampleRate)||f.mSampleRate<8000||f.mSampleRate>384000||std::floor(f.mSampleRate)!=f.mSampleRate||
           !maxFrames||maxFrames>LJEQ_MAX_BLOCK_FRAMES)return LJEQ_INVALID;
        try{scratch.resize(size_t(maxFrames)*f.mChannelsPerFrame);}catch(...){return LJEQ_NO_MEMORY;}
        auto rc=effect.lock(static_cast<uint32_t>(f.mSampleRate),f.mChannelsPerFrame,maxFrames,s);
        if(rc==LJEQ_OK){channels=f.mChannelsPerFrame;maximum=maxFrames;planar=split;}
        return rc;
    }
    int32_t submit(const ljeq_settings_v1& s,uint64_t revision)noexcept{return effect.submit(s,revision);}
    int32_t process(const AudioBufferList& in,AudioBufferList& out,UInt32 frames)noexcept{
        if(!channels||frames>maximum||!valid(out,frames))return LJEQ_INVALID;
        if(!frames)return LJEQ_OK;
        if(!valid(in,frames)){
            for(UInt32 i=0;i<out.mNumberBuffers;++i)std::fill_n(static_cast<float*>(out.mBuffers[i].mData),frames*(planar?1:channels),0.f);
            return LJEQ_INVALID;
        }
        const auto n=size_t(frames)*channels;
        if(!planar)return effect.process({static_cast<const float*>(in.mBuffers[0].mData),n},{static_cast<float*>(out.mBuffers[0].mData),n},frames).status;
        for(UInt32 c=0;c<channels;++c)for(UInt32 i=0;i<frames;++i)scratch[i*channels+c]=static_cast<const float*>(in.mBuffers[c].mData)[i];
        auto pcm=std::span(scratch).first(n);
        auto rc=effect.process(pcm,pcm,frames).status;
        for(UInt32 c=0;c<channels;++c)for(UInt32 i=0;i<frames;++i)static_cast<float*>(out.mBuffers[c].mData)[i]=scratch[i*channels+c];
        return rc;
    }
    void stop()noexcept{effect.unlock();channels=maximum=0;scratch.clear();}
};
}
