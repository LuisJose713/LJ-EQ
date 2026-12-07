#include <ljeq/drift_resampler.hpp>
#include <iostream>
#include <memory>
#include <limits>
#include <stdexcept>
#include <vector>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("drift resampler regression");}
int main(){
    constexpr std::size_t block=480,target=1024;constexpr int blocks=6000;
    for(double ppm:{-300.,0.,300.}){
        auto r=std::make_unique<DriftResampler<2>>(target);
        std::vector<float> input((target+block+2)*2),out(block*2);
        std::uint64_t index=0;double fractional=0,power=0;std::size_t measured=0;
        auto feed=[&](std::size_t n){for(std::size_t i=0;i<n;++i,++index){input[i*2]=.25f*std::sin(2*std::numbers::pi*1000*index/48000);input[i*2+1]=0;}check(r->push(input,n)==n);};
        feed(target);std::size_t minq=16384,maxq=0;
        for(int b=0;b<blocks;++b){fractional+=block*(1+ppm/1e6);auto n=static_cast<std::size_t>(fractional);fractional-=n;feed(n);
            // Startup can be delayed by one packet when the capture clock is slower.
            auto got=r->render(out,block);if(b>10)check(got==block);
            if(b>blocks-1000){auto s=r->stats();minq=std::min(minq,s.queued_frames);maxq=std::max(maxq,s.queued_frames);for(std::size_t i=0;i<block;++i){power+=double(out[2*i])*out[2*i];check(out[2*i+1]==0);++measured;}}
        }
        auto s=r->stats();check(s.dropped_frames==0&&s.missing_frames<=block);check(minq>700&&maxq<1700);check(std::abs(s.correction_ppm-ppm)<20);
        const double db=10*std::log10(power/measured/(.25*.25/2));check(std::abs(db)<.02);
        std::cout<<"clock "<<ppm<<" ppm: correction "<<s.correction_ppm<<" ppm, queue "<<minq<<".."<<maxq<<", level "<<db<<" dB\n";
    }
    auto r=std::make_unique<DriftResampler<1,1024>>(128);float y[64];std::fill_n(y,64,1.f);check(r->render(y,64)==0);for(float v:y)check(v==0);
    std::vector<float> x(1200,.25f);check(r->push(x,1200)==1024&&r->stats().dropped_frames==176);check(r->render(y,64)==64);for(float v:y)check(std::abs(v-.25f)<1e-6);
    bool starved=false;for(int i=0;i<20;++i){const auto got=r->render(y,64);if(got<64){starved=true;for(std::size_t k=got;k<64;++k)check(y[k]==0);break;}}
    check(starved&&!r->stats().primed);std::vector<float> refill(256,.25f);check(r->push(refill,256)==256&&r->render(y,64)==64);for(float v:y)check(std::abs(v-.25f)<1e-6);
    check(r->push({},1)==0);check(r->render({},1)==0);
    constexpr float max=std::numeric_limits<float>::max();
    auto extreme=std::make_unique<DriftResampler<2,1024>>(128);
    std::vector<float> hostile(192*2,0.f);float result[2]{};
    for(std::size_t k=0;k<48;++k){
        const double a=.94*std::numbers::pi*(double(k)-23.);
        const double sinc=std::abs(a)<1e-12?1.:std::sin(a)/a;
        hostile[2*k]=std::copysign(max,sinc);hostile[2*k+1]=-hostile[2*k];
    }
    check(extreme->push(hostile,192)==192);check(extreme->render(result,1)==1);
    std::cout<<"Extreme output: "<<result[0]<<", "<<result[1]<<std::endl;
    check(std::isfinite(result[0])&&std::isfinite(result[1]));
    check(result[0]==max&&result[1]==-max);
    auto normal=std::make_unique<DriftResampler<2,1024>>(128);
    for(std::size_t k=0;k<192;++k){hostile[2*k]=1.5f;hostile[2*k+1]=-.25f;}
    check(normal->push(hostile,192)==192);check(normal->render(result,1)==1);
    check(std::abs(result[0]-1.5f)<1e-6f&&std::abs(result[1]+.25f)<1e-6f);
    std::cout<<"OK: extreme finite PCM saturation and normal headroom preserved\n";
    std::cout<<"OK: simulated 3 x 60 seconds, clock correction, stereo isolation, level, overflow and startup silence\n";
}
