#include <ljeq/direct_effect.hpp>
#include <array>
#include <cmath>
#include <numbers>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("dynamic live regression");}
int main(){
    for(unsigned fs:{44100u,48000u,96000u,192000u}){
        ljeq_settings_v1 flat{};check(ljeq_defaults(&flat,sizeof(flat))==LJEQ_OK);
        DirectEffect effect;check(effect.lock(fs,2,512,flat)==LJEQ_OK);
        ljeq_dynamic_band_v1 b{sizeof(b),1,1000,4,-40,-12,2,50};
        std::array<float,1024> in{},out{};uint64_t clock=0;
        auto measure=[&](unsigned blocks){
            double sum_in=0,sum_out=0;
            for(unsigned k=0;k<blocks;++k){
                for(unsigned i=0;i<512;++i){const float v=float(.2*std::sin(2*std::numbers::pi*1000*double(clock++)/fs));in[2*i]=v;in[2*i+1]=-.5f*v;}
                check(effect.process(in,out,512).status==LJEQ_OK);
                for(unsigned i=0;i<512;++i){
                    check(std::isfinite(out[2*i])&&std::abs(out[2*i+1]+.5f*out[2*i])<1e-6);
                    if(k+16>=blocks){sum_in+=double(in[2*i])*in[2*i];sum_out+=double(out[2*i])*out[2*i];}
                }
            }
            return 10*std::log10(sum_out/sum_in);
        };
        const unsigned settle=fs/512+20;
        check(std::abs(measure(20))<1e-8);
        for(int i=0;i<7;++i){b.range_db=-2-i;check(effect.submit_dynamic_band(0,b)==LJEQ_OK);}
        b.range_db=-12;check(effect.submit_dynamic_band(0,b)==LJEQ_BUSY);
        measure(1);check(effect.submit_dynamic_band(0,b)==LJEQ_OK);
        check(std::abs(measure(settle)+12)<.08);
        b.range_db=-6;check(effect.submit_dynamic_band(0,b)==LJEQ_OK);
        measure(1);b.range_db=-18;check(effect.submit_dynamic_band(0,b)==LJEQ_OK);
        measure(1);b.range_db=-9;check(effect.submit_dynamic_band(0,b)==LJEQ_OK);
        check(std::abs(measure(settle)+9)<.08);
        auto bad=b;bad.enabled=2;check(effect.submit_dynamic_band(0,bad)==LJEQ_INVALID);
        check(effect.reset()==LJEQ_OK&&std::abs(measure(settle)+9)<.08);
        b.enabled=0;check(effect.submit_dynamic_band(0,b)==LJEQ_OK);
        check(std::abs(measure(settle))<1e-8);
    }
    std::cout<<"OK: live updates, queue pressure, coalescing, stereo continuity, reset and disable across four rates\n";
}
