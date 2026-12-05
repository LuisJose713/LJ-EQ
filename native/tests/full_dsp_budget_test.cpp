#include <ljeq/direct_effect.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("full DSP budget regression");}
int main(){
    using Clock=std::chrono::steady_clock;
    const double ceiling=std::pow(10.,-.05);
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned frames:{64u,256u,1024u}){
        ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);s.count=LJEQ_MAX_BANDS;
        for(unsigned i=0;i<LJEQ_MAX_BANDS;++i){s.bands[i].hz=40*std::pow(400.,i/double(LJEQ_MAX_BANDS-1));s.bands[i].gain_db=i%2?6:-3;}
        DirectEffect effect;check(effect.lock(rate,2,frames,s)==LJEQ_OK);
        check(effect.configure_lookahead(-1,100,5)==LJEQ_OK&&effect.configure_peak_meter(1)==LJEQ_OK);
        uint32_t delay=0;check(effect.latency_frames(delay)==LJEQ_OK&&delay==std::ceil(rate*.005));
        std::vector<float> x(frames*2),y(frames*2);std::vector<double> elapsed;elapsed.reserve(500);
        bool reduced=false;
        for(unsigned k=0;k<600;++k){
            for(unsigned i=0;i<frames;++i){x[2*i]=.95f*std::sin(.13*(k*frames+i));x[2*i+1]=.7f*std::cos(.07*(k*frames+i));}
            if(k%31==0){s.bands[5].gain_db=k%2?6:-6;const auto rc=effect.submit(s);check(rc==LJEQ_OK||rc==LJEQ_BUSY);}
            const auto start=Clock::now();auto r=effect.process(x,y,frames);const auto end=Clock::now();
            check(r.status==LJEQ_OK);for(float v:y)check(std::isfinite(v)&&std::abs(v)<=ceiling+1e-7);
            ljeq_meter_v3 m{};check(effect.meter(m)==LJEQ_OK&&m.peak_flags==3&&m.audio.audio.frames==uint64_t(k+1)*frames&&m.audio.audio.clip_blocks==0);
            check(m.reconstructed_l>=m.audio.audio.peak_l&&m.reconstructed_r>=m.audio.audio.peak_r);
            check(m.audio.limiter_min_gain>=0&&m.audio.limiter_min_gain<=m.audio.limiter_end_gain&&m.audio.limiter_end_gain<=1);
            reduced|=m.audio.limiter_min_gain<.99f;
            if(k>=100)elapsed.push_back(std::chrono::duration<double,std::micro>(end-start).count());
        }
        check(reduced);
        std::sort(elapsed.begin(),elapsed.end());const double budget=1e6*frames/rate;
        const auto misses=std::count_if(elapsed.begin(),elapsed.end(),[&](double t){return t>budget;});
        std::cout<<rate<<" Hz / "<<frames<<" frames: budget "<<budget<<" us, p99 "<<elapsed[494]<<" us, max "<<elapsed.back()<<" us, misses "<<misses<<"/500\n";
    }
    // Timing is informational on a non-RT OS, not a deadline guarantee.
}
