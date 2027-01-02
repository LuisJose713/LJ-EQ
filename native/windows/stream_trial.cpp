// Offline validation of the same native profile mailbox used by the system APO.
// No endpoint, loopback, capture driver, player or audible output.
#include <ljeq/adaptive_bass.hpp>
#include <ljeq/direct_effect.hpp>
#include <array>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>

namespace {
bool check_stream(unsigned rate){
    constexpr unsigned block=256;
    ljeq_settings_v1 flat{};
    ljeq::DirectEffect host;
    ljeq::DynamicBands bank{};
    if(ljeq_defaults(&flat,sizeof(flat))!=LJEQ_OK||
       !ljeq::set_adaptive_bass(bank,rate,2)||
       host.lock(rate,2,block,flat)!=LJEQ_OK||host.bind_native(0)!=LJEQ_OK)return false;
    std::array<float,2*block> pcm{};
    for(unsigned revision=1;revision<=2;++revision){
        if(revision==2)bank={};
        if(host.submit_native(0,flat,flat,bank,revision)!=LJEQ_OK)return false;
        double in=0.,out=0.;
        for(unsigned offset=0;offset<rate;){
            const auto frames=std::min(block,rate-offset);
            for(unsigned i=0;i<frames;++i){
                const float x=float(.65*std::sin(2.*std::numbers::pi*42.*(offset+i)/rate));
                pcm[2*i]=x;pcm[2*i+1]=-.5f*x;
                if(offset+i>=rate/2)in+=double(x)*x;
            }
            if(host.process(pcm,pcm,frames).status!=LJEQ_OK)return false;
            for(unsigned i=0;i<frames;++i){
                const double y=pcm[2*i];
                if(!std::isfinite(y)||!std::isfinite(pcm[2*i+1])||
                   std::abs(y)>.892||std::abs(y*.5+pcm[2*i+1])>1.e-6)return false;
                if(offset+i>=rate/2)out+=y*y;
            }
            offset+=frames;
        }
        uint64_t processed=0;
        if(host.processed_revision(processed)!=LJEQ_OK||processed!=revision||in<=0||out<=0)return false;
        const auto gain=10.*std::log10(out/in);
        std::cout<<rate<<" Hz, revision "<<revision<<", 42 Hz: "<<gain<<" dB\n";
        if(std::abs(gain-(revision==1?-3.07:0.))>.08)return false;
    }
    return true;
}
}
int main(int argc,char**){
    if(argc!=1)return 64;
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u})
        if(!check_stream(rate))return 1;
    return 0;
}
