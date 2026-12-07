// Explicit, unmuted, private system audio diagnostic. No playback or files.
#import <Foundation/Foundation.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreAudio/CATapDescription.h>
#include "playback_pipeline.hpp"
#include "tap_health.hpp"
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <thread>
#include <array>
#include <unistd.h>

namespace {
template<class T> OSStatus read(AudioObjectID id,AudioObjectPropertySelector selector,T& value,
                              UInt32 qualifierSize=0,const void* qualifier=nullptr){
    AudioObjectPropertyAddress address{selector,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
    UInt32 bytes=sizeof(T);
    const auto status=AudioObjectGetPropertyData(id,&address,qualifierSize,qualifier,&bytes,&value);
    return status==noErr&&bytes!=sizeof(T)?kAudioHardwareBadPropertySizeError:status;
}
struct Capture {
    // Same-callback in-memory loop only. No physical render stream. Prime
    // one frame because this diagnostic consumes each captured block itself.
    using Mono=ljeq::macos::PlaybackPipeline<1,16384,1,LJEQ_MAX_BLOCK_FRAMES>;
    using Stereo=ljeq::macos::PlaybackPipeline<2,16384,1,LJEQ_MAX_BLOCK_FRAMES>;
    std::unique_ptr<Mono> mono;
    std::unique_ptr<Stereo> stereo;
    std::array<float,LJEQ_MAX_BLOCK_FRAMES*2> output{};
    UInt32 channels=0,maximum=0;
    std::atomic<uint64_t> blocks{0},frames{0},invalid{0},signal{0},verified{0};
    bool prepare(UInt32 rate,const ljeq_settings_v1& settings){
        if(channels==1){mono=std::make_unique<Mono>();return mono->prepare(rate,settings)==LJEQ_OK;}
        if(channels==2){stereo=std::make_unique<Stereo>();return stereo->prepare(rate,settings)==LJEQ_OK;}
        return false;
    }
    bool process(std::span<const float> input,std::span<float> result,UInt32 n) noexcept {
        if(mono)return mono->capture(input,n)&&mono->render(result,n);
        if(stereo)return stereo->capture(input,n)&&stereo->render(result,n);
        return false;
    }
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    static OSStatus callback(AudioDeviceID,const AudioTimeStamp*,const AudioBufferList* input,
        const AudioTimeStamp*,AudioBufferList*,const AudioTimeStamp*,void* opaque) noexcept {
        auto& self=*static_cast<Capture*>(opaque);
        if(!input||input->mNumberBuffers!=1){++self.invalid;return noErr;}
        const auto& buf=input->mBuffers[0];
        const auto stride=self.channels*sizeof(float);
        if(!buf.mData||buf.mNumberChannels!=self.channels||buf.mDataByteSize%stride||
            reinterpret_cast<uintptr_t>(buf.mData)%alignof(float)){++self.invalid;return noErr;}
        const auto n=buf.mDataByteSize/stride;
        if(!n||n>self.maximum){++self.invalid;return noErr;}
        const auto samples=size_t(n)*self.channels;
        const std::span<const float> source(static_cast<const float*>(buf.mData),samples);
        auto result=std::span(self.output).first(samples);
        if(!self.process(source,result,n)){++self.invalid;return noErr;}
        // Confirm the actual diagnostic signal traversed the DSP and FIFO.
        // No logging, file writes or allocation inside the callback.
        constexpr float expected_gain=0.5011872336f; // -6 dB
        bool nonzero=false,verified=true;
        for(size_t i=0;i<samples;++i){
            const float expected=source[i]*expected_gain;
            if(!std::isfinite(expected)||!std::isfinite(result[i])||
                std::abs(result[i]-expected)>0.0001f+0.001f*std::abs(expected))verified=false;
            nonzero=nonzero||std::abs(expected)>0.00001f;
        }
        ++self.blocks;self.frames.fetch_add(n,std::memory_order_relaxed);
        if(nonzero){++self.signal;if(verified)++self.verified;}
        if(!verified)++self.invalid;
        return noErr;
    }
};
struct Route {
    AudioObjectID tap=kAudioObjectUnknown,aggregate=kAudioObjectUnknown;
    AudioDeviceIOProcID proc=nullptr;
    bool started=false;
    std::unique_ptr<Capture> capture;
    // No mutation of a physical endpoint. Keep callback memory alive if HAL
    // refuses to remove an active callback, until this diagnostic process exits.
    bool cleanup_attempted=false,cleanup_ok=false;
    bool close() noexcept {
        if(cleanup_attempted)return cleanup_ok;
        cleanup_attempted=true;
        bool ok=true;
        if(started){if(AudioDeviceStop(aggregate,proc)!=noErr)ok=false;else started=false;}
        bool detached=true;
        if(proc&&AudioDeviceDestroyIOProcID(aggregate,proc)!=noErr){detached=false;ok=false;}
        if(aggregate!=kAudioObjectUnknown&&AudioHardwareDestroyAggregateDevice(aggregate)!=noErr)ok=false;
        if(tap!=kAudioObjectUnknown&&AudioHardwareDestroyProcessTap(tap)!=noErr)ok=false;
        if(!detached){(void)capture.release();std::cerr<<"Callback cleanup failed; retaining context until exit.\n";}
        cleanup_ok=ok;
        if(!ok)std::cerr<<"HAL cleanup incomplete; automatic restart blocked.\n";
        return ok;
    }
    ~Route(){close();}
};
int error(const char* step,OSStatus status){
    std::cerr<<step<<" failed: "<<status<<". Original playback was not muted.\n";return 1;
}
int run(unsigned attempt){
    Route route;
    AudioDeviceID original=kAudioObjectUnknown;
    if(read(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,original)!=noErr||
       original==kAudioObjectUnknown)return error("Inspect default output",kAudioHardwareBadDeviceError);
    Float64 original_rate=0;
    if(read(original,kAudioDevicePropertyNominalSampleRate,original_rate)!=noErr||
       !std::isfinite(original_rate)||original_rate<=0)return error("Inspect default output rate",kAudioHardwareBadDeviceError);
    const pid_t pid=getpid();
    AudioObjectID own=kAudioObjectUnknown;
    auto status=read(kAudioObjectSystemObject,kAudioHardwarePropertyTranslatePIDToProcessObject,own,sizeof(pid),&pid);
    if(status!=noErr||own==kAudioObjectUnknown)return error("Resolve own audio process",status);
    CATapDescription* desc=[[CATapDescription alloc] initStereoGlobalTapButExcludeProcesses:@[@(own)]];
    if(!desc)return 1;
    desc.name=@"LJ-EQ unmuted diagnostic";desc.privateTap=YES;
    desc.muteBehavior=CATapUnmuted;
    status=AudioHardwareCreateProcessTap(desc,&route.tap);
    if(status!=noErr||route.tap==kAudioObjectUnknown)return error("Create private tap",status);
    AudioStreamBasicDescription format{};
    status=read(route.tap,kAudioTapPropertyFormat,format);
    if(status!=noErr)return error("Read tap format",status);
    if(format.mFormatID!=kAudioFormatLinearPCM||format.mFormatFlags!=kAudioFormatFlagsNativeFloatPacked||
        format.mChannelsPerFrame<1||format.mChannelsPerFrame>2||format.mBitsPerChannel!=32||
        format.mBytesPerFrame!=format.mChannelsPerFrame*sizeof(float)||format.mFramesPerPacket!=1||
        format.mBytesPerPacket!=format.mBytesPerFrame||!std::isfinite(format.mSampleRate)||
        format.mSampleRate<44100||format.mSampleRate>192000||std::floor(format.mSampleRate)!=format.mSampleRate){
        std::cerr<<"Unsupported diagnostic PCM format; no conversion attempted.\n";return 1;
    }
    CFStringRef tapUid=nullptr;
    status=read(route.tap,kAudioTapPropertyUID,tapUid);
    if(status!=noErr||!tapUid)return error("Read tap UID",status);
    NSString* uid=CFBridgingRelease(tapUid);
    NSDictionary* config=@{
        @kAudioAggregateDeviceNameKey: @"LJ-EQ private diagnostic",
        @kAudioAggregateDeviceUIDKey: [[NSUUID UUID] UUIDString],
        @kAudioAggregateDeviceIsPrivateKey: @YES,
        @kAudioAggregateDeviceTapListKey: @[@{@kAudioSubTapUIDKey:uid}],
        @kAudioAggregateDeviceTapAutoStartKey: @YES
    };
    status=AudioHardwareCreateAggregateDevice((__bridge CFDictionaryRef)config,&route.aggregate);
    if(status!=noErr||route.aggregate==kAudioObjectUnknown)return error("Create private aggregate",status);
    UInt32 block=0;
    status=read(route.aggregate,kAudioDevicePropertyBufferFrameSize,block);
    if(status!=noErr||!block||block>LJEQ_MAX_BLOCK_FRAMES)return error("Inspect aggregate block size",status);
    route.capture=std::make_unique<Capture>();
    auto& capture=*route.capture;
    capture.channels=format.mChannelsPerFrame;capture.maximum=LJEQ_MAX_BLOCK_FRAMES;
    ljeq_settings_v1 settings{};
    if(ljeq_defaults(&settings,sizeof(settings))!=LJEQ_OK)return 1;
    settings.preamp_db=-6;
    if(!capture.prepare(static_cast<uint32_t>(format.mSampleRate),settings))return 1;
    status=AudioDeviceCreateIOProcID(route.aggregate,&Capture::callback,&capture,&route.proc);
    if(status!=noErr||!route.proc)return error("Create diagnostic callback",status);
    status=AudioDeviceStart(route.aggregate,route.proc);
    if(status!=noErr)return error("Start diagnostic (check system audio permission)",status);
    route.started=true;
    using Clock=std::chrono::steady_clock;
    using namespace ljeq::macos;
    const auto start=Clock::now();
    TapHealth health(0);TapFault fault=TapFault::none;
    while(Clock::now()-start<std::chrono::seconds(5)){
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        AudioDeviceID current=kAudioObjectUnknown;Float64 rate=0;
        const bool same=read(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,current)==noErr&&
            current==original&&read(current,kAudioDevicePropertyNominalSampleRate,rate)==noErr&&rate==original_rate;
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count();
        fault=health.observe(static_cast<uint64_t>(elapsed),capture.frames.load(),capture.invalid.load()!=0,same);
        if(fault!=TapFault::none)break;
    }
    // Stop and detach before any retry; never reuse a failed DSP/FIFO.
    status=AudioDeviceStop(route.aggregate,route.proc);
    if(status!=noErr){route.close();return error("Stop diagnostic",status);}
    route.started=false;
    if(fault!=TapFault::none){
        std::cerr<<"Tap health fault "<<static_cast<unsigned>(fault)<<"; original playback remains unmuted.\n";
        return retry_tap(fault,route.close(),attempt)?2:1;
    }
    std::cout<<"DSP blocks: "<<capture.blocks.load()<<", frames: "<<capture.frames.load()
        <<", non-silent blocks: "<<capture.signal.load()<<", verified -6 dB blocks: "<<capture.verified.load()
        <<", rejected blocks: "<<capture.invalid.load()<<"\n";
    if(!capture.signal.load()||capture.verified.load()!=capture.signal.load()||capture.invalid.load()){
        std::cerr<<"No valid non-silent result or incompatible blocks; verify permission and audio.\n";return 1;
    }
    if(!route.close())return 1;
    std::cout<<"Captured PCM processed and checked through DSP and render FIFO in memory. No replay, no recording, no system-wide EQ claim.\n";
    return 0;
}
}
int main(int argc,char** argv){
    if(argc!=2||std::string_view(argv[1])!="--capture"){
        std::cout<<"Explicit --capture required. Plays original audio normally, captures in RAM for 5 seconds.\n";return 0;
    }
    @autoreleasepool {
        if(@available(macOS 14.2,*)){
            try{
                for(unsigned attempt=1;attempt<=3;++attempt){
                    const auto result=run(attempt);
                    if(result!=2)return result;
                    std::cerr<<"Rebuilding private tap after recoverable fault, attempt "<<attempt+1<<" of 3.\n";
                    std::this_thread::sleep_for(std::chrono::milliseconds(500u<<attempt));
                }
            }catch(...){std::cerr<<"Diagnostic setup failed.\n";}
            return 1;
        }
        std::cerr<<"Requires macOS 14.2 or later.\n";return 1;
    }
}
