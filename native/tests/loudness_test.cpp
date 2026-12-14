#include <ljeq/loudness.hpp>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <memory>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("loudness regression");}
int main(){
    unsigned cases=0;
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u})for(unsigned channels:{1u,2u}){
        auto a=std::make_unique<Loudness>(),b=std::make_unique<Loudness>();auto& l=*a;auto& split=*b;check(l.configure(rate,channels)&&split.configure(rate,channels));
        std::vector<float> x(rate*4*channels);
        for(unsigned i=0;i<rate*4;++i)for(unsigned c=0;c<channels;++c)x[i*channels+c]=.1f*std::sin(2*std::numbers::pi*997*i/rate);
        check(l.push(std::span(x).first((rate*4/10-1)*channels))&&!l.read().momentary_ready);
        check(l.push(std::span(x).subspan((rate*4/10-1)*channels,channels))&&l.read().momentary_ready&&!l.read().short_ready);
        check(l.push(std::span(x).subspan(rate*4/10*channels)));
        const auto m=l.read();const double expected=-23.01+(channels==2?10*std::log10(2.):0);
        check(m.short_ready&&std::abs(m.momentary-expected)<.15&&std::abs(m.short_term-expected)<.15);
        for(std::size_t p=0;p<x.size();){auto n=std::min(x.size()-p,std::size_t(113*channels));check(split.push(std::span(x).subspan(p,n)));p+=n;}
        auto s=split.read();check(s.momentary==m.momentary&&s.short_term==m.short_term);
        check(!l.configure(rate,3)&&l.read().short_term==m.short_term);
        l.reset();check(!l.read().momentary_ready&&!l.read().short_ready);
        std::fill(x.begin(),x.end(),0.f);x[0]=std::numeric_limits<float>::quiet_NaN();check(l.push(x));s=l.read();check(s.short_ready&&std::isinf(s.short_term)&&s.short_term<0&&std::isinf(s.momentary));
        std::cout<<rate<<" Hz / "<<channels<<" ch: M "<<m.momentary<<" S "<<m.short_term<<" LUFS\n";++cases;
    }
    auto ptr=std::make_unique<Loudness>();auto& l=*ptr;check(!l.configure(48001,2)&&!l.push({}));
    std::cout<<"OK: "<<cases<<" K-weighted loudness configurations, windows, channel sum, partition invariance and silence\n";
}
