#include <ljeq/loudness.hpp>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("integrated loudness regression");}
int main(){
    auto g=std::make_unique<IntegratedGate>();
    const auto power=[](double l){return std::pow(10.,(l+.691)/10.);};
    g->push(0);g->push(power(-80));check(!g->read().ready);
    g->push(power(-23));g->push(power(-43));auto r=g->read();
    check(r.ready&&r.windows==4&&r.accepted==1&&std::abs(r.lufs+23)<1e-10);
    g->push(power(-26));r=g->read();check(r.accepted==2&&std::abs(r.lufs-(-.691+10*std::log10((power(-23)+power(-26))/2)))<1e-10);
    g->reset();for(unsigned i=0;i<IntegratedGate::capacity;++i)g->push(power(-23));
    check(g->read().ready&&g->read().windows==IntegratedGate::capacity);g->push(0);check(g->read().overflow&&!g->read().ready);g->reset();check(!g->read().overflow);
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u})for(unsigned ch:{1u,2u}){
        auto l=std::make_unique<Loudness>(),split=std::make_unique<Loudness>();check(l->configure(rate,ch)&&split->configure(rate,ch));
        std::vector<float> pcm(std::size_t(rate)*12*ch);
        for(unsigned i=0;i<rate*12;++i){double amp=i<rate*4?.1:i<rate*8?.01:0;for(unsigned c=0;c<ch;++c)pcm[i*ch+c]=float(amp*std::sin(2*std::numbers::pi*997*i/rate));}
        check(l->push(std::span(pcm).first((rate*4/10-1)*ch))&&!l->read_integrated().ready);
        check(l->push(std::span(pcm).subspan((rate*4/10-1)*ch)));
        r=l->read_integrated();check(r.ready&&r.windows==117&&r.accepted<r.windows&&r.accepted>30);
        for(std::size_t p=0;p<pcm.size();){auto n=std::min(pcm.size()-p,std::size_t(127*ch));check(split->push(std::span(pcm).subspan(p,n)));p+=n;}
        auto q=split->read_integrated();check(q.lufs==r.lufs&&q.accepted==r.accepted);
        check(std::abs(r.lufs-(-23.01+(ch==2?10*std::log10(2.):0)))<.5);
        std::cout<<rate<<" Hz / "<<ch<<" ch: I "<<r.lufs<<" LUFS, "<<r.accepted<<"/"<<r.windows<<" windows\n";
        l->reset();check(!l->read_integrated().ready&&l->read_integrated().windows==0);
    }
    std::cout<<"OK: absolute/relative gating, overflow, reset, 12 PCM configurations and exact partition invariance\n";
}
