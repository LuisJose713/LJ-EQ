#include <ljeq/direct_effect.hpp>
#include <array>
#include <cmath>
#include <numbers>
#include <iostream>
#include <stdexcept>
#include <limits>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("dynamic EQ regression");}
int main(){
    for(unsigned fs:{44100u,48000u,96000u,192000u})for(unsigned ch:{1u,2u}){
        ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
        DirectEffect effect;check(effect.lock(fs,ch,512,s)==LJEQ_OK);
        ljeq_dynamic_band_v1 band{sizeof(band),1,1000,4,-30,-12,5,50};
        check(effect.configure_dynamic_band(15,band)==LJEQ_OK);
        auto bad=band;bad.q=std::numeric_limits<double>::quiet_NaN();check(effect.configure_dynamic_band(15,bad)==LJEQ_INVALID);
        for(const auto slot:{LJEQ_DYNAMIC_SLOTS,std::numeric_limits<uint32_t>::max()}){
            check(effect.configure_dynamic_band(slot,band)==LJEQ_INVALID);
            check(effect.submit_dynamic_band(slot,band)==LJEQ_INVALID);
        }
        std::array<float,1024> in{},out{};uint64_t clock=0;
        auto measure=[&](double hz,double amp){
            double a=0,b=0;
            for(unsigned block=0;block<fs/256;++block){
                for(unsigned i=0;i<512;++i){
                    const auto v=float(amp*std::sin(2*std::numbers::pi*hz*double(clock++)/fs));
                    in[ch*i]=v;if(ch==2)in[ch*i+1]=-.125f*v;
                }
                check(effect.process(in,out,512).status==LJEQ_OK);
                if(block>=fs/512)for(unsigned i=0;i<512;++i){
                    a+=double(in[i*ch])*in[i*ch];b+=double(out[i*ch])*out[i*ch];
                    if(ch==2)check(std::abs(out[2*i+1]+.125f*out[2*i])<1e-6);
                }
            }
            return 10*std::log10(b/a);
        };
        check(std::abs(measure(1000,.01))<.03);
        check(std::abs(measure(1000,.2)+12)<.08);
        check(std::abs(measure(1000,.01))<.03);
        check(std::abs(measure(100,.2))<.03);
        check(effect.reset()==LJEQ_OK);
        check(std::abs(measure(1000,.2)+12)<.08);
        band.enabled=0;check(effect.configure_dynamic_band(15,band)==LJEQ_OK);
        check(std::abs(measure(1000,.2))<1e-7);
        // Disabled mode is bit-exact for flat EQ, even with irregular blocks.
        in[0]=.125f;in[1]=-.25f;check(effect.process(in,out,1).status==LJEQ_OK&&out[0]==in[0]);
    }
    std::cout<<"OK: level-dependent bell attenuation, off-band rejection, stereo link, release, reset, disable and validation at four rates\n";
}
