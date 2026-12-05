#include <ljeq/direct_effect.hpp>
#include <ljeq/effect_host.hpp>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("limiter meter regression");}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    DirectEffect e;check(e.lock(48000,2,480,s)==LJEQ_OK);
    ljeq_meter_v2 m{};check(e.meter(m)==LJEQ_OK&&m.audio.frames==0&&m.limiter_min_gain==1&&m.limiter_end_gain==1);
    check(e.configure_limiter(1,-6,100)==LJEQ_OK);
    const double ceiling=std::pow(10.,-.3);std::array<float,960> x{},y{};
    x[0]=1;x[1]=.5f;check(e.process(x,y,480).status==LJEQ_OK);
    check(e.meter(m)==LJEQ_OK&&m.audio.frames==480&&m.audio.clip_blocks==0);
    check(std::abs(m.limiter_min_gain-ceiling)<1e-6&&m.limiter_end_gain>m.limiter_min_gain&&m.limiter_end_gain<1);
    check(std::abs(m.audio.peak_l-ceiling)<1e-6&&std::abs(m.audio.peak_r-ceiling/2)<1e-6);
    ljeq_meter_v1 v1{};check(e.meter(v1)==LJEQ_OK&&v1.frames==m.audio.frames&&v1.peak_l==m.audio.peak_l);
    check(e.configure_limiter(1,1,100)==LJEQ_INVALID&&e.reset()==LJEQ_OK);
    check(e.meter(m)==LJEQ_OK&&m.audio.frames==0&&m.limiter_min_gain==1);
    check(e.process(x,y,480).status==LJEQ_OK&&e.meter(m)==LJEQ_OK&&std::abs(m.limiter_min_gain-ceiling)<1e-6);
    check(e.configure_limiter(0,-6,100)==LJEQ_OK&&e.reset()==LJEQ_OK);
    check(e.process(x,y,480).status==LJEQ_OK&&e.meter(m)==LJEQ_OK&&m.limiter_min_gain==1&&m.limiter_end_gain==1&&y[0]==1);
    e.unlock();check(e.meter(m)==LJEQ_INVALID);
    EffectHost h;HostConnection c{{SampleType::ieee_float,48000,2,32,32,8},480};check(h.lock(c,c,s)==LJEQ_OK&&h.configure_limiter(1,-6,100)==LJEQ_OK&&h.reset()==LJEQ_OK);
    HostPacket a{x.data(),480,BufferState::valid},b{y.data(),0,BufferState::invalid};check(h.process(a,b)==LJEQ_OK&&h.meter(m)==LJEQ_OK&&std::abs(m.limiter_min_gain-ceiling)<1e-6);
    h.unlock();check(ljeq_meter_read_v2(nullptr,&m,sizeof(m))==LJEQ_INVALID);
    std::cout<<"OK: coherent reduction meter, -6 dB ceiling, v1 compatibility, reset preservation and host forwarding\n";
}
