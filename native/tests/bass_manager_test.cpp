#include <ljeq/bass_manager.hpp>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("bass manager regression");}
int main(){
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        BassManager b;BassManager::Config c{};c.trim_db={0,0,0};c.slots={2,0,1};
        check(b.process(1,1).pcm==std::array<float,3>{});check(!b.reset());
        check(b.configure(rate,c));BassManager::Frame y{};
        for(unsigned i=0;i<rate/2;++i)y=b.process(.25f,.25f);
        check(std::abs(y.pcm[1]-.25)<1e-6&&std::abs(y.pcm[0])<1e-6&&std::abs(y.pcm[2])<1e-6);
        check(b.reset());for(unsigned i=0;i<rate/2;++i)y=b.process(.25f,-.25f);
        check(std::abs(y.pcm[1])<1e-7);
        c.invert_sub=true;c.trim_db[2]=-6;check(b.configure(rate,c));
        for(unsigned i=0;i<rate/2;++i)y=b.process(.25f,.25f);
        check(std::abs(y.pcm[1]+.25*std::pow(10.,-.3))<1e-6);
        auto bad=c;bad.slots={0,0,2};check(!b.configure(rate,bad));bad=c;bad.slots[2]=3;check(!b.configure(rate,bad));bad=c;bad.trim_db[0]=7;check(!b.configure(rate,bad));
        y=b.process(.25f,.25f);check(std::abs(y.pcm[1]+.25*std::pow(10.,-.3))<1e-6);
        // Loud bass and quiet treble: only the sub protection should engage.
        c.invert_sub=false;c.trim_db={0,0,6};c.main_ceiling_db=-1;c.sub_ceiling_db=-6;check(b.configure(rate,c));
        const double subcap=std::pow(10.,-.3),maincap=std::pow(10.,-.05);
        for(unsigned i=0;i<rate/2;++i){y=b.process(1,1);check(std::abs(y.pcm[1])<=subcap+1e-7&&std::abs(y.pcm[0])<=maincap+1e-7&&std::abs(y.pcm[2])<=maincap+1e-7);}
        check(y.sub_gain<.3&&y.main_gain>.999&&std::abs(y.pcm[1]-subcap)<1e-6);
        // High-frequency left-only overload: channel mapping and independent bass protection.
        c.trim_db={6,6,0};check(b.configure(rate,c));bool limited=false;
        for(unsigned i=0;i<rate/2;++i){y=b.process(float(std::sin(2*std::numbers::pi*4000*i/rate)),0);check(y.pcm[0]==0&&std::abs(y.pcm[2])<=maincap+1e-7&&std::abs(y.pcm[1])<=subcap+1e-7);limited|=y.main_gain<.9;}
        check(limited&&y.sub_gain==1);
        check(b.reset());y=b.process(std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity());check(y.pcm==std::array<float,3>{});
        y=b.process(std::numeric_limits<float>::max(),-std::numeric_limits<float>::max());for(float v:y.pcm)check(std::isfinite(v)&&std::abs(v)<=1);
    }
    std::cout<<"OK: 2.1 mapping, mono bass averaging/cancellation, polarity, trims, separate ceilings, reset and invalid config at four rates\n";
}
