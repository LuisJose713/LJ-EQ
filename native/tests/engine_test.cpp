#include <ljeq/engine.hpp>
#include <iostream>
#include <vector>
#include <stdexcept>
using namespace ljeq;
void check(bool x){if(!x)throw std::runtime_error("native DSP regression");}
int main(){
    unsigned cases=0;
    for(double rate:{44100.,48000.,96000.,192000.})for(std::size_t n=5;n<=max_bands;++n){
        Settings s{};s.count=n;Prepared p{};Engine e;check(prepare(s,rate,p)&&e.reset(p,2));float flat[]={.25f,-.5f,0,1};check(!e.process(flat,2)&&flat[0]==.25f&&flat[1]==-.5f&&flat[3]==1);
        s.bands[0].gain=-6;check(prepare(s,rate,p)&&e.transition(p));check(!e.transition(p));
        std::size_t frames=static_cast<std::size_t>(rate);std::vector<float> signal(frames*2);double in=0,out=0;
        for(std::size_t i=0;i<frames;++i){float v=.1f*std::sin(2*std::numbers::pi*1000*i/rate);signal[2*i]=v;if(i>=frames/2)in+=double(v)*v;}
        check(!e.process(signal.data(),frames));for(std::size_t i=frames/2;i<frames;++i){double v=signal[2*i];out+=v*v;check(signal[2*i+1]==0);}
        check(std::abs(10*std::log10(out/in)+6)<.001);s.bypass=true;check(prepare(s,rate,p)&&e.transition(p));check(!e.process(signal.data(),frames));float b[]={.25f,-.5f};check(!e.process(b,1)&&b[0]==.25f&&b[1]==-.5f);++cases;
    }
    Settings bad{};Prepared p{};bad.bands[0].q=0;check(!prepare(bad,48000,p));bad.bands[0].q=1;bad.preamp=1;check(!prepare(bad,48000,p));bad.preamp=0;check(!prepare(bad,0,p));
    std::cout<<"OK: "<<cases<<" native DSP cases; unity, -6 dB tone, stereo isolation, transition, bypass and invalid settings\n";
}
