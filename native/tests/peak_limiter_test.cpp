#include <ljeq/peak_limiter.hpp>
#include <ljeq/api.h>
#include <array>
#include <iostream>
#include <stdexcept>
#include <limits>
#include <memory>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("peak limiter regression");}
int main(){
    constexpr double db=-1.;const auto cap=std::pow(10.,db/20.);
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        PeakLimiter lim;check(lim.configure(rate,true,db,100));
        double l=2,r=-.5;lim.process(l,r);check(std::abs(l-cap)<1e-12&&std::abs(r+l/4)<1e-12);
        double previous=0;
        for(unsigned i=0;i<rate/10;++i){l=.1;r=-.05;lim.process(l,r);check(l>=previous&&l<=.1&&std::abs(r+l/2)<1e-12);previous=l;}
        check(std::abs(l-.1*(1-(1-cap/2)/std::exp(1.)))<.000002);
        check(!lim.configure(rate,true,1,100));check(!lim.configure(rate,true,db,0));check(!lim.configure(rate,true,std::numeric_limits<double>::quiet_NaN(),100));
        check(lim.configure(rate,false,db,100));l=2;r=.5;lim.process(l,r);check(l==2&&r==.5);
        ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
        s.bands[4].gain_db=12;ljeq_engine* raw=nullptr;
        check(ljeq_create(rate,2,&s,&raw)==LJEQ_OK);std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> engine(raw,ljeq_destroy);
        check(ljeq_configure_limiter(raw,2,db,100)==LJEQ_INVALID);
        check(ljeq_configure_limiter(raw,1,db,100)==LJEQ_OK);
        std::array<float,512> pcm{};double peak=0;
        for(unsigned k=0;k<200;++k){for(unsigned i=0;i<256;++i){pcm[2*i]=.8f*std::sin(2*3.141592653589793*1600*(k*256+i)/rate);pcm[2*i+1]=pcm[2*i]*.25f;}
            check(ljeq_process(raw,pcm.data(),256)==LJEQ_OK);
            for(unsigned i=0;i<256;++i){peak=std::max(peak,double(std::abs(pcm[2*i])));check(std::abs(pcm[2*i])<=cap+1e-7&&std::abs(pcm[2*i+1]-pcm[2*i]*.25f)<1e-6);}}
        check(peak>cap-.001);
        ljeq_meter_v1 m{};check(ljeq_meter_read(raw,&m,sizeof(m))==LJEQ_OK&&m.clip_blocks==0);
        check(ljeq_configure_limiter(raw,0,db,100)==LJEQ_OK);
        bool clipped=false;for(unsigned k=0;k<20;++k){for(unsigned i=0;i<256;++i){pcm[2*i]=.8f*std::sin(2*3.141592653589793*1600*(k*256+i)/rate);pcm[2*i+1]=pcm[2*i]*.25f;}clipped|=ljeq_process(raw,pcm.data(),256)==LJEQ_CLIPPED;}check(clipped);
    }
    check(ljeq_configure_limiter(nullptr,1,db,100)==LJEQ_INVALID);
    std::cout<<"OK: linked sample-peak ceiling, release, disabled path and pre-clip integration at four sample rates\n";
}
