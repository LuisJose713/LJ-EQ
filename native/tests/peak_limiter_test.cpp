#include <ljeq/peak_limiter.hpp>
#include <ljeq/api.h>
#include <array>
#include <iostream>
#include <stdexcept>
#include <limits>
#include <memory>
#include <numbers>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("peak limiter regression");}
// Measure steady modulation separately from attenuation. The full-scale
// reference is the same sine at unity amplitude. Test non-integer periods,
// off-grid crests and an unequal, inverted right channel.
void sustained_bass(){
    double worst=0;
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u}){
        for(double hz:{20.,31.5,42.,50.,62.,80.,98.,130.,160.,200.}){
            PeakLimiter lim;
            check(lim.configure(rate,true,0.,100.));
            double energy=0,error=0;
            for(unsigned i=0;i<rate/2;++i){
                const double x=std::sin(2*std::numbers::pi*hz*i/rate+.123);
                double l=x*1.6,r=-.4*x;
                lim.process(l,r);
                check(std::abs(l)<=1.+1e-12&&std::abs(r+.25*l)<1e-12);
                if(i<rate/4)continue;
                energy+=x*x;
                error+=(l-x)*(l-x);
            }
            const double residual=std::sqrt(error/energy);
            check(residual<.00015);
            worst=std::max(worst,residual);
            // After the last crest, recovery may wait at most one bass
            // half-cycle plus jitter. No permanent attenuation.
            for(unsigned i=0;i<rate/4;++i){
                double l=.1,r=-.05;
                lim.process(l,r);
                check(l<=.1&&r==-.5*l);
            }
            check(lim.current_gain()>.95);
        }
    }
    std::cout<<"60 sustained bass cases, worst normalized RMS error "<<worst<<"\n";
}
void transient_after_bass(){
    PeakLimiter lim;
    check(lim.configure(48000,true,0.,100.));
    auto pulse=[&](double x){
        double r=-.5*x;
        lim.process(x,r);
        check(r==-.5*x&&std::abs(x)<=1.);
        return x;
    };
    check(pulse(2.)==1.);
    for(int i=0;i<479;++i)pulse(0.);
    check(pulse(2.)==1.);
    for(int i=0;i<120;++i)check(pulse(.5)==.25);
    // A louder transient must interrupt the hold immediately, then
    // recover normally even though the bass hold had time remaining.
    check(pulse(4.)==1.);
    check(pulse(.5)>.125);
    check(lim.configure(48000,true,0.,100.)&&pulse(.5)==.5);
}
int main(){
    sustained_bass();
    transient_after_bass();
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
