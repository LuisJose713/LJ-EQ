// Explicit private tap diagnostics; bounded audible test only after silent preflight. No files.
#import <Foundation/Foundation.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreAudio/CATapDescription.h>
#import <CoreAudio/AudioHardwareTapping.h>
#include "playback_pipeline.hpp"
#include "tap_health.hpp"
#include "continuous_recovery.hpp"
#include "output_identity.hpp"
#include "hifi_hal_render.hpp"
#include "channel_tone_hal.hpp"
#include <ljeq/hifi_profile.hpp>
#include "stereo_layout.hpp"
#include "live_profile_mailbox.hpp"
#include "studio_route.h"
#include "output_guard.hpp"
#include <ljeq/band_audition.hpp>
#include <optional>
#include "display_spectrum.hpp"
#include "output_metrics.hpp"
#include <ljeq/spectrum_tap.hpp>
#include <mutex>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <thread>
#include <array>
#include <cstring>
#include <string_view>
#include <string>
#include <algorithm>
#include <unistd.h>

namespace {
struct LiveControl {
    ljeq::macos::LiveProfileMailbox profiles;
    std::atomic<bool> stop{false};
    std::shared_ptr<std::atomic<bool>> analysis_enabled=std::make_shared<std::atomic<bool>>(true);
    std::atomic<uint32_t> state{1};
    std::atomic<uint64_t> processed{0},frames{0},limited_samples{0};
    std::atomic<uint32_t> rate{0},failure{0},remaining{0};
    unsigned duration=30;
    bool reconnect_same_device=false;
    std::atomic<unsigned> recoveries{0};
    bool hifi_check=false,hifi_continuous=false;
    std::atomic<bool> hifi_edit_ready{false};
    std::mutex hifi_edit_mutex;
    std::optional<ljeq::hifi::Config> hifi_initial,hifi_latest;
    uint64_t hifi_revision=0;
    std::optional<ljeq_band_v1> solo;
    std::mutex analysis_mutex;
    ljeq::macos::DisplaySpectrum display{};
    uint64_t spectrum_frame=0,spectrum_dropped=0,spectrum_gaps=0;
    ljeq::macos::OutputMetrics::Reading metrics{};
    ljeq::hifi::MeterReading hifi_meter{};
    std::string checked_identity; // immutable after successful worker completion
};
std::atomic<bool> route_busy{false},route_poisoned{false},shutdown_requested{false};
template<class T> OSStatus read(AudioObjectID id,AudioObjectPropertySelector selector,T& value,
                              UInt32 qualifierSize=0,const void* qualifier=nullptr,
                              AudioObjectPropertyScope scope=kAudioObjectPropertyScopeGlobal){
    AudioObjectPropertyAddress address{selector,scope,kAudioObjectPropertyElementMain};
    UInt32 bytes=sizeof(T);
    const auto status=AudioObjectGetPropertyData(id,&address,qualifierSize,qualifier,&bytes,&value);
    return status==noErr&&bytes!=sizeof(T)?kAudioHardwareBadPropertySizeError:status;
}
bool single_stream(AudioObjectID device,AudioObjectPropertyScope scope,AudioStreamID& stream){
    AudioObjectPropertyAddress address{kAudioDevicePropertyStreams,scope,kAudioObjectPropertyElementMain};
    UInt32 size=0;
    if(AudioObjectGetPropertyDataSize(device,&address,0,nullptr,&size)!=noErr||size!=sizeof(stream))return false;
    return AudioObjectGetPropertyData(device,&address,0,nullptr,&size,&stream)==noErr&&
        size==sizeof(stream)&&stream!=kAudioObjectUnknown;
}
bool no_input_streams(AudioObjectID device){
    AudioObjectPropertyAddress address{kAudioDevicePropertyStreams,kAudioDevicePropertyScopeInput,kAudioObjectPropertyElementMain};
    UInt32 size=0;
    return AudioObjectGetPropertyDataSize(device,&address,0,nullptr,&size)==noErr&&size==0;
}
bool planar_format(const AudioStreamBasicDescription& f) noexcept {
    return (f.mFormatFlags&kAudioFormatFlagIsNonInterleaved)!=0;
}
bool float_pcm(const AudioStreamBasicDescription& f,unsigned maximum_channels=2) noexcept {
    const auto flags=kAudioFormatFlagsNativeFloatPacked|(planar_format(f)?kAudioFormatFlagIsNonInterleaved:0);
    return f.mFormatID==kAudioFormatLinearPCM&&f.mFormatFlags==flags&&
        f.mChannelsPerFrame>=1&&f.mChannelsPerFrame<=maximum_channels&&f.mBitsPerChannel==32&&
        f.mBytesPerFrame==sizeof(float)*(planar_format(f)?1:f.mChannelsPerFrame)&&
        f.mFramesPerPacket==1&&f.mBytesPerPacket==f.mBytesPerFrame&&
        std::isfinite(f.mSampleRate)&&f.mSampleRate>=44100&&f.mSampleRate<=192000&&
        std::floor(f.mSampleRate)==f.mSampleRate;
}
bool float_stereo(const AudioStreamBasicDescription& f,double rate) noexcept {
    return float_pcm(f)&&f.mChannelsPerFrame==2&&f.mSampleRate==rate;
}
// Validate exact per-buffer frame counts before accessing sample memory.
UInt32 pcm_frames(const AudioBufferList* list,UInt32 channels,bool planar,UInt32 maximum) noexcept {
    if(!list||!channels||channels>2||list->mNumberBuffers!=(planar?channels:1))return 0;
    const UInt32 per=planar?1:channels,stride=per*sizeof(float);
    UInt32 frames=0;
    for(UInt32 i=0;i<list->mNumberBuffers;++i){
        const auto& b=list->mBuffers[i];
        if(!b.mData||b.mNumberChannels!=per||b.mDataByteSize%stride||
           reinterpret_cast<uintptr_t>(b.mData)%alignof(float))return 0;
        const UInt32 n=b.mDataByteSize/stride;
        if(!n||n>maximum||(i&&n!=frames))return 0;
        frames=n;
    }
    return frames;
}
struct Capture {
    // Same-callback in-memory loop only. No physical render stream. Prime
    // one frame because this diagnostic consumes each captured block itself.
    using Mono=ljeq::macos::PlaybackPipeline<1,16384,1,LJEQ_MAX_BLOCK_FRAMES>;
    using Stereo=ljeq::macos::PlaybackPipeline<2,16384,1,LJEQ_MAX_BLOCK_FRAMES>;
    std::unique_ptr<Mono> mono;
    std::unique_ptr<Stereo> stereo;
    std::optional<ljeq::StereoAudition> solo;
    std::array<float,LJEQ_MAX_BLOCK_FRAMES*2> output{},input_scratch{};
    UInt32 channels=0,maximum=0;
    bool input_planar=false,output_planar=false;
    bool output_check=false,audible=false,live_profile=false; // immutable once callback starts
    std::atomic<bool> halt{false};
    std::shared_ptr<std::atomic<bool>> analysis_enabled; // survives failed callback detach
    ljeq::macos::OutputGuard output_guard;
    std::unique_ptr<ljeq::SpectrumTap> analyzer;
    std::unique_ptr<ljeq::macos::OutputMetrics> metrics;
    std::atomic<uint64_t> blocks{0},frames{0},invalid{0},signal{0},verified{0},rendered{0},limited_samples{0};
    bool prepare(UInt32 rate,const ljeq_settings_v1& settings,const ljeq_band_v1* audition=nullptr){
        if(audible&&!output_guard.prepare(rate))return false;
        if(live_profile){
            // Analysis is optional: an unsupported loudness hop must not
            // prevent otherwise compatible PCM from reaching the DSP.
            analyzer=std::make_unique<ljeq::SpectrumTap>();if(!analyzer->configure(rate,8192,2))analyzer.reset();
            metrics=std::make_unique<ljeq::macos::OutputMetrics>();if(!metrics->configure(rate))metrics.reset();
        }
        if(audition){if(channels!=2)return false;solo.emplace();return solo->prepare(*audition,rate);}
        if(channels==1){mono=std::make_unique<Mono>();return mono->prepare(rate,settings)==LJEQ_OK;}
        if(channels==2){stereo=std::make_unique<Stereo>();return stereo->prepare(rate,settings)==LJEQ_OK;}
        return false;
    }
    bool process(std::span<const float> input,std::span<float> result,UInt32 n) noexcept {
        if(solo)return solo->process(input,result);
        if(mono)return mono->capture(input,n)&&mono->render(result,n);
        if(stereo)return stereo->capture(input,n)&&stereo->render(result,n);
        return false;
    }
    bool configure_dynamic(const ljeq::AdvancedProfile& p,unsigned rate)noexcept{
        return stereo&&stereo->configure_dynamic(p.dynamic,rate)==LJEQ_OK;
    }
    bool apply_profile(const ljeq::AdvancedProfile& p,uint64_t rev)noexcept{
        if(!stereo)return false;
        const auto rc=p.domain?stereo->submit_split(p.domain,p.first,p.second,rev):stereo->submit(p.first,rev);
        return rc==LJEQ_OK;
    }
    uint64_t processed_revision()const noexcept{
        if(solo)return frames.load(std::memory_order_acquire)?1:0;
        uint64_t rev=0;
        if(stereo&&stereo->processed_revision(rev)==LJEQ_OK)return rev;
        return 0;
    }
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    static OSStatus callback(AudioDeviceID,const AudioTimeStamp*,const AudioBufferList* input,
        const AudioTimeStamp*,AudioBufferList* output,const AudioTimeStamp*,void* opaque) noexcept {
        if(!opaque)return kAudioHardwareIllegalOperationError;
        auto& self=*static_cast<Capture*>(opaque);
        // Validate same-direction buffers before accessing PCM. Input and
        // output may overlap: preserve the entire source before clearing HAL.
        auto silence=[&]()noexcept{
            if(!self.output_check||!output||output->mNumberBuffers>2)return;
            for(UInt32 i=0;i<output->mNumberBuffers;++i){
                auto& b=output->mBuffers[i];
                if(b.mData&&b.mDataByteSize<=self.maximum*2*sizeof(float))
                    std::memset(b.mData,0,b.mDataByteSize);
            }
        };
        auto reject=[&]()noexcept{silence();++self.invalid;return noErr;};
        auto distinct=[](const AudioBufferList* list)noexcept{
            if(!list||list->mNumberBuffers>2)return false;
            if(list->mNumberBuffers<2)return true;
            const auto& a=list->mBuffers[0];const auto& b=list->mBuffers[1];
            const auto x=reinterpret_cast<uintptr_t>(a.mData),y=reinterpret_cast<uintptr_t>(b.mData);
            return x<=y?y-x>=a.mDataByteSize:x-y>=b.mDataByteSize;
        };
        if(self.halt.load(std::memory_order_acquire)||self.invalid.load(std::memory_order_relaxed)){
            silence();return noErr;
        }
        const auto n=pcm_frames(input,self.channels,self.input_planar,self.maximum);
        if(!n||!distinct(input))return reject();
        if(self.output_check&&(pcm_frames(output,2,self.output_planar,self.maximum)!=n||!distinct(output)))return reject();
        const auto samples=size_t(n)*self.channels;
        auto packed=std::span(self.input_scratch).first(samples);
        if(self.input_planar&&self.channels==2){
            if(!ljeq::macos::pack_stereo({static_cast<const float*>(input->mBuffers[0].mData),n},
                {static_cast<const float*>(input->mBuffers[1].mData),n},packed))return reject();
        }else std::memcpy(packed.data(),input->mBuffers[0].mData,samples*sizeof(float));
        std::span<const float> source=packed;
        silence();
        if(self.halt.load(std::memory_order_acquire))return noErr;
        auto result=std::span(self.output).first(samples);
        if(!self.process(source,result,n)){++self.invalid;return noErr;}
        // Confirm the actual diagnostic signal traversed the DSP and FIFO.
        // No logging, file writes or allocation inside the callback.
        constexpr float expected_gain=0.5011872336f; // -6 dB
        bool nonzero=false,verified=true;
        for(size_t i=0;i<samples;++i){
            const float expected=source[i]*expected_gain;
            if(!std::isfinite(expected)||!std::isfinite(result[i])||
                (!self.live_profile&&std::abs(result[i]-expected)>0.0001f+0.001f*std::abs(expected)))verified=false;
            nonzero=nonzero||std::abs(expected)>0.00001f;
        }
        ++self.blocks;self.frames.fetch_add(n,std::memory_order_relaxed);
        if(nonzero){++self.signal;if(verified)++self.verified;}
        if(!verified)++self.invalid;
        if(self.output_check&&verified){
            if(self.audible&&!self.halt.load(std::memory_order_acquire)){
                // Linked gain reduction preserves the stereo image. The
                // guard operates only on this laboratory playback path.
                uint64_t limited=0;
                if(!self.output_guard.process(result,result,limited)){++self.invalid;return noErr;}
                if(self.output_planar){
                    if(!ljeq::macos::unpack_stereo(result,{static_cast<float*>(output->mBuffers[0].mData),n},
                        {static_cast<float*>(output->mBuffers[1].mData),n})){++self.invalid;return noErr;}
                }else std::memcpy(output->mBuffers[0].mData,result.data(),samples*sizeof(float));
                if(limited)self.limited_samples.fetch_add(limited,std::memory_order_relaxed);
                // Actual post-protection interleaved PCM for analysis.
                const bool measure=!self.analysis_enabled||self.analysis_enabled->load(std::memory_order_acquire);
                if(self.analyzer){if(measure)self.analyzer->push(result,n);else self.analyzer->skip(n);}
                if(self.metrics){if(measure)self.metrics->push(result,n);else self.metrics->skip(n);}
            }
            self.rendered.fetch_add(n,std::memory_order_relaxed);
        }
        return noErr;
    }
};
struct Route {
    AudioObjectID tap=kAudioObjectUnknown,aggregate=kAudioObjectUnknown;
    AudioDeviceIOProcID proc=nullptr;
    bool started=false;
    std::unique_ptr<Capture> capture;
    std::unique_ptr<ljeq::macos::HiFiHalRender> hifi_capture;
    // No mutation of a physical endpoint. Keep callback memory alive if HAL
    // refuses to remove an active callback, until this diagnostic process exits.
    bool cleanup_attempted=false,cleanup_ok=false;
    bool close() noexcept {
        if(cleanup_attempted)return cleanup_ok;
        cleanup_attempted=true;
        if(capture)capture->halt.store(true,std::memory_order_release);
        if(hifi_capture)hifi_capture->stop();
        bool ok=true;
        if(started){if(AudioDeviceStop(aggregate,proc)!=noErr)ok=false;else started=false;}
        bool detached=true;
        if(proc&&AudioDeviceDestroyIOProcID(aggregate,proc)!=noErr){detached=false;ok=false;}
        if(aggregate!=kAudioObjectUnknown&&AudioHardwareDestroyAggregateDevice(aggregate)!=noErr)ok=false;
        if(tap!=kAudioObjectUnknown&&AudioHardwareDestroyProcessTap(tap)!=noErr)ok=false;
        if(!detached){(void)capture.release();(void)hifi_capture.release();std::cerr<<"Callback cleanup failed; retaining context until exit.\n";}
        cleanup_ok=ok;
        if(!ok){route_poisoned.store(true);std::cerr<<"HAL cleanup incomplete; automatic restart blocked.\n";}
        return ok;
    }
    ~Route(){close();}
};
int error(const char* step,OSStatus status){
    std::cerr<<step<<" failed: "<<status<<". Private route cleanup will be attempted.\n";return 1;
}
using ljeq::macos::OutputIdentity;
// HAL control worker only. Read the endpoint twice so a mixed snapshot
// cannot authorize a muted route. No device mutation or input capture.
OutputIdentity inspect_output(unsigned channels=2){
    @autoreleasepool {
    OutputIdentity result{};
    AudioDeviceID id=kAudioObjectUnknown;
    AudioStreamID stream=kAudioObjectUnknown;
    Float64 rate=0;
    UInt32 alive=0;
    AudioStreamBasicDescription format{};
    if(read(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,id)!=noErr||
       id==kAudioObjectUnknown||read(id,kAudioDevicePropertyDeviceIsAlive,alive)!=noErr||!alive||
       read(id,kAudioDevicePropertyNominalSampleRate,rate)!=noErr||
       !no_input_streams(id)||!single_stream(id,kAudioDevicePropertyScopeOutput,stream)||
       read(stream,kAudioStreamPropertyVirtualFormat,format)!=noErr||(!float_pcm(format,channels)||format.mChannelsPerFrame!=channels||format.mSampleRate!=rate))return {};
    CFStringRef uid=nullptr;
    if(read(id,kAudioDevicePropertyDeviceUID,uid)!=noErr||!uid)return {};
    NSString* label=CFBridgingRelease(uid);
    const char* utf8=label.UTF8String;
    if(!utf8||!*utf8)return {};
    result={id,stream,rate,utf8,true,true,planar_format(format),channels};
    AudioDeviceID current=kAudioObjectUnknown;
    AudioStreamID current_stream=kAudioObjectUnknown;
    Float64 current_rate=0;UInt32 current_alive=0;
    AudioStreamBasicDescription current_format{};
    if(read(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,current)!=noErr||current!=id||
       read(id,kAudioDevicePropertyNominalSampleRate,current_rate)!=noErr||current_rate!=rate||
       read(id,kAudioDevicePropertyDeviceIsAlive,current_alive)!=noErr||!current_alive||
       !single_stream(id,kAudioDevicePropertyScopeOutput,current_stream)||current_stream!=stream||
       read(current_stream,kAudioStreamPropertyVirtualFormat,current_format)!=noErr||(!float_pcm(current_format,channels)||current_format.mChannelsPerFrame!=channels||current_format.mSampleRate!=rate)||
       planar_format(current_format)!=result.planar)return {};
    return result.valid()?result:OutputIdentity{};
    }
}
int run(unsigned attempt,bool output_check,bool audible=false,OutputIdentity* verified_output=nullptr,LiveControl* control=nullptr,const OutputIdentity* recovery_anchor=nullptr){
    const auto stopping=[&]{return control&&(control->stop.load()||shutdown_requested.load());};
    if(stopping())return 3;
    Route route;
    AudioDeviceID original=kAudioObjectUnknown;
    if(read(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,original)!=noErr||
       original==kAudioObjectUnknown)return error("Inspect default output",kAudioHardwareBadDeviceError);
    Float64 original_rate=0;
    if(read(original,kAudioDevicePropertyNominalSampleRate,original_rate)!=noErr||
       !std::isfinite(original_rate)||original_rate<=0)return error("Inspect default output rate",kAudioHardwareBadDeviceError);
    OutputIdentity identity{};
    NSString* outputUID=nil;
    if(output_check){
        identity=inspect_output();
        if(!identity.valid()||identity.id!=original||identity.rate!=original_rate){
            std::cerr<<"Output requires a stable, alive, output-only stereo Float32 endpoint.\n";return 1;
        }
        if(audible&&(!verified_output||!identity.matches(*verified_output))){
            if(control)control->failure.store(3);
            std::cerr<<"Output changed after silent preflight; audible test cancelled.\n";return 1;
        }
        if(recovery_anchor&&!ljeq::macos::ContinuousRecovery::accepts(*recovery_anchor,identity)){if(control)control->failure.store(3);return 1;}
        outputUID=[NSString stringWithUTF8String:identity.uid.c_str()];
        if(!outputUID)return 1;
    }else if(audible)return 1;
    const pid_t pid=getpid();
    AudioObjectID own=kAudioObjectUnknown;
    auto status=read(kAudioObjectSystemObject,kAudioHardwarePropertyTranslatePIDToProcessObject,own,sizeof(pid),&pid);
    if(status!=noErr||own==kAudioObjectUnknown)return error("Resolve own audio process",status);
    // Scope output tests to the exact physical stream; other devices are
    // not part of the replacement route. Exclude our own render process.
    CATapDescription* desc=output_check?
        [[CATapDescription alloc] initExcludingProcesses:@[@(own)] andDeviceUID:outputUID withStream:0]:
        [[CATapDescription alloc] initStereoGlobalTapButExcludeProcesses:@[@(own)]];
    if(!desc)return 1;
    desc.name=audible?@"LJ-EQ bounded audible test":@"LJ-EQ unmuted diagnostic";desc.privateTap=YES;
    desc.muteBehavior=audible?CATapMutedWhenTapped:CATapUnmuted;
    status=AudioHardwareCreateProcessTap(desc,&route.tap);
    if(status!=noErr||route.tap==kAudioObjectUnknown)return error("Create private tap",status);
    AudioStreamBasicDescription format{};
    status=read(route.tap,kAudioTapPropertyFormat,format);
    if(status!=noErr)return error("Read tap format",status);
    if(!float_pcm(format)){
        std::cerr<<"Unsupported diagnostic PCM format; no conversion attempted.\n";return 1;
    }
    CFStringRef tapUid=nullptr;
    status=read(route.tap,kAudioTapPropertyUID,tapUid);
    if(status!=noErr||!tapUid)return error("Read tap UID",status);
    NSString* uid=CFBridgingRelease(tapUid);
    NSMutableDictionary* config=[@{
        @kAudioAggregateDeviceNameKey: @"LJ-EQ private diagnostic",
        @kAudioAggregateDeviceUIDKey: [[NSUUID UUID] UUIDString],
        @kAudioAggregateDeviceIsPrivateKey: @YES,
        @kAudioAggregateDeviceTapListKey: @[@{@kAudioSubTapUIDKey:uid}],
        @kAudioAggregateDeviceTapAutoStartKey: @YES
    } mutableCopy];
    if(output_check){
        if(!float_stereo(format,original_rate)){
            std::cerr<<"Tap format differs from physical stream.\n";return 1;
        }
        config[@kAudioAggregateDeviceSubDeviceListKey]=@[@{@kAudioSubDeviceUIDKey:outputUID,@kAudioSubDeviceDriftCompensationKey:@NO}];
        config[@kAudioAggregateDeviceMasterSubDeviceKey]=outputUID;
        config[@kAudioAggregateDeviceTapListKey]=@[@{@kAudioSubTapUIDKey:uid,@kAudioSubTapDriftCompensationKey:@YES}];
    }
    status=AudioHardwareCreateAggregateDevice((__bridge CFDictionaryRef)config,&route.aggregate);
    if(status!=noErr||route.aggregate==kAudioObjectUnknown)return error("Create private aggregate",status);
    UInt32 block=0;
    status=read(route.aggregate,kAudioDevicePropertyBufferFrameSize,block);
    if(status!=noErr||!block||block>LJEQ_MAX_BLOCK_FRAMES)return error("Inspect aggregate block size",status);
    bool input_planar=planar_format(format),output_planar=false;
    if(output_check){
        AudioStreamID in=kAudioObjectUnknown,out=kAudioObjectUnknown;
        AudioStreamBasicDescription inf{},outf{};
        Float64 aggregate_rate=0;
        if(!single_stream(route.aggregate,kAudioDevicePropertyScopeInput,in)||
            !single_stream(route.aggregate,kAudioDevicePropertyScopeOutput,out)||
            read(in,kAudioStreamPropertyVirtualFormat,inf)!=noErr||
            read(out,kAudioStreamPropertyVirtualFormat,outf)!=noErr||
            read(route.aggregate,kAudioDevicePropertyNominalSampleRate,aggregate_rate)!=noErr||
            aggregate_rate!=original_rate||!float_stereo(inf,original_rate)||!float_stereo(outf,original_rate)){
            std::cerr<<"Aggregate stream layout or clock is incompatible; no output started.\n";return 1;
        }
        input_planar=planar_format(inf);output_planar=planar_format(outf);
    }
    route.capture=std::make_unique<Capture>();
    auto& capture=*route.capture;
    capture.channels=format.mChannelsPerFrame;capture.maximum=LJEQ_MAX_BLOCK_FRAMES;capture.output_check=output_check;capture.audible=audible;
    capture.live_profile=audible&&control;
    if(capture.live_profile)capture.analysis_enabled=control->analysis_enabled;
    capture.input_planar=input_planar;capture.output_planar=output_planar;
    ljeq_settings_v1 settings{};
    if(ljeq_defaults(&settings,sizeof(settings))!=LJEQ_OK)return 1;
    settings.preamp_db=-6;
    const auto* audition=capture.live_profile&&control->solo?&*control->solo:nullptr;
    if(!capture.prepare(static_cast<uint32_t>(format.mSampleRate),settings,audition))return 1;
    uint64_t submitted=0;
    auto update_profile=[&](){
        if(!capture.live_profile)return true;
        if(audition){submitted=1;return true;}
        std::string raw;uint64_t revision=0;
        if(!control->profiles.next(submitted,raw,revision))return submitted!=0;
        ljeq::AdvancedProfile p{};
        const auto rate=static_cast<unsigned>(format.mSampleRate);
        if(!ljeq::AdvancedProfileCodec::decode(raw,rate,p)||
           (!submitted&&!capture.configure_dynamic(p,rate))||
           !capture.apply_profile(p,revision))return false;
        submitted=revision;return true;
    };
    if(!update_profile()){if(control)control->failure.store(6);return 1;}
    status=AudioDeviceCreateIOProcID(route.aggregate,&Capture::callback,&capture,&route.proc);
    if(status!=noErr||!route.proc)return error("Create diagnostic callback",status);
    AudioDeviceID before_start=kAudioObjectUnknown;Float64 before_rate=0;
    if(read(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,before_start)!=noErr||
        before_start!=original||read(original,kAudioDevicePropertyNominalSampleRate,before_rate)!=noErr||
        before_rate!=original_rate||(output_check&&!identity.matches(inspect_output()))){
        std::cerr<<"Output changed before start; test cancelled.\n";
        if(control)control->failure.store(3);
        const bool closed=route.close();
        return !audible&&ljeq::macos::retry_tap(ljeq::macos::TapFault::output_changed,closed,attempt)?2:1;
    }
    if(stopping())return 3;
    if(capture.live_profile){
        control->rate.store(static_cast<uint32_t>(format.mSampleRate));
        control->remaining.store(control->duration);control->state.store(2);
    }
    status=AudioDeviceStart(route.aggregate,route.proc);
    if(status!=noErr)return error("Start diagnostic (check system audio permission)",status);
    route.started=true;
    using Clock=std::chrono::steady_clock;
    using namespace ljeq::macos;
    const auto start=Clock::now();
    TapHealth health(0);RevisionHealth revision_health(0);TapFault fault=TapFault::none;
    bool cancelled=false,profile_failed=false;
    // One analysis consumer, not the HAL audio callback or main UI thread.
    auto fft=std::make_unique<ljeq::SpectrumTap::Result>();
    // Duration zero is an explicitly requested continuous stereo session.
    // Silent preflight and solo audition remain bounded. All health and
    // cancellation checks remain active throughout continuous processing.
    const bool continuous=capture.live_profile&&control->duration==0&&!control->solo;
    const auto duration=std::chrono::seconds(capture.live_profile?control->duration:5);
    while(continuous||Clock::now()-start<duration){
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        if(stopping()){cancelled=true;break;}
        if(!update_profile()){profile_failed=true;break;}
        if(capture.live_profile){
            const auto revision=capture.processed_revision();
            const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count();
            if(!revision_health.observe(static_cast<uint64_t>(elapsed),submitted,revision)){profile_failed=true;break;}
            control->processed.store(revision);
            control->frames.store(capture.rendered.load());
            control->limited_samples.store(capture.limited_samples.load());
            if(control->analysis_enabled->load(std::memory_order_acquire)&&capture.analyzer){
                // The UI displays only the newest complete spectrum. Do
                // not calculate FFTs for intermediate windows it never sees.
                const bool available=capture.analyzer->poll_latest(*fft);
                ljeq::macos::DisplaySpectrum display{};
                if(available&&ljeq::macos::display_spectrum(fft->spectrum,display)){
                    std::lock_guard lock(control->analysis_mutex);
                    control->display=display;control->spectrum_frame=fft->end_frame;
                    control->spectrum_dropped=fft->dropped;control->spectrum_gaps=fft->gaps;
                }
            }
            if(control->analysis_enabled->load(std::memory_order_acquire)&&capture.metrics){
                ljeq::macos::OutputMetrics::Reading reading{};
                if(capture.metrics->poll(reading)){
                    std::lock_guard lock(control->analysis_mutex);control->metrics=reading;
                }
            }
            const auto remaining=continuous?0:std::max<int64_t>(0,static_cast<int64_t>(control->duration)-(elapsed/1000));
            control->remaining.store(static_cast<uint32_t>(remaining));
            if(revision&&capture.rendered.load())control->state.store(3);
        }
        AudioDeviceID current=kAudioObjectUnknown;Float64 rate=0;
        const bool same=read(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,current)==noErr&&
            current==original&&read(current,kAudioDevicePropertyNominalSampleRate,rate)==noErr&&rate==original_rate&&
            (!output_check||identity.matches(inspect_output()));
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count();
        fault=health.observe(static_cast<uint64_t>(elapsed),capture.frames.load(),capture.invalid.load()!=0,same);
        if(fault!=TapFault::none)break;
    }
    // Stop and detach before any retry; never reuse a failed DSP/FIFO.
    capture.halt.store(true,std::memory_order_release);
    status=AudioDeviceStop(route.aggregate,route.proc);
    if(status!=noErr){route.close();return error("Stop diagnostic",status);}
    route.started=false;
    // A callback may reject PCM between the last health poll and HAL stop.
    if(capture.invalid.load()!=0){
        if(control)control->failure.store(4);
        route.close();return 1;
    }
    if(cancelled||profile_failed){
        if(control&&profile_failed)control->failure.store(6);
        const bool closed=route.close();
        return closed&&cancelled?3:1;
    }
    if(fault!=TapFault::none){
        std::cerr<<"Tap health fault "<<static_cast<unsigned>(fault)<<"; stopping private route.\n";
        if(control)control->failure.store(static_cast<uint32_t>(fault)+1);
        const bool closed=route.close();
        // Only the explicitly consented continuous worker may consider a
        // fresh generation after a clean device-change teardown.
        if(continuous&&control->reconnect_same_device&&closed&&fault==TapFault::output_changed)return 4;
        return !audible&&retry_tap(fault,closed,attempt)?2:1;
    }
    std::cout<<"DSP blocks: "<<capture.blocks.load()<<", frames: "<<capture.frames.load()
        <<", non-silent blocks: "<<capture.signal.load()<<", verified -6 dB blocks: "<<capture.verified.load()
        <<", rejected blocks: "<<capture.invalid.load()<<"\n";
    if(!capture.signal.load()||capture.verified.load()!=capture.signal.load()||capture.invalid.load()||
        (capture.live_profile&&capture.processed_revision()!=submitted)){
        if(control)control->failure.store(capture.invalid.load()?4u:
            capture.live_profile&&capture.processed_revision()!=submitted?6u:8u);
        std::cerr<<"No valid non-silent result or incompatible blocks; verify permission and audio.\n";return 1;
    }
    if(output_check&&(!capture.rendered.load()||capture.rendered.load()!=capture.frames.load())){
        std::cerr<<"Physical output callback verification incomplete.\n";return 1;
    }
    if(!route.close())return 1;
    if(output_check&&!audible&&verified_output)*verified_output=identity;
    if(output_check)std::cout<<"Private aggregate callbacks: "<<capture.rendered.load()<<(audible?" processed":" silent")<<" output frames.\n";
    if(audible)std::cout<<"Bounded audible trial completed; confirm listening and restored original audio. No physical proof from counters alone.\n";
    else std::cout<<"Captured PCM processed and checked through DSP and render FIFO in memory. No replay, no recording, no system-wide EQ claim.\n";
    return 0;
}
// A separate bounded IOProc on the existing physical device. Never changes
// default output, rate, volume or device ownership. No process tap.
static std::string identity_key(const ljeq::macos::OutputIdentity& i){
    // Exact, session-local identity; do not persist or transmit the UID.
    if(!i.valid())return {};
    return std::to_string(i.id)+":"+std::to_string(i.stream)+":"+std::to_string(static_cast<unsigned>(i.rate))+":"+
        std::to_string(i.channels)+":"+std::to_string(i.planar)+":"+i.uid;
}
static int run_channel_tone(unsigned channels,unsigned slot,bool bass,LiveControl& control){
    using namespace ljeq::macos;
    const auto stopping=[&]{return control.stop.load()||shutdown_requested.load();};
    if(stopping())return 3;
    const auto identity=inspect_output(channels);
    if(!identity.valid()||slot>=channels)return 1;
    struct ToneRoute {
        AudioDeviceID device;
        AudioDeviceIOProcID proc=nullptr;
        bool started=false,closed=false,ok=true;
        std::unique_ptr<ChannelToneHal> context;
        bool close()noexcept{
            if(closed)return ok;closed=true;
            if(context)context->stop();
            if(started&&AudioDeviceStop(device,proc)!=noErr)ok=false;
            if(proc&&AudioDeviceDestroyIOProcID(device,proc)!=noErr){
                ok=false;(void)context.release();
            }
            if(!ok)route_poisoned.store(true);
            return ok;
        }
        ~ToneRoute(){close();}
    } route{identity.id};
    route.context=std::make_unique<ChannelToneHal>();
    auto& tone=*route.context;
    if(!tone.prepare(static_cast<unsigned>(identity.rate),channels,slot,identity.planar,bass))return 1;
    auto status=AudioDeviceCreateIOProcID(identity.id,&ChannelToneHal::io_proc,&tone,&route.proc);
    if(status!=noErr||!route.proc)return error("Register channel identification",status);
    if(!identity.matches(inspect_output(channels))){control.failure.store(3);return 1;}
    if(stopping())return 3;
    control.rate.store(static_cast<uint32_t>(identity.rate));control.remaining.store(1);control.state.store(2);
    status=AudioDeviceStart(identity.id,route.proc);
    if(status!=noErr)return error("Start channel identification",status);
    route.started=true;
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    bool changed=false;
    while(!tone.done()&&!tone.failed()&&!stopping()&&Clock::now()-start<std::chrono::seconds(3)){
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        if(!identity.matches(inspect_output(channels))){changed=true;break;}
        control.frames.store(tone.frames());
        if(tone.frames())control.state.store(3);
    }
    const bool closed=route.close();
    const auto frames=tone.frames();control.frames.store(frames);
    if(!closed){control.failure.store(7);return 1;}
    if(changed||!identity.matches(inspect_output(channels))){control.failure.store(3);return 1;}
    if(stopping())return 3;
    if(tone.failed()){control.failure.store(4);return 1;}
    if(!tone.done()||frames!=static_cast<uint64_t>(identity.rate)){control.failure.store(2);return 1;}
    {std::lock_guard lock(control.analysis_mutex);control.checked_identity=identity_key(identity);}
    return 0;
}
// Unmuted diagnostic; exact endpoint stream and stereo-only program material.
// No DSP samples reach the physical outputs.
static int run_hifi_output_check(unsigned mode,LiveControl* control=nullptr,const ljeq::hifi::Config* draft=nullptr,const std::array<unsigned,6>* slots=nullptr,bool audible=false,const std::string* expected_identity=nullptr){
    const auto stopping=[&]{return control&&(control->stop.load()||shutdown_requested.load());};
    if(stopping())return 3;
    using namespace ljeq::macos;
    namespace hf=ljeq::hifi;
    if(mode>=hf::layouts.size()||route_poisoned.load())return 1;
    const auto profile=draft?*draft:hf::defaults(static_cast<hf::Mode>(mode));
    if(static_cast<unsigned>(profile.mode)!=mode)return 1;
    const auto identity=inspect_output(profile.outputs);
    if(!identity.valid()){std::cerr<<"Default output does not match required Float32 channel layout.\n";return 1;}
    if(expected_identity&&identity_key(identity)!=*expected_identity){if(control)control->failure.store(3);return 1;}
    if(audible&&(!expected_identity||!control||!draft||!slots))return 1;
    Route route;
    const pid_t pid=getpid();AudioObjectID own=kAudioObjectUnknown;
    auto status=read(kAudioObjectSystemObject,kAudioHardwarePropertyTranslatePIDToProcessObject,own,sizeof(pid),&pid);
    if(status!=noErr||own==kAudioObjectUnknown)return error("Resolve diagnostic process",status);
    NSString* outputUID=[NSString stringWithUTF8String:identity.uid.c_str()];
    if(!outputUID)return 1;
    // The selected endpoint's only stream, not every output in the system.
    CATapDescription* desc=[[CATapDescription alloc] initExcludingProcesses:@[@(own)] andDeviceUID:outputUID withStream:0];
    if(!desc)return 1;
    desc.name=audible?@"LJ-EQ Hi-Fi audible validation":@"LJ-EQ Hi-Fi silent topology check";desc.privateTap=YES;desc.muteBehavior=audible?CATapMutedWhenTapped:CATapUnmuted;
    status=AudioHardwareCreateProcessTap(desc,&route.tap);
    if(status!=noErr||route.tap==kAudioObjectUnknown)return error("Create unmuted device-scoped tap",status);
    AudioStreamBasicDescription tap_format{};
    if(read(route.tap,kAudioTapPropertyFormat,tap_format)!=noErr||!float_pcm(tap_format,identity.channels)||tap_format.mChannelsPerFrame!=identity.channels||tap_format.mSampleRate!=identity.rate){
        std::cerr<<"Device tap does not match selected stream and clock.\n";return 1;
    }
    CFStringRef tap_uid=nullptr;
    status=read(route.tap,kAudioTapPropertyUID,tap_uid);
    if(status!=noErr||!tap_uid)return error("Read Hi-Fi tap UID",status);
    NSString* uid=CFBridgingRelease(tap_uid);
    NSDictionary* config=@{
        @kAudioAggregateDeviceNameKey:@"LJ-EQ Hi-Fi silent diagnostic",
        @kAudioAggregateDeviceUIDKey:[[NSUUID UUID] UUIDString],
        @kAudioAggregateDeviceIsPrivateKey:@YES,
        @kAudioAggregateDeviceSubDeviceListKey:@[@{@kAudioSubDeviceUIDKey:outputUID,@kAudioSubDeviceDriftCompensationKey:@NO}],
        @kAudioAggregateDeviceMasterSubDeviceKey:outputUID,
        @kAudioAggregateDeviceTapListKey:@[@{@kAudioSubTapUIDKey:uid,@kAudioSubTapDriftCompensationKey:@YES}],
        @kAudioAggregateDeviceTapAutoStartKey:@YES
    };
    status=AudioHardwareCreateAggregateDevice((__bridge CFDictionaryRef)config,&route.aggregate);
    if(status!=noErr||route.aggregate==kAudioObjectUnknown)return error("Create Hi-Fi private aggregate",status);
    AudioStreamID in=kAudioObjectUnknown,out=kAudioObjectUnknown;
    AudioStreamBasicDescription inf{},outf{};Float64 rate=0;UInt32 block=0;
    if(!single_stream(route.aggregate,kAudioDevicePropertyScopeInput,in)||
       !single_stream(route.aggregate,kAudioDevicePropertyScopeOutput,out)||
       read(in,kAudioStreamPropertyVirtualFormat,inf)!=noErr||
       read(out,kAudioStreamPropertyVirtualFormat,outf)!=noErr||
       inf.mChannelsPerFrame!=identity.channels||outf.mChannelsPerFrame!=identity.channels||
       read(route.aggregate,kAudioDevicePropertyNominalSampleRate,rate)!=noErr||rate!=identity.rate||
       read(route.aggregate,kAudioDevicePropertyBufferFrameSize,block)!=noErr||!block||block>8192){
        std::cerr<<"Unsupported Hi-Fi aggregate topology.\n";return 1;
    }
    HiFiOutputPlan plan{};plan.rate=static_cast<unsigned>(rate);plan.physical_channels=profile.outputs;
    // Confirm only the synthetic diagnostic mapping; it is never persisted
    // or presented as a verified physical speaker assignment.
    for(unsigned i=0;i<6;++i)plan.slots[i]=slots?(*slots)[i]:profile.channels[i].slot;
    plan.confirmed=true;
    route.hifi_capture=std::make_unique<HiFiHalRender>();
    auto& capture=*route.hifi_capture;
    if(!capture.prepare(inf,outf,8192,profile,plan,!audible))return 1;
    status=AudioDeviceCreateIOProcID(route.aggregate,&HiFiHalRender::io_proc,&capture,&route.proc);
    if(status!=noErr||!route.proc)return error("Register Hi-Fi silent callback",status);
    if(!identity.matches(inspect_output(profile.outputs))){std::cerr<<"Output changed before start.\n";return 1;}
    if(stopping())return 3;
    const bool continuous=audible&&control&&control->hifi_continuous;
    const unsigned seconds=audible?(continuous?0:30):5;
    if(control){control->rate.store(static_cast<uint32_t>(rate));control->remaining.store(seconds);control->state.store(2);}
    status=AudioDeviceStart(route.aggregate,route.proc);
    if(status!=noErr)return error("Start Hi-Fi silent diagnostic",status);
    route.started=true;
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();TapHealth health(0);TapFault fault=TapFault::none;
    bool cancelled=false,edit_failed=false;
    uint64_t submitted=0;RevisionHealth revisions(0);
    if(continuous)control->hifi_edit_ready.store(true);
    while(continuous||Clock::now()-start<std::chrono::seconds(seconds)){
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        if(stopping()){cancelled=true;break;}
        const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count();
        if(continuous){
            std::optional<hf::Config> next;uint64_t revision=0;
            {std::lock_guard lock(control->hifi_edit_mutex);if(control->hifi_revision>submitted){next=control->hifi_latest;revision=control->hifi_revision;}}
            if(next){if(!capture.submit_eq(hf::eq_settings(*next),revision)){edit_failed=true;break;}submitted=revision;}
            const auto processed=capture.processed_revision();
            control->processed.store(processed);
            if(!revisions.observe(static_cast<uint64_t>(elapsed),submitted,processed)){edit_failed=true;break;}
        }
        fault=health.observe(static_cast<uint64_t>(elapsed),capture.frames(),capture.failed(),
            identity.matches(inspect_output(profile.outputs)));
        if(control){control->frames.store(capture.frames());control->remaining.store(static_cast<uint32_t>(std::max<int64_t>(0,static_cast<int64_t>(seconds)-elapsed/1000)));if(capture.frames())control->state.store(3);hf::MeterReading meter{};if(capture.read_meter(meter)){std::lock_guard lock(control->analysis_mutex);control->hifi_meter=meter;}}
        if(fault!=TapFault::none)break;
    }
    if(continuous)control->hifi_edit_ready.store(false);
    if(control){hf::MeterReading meter{};if(capture.read_meter(meter)){std::lock_guard lock(control->analysis_mutex);control->hifi_meter=meter;}}
    const bool closed=route.close();
    const auto frames=capture.frames();
    const bool passed=fault==TapFault::none&&!capture.failed()&&frames>0&&(!expected_identity||capture.signal_frames()>0);
    if(control){control->frames.store(frames);if(!closed)control->failure.store(7);else if(capture.rejected_source())control->failure.store(9);else if(fault!=TapFault::none)control->failure.store(static_cast<uint32_t>(fault)+1);else if(!passed&&!cancelled)control->failure.store(capture.failed()?4u:8u);}
    if(edit_failed){if(control)control->failure.store(closed?6:7);return 1;}
    // A simultaneous Stop must not turn a rejected source or PCM fault into success.
    if(cancelled)return closed&&fault==TapFault::none&&!capture.failed()?3:1;
    if(capture.rejected_source())std::cerr<<"Source contains non-stereo or invalid PCM; no channels discarded.\n";
    if(passed&&closed&&control){
        if(!identity.matches(inspect_output(profile.outputs))){control->failure.store(3);return 1;}
        std::lock_guard lock(control->analysis_mutex);control->checked_identity=identity_key(identity);
    }
    std::cout<<(audible?"Hi-Fi audible validation: ":"Hi-Fi silent diagnostic: ")<<frames<<" PCM frames, "<<profile.outputs
        <<" output channels at "<<rate<<" Hz; "<<(passed&&closed?"PASS":"FAIL")<<"\n";
    if(!audible)std::cout<<"Original playback was not muted; no processed signal sent to speakers. Not a physical mapping or audible test.\n";
    else std::cout<<"Audible validation ended; verify speakers and restored original audio.\n";
    return passed&&closed?0:1;
}
}
#ifdef LJEQ_STUDIO_ROUTE
struct LJRoute {std::shared_ptr<LiveControl> control;};
extern "C" {
static LJRoute* start_route(const char* bytes,uint32_t size,uint32_t seconds,uint32_t selected,bool reconnect=false){
    if(!bytes||!size||size>16384||(seconds!=0&&seconds!=30&&seconds!=300)||route_poisoned.load())return nullptr;
    bool expected=false;if(!route_busy.compare_exchange_strong(expected,true))return nullptr;
    shutdown_requested.store(false);
    try{
        auto control=std::make_shared<LiveControl>();control->duration=seconds;control->reconnect_same_device=seconds==0&&reconnect;
        if(selected!=UINT32_MAX){
            ljeq::AdvancedProfile p{};
            if(seconds!=30||!ljeq::AdvancedProfileCodec::decode({bytes,size},48000,p)||p.domain||selected>=p.first.count){route_busy.store(false);return nullptr;}
            control->solo=p.first.bands[selected];
        }
        if(!control->profiles.submit({bytes,size})){route_busy.store(false);return nullptr;}
        auto handle=std::make_unique<LJRoute>();handle->control=control;
        std::thread worker([control]{
            @autoreleasepool {
                int result=1;
                try{
                    OutputIdentity verified{},anchor{};
                    ljeq::macos::ContinuousRecovery recovery;
                    const auto stopping=[&]{return control->stop.load()||shutdown_requested.load();};
                    if(@available(macOS 14.2,*)){
                        for(;;){
                            // A fresh preflight is required for every generation.
                            for(unsigned attempt=1;attempt<=3;++attempt){
                                control->failure.store(0);
                                result=run(attempt,true,false,&verified,control.get(),anchor.valid()?&anchor:nullptr);
                                if(result!=2||stopping())break;
                                for(unsigned wait=0;wait<10*attempt&&!stopping();++wait)
                                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                            }
                            if(result==0&&!stopping()){
                                if(!anchor.valid())anchor=verified;
                                result=run(1,true,true,&verified,control.get(),&anchor);
                            }
                            if(stopping()){result=ljeq::macos::stopped_route_result(result);break;}
                            if(result!=4||!recovery.begin(control->reconnect_same_device,ljeq::macos::TapFault::output_changed,!route_poisoned.load(),stopping())){if(result==4)result=1;break;}
                            // Old callback detached. Wait unmuted for the same UID.
                            control->state.store(1);control->recoveries.store(recovery.attempts());
                            control->processed.store(0);control->frames.store(0);control->limited_samples.store(0);control->rate.store(0);
                            {std::lock_guard lock(control->analysis_mutex);control->display={};control->spectrum_frame=0;control->spectrum_dropped=0;control->spectrum_gaps=0;control->metrics={};}
                            bool found=false;
                            using Clock=std::chrono::steady_clock;
                            const auto deadline=Clock::now()+std::chrono::milliseconds(ljeq::macos::ContinuousRecovery::wait_ms);
                            while(!stopping()&&Clock::now()<deadline){
                                if(ljeq::macos::ContinuousRecovery::accepts(anchor,inspect_output())){found=true;break;}
                                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                            }
                            if(stopping()){result=3;break;}
                            if(!found){control->failure.store(3);result=1;break;}
                        }
                    }
                }catch(...){result=1;}
                const bool good=(result==0||result==3)&&!route_poisoned.load();
                if(route_poisoned.load())control->failure.store(7);
                else if(!good&&!control->failure.load())control->failure.store(1);
                control->remaining.store(0);
                route_busy.store(false);
                control->state.store(good?5u:6u);
            }
        });
        worker.detach();return handle.release();
    }catch(...){route_busy.store(false);return nullptr;}
}
LJRoute* ljroute_start(const char* bytes,uint32_t size,uint32_t seconds){return seconds?start_route(bytes,size,seconds,UINT32_MAX):nullptr;}
LJRoute* ljroute_start_continuous(const char* bytes,uint32_t size){return start_route(bytes,size,0,UINT32_MAX);}
LJRoute* ljroute_start_continuous_recovering(const char* bytes,uint32_t size){return start_route(bytes,size,0,UINT32_MAX,true);}
uint32_t ljroute_recoveries(const LJRoute* h){return h?h->control->recoveries.load():0;}
LJRoute* ljroute_start_solo(const char* bytes,uint32_t size,uint32_t selected){if(selected>=LJEQ_MAX_BANDS)return nullptr;return start_route(bytes,size,30,selected);}
static LJRoute* start_hifi_check(uint32_t mode,std::optional<ljeq::hifi::Config> profile,std::optional<std::array<unsigned,6>> slots){
    if(mode>=ljeq::hifi::layouts.size()||route_poisoned.load())return nullptr;
    bool expected=false;if(!route_busy.compare_exchange_strong(expected,true))return nullptr;
    shutdown_requested.store(false);
    try{
        auto control=std::make_shared<LiveControl>();control->duration=5;control->hifi_check=true;
        auto handle=std::make_unique<LJRoute>();handle->control=control;
        std::thread worker([control,mode,profile=std::move(profile),slots=std::move(slots)]{
            @autoreleasepool {
                int result=1;
                try{if(@available(macOS 14.2,*))result=run_hifi_output_check(mode,control.get(),profile?&*profile:nullptr,slots?&*slots:nullptr);}catch(...){result=1;}
                if(route_poisoned.load())control->failure.store(7);
                const bool good=(result==0||result==3)&&!route_poisoned.load();
                if(!good&&!control->failure.load())control->failure.store(1);
                // A cancelled diagnostic is a distinct result, not a PASS.
                control->processed.store(result==0&&good?1:0);
                control->remaining.store(0);route_busy.store(false);control->state.store(good?5u:6u);
            }
        });
        worker.detach();return handle.release();
    }catch(...){route_busy.store(false);return nullptr;}
}
LJRoute* ljroute_start_hifi_check(uint32_t mode){return start_hifi_check(mode,std::nullopt,std::nullopt);}
LJRoute* ljroute_start_hifi_profile_check(const char* bytes,uint32_t size,const uint32_t* slots,uint32_t count){
    if(!bytes||!size||size>ljeq::hifi::profile_limit||!slots||count!=6)return nullptr;
    try{
        ljeq::hifi::Config profile{};
        if(!ljeq::hifi::decode_profile({bytes,size},48000,profile))return nullptr;
        ljeq::macos::HiFiOutputPlan plan{};plan.rate=48000;plan.physical_channels=profile.outputs;plan.confirmed=true;
        for(unsigned i=0;i<6;++i)plan.slots[i]=slots[i];
        ljeq::hifi::Config mapped{};if(!plan.apply(profile,mapped))return nullptr;
        return start_hifi_check(static_cast<uint32_t>(profile.mode),profile,plan.slots);
    }catch(...){return nullptr;}
}
// Explicit 30-second audible validation, never auto-start or auto-retry.
// Speaker confirmation is supplied by the current UI session, not inferred
// from callback counters. Every start runs an independent unmuted preflight.
static LJRoute* start_hifi_audible(const char* bytes,uint32_t size,const uint32_t* slots,uint32_t count,
                                  const char* identity,uint32_t identity_size,uint32_t confirmed_roles,bool continuous){
    if(!bytes||!size||size>ljeq::hifi::profile_limit||!slots||count!=6||!identity||
       !identity_size||identity_size>4096||route_poisoned.load())return nullptr;
    try{
        ljeq::hifi::Config profile{};
        if(!ljeq::hifi::decode_profile({bytes,size},48000,profile))return nullptr;
        ljeq::macos::HiFiOutputPlan plan{};plan.rate=48000;plan.physical_channels=profile.outputs;plan.confirmed=true;
        unsigned active=0;
        for(unsigned i=0;i<6;++i){plan.slots[i]=slots[i];if(slots[i]!=255)active|=1u<<i;}
        ljeq::hifi::Config mapped{};
        if(confirmed_roles!=active||!plan.apply(profile,mapped))return nullptr;
        std::string expected(identity,identity_size);
        if(expected.find('\0')!=std::string::npos)return nullptr;
        bool busy=false;if(!route_busy.compare_exchange_strong(busy,true))return nullptr;
        shutdown_requested.store(false);
        try{
            auto control=std::make_shared<LiveControl>();control->duration=continuous?0:30;control->hifi_check=true;control->hifi_continuous=continuous;control->hifi_initial=profile;
            auto handle=std::make_unique<LJRoute>();handle->control=control;
            std::thread worker([control,profile,slots=plan.slots,expected=std::move(expected)]{
                @autoreleasepool {
                    int result=1;
                    try{
                        if(@available(macOS 14.2,*)){
                            const auto mode=static_cast<unsigned>(profile.mode);
                            result=run_hifi_output_check(mode,control.get(),&profile,&slots,false,&expected);
                            if(result==0&&!control->stop.load()&&!shutdown_requested.load()&&!route_poisoned.load()){
                                control->frames.store(0);control->remaining.store(30);control->state.store(1);
                                {std::lock_guard lock(control->analysis_mutex);control->hifi_meter={};control->checked_identity.clear();}
                                result=run_hifi_output_check(mode,control.get(),&profile,&slots,true,&expected);
                            }else if(control->stop.load()||shutdown_requested.load())result=ljeq::macos::stopped_route_result(result);
                        }
                    }catch(...){result=1;}
                    if(route_poisoned.load())control->failure.store(7);
                    const bool good=(result==0||result==3)&&!route_poisoned.load();
                    if(!good&&!control->failure.load())control->failure.store(1);
                    control->processed.store(result==0&&good?1:0);
                    control->remaining.store(0);route_busy.store(false);control->state.store(good?5u:6u);
                }
            });
            worker.detach();return handle.release();
        }catch(...){route_busy.store(false);return nullptr;}
    }catch(...){return nullptr;}
}
LJRoute* ljroute_start_hifi_audible(const char* bytes,uint32_t size,const uint32_t* slots,uint32_t count,const char* identity,uint32_t identity_size,uint32_t confirmed_roles){
    return start_hifi_audible(bytes,size,slots,count,identity,identity_size,confirmed_roles,false);
}
LJRoute* ljroute_start_hifi_continuous(const char* bytes,uint32_t size,const uint32_t* slots,uint32_t count,const char* identity,uint32_t identity_size,uint32_t confirmed_roles){
    return start_hifi_audible(bytes,size,slots,count,identity,identity_size,confirmed_roles,true);
}
uint32_t ljroute_hifi_edit_ready(const LJRoute* h){return h&&h->control->hifi_edit_ready.load()&&!h->control->stop.load()&&h->control->state.load()==3?1:0;}
uint64_t ljroute_hifi_submit(LJRoute* h,const char* bytes,uint32_t size){
    if(!ljroute_hifi_edit_ready(h)||!bytes||!size||size>ljeq::hifi::profile_limit)return 0;
    try{
        namespace hf=ljeq::hifi;
        auto& c=*h->control;hf::Config next{};
        if(!hf::decode_profile({bytes,size},48000,next)||!c.hifi_initial)return 0;
        // Only EQ may change in this generation. Compare canonical serialized
        // topology after replacing every EQ with its original value.
        auto topology=next;topology.master_eq=c.hifi_initial->master_eq;
        for(unsigned i=0;i<6;++i)topology.channels[i].eq=c.hifi_initial->channels[i].eq;
        std::string a,b;
        if(!hf::encode_profile(topology,48000,a)||!hf::encode_profile(*c.hifi_initial,48000,b)||a!=b)return 0;
        std::lock_guard lock(c.hifi_edit_mutex);
        if(!ljroute_hifi_edit_ready(h)||c.hifi_revision==UINT64_MAX)return 0;
        c.hifi_latest=next;return ++c.hifi_revision;
    }catch(...){return 0;}
}
uint32_t ljroute_checked_identity(const LJRoute* h,char* bytes,uint32_t capacity){
    if(!h||!bytes||!capacity||!h->control->hifi_check||h->control->state.load()!=5||
       h->control->processed.load()!=1)return 0;
    try{
        auto& c=*h->control;std::lock_guard lock(c.analysis_mutex);
        if(c.checked_identity.empty()||c.checked_identity.size()>capacity)return 0;
        std::memcpy(bytes,c.checked_identity.data(),c.checked_identity.size());
        return static_cast<uint32_t>(c.checked_identity.size());
    }catch(...){return 0;}
}
int ljroute_hifi_peaks(const LJRoute* h,float* peaks,uint32_t capacity,uint32_t* channels){
    if(!h||!h->control->hifi_check||!peaks||capacity<6||!channels)return 0;
    try{
        auto& c=*h->control;std::lock_guard lock(c.analysis_mutex);
        if(!c.hifi_meter.frames||c.hifi_meter.outputs<2||c.hifi_meter.outputs>6)return 0;
        std::copy(c.hifi_meter.peak.begin(),c.hifi_meter.peak.end(),peaks);
        *channels=c.hifi_meter.outputs;return 1;
    }catch(...){return 0;}
}
LJRoute* ljroute_start_channel_tone(uint32_t channels,uint32_t slot,uint32_t bass){
    if(channels<2||channels>6||slot>=channels||bass>1||route_poisoned.load())return nullptr;
    bool expected=false;if(!route_busy.compare_exchange_strong(expected,true))return nullptr;
    shutdown_requested.store(false);
    try{
        auto control=std::make_shared<LiveControl>();control->duration=1;control->hifi_check=true;
        auto handle=std::make_unique<LJRoute>();handle->control=control;
        std::thread worker([control,channels,slot,bass]{
            @autoreleasepool {
                int result=1;
                try{result=run_channel_tone(channels,slot,bass!=0,*control);}catch(...){result=1;}
                if(route_poisoned.load())control->failure.store(7);
                const bool good=(result==0||result==3)&&!route_poisoned.load();
                if(!good&&!control->failure.load())control->failure.store(1);
                control->processed.store(result==0&&good?1:0);
                control->remaining.store(0);route_busy.store(false);control->state.store(good?5u:6u);
            }
        });
        worker.detach();return handle.release();
    }catch(...){route_busy.store(false);return nullptr;}
}
uint64_t ljroute_submit(LJRoute* h,const char* bytes,uint32_t size){
    if(!h||h->control->hifi_check||h->control->solo||!bytes||!size||size>16384||h->control->stop.load()||h->control->state.load()>3)return 0;
    try{return h->control->profiles.submit({bytes,size});}catch(...){return 0;}
}
uint32_t ljroute_status(const LJRoute* h){
    if(!h)return 0;const auto state=h->control->state.load();
    return h->control->stop.load()&&state<=3?4:state;
}
uint64_t ljroute_processed(const LJRoute* h){return h?h->control->processed.load():0;}
int ljroute_read(const LJRoute* h,LJRouteReading* out){
    if(!h||!out)return 0;
    const auto& c=*h->control;
    *out={c.frames.load(),c.limited_samples.load(),c.processed.load(),c.rate.load(),c.failure.load(),c.remaining.load()};
    return 1;
}
int ljroute_spectrum(const LJRoute* h,float* left,float* right,uint32_t count,uint64_t* end_frame,uint64_t* dropped,uint64_t* gaps){
    if(!h||!left||!right||!end_frame||!dropped||!gaps||count!=ljeq::macos::display_bins||h->control->state.load()!=3)return 0;
    try{
        auto& c=*h->control;std::lock_guard lock(c.analysis_mutex);
        const auto frames=c.frames.load();
        if(!ljeq::macos::fresh_analysis_frame(frames,c.spectrum_frame,c.rate.load()))return 0;
        std::copy(c.display.left.begin(),c.display.left.end(),left);
        std::copy(c.display.right.begin(),c.display.right.end(),right);
        *end_frame=c.spectrum_frame;*dropped=c.spectrum_dropped;*gaps=c.spectrum_gaps;return 1;
    }catch(...){return 0;}
}
int ljroute_metrics(const LJRoute* h,LJRouteMetrics* out){
    if(!h||!out||h->control->state.load()!=3)return 0;
    try{
        auto& c=*h->control;std::lock_guard lock(c.analysis_mutex);
        const auto& m=c.metrics;
        if(!ljeq::macos::fresh_analysis_frame(c.frames.load(),m.end_frame,c.rate.load()))return 0;
        *out={m.end_frame,m.dropped,m.gaps,m.flags,m.momentary,m.short_term,m.integrated,m.peak_l,m.peak_r};
        return 1;
    }catch(...){return 0;}
}
void ljroute_set_analysis(LJRoute* h,uint32_t enabled){if(h&&!h->control->hifi_check)h->control->analysis_enabled->store(enabled!=0,std::memory_order_release);}
void ljroute_stop(LJRoute* h){if(h)h->control->stop.store(true);}
void ljroute_destroy(LJRoute* h){if(h){ljroute_stop(h);delete h;}}
void ljroute_request_shutdown(){shutdown_requested.store(true);}
int ljroute_shutdown_pending(){return route_busy.load()?1:0;}
int ljroute_cleanup_failed(){return route_poisoned.load()?1:0;}
}
#else
int main(int argc,char** argv){
    if(argc==3&&std::string_view(argv[1])=="--hifi-output-check"){
        constexpr std::array<std::string_view,6> modes{"2.0","2.1","2.2","4.0","4.1","4.2"};
        const auto found=std::find(modes.begin(),modes.end(),std::string_view(argv[2]));
        if(found==modes.end()){std::cerr<<"Invalid Hi-Fi layout.\n";return 1;}
        @autoreleasepool {
            if(@available(macOS 14.2,*)){
                try{return run_hifi_output_check(static_cast<unsigned>(found-modes.begin()));}
                catch(...){std::cerr<<"Hi-Fi diagnostic setup failed.\n";return 1;}
            }
        }
        return 1;
    }
    const bool audible=argc==2&&std::string_view(argv[1])=="--audible-lab";
    const bool output_check=audible||(argc==2&&std::string_view(argv[1])=="--output-check");
    if(argc!=2||(!output_check&&std::string_view(argv[1])!="--capture")){
        std::cout<<"Use --capture, --output-check, --audible-lab or --hifi-output-check <layout> explicitly. No samples stored.\n";return 0;
    }
    if(audible){
        std::cout<<"Experimental five-second audio replacement at -6 dB after silent preflight. Lower volume first. "
            "A fault can interrupt audio until the private route closes. Type YES to allow: "<<std::flush;
        std::string answer;
        if(!std::getline(std::cin,answer)||answer!="YES")return 1;
    }
    @autoreleasepool {
        if(@available(macOS 14.2,*)){
            try{
                OutputIdentity verified{};
                for(unsigned attempt=1;attempt<=3;++attempt){
                    const auto result=run(attempt,output_check,false,&verified);
                    if(result==0&&audible)return run(1,true,true,&verified);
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

#endif
