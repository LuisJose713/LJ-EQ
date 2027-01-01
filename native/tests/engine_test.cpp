#include <ljeq/engine.hpp>
#include <iostream>
#include <memory>
#include <vector>
#include <stdexcept>
using namespace ljeq;
void check(bool x){if(!x)throw std::runtime_error("native DSP regression");}
// The independent L/R path is a scalar reference for the linked stereo
// cascade, including sparse stages, two-section cuts and checkpoint replay.
void compare_linked(){
    auto linked=std::make_unique<Engine>(),reference=std::make_unique<Engine>();
    Settings s{};s.count=max_bands;s.preamp=-3;
    for(unsigned i=0;i<max_bands;++i){
        s.bands[i]={Kind::bell,20.*std::pow(1000.,double(i)/(max_bands-1)),i%2?-2.:1.,1.3};
    }
    s.bands[0]={Kind::high_pass24,25,0,default_cut_q};
    s.bands[8].enabled=false;
    s.bands[max_bands-1]={Kind::low_pass24,18500,0,default_cut_q};
    for(unsigned edit=0;edit<3;++edit){
        if(edit==1)s.bands[16].gain=-4;
        if(edit==2)s.bands[29].gain=-2.25;
        Prepared p{};check(prepare(s,192000,p));
        check(edit?linked->transition(p):linked->reset(p,2));
        p.domain=EqDomain::independent;p.second=p.stages;p.second_gain=p.gain;p.second_count=p.count;
        check(edit?reference->transition(p):reference->reset(p,2));
        for(unsigned block=0;block<131;++block){
            std::array<float,128> a{};
            for(unsigned i=0;i<64;++i){
                const auto n=64*(edit*131+block)+i;
                a[2*i]=float(.09*std::sin(.043*n)+.03*std::cos(.0009*n));
                a[2*i+1]=float(.05*std::sin(.41*n)-.02*std::cos(.0011*n));
            }
            auto b=a;
            check(!linked->process(a.data(),64)&&!reference->process(b.data(),64));
            check(linked->transitioning()==reference->transitioning());
            for(unsigned i=0;i<a.size();++i)check(std::abs(a[i]-b[i])<1e-6f);
        }
        check(!linked->transitioning());
    }
}
int main(){
    compare_linked();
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
