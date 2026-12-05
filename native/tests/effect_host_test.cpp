#include <ljeq/effect_host.hpp>
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("effect host regression");}

void check_delayed_tail(const ljeq_settings_v1& flat){
    constexpr unsigned max_frames=16;
    constexpr float untouched=.75f;
    std::array<float,2> pulse{.25f,-.125f};
    for(const unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u}){
        for(const std::uint16_t channels:{1,2}){
            HostConnection format{{SampleType::ieee_float,rate,channels,32,32,static_cast<std::uint16_t>(4*channels)},max_frames};
            EffectHost host;
            check(host.lock(format,format,flat)==LJEQ_OK&&host.configure_intersample(-1,100)==LJEQ_OK);
            std::uint32_t latency=0;
            check(host.latency_frames(latency)==LJEQ_OK&&latency==31);
            std::array<float,2*max_frames+2> samples{};
            HostPacket output{samples.data(),0,BufferState::invalid};
            unsigned position=0;
            for(const unsigned frames:{1u,0u,7u,16u,6u,4u,8u}){
                samples.fill(untouched);
                const bool first=position==0;
                HostPacket input{first?pulse.data():nullptr,frames,first?BufferState::valid:BufferState::silent};
                check(host.process(input,output)==LJEQ_OK&&output.frames==frames);
                const bool contains_pulse=position<=latency&&latency<position+frames;
                check(output.state==(contains_pulse?BufferState::valid:BufferState::silent));
                for(unsigned i=0;i<frames;++i)for(unsigned ch=0;ch<channels;++ch)
                    check(samples[i*channels+ch]==(position+i==latency?pulse[ch]:0.f));
                check(std::all_of(samples.begin()+frames*channels,samples.end(),[](float sample){return sample==untouched;}));
                position+=frames;
            }
            // Reset with a pulse still in the delay line. It must never reach the next stream.
            check(host.process({pulse.data(),1,BufferState::valid},output)==LJEQ_OK);
            check(host.reset()==LJEQ_OK);
            for(unsigned i=0;i<2;++i){
                samples.fill(untouched);
                check(host.process({nullptr,max_frames,BufferState::silent},output)==LJEQ_OK);
                check(output.state==BufferState::silent&&output.frames==max_frames);
                check(std::all_of(samples.begin(),samples.begin()+max_frames*channels,[](float sample){return sample==0.f;}));
            }
        }
    }
    std::cout<<"OK: delayed impulse across silent and zero-frame blocks, reset, and buffer bounds in 12 formats\n";
}

int main(){
    HostConnection a{{SampleType::ieee_float,48000,2,32,32,8},480},b=a;
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    check_delayed_tail(s);
    check(EffectHost::compatible(a,b));
    b.format.rate=44100;check(!EffectHost::compatible(a,b));b=a;
    b.format.channels=1;b.format.frame_bytes=4;check(!EffectHost::compatible(a,b));b=a;
    b.format.type=SampleType::pcm_integer;check(!EffectHost::compatible(a,b));b=a;
    b.max_frames=479;check(!EffectHost::compatible(a,b));b=a;
    b.max_frames=8193;check(!EffectHost::compatible(a,b));b=a;
    EffectHost host;float x[]={.25f,-.5f},y[2]{};
    HostPacket in{x,1,BufferState::valid},out{y,99,BufferState::valid};
    check(host.process(in,out)==LJEQ_INVALID&&out.frames==0&&out.state==BufferState::invalid);
    check(host.lock(a,b,s)==LJEQ_OK&&host.lock(a,b,s)==LJEQ_BUSY);
    check(host.process(in,out)==LJEQ_OK&&out.frames==1&&out.state==BufferState::valid&&y[0]==x[0]&&y[1]==x[1]);
    check(host.process(in,in)==LJEQ_OK&&in.frames==1&&x[0]==.25f&&x[1]==-.5f);
    check(host.process({nullptr,1,BufferState::silent},out)==LJEQ_OK&&out.state==BufferState::silent&&out.frames==1&&y[0]==0&&y[1]==0);
    y[0]=.5f;check(host.process({x,481,BufferState::valid},out)==LJEQ_INVALID&&out.frames==0&&out.state==BufferState::invalid&&y[0]==.5f);
    check(host.process({nullptr,1,BufferState::valid},out)==LJEQ_INVALID);
    check(host.process({x,1,BufferState::invalid},out)==LJEQ_INVALID);
    out.data=nullptr;check(host.process(in,out)==LJEQ_INVALID);check(host.process({nullptr,0,BufferState::silent},out)==LJEQ_OK&&out.state==BufferState::silent);
    host.unlock();check(host.lock(a,b,s)==LJEQ_OK);host.unlock();
    std::cout<<"OK: format negotiation, lifecycle, flags, aliased properties, silent/null and bounded frame validation\n";
}
