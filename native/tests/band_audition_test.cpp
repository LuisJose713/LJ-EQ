#include <ljeq/band_audition.hpp>
#include <ljeq/system_profile.hpp>
#include <complex>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("band audition regression");}
double response(const Prepared& p,double hz){
    auto z=std::polar(1.,-2*std::numbers::pi*hz/p.rate);
    const auto& c=p.stages[0];
    return 20*std::log10(p.gain*std::abs((c.b0+c.b1*z+c.b2*z*z)/(1.+c.a1*z+c.a2*z*z)));
}
int main(){
    constexpr auto guid="{99887766-5544-3322-1100-AABBCCDDEEFF}";
    for(unsigned fs:{44100u,48000u,96000u,192000u}){
        ljeq_band_v1 b{1000,24,4,.85,LJEQ_BELL,1};
        Prepared p{};check(prepare_audition(b,fs,p));
        check(std::abs(response(p,1000)+12)<1e-6);
        check(response(p,100)<-40&&response(p,10000)<-40);
        auto text=audition_profile(b,fs,2,guid);
        check(text.find("Preamp: -12 dB")!=text.npos&&text.find("Filter: ON BP Fc 1000.000000000000 Hz Q 4.000000000000")!=text.npos);
        check(text.find("Gain 24")==text.npos);
        b.kind=LJEQ_LOW;check(prepare_audition(b,fs,p));
        check(std::abs(response(p,100)+12)<.01&&response(p,10000)<-50);
        check(audition_profile(b,fs,1,guid).find("Filter: ON LP")!=text.npos);
        b.kind=LJEQ_HIGH;check(prepare_audition(b,fs,p));
        check(response(p,100)<-50&&std::abs(response(p,10000)+12)<.01);
        check(audition_profile(b,fs,2,guid).find("Filter: ON HP")!=text.npos);
        check(audition_profile(b,fs,6,guid).empty());
        b.hz=0;check(!prepare_audition(b,fs,p)&&audition_profile(b,fs,2,guid).empty());
    }
    std::cout<<"OK: temporary band audition responses and APO export at four rates\n";
}
