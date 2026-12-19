#include <ljeq/engine.hpp>
#include <iostream>
#include <vector>
#include <memory>
#include <stdexcept>
using namespace ljeq;
void check(bool x){if(!x)throw std::runtime_error("incremental transition regression");}
// A narrow 25 Hz resonance lasts longer than the replay buffer. Changing
// the other cascade must leave it continuous, even across callback boundaries.
void one_side(unsigned rate,EqDomain domain,unsigned edited,bool adaptive){
    Settings bass{},flat{},cut{};
    bass.count=flat.count=cut.count=max_bands;
    bass.bands[0]={Kind::bell,25,12,10};
    cut.bands[3]={Kind::bell,1000,-9,1};
    auto split=[&](const Settings& moving){
        Prepared p{},q{};
        check(prepare(edited?bass:moving,rate,p)&&prepare(edited?moving:bass,rate,q));
        p.domain=domain;p.second=q.stages;p.second_count=q.count;p.second_gain=q.gain;
        return p;
    };
    const auto a=split(flat),b=split(cut);
    auto live=std::make_unique<Engine>(),old=std::make_unique<Engine>(),fresh=std::make_unique<Engine>();
    check(live->reset(a,2)&&old->reset(a,2)&&fresh->reset(b,2));
    if(adaptive)live->enable_adaptive_replay();
    const std::size_t h=rate/25,pre=rate/4+17,fade=rate/50;
    const std::size_t warm=(h-2)/(adaptive?7:3),end=warm+fade,post=end+h;
    std::vector<float> pcm(2*(pre+post));
    for(std::size_t i=0;i<pre+post;++i){
        const double t=2*std::numbers::pi*i/rate;
        const double slow=.1*std::sin(25*t),fast=.08*std::sin(1000*t);
        const double u=edited?slow:fast,v=edited?fast:slow;
        pcm[2*i]=float(domain==EqDomain::mid_side?u+v:u);
        pcm[2*i+1]=float(domain==EqDomain::mid_side?u-v:v);
    }
    auto unchanged=pcm,updated=pcm;
    check(!old->process(unchanged.data(),pre+post));
    check(!fresh->process(updated.data()+2*(pre-h),h+post));
    check(!live->process(pcm.data(),pre)&&live->transition(b));
    for(std::size_t i=0;i<end-1;){
        const auto n=std::min<std::size_t>(end-1-i,1+i%97);
        check(!live->process(pcm.data()+2*(pre+i),n)&&live->transitioning());
        i+=n;
    }
    check(!live->process(pcm.data()+2*(pre+end-1),1)&&!live->transitioning());
    check(!live->process(pcm.data()+2*(pre+end),post-end));
    for(std::size_t i=0;i<post;++i){
        const auto k=2*(pre+i);
        auto component=[&](const auto& samples,unsigned c){
            if(domain==EqDomain::independent)return double(samples[k+c]);
            return (double(samples[k])+(c?-double(samples[k+1]):double(samples[k+1])))*.5;
        };
        const auto kept=1-edited;
        if(domain==EqDomain::independent)check(pcm[k+kept]==unchanged[k+kept]);
        else check(std::abs(component(pcm,kept)-component(unchanged,kept))<1e-7);
        const double mix=i<warm?0:smooth_transition(i-warm+1,fade);
        const double expected=std::lerp(component(unchanged,edited),component(updated,edited),mix);
        check(std::abs(component(pcm,edited)-expected)<1e-7);
    }
}
// The 25 Hz stage precedes both edits in the same cascade. Compare each
// fade with banks that have processed the complete input since frame zero.
void retained_bass(unsigned rate,EqDomain domain,unsigned channels){
    const bool split=domain!=EqDomain::linked;
    auto profile=[&](double hz,double gain){
        Settings s{};s.count=max_bands;
        s.bands[0]={Kind::bell,25,12,10};
        s.bands[10]={Kind::bell,hz,gain,1};
        Prepared p{};check(prepare(s,rate,p));p.domain=domain;
        if(split){
            p.second_count=p.count;p.second=p.stages;
            // Move only one component in each split domain.
            if(domain==EqDomain::independent)p.stages[10]={};
            else p.second[10]={};
        }
        return p;
    };
    const auto a=profile(1000,0),b=profile(6000,-9),c=profile(300,4);
    const std::size_t h=rate/25,fade=rate/50,pre=(rate/256)*128+h+127;
    const std::size_t total=pre+2*h+37;
    std::vector<float> x(total*channels);
    for(std::size_t i=0;i<total;++i){
        const double t=2*std::numbers::pi*i/rate;
        x[channels*i]=float(.08*std::sin(25*t)+.025*std::cos(6000*t));
        if(channels==2)x[2*i+1]=float(.07*std::cos(25*t)+.03*std::sin(300*t));
    }
    auto reference=[&](const Prepared& p){
        auto bank=std::make_unique<Engine>();auto y=x;
        check(bank->reset(p,channels)&&!bank->process(y.data(),total));
        return y;
    };
    const auto first=reference(a),second=reference(b),third=reference(c);
    auto live=std::make_unique<Engine>();
    live->enable_adaptive_replay();
    check(live->reset(a,channels)&&!live->process(x.data(),pre));
    std::size_t pos=pre;
    auto edit=[&](const Prepared& p,const auto& from,const auto& to){
        check(live->transition(p));
        const auto warm=(h+(pos-h)%128-2)/(split?7:3);
        const auto frames=warm+fade;
        check(pos+frames<total);
        for(std::size_t i=0;i<frames;){
            const auto n=std::min<std::size_t>(frames-i,1+i%73);
            check(!live->process(x.data()+channels*(pos+i),n));
            i+=n;check(live->transitioning()==(i<frames));
        }
        for(std::size_t i=0;i<frames;++i)for(unsigned ch=0;ch<channels;++ch){
            const auto k=(pos+i)*channels+ch;
            const double mix=i<warm?0:smooth_transition(i-warm+1,fade);
            check(std::abs(x[k]-std::lerp(double(from[k]),double(to[k]),mix))<1e-6);
        }
        pos+=frames;
    };
    edit(b,first,second);edit(c,second,third);
    check(!live->process(x.data()+channels*pos,total-pos));
    for(auto k=channels*pos;k<x.size();++k)check(std::abs(x[k]-third[k])<1e-6);
    // Reuse storage with short, silent history. Old delay state must not leak.
    std::array<float,128> zero{};
    check(live->reset(a,channels)&&!live->process(zero.data(),17)&&live->transition(b));
    for(std::size_t i=0;i<h;i+=64){
        check(!live->process(zero.data(),64));
        for(auto value:zero)check(value==0);
    }
}
int main(){
  try {
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        retained_bass(rate,EqDomain::linked,1);
        for(auto domain:{EqDomain::linked,EqDomain::independent,EqDomain::mid_side})
            retained_bass(rate,domain,2);
        for(auto domain:{EqDomain::independent,EqDomain::mid_side})
            for(unsigned edited:{0u,1u})for(bool adaptive:{false,true})one_side(rate,domain,edited,adaptive);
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
      for(unsigned count:{5u,8u,12u,16u,24u,LJEQ_MAX_BANDS}){
        for(auto domain:{EqDomain::linked,EqDomain::independent,EqDomain::mid_side}){
          Settings a{},b{},s{};a.count=b.count=count;s.count=max_bands;
          a.preamp=b.preamp=s.preamp=-12;
          for(unsigned i=0;i<max_bands;++i){
              a.bands[i].hz=b.bands[i].hz=s.bands[i].hz=40*std::pow(400.,i/double(max_bands-1));
              a.bands[i].gain=i%2?3:-3;b.bands[i].gain=i%2?-6:6;s.bands[i].gain=i%2?2:-2;
          }
          Prepared pa{},pb{},ps{};check(prepare(a,rate,pa)&&prepare(b,rate,pb)&&prepare(s,rate,ps));
          if(domain!=EqDomain::linked){
              // Exercise the full replay budget with BOTH cascades changed.
              pa.domain=pb.domain=domain;pb.second=ps.stages;
              pa.second_count=pb.second_count=ps.count;pa.second_gain=pb.second_gain=ps.gain;
          }
          const auto limit=Engine::adaptive_replay_limit(pb,2);
          const auto stages=count+(domain==EqDomain::linked?count:max_bands);
          check(limit>=4&&limit<=8&&limit*stages<=4*max_bands*2);
          if(count==max_bands)check(limit==4);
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
