#include <ljeq/loudness.hpp>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("LRA regression");}
int main(){
    auto g=std::make_unique<LoudnessRange>();auto power=[](double lu){return std::pow(10.,(lu+.691)/10.);};
    g->push(0);g->push(power(-80));check(!g->read().ready);
    for(unsigned i=0;i<100;++i){g->push(power(-30));g->push(power(-20));g->push(power(-60));}
    auto r=g->read();check(r.ready&&!r.stable&&r.accepted==200&&std::abs(r.range-10)<1e-10);
    g->reset();for(unsigned i=0;i<571;++i)g->push(power(-23));r=g->read();check(r.ready&&r.stable&&r.range==0);
    for(unsigned i=571;i<LoudnessRange::capacity;++i)g->push(power(-23));check(g->read().ready);g->push(0);check(g->read().overflow&&!g->read().ready);g->reset();check(!g->read().overflow);
    auto l=std::make_unique<Loudness>();
    for(double separation:{5.,10.,20.}){
        constexpr unsigned rate=48000;check(l->configure(rate,2));std::vector<float> pcm(rate*2);
        for(unsigned sec=0;sec<40;++sec){double amp=.1*std::pow(10.,sec<20?0.:-separation/20.);for(unsigned i=0;i<rate;++i)pcm[2*i]=pcm[2*i+1]=float(amp*std::sin(2*std::numbers::pi*1000*i/rate));check(l->push(pcm));}
        r=l->read_range();check(r.ready&&!r.stable&&r.windows==371&&std::abs(r.range-separation)<1.);
        std::cout<<"Step "<<separation<<" LU: LRA "<<r.range<<" LU, "<<r.accepted<<"/"<<r.windows<<" windows\n";
        l->reset();check(!l->read_range().ready);
    }
    std::cout<<"OK: absolute/relative gates, percentiles, warmup, overflow, reset and three EBU-style step signals\n";
}
