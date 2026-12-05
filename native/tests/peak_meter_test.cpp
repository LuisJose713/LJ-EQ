#include <ljeq/direct_effect.hpp>
#include <ljeq/effect_host.hpp>
#include <array>
#include <cmath>
#include <numbers>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("peak meter regression");}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        DirectEffect e;check(e.lock(rate,2,480,s)==LJEQ_OK);ljeq_meter_v3 m{};
        check(e.meter(m)==LJEQ_OK&&m.peak_flags==0&&m.delay_frames==0);
        std::array<float,960> x{},y{};for(unsigned i=0;i<480;++i){x[2*i]=1.2f*std::sin(std::numbers::pi*(double(i%4)/2.+.25));x[2*i+1]=x[2*i]*.25f;}
        check(e.process(x,y,480).status==LJEQ_OK&&x==y&&e.meter(m)==LJEQ_OK&&m.peak_flags==0);
        check(e.configure_peak_meter(2)==LJEQ_INVALID&&e.configure_peak_meter(1)==LJEQ_OK);
        check(e.meter(m)==LJEQ_OK&&m.peak_flags==1&&m.delay_frames==16&&m.reconstructed_l==0);
        for(int i=0;i<2;++i)check(e.process(x,y,480).status==LJEQ_OK&&x==y);
        check(e.meter(m)==LJEQ_OK&&m.peak_flags==3&&m.audio.audio.frames==1440&&m.audio.audio.clip_blocks==0);
        check(m.audio.audio.peak_l<1&&std::abs(m.reconstructed_l-1.2)<.003&&std::abs(m.reconstructed_r-m.reconstructed_l/4)<1e-6);
        ljeq_meter_v2 old{};check(e.meter(old)==LJEQ_OK&&old.audio.frames==m.audio.audio.frames&&old.audio.peak_l==m.audio.audio.peak_l);
        check(e.reset()==LJEQ_OK&&e.meter(m)==LJEQ_OK&&m.peak_flags==1&&m.audio.audio.frames==0);
        check(e.process(x,y,480).status==LJEQ_OK&&e.process(x,y,480).status==LJEQ_OK&&e.meter(m)==LJEQ_OK&&m.reconstructed_l>1);
        check(e.configure_peak_meter(0)==LJEQ_OK&&e.meter(m)==LJEQ_OK&&m.peak_flags==0&&m.reconstructed_l==0);
        check(e.process(x,y,480).status==LJEQ_OK&&e.meter(m)==LJEQ_OK&&m.peak_flags==0&&x==y);
    }
    EffectHost h;HostConnection c{{SampleType::ieee_float,48000,1,32,32,4},64};check(h.lock(c,c,s)==LJEQ_OK&&h.configure_peak_meter(1)==LJEQ_OK);
    float x[64]{},y[64]{};std::fill_n(x,64,.25f);HostPacket a{x,64,BufferState::valid},b{y,0,BufferState::invalid};check(h.process(a,b)==LJEQ_OK);ljeq_meter_v3 m{};check(h.meter(m)==LJEQ_OK&&m.peak_flags==3&&m.reconstructed_l==m.reconstructed_r);
    check(ljeq_meter_read_v3(nullptr,&m,sizeof(m))==LJEQ_INVALID);
    std::cout<<"OK: optional integrated 4x peak meter, unchanged PCM, reset, stale-value invalidation, v2 compatibility, four rates and mono host\n";
}
