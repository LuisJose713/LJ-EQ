#include <ljeq/direct_effect.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("realtime budget regression");}
int main(){
    using Clock=std::chrono::steady_clock;
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned frames:{64u,256u,1024u}){
        ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);s.count=LJEQ_MAX_BANDS;s.preamp_db=-12;
        for(unsigned i=0;i<LJEQ_MAX_BANDS;++i){s.bands[i].hz=40*std::pow(400.,i/double(LJEQ_MAX_BANDS-1));s.bands[i].gain_db=i%2?3:-3;}
        DirectEffect effect;check(effect.lock(rate,2,frames,s)==LJEQ_OK);
        std::vector<float> x(frames*2),y(frames*2);std::vector<double> elapsed;elapsed.reserve(500);
        for(unsigned k=0;k<600;++k){
            for(unsigned i=0;i<frames;++i){x[2*i]=.1f*std::sin(.13*(k*frames+i));x[2*i+1]=.05f*std::cos(.07*(k*frames+i));}
            if(k%31==0){s.bands[5].gain_db=k%2?6:-6;const auto rc=effect.submit(s);check(rc==LJEQ_OK||rc==LJEQ_BUSY);}
            auto start=Clock::now();auto r=effect.process(x,y,frames);auto end=Clock::now();
            check(r.status==LJEQ_OK);for(float v:y)check(std::isfinite(v)&&std::abs(v)<=1);
            if(k>=100)elapsed.push_back(std::chrono::duration<double,std::micro>(end-start).count());
        }
        std::sort(elapsed.begin(),elapsed.end());const double budget=1e6*frames/rate;
        const auto misses=std::count_if(elapsed.begin(),elapsed.end(),[&](double t){return t>budget;});
        std::cout<<rate<<" Hz / "<<frames<<" frames: budget "<<budget<<" us, p99 "<<elapsed[494]<<" us, max "<<elapsed.back()<<" us, misses "<<misses<<"/500\n";
    }
    // Timing is informational: a non-RT test host is not a deadline guarantee.
}
