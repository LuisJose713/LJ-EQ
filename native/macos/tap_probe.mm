// Explicit, unmuted, private system audio diagnostic. No playback or files.
#import <Foundation/Foundation.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreAudio/CATapDescription.h>
#include <ljeq/direct_effect.hpp>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>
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
    ljeq::DirectEffect dsp;
    std::vector<float> output;
    UInt32 channels=0,maximum=0;
    std::atomic<uint64_t> blocks{0},frames{0},invalid{0},signal{0};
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
        const auto result=self.dsp.process({static_cast<const float*>(buf.mData),samples},
            std::span(self.output).first(samples),static_cast<uint32_t>(n));
        if(result.status<0){++self.invalid;return noErr;}
        ++self.blocks;self.frames.fetch_add(n,std::memory_order_relaxed);
        if(!result.silent)++self.signal;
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
    ~Route(){
        if(started&&AudioDeviceStop(aggregate,proc)!=noErr)
            std::cerr<<"HAL stop failed; process exit will terminate private diagnostic.\n";
        bool detached=true;
        if(proc&&AudioDeviceDestroyIOProcID(aggregate,proc)!=noErr)detached=false;
        if(aggregate!=kAudioObjectUnknown&&AudioHardwareDestroyAggregateDevice(aggregate)!=noErr)
            std::cerr<<"Private aggregate cleanup failed.\n";
        if(tap!=kAudioObjectUnknown&&AudioHardwareDestroyProcessTap(tap)!=noErr)
            std::cerr<<"Private tap cleanup failed.\n";
        if(!detached){(void)capture.release();std::cerr<<"Callback cleanup failed; retaining context until exit.\n";}
    }
};
int error(const char* step,OSStatus status){
    std::cerr<<step<<" failed: "<<status<<". Original playback was not muted.\n";return 1;
}
int run(){
    Route route;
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
    capture.output.resize(size_t(capture.maximum)*capture.channels);
    ljeq_settings_v1 settings{};
    if(ljeq_defaults(&settings,sizeof(settings))!=LJEQ_OK)return 1;
    settings.preamp_db=-6;
    if(capture.dsp.lock(static_cast<uint32_t>(format.mSampleRate),capture.channels,capture.maximum,settings)!=LJEQ_OK)return 1;
    status=AudioDeviceCreateIOProcID(route.aggregate,&Capture::callback,&capture,&route.proc);
    if(status!=noErr||!route.proc)return error("Create diagnostic callback",status);
    status=AudioDeviceStart(route.aggregate,route.proc);
    if(status!=noErr)return error("Start diagnostic (check system audio permission)",status);
    route.started=true;
    std::this_thread::sleep_for(std::chrono::seconds(5));
    status=AudioDeviceStop(route.aggregate,route.proc);
    if(status!=noErr)return error("Stop diagnostic",status);
    route.started=false;
    std::cout<<"DSP blocks: "<<capture.blocks.load()<<", frames: "<<capture.frames.load()
        <<", non-silent blocks: "<<capture.signal.load()<<", rejected blocks: "<<capture.invalid.load()<<"\n";
    if(!capture.signal.load()||capture.invalid.load()){
        std::cerr<<"No valid non-silent result or incompatible blocks; verify permission and audio.\n";return 1;
    }
    std::cout<<"Captured PCM processed in memory. No replay, no recording, no system-wide EQ claim.\n";
    return 0;
}
}
int main(int argc,char** argv){
    if(argc!=2||std::string_view(argv[1])!="--capture"){
        std::cout<<"Explicit --capture required. Plays original audio normally, captures in RAM for 5 seconds.\n";return 0;
    }
    @autoreleasepool {
        if(@available(macOS 14.2,*)){try{return run();}catch(...){std::cerr<<"Diagnostic setup failed.\n";return 1;}}
        std::cerr<<"Requires macOS 14.2 or later.\n";return 1;
    }
}
