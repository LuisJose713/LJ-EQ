#include "pcm_adapter.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
void check(bool v){if(!v)throw std::runtime_error("macOS PCM regression");}
int main(){
    static_assert(LJEQ_MAX_BANDS==31&&LJEQ_DYNAMIC_SLOTS==16);
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    for(double rate:{44100.,48000.,96000.})for(bool planar:{false,true}){
        AudioStreamBasicDescription f{};
        f.mSampleRate=rate;f.mFormatID=kAudioFormatLinearPCM;
        f.mFormatFlags=kAudioFormatFlagsNativeFloatPacked|(planar?kAudioFormatFlagIsNonInterleaved:0);
        f.mBitsPerChannel=32;f.mFramesPerPacket=1;f.mChannelsPerFrame=2;
        f.mBytesPerFrame=f.mBytesPerPacket=planar?4:8;
        ljeq::macos::PcmAdapter adapter;
        auto bad=f;bad.mBitsPerChannel=16;check(adapter.prepare(bad,64,s)==LJEQ_INVALID);
        check(adapter.prepare(f,64,s)==LJEQ_OK);
        struct Two {UInt32 count;AudioBuffer buffers[2];};
        std::array<float,128> x{},y{};x.fill(.25f);
        Two input{planar?2u:1u,{{planar?1u:2u,planar?256u:512u,x.data()},{1,256,x.data()+64}}};
        Two output{planar?2u:1u,{{planar?1u:2u,planar?256u:512u,y.data()},{1,256,y.data()+64}}};
        // AudioBufferList is a variable-sized SDK C struct.
        auto& in=*reinterpret_cast<AudioBufferList*>(&input);
        auto& out=*reinterpret_cast<AudioBufferList*>(&output);
        check(adapter.process(in,out,64)==LJEQ_OK&&y==x);
        auto cut=s;cut.preamp_db=-6;check(adapter.submit(cut,1)==LJEQ_OK);
        for(int i=0;i<200;++i)check(adapter.process(in,out,64)==LJEQ_OK);
        for(auto v:y)check(std::abs(v-.25*std::pow(10.,-.3))<.0001);
        for(uint64_t rev=2;rev<=502;++rev){
            cut.preamp_db=rev==502?-12:-3;
            check(adapter.submit(cut,rev)==LJEQ_OK);
        }
        for(int i=0;i<200;++i)check(adapter.process(in,out,64)==LJEQ_OK);
        uint64_t revision=0;check(adapter.processed_revision(revision)==LJEQ_OK&&revision==502);
        for(auto v:y)check(std::abs(v-.25*std::pow(10.,-.6))<.0001);
        auto left=s,right=s;left.preamp_db=-6;right.preamp_db=-12;
        check(adapter.submit_split(LJEQ_EQ_LR,left,right,503)==LJEQ_OK);
        for(int i=0;i<200;++i)check(adapter.process(in,out,64)==LJEQ_OK);
        for(size_t i=0;i<y.size();++i){
            const bool isRight=planar?i>=64:i%2!=0;
            check(std::abs(y[i]-.25*std::pow(10.,isRight?-.6:-.3))<.0001);
        }
        check(adapter.processed_revision(revision)==LJEQ_OK&&revision==503);
        ljeq_meter_v1 meter{};check(adapter.meter(meter)==LJEQ_OK&&meter.frames>0);
        check(adapter.process(in,out,65)==LJEQ_INVALID);
        input.buffers[0].mDataByteSize=0;
        check(adapter.process(in,out,64)==LJEQ_INVALID);
        for(auto v:y)check(v==0);
        adapter.stop();check(adapter.process(in,out,64)==LJEQ_INVALID);
    }
    std::cout<<"OK: Core Audio Float32 layouts, 16-band engine, gain, bounds and lifecycle\n";
}
