#include "hifi_hal_render.hpp"
#include <iostream>
#include <stdexcept>
#include <memory>
#include <limits>
using namespace ljeq::macos;
using namespace ljeq::hifi;
void check(bool b){if(!b)throw std::runtime_error("Hi-Fi HAL buffer regression");}
AudioStreamBasicDescription format(unsigned channels,unsigned rate,bool planar){
    AudioStreamBasicDescription f{};f.mSampleRate=rate;f.mFormatID=kAudioFormatLinearPCM;
    f.mFormatFlags=kAudioFormatFlagsNativeFloatPacked|(planar?kAudioFormatFlagIsNonInterleaved:0);
    f.mBitsPerChannel=32;f.mFramesPerPacket=1;f.mChannelsPerFrame=channels;
    f.mBytesPerFrame=f.mBytesPerPacket=sizeof(float)*(planar?1:channels);return f;
}
// Storage for the variable-length Core Audio C struct, preserving alignment.
struct Buffers {
    alignas(AudioBufferList) std::array<std::byte,offsetof(AudioBufferList,mBuffers)+6*sizeof(AudioBuffer)> storage{};
    AudioBufferList* list(){return reinterpret_cast<AudioBufferList*>(storage.data());}
    void bind(float* data,unsigned channels,unsigned frames,bool split){
        auto* p=list();p->mNumberBuffers=split?channels:1;
        for(unsigned c=0;c<p->mNumberBuffers;++c){
            auto& b=p->mBuffers[c];b.mNumberChannels=split?1:channels;
            b.mDataByteSize=frames*b.mNumberChannels*sizeof(float);b.mData=data+(split?c*frames:0);
        }
    }
};
int main(){
    constexpr unsigned n=64;
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u})
    for(unsigned m=0;m<6;++m)for(bool in_planar:{false,true})for(bool out_planar:{false,true}){
        auto profile=defaults(static_cast<Mode>(m));
        HiFiOutputPlan plan{};plan.rate=rate;plan.physical_channels=profile.outputs;
        for(unsigned role=0;role<6;++role)plan.slots[role]=profile.channels[role].slot;
        auto render=std::make_unique<HiFiHalRender>();
        auto inf=format(2,rate,in_planar),outf=format(profile.outputs,rate,out_planar);
        check(!render->prepare(inf,outf,n,profile,plan));
        plan.confirmed=true;
        auto wrong=outf;wrong.mSampleRate=rate+1;
        check(!render->prepare(inf,wrong,n,profile,plan));
        check(render->prepare(inf,outf,n,profile,plan));
        std::array<float,n*2> input{};std::array<float,n*6> output{};
        for(unsigned i=0;i<n;++i){
            input[in_planar?i:i*2]=.2f;input[in_planar?n+i:i*2+1]=.05f;
        }
        Buffers in,out;in.bind(input.data(),2,n,in_planar);out.bind(output.data(),profile.outputs,n,out_planar);
        for(unsigned i=0;i<rate/n;++i)
            check(HiFiHalRender::io_proc(0,nullptr,in.list(),nullptr,out.list(),nullptr,render.get())==noErr&&!render->failed());
        check(render->frames()==(rate/n)*n);
        auto sample=[&](unsigned channel){return output[out_planar?channel*n:channel];};
        if(layouts[m][1]==0){check(std::abs(sample(plan.slots[front_l])-.2f)<.001f);check(std::abs(sample(plan.slots[front_r])-.05f)<.001f);}
        else check(std::abs(sample(plan.slots[sub1])-.125*std::pow(10.,-.3))<.001);
        MeterReading meter{};check(render->read_meter(meter)&&meter.outputs==profile.outputs);
        // Malformed input latches a failure, clears previously valid output.
        input[0]=std::numeric_limits<float>::quiet_NaN();
        check(!render->process(in.list(),out.list())&&render->failed());
        check(std::all_of(output.begin(),output.end(),[](float x){return x==0;}));
        check(!render->submit_eq(eq_settings(profile),1));
    }
    std::cout<<"OK: 144 Core Audio buffer format/layout cases; synthetic IOProc only\n";
}
