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
    // Exercise the opt-in replay policy with the same historical samples,
    // exact fade and reference bank as the original default policy.
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
      for(unsigned count:{5u,8u,12u,16u}){
        for(auto domain:{EqDomain::linked,EqDomain::independent,EqDomain::mid_side}){
          Settings a{},b{},s{};a.count=b.count=count;s.count=16;
          a.preamp=b.preamp=s.preamp=-12;
          for(unsigned i=0;i<16;++i){
              a.bands[i].hz=b.bands[i].hz=s.bands[i].hz=40*std::pow(400.,i/15.);
              a.bands[i].gain=i%2?3:-3;b.bands[i].gain=i%2?-6:6;s.bands[i].gain=i%2?2:-2;
          }
          Prepared pa{},pb{},ps{};check(prepare(a,rate,pa)&&prepare(b,rate,pb)&&prepare(s,rate,ps));
          if(domain!=EqDomain::linked){
              pa.domain=pb.domain=domain;pa.second=pb.second=ps.stages;
              pa.second_count=pb.second_count=ps.count;pa.second_gain=pb.second_gain=ps.gain;
          }
          const auto limit=Engine::adaptive_replay_limit(pb,2);
          const auto stages=count+(domain==EqDomain::linked?count:16u);
          check(limit>=4&&limit<=8&&limit*stages<=4*max_bands*2);
          if(count==16)check(limit==4);
          if(count==8&&domain==EqDomain::linked)check(limit==8);
          const std::size_t h=rate/25,pre=h*2+17,fade=rate/50;
          const std::size_t warm=(h-2)/(limit-1),post=(h-2)/3+fade+100;
          auto fast=std::make_unique<Engine>(),old=std::make_unique<Engine>(),reference=std::make_unique<Engine>(),partition=std::make_unique<Engine>();
          check(fast->reset(pa,2)&&old->reset(pa,2)&&reference->reset(pb,2)&&partition->reset(pa,2));
          fast->enable_adaptive_replay();partition->enable_adaptive_replay();
          std::vector<float> x((pre+post)*2);
          for(std::size_t i=0;i<pre+post;++i){x[2*i]=.04f*std::sin(.037*i);x[2*i+1]=.03f*std::cos(.113*i);}
          auto y=x,z=x,o=x,r=x;
          check(!fast->process(y.data(),pre)&&!partition->process(z.data(),pre)&&!old->process(o.data(),pre));
          check(!reference->process(r.data()+2*(pre-h),h));
          check(fast->transition(pb)&&partition->transition(pb));
          // Exact completion frame, not merely an eventual revision.
          check(!fast->process(y.data()+2*pre,warm+fade-1)&&fast->transitioning());
          check(!fast->process(y.data()+2*(pre+warm+fade-1),1)&&!fast->transitioning());
          check(!fast->process(y.data()+2*(pre+warm+fade),post-warm-fade));
          for(std::size_t i=0;i<post;){const auto n=std::min<std::size_t>(post-i,1+i%97);check(!partition->process(z.data()+2*(pre+i),n));i+=n;}
          check(!old->process(o.data()+2*pre,post)&&!reference->process(r.data()+2*pre,post));
          for(std::size_t i=0;i<post;++i)for(std::size_t ch=0;ch<2;++ch){
              const auto k=2*(pre+i)+ch;const double time=i<warm?0:std::min(1.,double(i-warm+1)/fade);
              const double mix=time*time*(3.-2.*time);
              check(std::abs(y[k]-(o[k]+mix*(r[k]-o[k])))<1e-6);
              check(y[k]==z[k]);
          }
          check(!partition->transitioning());
          if(count==8&&domain==EqDomain::linked)
              std::cout<<"Native adaptive 8-band "<<rate<<" Hz: "<<1000.0*(warm+fade)/rate<<" ms vs "<<1000.0*((h-2)/3+fade)/rate<<" ms default PCM completion\n";
        }
      }
    }
    std::cout<<"OK: incremental history catch-up, wrapped history, reference smooth crossfade and block partition invariance at four sample rates\n";
  } catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
