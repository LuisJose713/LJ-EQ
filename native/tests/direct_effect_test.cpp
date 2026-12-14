#include <ljeq/direct_effect.hpp>
#include <array>
#include <cmath>
#include <numbers>
#include <iostream>
#include <stdexcept>
#include <limits>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("direct effect regression");}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    DirectEffect effect;float a[]={.25f,-.5f},b[2]{};
    check(effect.process(a,b,1).status==LJEQ_INVALID);
    check(effect.lock(48000,2,0,s)==LJEQ_INVALID);
    check(effect.lock(48000,2,480,s)==LJEQ_OK&&effect.lock(48000,2,480,s)==LJEQ_BUSY);
    auto r=effect.process(a,b,1);check(r.status==LJEQ_OK&&!r.silent&&b[0]==a[0]&&b[1]==a[1]);
    r=effect.process(b,b,1);check(r.status==LJEQ_OK&&b[0]==a[0]&&b[1]==a[1]);
    float overlap[]={.25f,-.5f,0};r=effect.process(std::span<const float>(overlap,2),std::span<float>(overlap+1,2),1);check(r.status==LJEQ_OK&&overlap[1]==.25f&&overlap[2]==-.5f);
    r=effect.process({},b,1,true);check(r.status==LJEQ_OK&&r.silent&&b[0]==0&&b[1]==0);
    b[0]=1;b[1]=1;r=effect.process({},b,1);check(r.status==LJEQ_INVALID&&r.silent&&b[0]==0&&b[1]==0);
    b[0]=.75f;r=effect.process(a,b,2);check(r.status==LJEQ_INVALID&&b[0]==.75f);
    check(effect.process(a,b,0).silent);
    // El último cuadro debe caber entero. No tocar los extremos del búfer del host.
    std::array<float,6> guarded{1,2,3,4,5,6};
    auto middle=std::span(guarded).subspan(1,4);
    for(bool silence:{false,true}){
        const auto original=guarded;
        r=effect.process({},middle.first(3),2,silence);
        check(r.status==LJEQ_INVALID&&!r.silent&&guarded==original);
        r=effect.process({},middle,std::numeric_limits<uint32_t>::max(),silence);
        check(r.status==LJEQ_INVALID&&!r.silent&&guarded==original);
    }
    r=effect.process(a,middle,2);
    check(r.status==LJEQ_INVALID&&r.silent&&guarded==std::array<float,6>{1,0,0,0,0,6});
    s.bands[6].gain_db=-6;check(effect.submit(s)==LJEQ_OK);
    std::array<float,960> x{},y{};double input=0,output=0;
    for(int k=0;k<100;++k){for(int i=0;i<480;++i)x[i*2]=.2f*std::sin(2*std::numbers::pi*8000*(k*480+i)/48000);r=effect.process(x,y,480);check(r.status==LJEQ_OK);if(k>50)for(int i=0;i<480;++i){input+=double(x[i*2])*x[i*2];output+=double(y[i*2])*y[i*2];check(y[i*2+1]==0);}}
    const auto db=10*std::log10(output/input);check(std::abs(db+6)<.001);
    r=effect.process({},y,480,true);check(r.status==LJEQ_OK&&!r.silent); // filter tail
    ljeq_meter_v1 m{};check(effect.meter(m)==LJEQ_OK&&m.frames>=48000);
    effect.unlock();check(effect.lock(96000,1,1,s)==LJEQ_OK);
    float invalid[]={std::numeric_limits<float>::quiet_NaN()};r=effect.process(invalid,invalid,1);check(r.status==LJEQ_CLIPPED&&r.silent&&invalid[0]==0);
    effect.unlock();check(effect.submit(s)==LJEQ_INVALID);
    std::cout<<"OK: direct effect lifecycle, alias/overlap, silence/tail, bounds, mono, invalid PCM and 8 kHz "<<db<<" dB\n";
}
