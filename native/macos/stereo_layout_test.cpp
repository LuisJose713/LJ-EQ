#include "stereo_layout.hpp"
#include "output_guard.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
using namespace ljeq::macos;
void check(bool b){if(!b)throw std::runtime_error("stereo layout regression");}
int main(){
    std::array<float,1024> l{},r{},outl{},outr{};
    std::array<float,2048> pcm{},processed{};
    for(std::size_t i=0;i<l.size();++i){l[i]=float(i%17)/16;r[i]=-float(i%11)/10;}
    for(unsigned n:{1u,32u,127u,256u,511u,1024u}){
        auto a=std::span(l).first(n),b=std::span(r).first(n);
        auto packed=std::span(pcm).first(2*n);
        auto x=std::span(outl).first(n),y=std::span(outr).first(n);
        check(pack_stereo(a,b,packed)&&unpack_stereo(packed,x,y));
        check(std::equal(a.begin(),a.end(),x.begin())&&std::equal(b.begin(),b.end(),y.begin()));
        OutputGuard guard;check(guard.prepare(48000));std::uint64_t limited=0;
        auto p=std::span(processed).first(2*n);
        check(guard.process(packed,p,limited)&&unpack_stereo(p,x,y));
        for(unsigned i=0;i<n;++i)check(x[i]==p[2*i]&&y[i]==p[2*i+1]&&std::abs(x[i])<=.8f&&std::abs(y[i])<=.8f);
    }
    check(!pack_stereo(l,std::span(r).first(4),pcm));
    check(!unpack_stereo(std::span(pcm).first(7),outl,outr));
    check(!pack_stereo(l,r,std::span(pcm).first(2047)));
    std::cout<<"OK: planar stereo roundtrip, protected output and invalid sizes\n";
}
