#include <ljeq/direct_effect.hpp>
#include <ljeq/effect_host.hpp>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <iostream>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("effect reset regression");}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    DirectEffect effect;check(effect.reset()==LJEQ_INVALID);
    check(effect.lock(48000,2,480,s)==LJEQ_OK);
    std::array<float,960> x{},y{};x[0]=.5f;check(effect.process(x,y,480).status==LJEQ_OK);
    s.bands[6].gain_db=-6;check(effect.submit(s)==LJEQ_OK);
    auto bad=s;bad.preamp_db=99;check(effect.submit(bad)==LJEQ_INVALID);
    check(effect.reset()==LJEQ_OK);ljeq_meter_v1 m{};check(effect.meter(m)==LJEQ_OK&&m.frames==0);
    double in=0,out=0;
    for(int k=0;k<20;++k){for(int i=0;i<480;++i)x[i*2]=.2f*std::sin(2*std::numbers::pi*8000*(k*480+i)/48000);check(effect.process(x,y,480).status==LJEQ_OK);if(k>10)for(int i=0;i<480;++i){in+=double(x[2*i])*x[2*i];out+=double(y[2*i])*y[2*i];}}
    check(std::abs(10*std::log10(out/in)+6)<.001);
    check(!effect.process({},y,480,true).silent);check(effect.reset()==LJEQ_OK);check(effect.process({},y,480,true).silent);
    effect.unlock();check(effect.reset()==LJEQ_INVALID);
    EffectHost host;HostConnection c{{SampleType::ieee_float,48000,2,32,32,8},480};check(host.lock(c,c,s)==LJEQ_OK&&host.reset()==LJEQ_OK);host.unlock();check(host.reset()==LJEQ_INVALID);
    std::cout<<"OK: transactional reset, latest accepted settings, cleared history/meters, host lifecycle\n";
}
