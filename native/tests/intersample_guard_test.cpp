#include <ljeq/direct_effect.hpp>
#include <ljeq/oversampled_peak.hpp>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <array>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("intersample guard regression");}
void check_ceiling(const ljeq_settings_v1& s,unsigned rate,double db,double release){
    DirectEffect effect;
    check(effect.lock(rate,2,128,s)==LJEQ_OK);
    check(effect.configure_intersample(db,release)==LJEQ_OK);
    const double cap=std::pow(10.,db/20.);
    std::array<float,256> in{},out{};
    OversampledPeak meter;OversampledPeak::Peaks p{};
    // Repeated ++-- is below the ceiling at sample times, but has a
    // reconstructed peak above it. The stereo gain must track both channels.
    for(unsigned i=0;i<128;++i){
        in[2*i]=float((i%4<2?.9:-.9)*cap);in[2*i+1]=-.5f*in[2*i];
    }
    check(meter.measure(in,128,2,p)&&p.left>cap*1.2);
    meter.reset();
    for(unsigned block=0;block<64;++block){
        if(block==5)in.fill(0);
        if(block>5&&block<62)for(unsigned i=0;i<128;++i){
            const unsigned n=block*128+i;
            in[2*i]=n%127==0?9.f:float(.85*cap*std::sin(n*.1));
            in[2*i+1]=n%371==0?-12.f:float(.85*cap*std::cos(n*.17));
        }
        if(block>=62)in.fill(0);
        check(effect.process(in,out,128).status==LJEQ_OK&&meter.measure(out,128,2,p));
        check(std::max(p.left,p.right)<=cap+1e-7);
        if(block<5){
            check(p.left>.55*cap);
            for(unsigned i=0;i<128;++i)check(out[2*i+1]==-.5f*out[2*i]);
        }
    }
    check(effect.reset()==LJEQ_OK);
    in.fill(0);in[0]=float(8.*cap);
    check(effect.process(in,out,128).status==LJEQ_OK);
    check(out[62]>.6*cap&&out[62]<=cap);
}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    for(unsigned rate:{44100u,192000u})for(double release:{10.,1000.})
        for(double db:{-12.,-3.,-.1,0.})check_ceiling(s,rate,db,release);
    const double cap=std::pow(10.,-.05);
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned ch:{1u,2u}){
        DirectEffect effect;check(effect.lock(rate,ch,512,s)==LJEQ_OK);
        check(effect.configure_intersample(-1,100)==LJEQ_OK);
        uint32_t delay=0;check(effect.latency_frames(delay)==LJEQ_OK&&delay==31);
        check(effect.configure_intersample(-13,100)==LJEQ_INVALID&&effect.latency_frames(delay)==LJEQ_OK&&delay==31);
        std::array<float,1024> in{},out{};
        in[0]=.1f;if(ch==2)in[1]=-.05f;
        check(effect.process(in,out,64).status==LJEQ_OK);
        for(unsigned i=0;i<31;++i)check(out[i*ch]==0);
        check(out[31*ch]==.1f);
        check(effect.reset()==LJEQ_OK&&effect.latency_frames(delay)==LJEQ_OK&&delay==31);
        // An ordinary plateau has no intersample overshoot in steady state.
        // Summing the magnitudes of the taps used to attenuate even this case.
        in.fill(.65f);
        check(effect.process(in,out,512).status==LJEQ_OK&&out[511*ch]==.65f);
        check(effect.reset()==LJEQ_OK);
        OversampledPeak meter;OversampledPeak::Peaks p{};
        double max=0,min_gain=1;
        for(unsigned k=0;k<100;++k){
            const unsigned frames=1+(k*37)%512;
            for(unsigned i=0;i<frames;++i){
                const auto n=k*512+i;
                const double v=k<30?1.2*std::sin(std::numbers::pi*(double(n%4)/2.+.25)):
                    k<60?1.4*std::sin(.071*n)+.8*std::cos(1.93*n):
                    k<99?(i%17==0?3.:-.5):0.;
                in[i*ch]=float(v);if(ch==2)in[i*ch+1]=-.25f*in[i*ch];
            }
            check(effect.process(in,out,frames).status==LJEQ_OK);
            check(meter.measure(out,frames,ch,p));
            max=std::max({max,p.left,p.right});
            for(unsigned i=0;i<frames;++i)if(ch==2)check(std::abs(out[i*ch+1]+.25f*out[i*ch])<1e-6);
            ljeq_meter_v2 m{};check(effect.meter(m)==LJEQ_OK);min_gain=std::min(min_gain,double(m.limiter_min_gain));
        }
        in.fill(0);check(effect.process(in,out,128).status==LJEQ_OK&&meter.measure(out,128,ch,p));
        check(std::max({max,p.left,p.right})<=cap+1e-7&&min_gain<.8);
        check(effect.configure_limiter(0,-1,100)==LJEQ_OK&&effect.latency_frames(delay)==LJEQ_OK&&delay==0);
        in[0]=.25f;check(effect.process(in,out,1).status==LJEQ_OK&&out[0]==.25f);
    }
    std::cout<<"OK: eight configurations, bounded reconstruction, stereo linkage, reset, fixed delay and mode switching\n";
}
