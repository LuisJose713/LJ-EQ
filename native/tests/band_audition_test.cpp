#include <ljeq/band_audition.hpp>
#include <ljeq/system_profile.hpp>
#include <complex>
#include <iostream>
#include <stdexcept>
#include <limits>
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
    for(unsigned fs:{44100u,48000u,96000u,192000u}){
        StereoAudition solo;
        std::array<float,256> input{},output{};
        check(!solo.process(input,output));
        ljeq_band_v1 b{1000,24,4,.85,LJEQ_BELL,1};
        check(solo.prepare(b,fs));
        for(double hz:{100.,1000.,10000.}){
            check(solo.prepare(b,fs));
            double energy=0,original=0;
            for(unsigned frame=0;frame<fs;frame+=128){
                for(unsigned i=0;i<128;++i){input[2*i]=float(.2*std::sin(2*std::numbers::pi*hz*(frame+i)/fs));input[2*i+1]=0;}
                check(solo.process(input,output));
                if(frame>fs/2)for(unsigned i=0;i<128;++i){energy+=output[2*i]*output[2*i];original+=input[2*i]*input[2*i];check(output[2*i+1]==0);}
            }
            const auto db=10*std::log10(energy/original);
            check(hz==1000?std::abs(db+12)<.05:db< -40);
        }
        input[0]=std::numeric_limits<float>::quiet_NaN();check(!solo.process(input,output));
        check(!solo.process(std::span(input).first(3),std::span(output).first(3)));
    }
    std::cout<<"OK: temporary band audition, stereo PCM isolation and APO export at four rates\n";
}
