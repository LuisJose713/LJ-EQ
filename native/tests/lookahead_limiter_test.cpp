#include <ljeq/lookahead_limiter.hpp>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <limits>
#include <vector>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("lookahead limiter regression");}
int main(){
    const double ceiling=std::pow(10.,-1./20.);
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(double ms:{1.,5.,10.}){
        auto l=std::make_unique<LookaheadLimiter>();check(l->configure(rate,true,-1,100,ms));const auto d=l->delay_frames();check(d==static_cast<std::size_t>(std::ceil(rate*ms*.001)));
        // Below-ceiling impulse is delayed exactly, with unity gain.
        for(std::size_t i=0;i<=d+1;++i){double a=i==0?.25:0,b=-a/2;l->process(a,b);check(a==(i==d?.25:0)&&b==-a/2);}
        l->reset();const auto pulse=d*3;double prior=1.;bool anticipates=false;
        for(std::size_t i=0;i<d*6+1;++i){double a=i==pulse?2.:.25,b=-a/4;l->process(a,b);check(std::abs(a)<=ceiling+1e-12&&std::abs(b+a/4)<1e-12);if(i>=pulse&&i<pulse+d){check(l->current_gain()<=prior+1e-12);if(l->current_gain()<.99)anticipates=true;}prior=l->current_gain();if(i==pulse+d)check(std::abs(a-ceiling)<1e-10);}
        check(anticipates);
        // Repeated varying peaks, ring wraps, bounded output and stereo linkage.
        l->reset();for(unsigned i=0;i<50000;++i){double a=2.5*std::sin(i*.19),b=-a*.3;l->process(a,b);check(std::isfinite(a)&&std::abs(a)<=ceiling+1e-12&&std::abs(b+a*.3)<1e-12);}
        check(!l->configure(rate,true,-1,100,11)&&l->delay_frames()==d);
        check(l->configure(rate,false,-1,100,ms)&&l->delay_frames()==0);double a=2,b=.5;l->process(a,b);check(a==2&&b==.5);
        a=std::numeric_limits<double>::quiet_NaN();l->process(a,b);check(a==0&&b==.5);
    }
    std::cout<<"OK: 12 lookahead configurations, exact delay, anticipatory attack, stereo ceiling, wrap and invalid settings\n";
}
