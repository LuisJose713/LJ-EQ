#include <ljeq/api.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <iostream>
#include <stdexcept>
#include <memory>
#include <utility>
#include <tuple>
void check(bool ok){if(!ok)throw std::runtime_error("split EQ regression");}
int main(){
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        ljeq_settings_v1 flat{},a{},b{};
        check(ljeq_defaults(&flat,sizeof(flat))==LJEQ_OK);
        a=b=flat;a.bands[3].hz=b.bands[3].hz=1000;
        a.bands[3].gain_db=-12;b.bands[3].gain_db=6;
        ljeq_engine* raw=nullptr;check(ljeq_create(rate,2,&flat,&raw)==LJEQ_OK);
        std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> e(raw,ljeq_destroy);
        std::array<float,1024> pcm{};
        uint64_t clock=0;
        auto measure=[&](double l,double r){
            double sum_l=0,sum_r=0,ref=0;
            // Continue input across block boundaries; discard warmup/fade.
            for(unsigned block=0;block<300;++block){
                for(unsigned i=0;i<512;++i){
                    const auto x=.04*std::sin(2*std::numbers::pi*1000*double(clock++)/rate);
                    pcm[2*i]=float(l*x);pcm[2*i+1]=float(r*x);
                    if(block>=250)ref+=x*x;
                }
                check(ljeq_process(e.get(),pcm.data(),512)==LJEQ_OK);
                if(block>=250)for(unsigned i=0;i<512;++i){sum_l+=double(pcm[2*i])*pcm[2*i];sum_r+=double(pcm[2*i+1])*pcm[2*i+1];}
            }
            return std::pair{10*std::log10(sum_l/ref),10*std::log10(sum_r/ref)};
        };
        auto revision=[&](uint64_t expected){uint64_t observed=0;check(ljeq_processed_revision(e.get(),&observed)==LJEQ_OK&&observed==expected);};
        auto near=[](double x,double y){return std::abs(x-y)<.025;};
        check(ljeq_submit_split(e.get(),LJEQ_EQ_LR,&a,&b,1)==LJEQ_OK);
        auto [l,r]=measure(1,1);check(near(l,-12)&&near(r,6));revision(1);
        auto bad=b;bad.width=90;check(ljeq_submit_split(e.get(),LJEQ_EQ_MS,&a,&bad,2)==LJEQ_INVALID);
        bad=b;bad.bands[3].gain_db=25;check(ljeq_submit_split(e.get(),LJEQ_EQ_MS,&a,&bad,2)==LJEQ_INVALID);
        check(ljeq_submit_split(e.get(),0,&a,&b,2)==LJEQ_INVALID);
        check(ljeq_submit_split(e.get(),LJEQ_EQ_MS,&a,&b,2)==LJEQ_OK);
        std::tie(l,r)=measure(1,1);check(near(l,-12)&&near(r,-12));revision(2);
        std::tie(l,r)=measure(1,-1);check(near(l,6)&&near(r,6));
        // Isolate the side path with a correlated signal; opposite-phase signal
        // sees the side filter without contaminating the center.
        b.bypass=1;check(ljeq_submit_split(e.get(),LJEQ_EQ_MS,&a,&b,3)==LJEQ_OK);
        std::tie(l,r)=measure(1,-1);check(near(l,0)&&near(r,0));revision(3);
        check(ljeq_submit_revision(e.get(),&flat,4)==LJEQ_OK);
        std::tie(l,r)=measure(1,1);check(near(l,0)&&near(r,0));revision(4);
        // Strong center boost: linked limiter follows reconstructed L/R, not M/S.
        a.bands[3].gain_db=24;check(ljeq_configure_limiter(e.get(),1,-1,100)==LJEQ_OK);
        check(ljeq_submit_split(e.get(),LJEQ_EQ_MS,&a,&b,5)==LJEQ_OK);
        for(unsigned block=0;block<200;++block){
            for(unsigned i=0;i<512;++i)pcm[2*i]=pcm[2*i+1]=float(.25*std::sin(2*std::numbers::pi*1000*double(clock++)/rate));
            check(ljeq_process(e.get(),pcm.data(),512)==LJEQ_OK);
            for(unsigned i=0;i<512;++i)check(std::abs(pcm[2*i])<=std::pow(10.,-.05)+1e-6&&std::abs(pcm[2*i]-pcm[2*i+1])<1e-6);
        }
        revision(5);
        ljeq_meter_v2 meter{};check(ljeq_meter_read_v2(e.get(),&meter,sizeof(meter))==LJEQ_OK&&meter.limiter_end_gain<.5f);
        raw=nullptr;check(ljeq_create(rate,1,&flat,&raw)==LJEQ_OK);
        std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> mono(raw,ljeq_destroy);
        check(ljeq_submit_split(mono.get(),LJEQ_EQ_MS,&a,&b,1)==LJEQ_INVALID);
    }
    std::cout<<"OK: independent LR and MS response at four rates, revision, bypass, linked return, invalid input and post-matrix limiter\n";
}
