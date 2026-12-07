#include <ljeq/spectrum_advisor.hpp>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace ljeq;
int main(){
    unsigned checks=0;auto check=[&](bool v){if(!v)throw std::runtime_error("spectrum advice");++checks;};
    std::array<float,96> l{},r{};l.fill(-100);r.fill(-100);SpectrumAdvice a{};
    check(spectrum_advice(l,r,a)&&!a.signal&&a.lo_hz==0);
    for(unsigned i=0;i<96;++i){l.fill(-100);r.fill(-100);l[i]=-10;r[i]=-20;
        check(spectrum_advice(l,r,a)&&a.signal&&a.left_db==-10&&a.right_db==-20);
        check(std::abs(a.lo_hz-20*std::pow(1000.,i/96.))<1e-9&&a.hi_hz>a.lo_hz);
        check(spectrum_advice(r,l,a)&&a.left_db==-20&&a.right_db==-10);
    }
    const auto prior=a;l[0]=std::numeric_limits<float>::quiet_NaN();check(!spectrum_advice(l,r,a)&&a.lo_hz==prior.lo_hz);
    l[0]=13;check(!spectrum_advice(l,r,a));l[0]=-101;check(!spectrum_advice(l,r,a));
    check(!spectrum_advice(std::span<const float>(l.data(),95),r,a));
    std::array<float,4097> x{},y{};
    for(unsigned fs:{44100u,48000u,96000u,192000u})for(unsigned fft:{1024u,2048u,4096u,8192u}){
        const unsigned n=fft/2+1;auto xs=std::span<const float>(x.data(),n),ys=std::span<const float>(y.data(),n);
        x.fill(0);y.fill(0);x[0]=1;check(spectrum_advice_linear(xs,ys,fft,fs,a)&&!a.signal);
        unsigned k=unsigned(std::round(1000.*fft/fs));x[k]=.5f;y[k]=.25f;
        check(spectrum_advice_linear(xs,ys,fft,fs,a)&&a.signal);
        check(std::abs(a.left_db-20*std::log10(.5))<1e-5&&std::abs(a.right_db-20*std::log10(.25))<1e-5);
        check(a.lo_hz>500&&a.hi_hz<1500);
        x[k]=-1;check(!spectrum_advice_linear(xs,ys,fft,fs,a));
    }
    check(!spectrum_advice_linear(x,y,8191,48000,a));check(!spectrum_advice_linear(x,y,8192,0,a));
    std::cout<<"PASS: "<<checks<<" spectrum advisor checks\n";
}
