#include <ljeq/engine.hpp>
#include <iostream>
#include <vector>
#include <memory>
#include <stdexcept>
using namespace ljeq;
void check(bool x){if(!x)throw std::runtime_error("incremental transition regression");}
int main(){
  try {
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        Settings a{},b{};a.count=b.count=max_bands;a.preamp=b.preamp=-12;
        for(unsigned i=0;i<max_bands;++i){a.bands[i].hz=b.bands[i].hz=40*std::pow(400.,i/double(max_bands-1));a.bands[i].gain=i%2?3:-3;b.bands[i].gain=i%2?-6:6;}
        Prepared pa{},pb{};check(prepare(a,rate,pa)&&prepare(b,rate,pb));
        auto e=std::make_unique<Engine>(),split=std::make_unique<Engine>(),reference=std::make_unique<Engine>(),old=std::make_unique<Engine>();
        check(e->reset(pa,2)&&split->reset(pa,2)&&reference->reset(pb,2)&&old->reset(pa,2));
        const std::size_t h=rate/25,pre=h*2+17,fade=rate/50;
        const std::size_t warm=(h-2)/3; // first fade frame when pending <= 4
        const std::size_t post=warm+fade+100;
        std::vector<float> x((pre+post)*2);
        for(std::size_t i=0;i<pre+post;++i){x[2*i]=.08f*std::sin(.037*i);x[2*i+1]=.07f*std::cos(.113*i);}
        auto y=x,z=x,o=x,r=x;
        check(!e->process(y.data(),pre)&&!split->process(z.data(),pre)&&!old->process(o.data(),pre));
        check(!reference->process(r.data()+2*(pre-h),h));
        check(e->transition(pb)&&split->transition(pb)&&!e->transition(pa));
        check(!e->process(y.data()+2*pre,post)&&!e->transitioning());
        for(std::size_t i=0;i<post;){const auto n=std::min<std::size_t>(post-i,1+i%97);check(!split->process(z.data()+2*(pre+i),n));i+=n;}
        check(!old->process(o.data()+2*pre,post)&&!reference->process(r.data()+2*pre,post));
        for(std::size_t i=0;i<post;++i)for(std::size_t c=0;c<2;++c){const auto k=2*(pre+i)+c;const double t=i<warm?0:std::min(1.,double(i-warm+1)/fade);const double mix=t*t*(3.-2.*t);check(std::abs(y[k]-(o[k]+mix*(r[k]-o[k])))<1e-6);check(y[k]==z[k]);}
        check(!split->transitioning());
    }
    std::cout<<"OK: incremental history catch-up, wrapped history, reference smooth crossfade and block partition invariance at four sample rates\n";
  } catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
