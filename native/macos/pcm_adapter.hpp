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
           !std::isfinite(f.mSampleRate)||f.mSampleRate<44100||f.mSampleRate>192000||std::floor(f.mSampleRate)!=f.mSampleRate||
           !maxFrames||maxFrames>LJEQ_MAX_BLOCK_FRAMES)return LJEQ_INVALID;
        try{scratch.resize(size_t(maxFrames)*f.mChannelsPerFrame);}catch(...){return LJEQ_NO_MEMORY;}
        auto rc=effect.lock(static_cast<uint32_t>(f.mSampleRate),f.mChannelsPerFrame,maxFrames,s);
        if(rc!=LJEQ_OK)return rc;
        rc=effect.enable_latest_control();
        if(rc!=LJEQ_OK){effect.unlock();return rc;}
        channels=f.mChannelsPerFrame;maximum=maxFrames;planar=split;
        return LJEQ_OK;
    }
    int32_t submit(const ljeq_settings_v1& s,uint64_t revision)noexcept{return effect.submit(s,revision);}
    int32_t submit_split(uint32_t domain,const ljeq_settings_v1& first,const ljeq_settings_v1& second,uint64_t revision)noexcept{return effect.submit_split(domain,first,second,revision);}
    int32_t processed_revision(uint64_t& revision)const noexcept{return effect.processed_revision(revision);}
    int32_t meter(ljeq_meter_v1& out)noexcept{return effect.meter(out);}
    // Quiescent configuration only, before playback starts.
    int32_t configure_peak_guard(double ceiling,double release)noexcept{return effect.configure_intersample(ceiling,release);}
    int32_t configure_dynamic(unsigned slot,const ljeq_dynamic_band_v1& band)noexcept{return effect.configure_dynamic_band(slot,band);}
    int32_t latency_frames(uint32_t& frames)const noexcept{return effect.latency_frames(frames);}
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
