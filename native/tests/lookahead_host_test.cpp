#include <ljeq/direct_effect.hpp>
#include <ljeq/effect_host.hpp>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <cmath>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("lookahead host regression");}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        DirectEffect effect;check(effect.lock(rate,2,8192,s)==LJEQ_OK);
        uint32_t delay=99;check(effect.latency_frames(delay)==LJEQ_OK&&delay==0);
        check(effect.configure_lookahead(-1,100,5)==LJEQ_OK&&effect.latency_frames(delay)==LJEQ_OK&&delay==std::ceil(rate*.005));
        check(effect.configure_lookahead(-1,100,11)==LJEQ_INVALID);uint32_t still=0;check(effect.latency_frames(still)==LJEQ_OK&&still==delay);
        check(effect.configure_limiter(2,-1,100)==LJEQ_INVALID&&effect.latency_frames(still)==LJEQ_OK&&still==delay);
        std::vector<float> x((delay+1)*2),y(x.size());x[0]=.25f;x[1]=-.125f;
        check(effect.process(x,y,delay+1).status==LJEQ_OK);for(uint32_t i=0;i<delay;++i)check(y[2*i]==0&&y[2*i+1]==0);check(y[2*delay]==.25f&&y[2*delay+1]==-.125f);
        check(effect.configure_peak_meter(1)==LJEQ_OK&&effect.reset()==LJEQ_OK&&effect.latency_frames(still)==LJEQ_OK&&still==delay);
        ljeq_meter_v3 m{};check(effect.meter(m)==LJEQ_OK&&m.peak_flags==1&&m.audio.audio.frames==0);
        x[0]=1;x[1]=.25f;check(effect.process(x,y,delay+1).status==LJEQ_OK);
        const auto cap=std::pow(10.,-.05);check(std::abs(y[delay*2]-cap)<1e-6&&std::abs(y[delay*2+1]-cap/4)<1e-6);
        check(effect.meter(m)==LJEQ_OK&&m.peak_flags==3&&m.audio.audio.clip_blocks==0&&std::abs(m.audio.limiter_min_gain-cap)<1e-6);
        check(effect.configure_limiter(1,-6,100)==LJEQ_OK&&effect.latency_frames(still)==LJEQ_OK&&still==0);
        check(effect.process(x,y,1).status==LJEQ_OK&&std::abs(y[0]-std::pow(10.,-.3))<1e-6);
        check(effect.configure_limiter(0,-1,100)==LJEQ_OK&&effect.reset()==LJEQ_OK&&effect.latency_frames(still)==LJEQ_OK&&still==0);
        check(effect.process(x,y,1).status==LJEQ_OK&&y[0]==1);
    }
    EffectHost host;HostConnection c{{SampleType::ieee_float,48000,1,32,32,4},64};check(host.lock(c,c,s)==LJEQ_OK&&host.configure_lookahead(-1,100,1)==LJEQ_OK);
    uint32_t d=0;check(host.latency_frames(d)==LJEQ_OK&&d==48);
    float x=.25f,y[64]{};HostPacket a{&x,1,BufferState::valid},b{y,0,BufferState::invalid};check(host.process(a,b)==LJEQ_OK&&b.state==BufferState::silent);
    check(host.process({nullptr,48,BufferState::silent},b)==LJEQ_OK&&b.state==BufferState::valid&&b.frames==48&&y[47]==.25f);
    host.unlock();check(host.latency_frames(d)==LJEQ_INVALID&&ljeq_latency_frames(nullptr,&d)==LJEQ_INVALID);
    std::cout<<"OK: integrated lookahead, exact latency, silent tail, meter, reset, exclusive modes and invalid config at four rates\n";
}
