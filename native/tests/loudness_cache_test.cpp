#include <ljeq/loudness.hpp>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("loudness cache regression");}
int main(){
    auto i=std::make_unique<IntegratedGate>();auto r=std::make_unique<LoudnessRange>();
    std::vector<double> energies;energies.reserve(36000);
    for(unsigned n=0;n<35999;++n){double e=std::pow(10.,(-10.-double((n*7919u)%6000)/100.+.691)/10.);energies.push_back(e);i->push(e);r->push(e);}
    auto verify=[&]{auto a=i->read();auto b=r->read();
        double sum=0;unsigned count=0;const double absolute=std::pow(10.,(-70.+.691)/10.);
        for(double e:energies)if(e>absolute){sum+=e;++count;}
        const double ti=std::max(absolute,.1*sum/count),tr=std::max(absolute,.01*sum/count);
        double total=0;unsigned accepted=0;std::vector<double> v;
        for(double e:energies){if(e>ti){total+=e;++accepted;}if(e>tr)v.push_back(-.691+10*std::log10(e));}
        std::sort(v.begin(),v.end());auto percentile=[&](double f){double x=(v.size()-1)*f;auto j=static_cast<std::size_t>(x);return v[j]+(x-j)*(v[std::min(j+1,v.size()-1)]-v[j]);};
        check(a.ready&&b.ready&&a.windows==energies.size()&&b.windows==energies.size()&&a.accepted==accepted&&b.accepted==v.size());
        check(a.lufs==-.691+10*std::log10(total/accepted)&&b.low==percentile(.1)&&b.high==percentile(.95)&&b.range==b.high-b.low);
    };
    verify();auto a=i->read();auto b=r->read();
    using Clock=std::chrono::steady_clock;double checksum=0;const auto start=Clock::now();
    for(unsigned n=0;n<200;++n){auto x=i->read();auto y=r->read();check(x.lufs==a.lufs&&x.accepted==a.accepted&&y.range==b.range&&y.accepted==b.accepted);checksum+=x.lufs+y.range;}
    const auto us=std::chrono::duration<double,std::micro>(Clock::now()-start).count();
    check(std::isfinite(checksum));
    energies.push_back(.25);i->push(.25);r->push(.25);verify();
    i->push(0);r->push(0);check(i->read().overflow&&!i->read().ready&&r->read().overflow&&!r->read().ready);
    i->push(.5);r->push(.5);check(i->read().overflow&&r->read().overflow);
    i->reset();r->reset();check(!i->read().ready&&!r->read().ready&&!i->read().overflow&&!r->read().overflow);
    i->push(.1);r->push(.1);check(i->read().ready&&r->read().ready&&r->read().range==0);
    std::cout<<"200 paired I/LRA reads at 35999 windows: "<<us<<" us, checksum "<<checksum<<'\n';
}
