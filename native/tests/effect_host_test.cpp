#include <ljeq/effect_host.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("effect host regression");}
int main(){
    HostConnection a{{SampleType::ieee_float,48000,2,32,32,8},480},b=a;
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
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
