#include "render_bridge.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
using namespace ljeq::macos;
void check(bool ok){if(!ok)throw std::runtime_error("render bridge regression");}
int main(){
    using Bridge=RenderBridge<16,2,4,8>;
    Bridge a;
    std::array<float,16> src{},dst{};
    for(std::size_t i=0;i<src.size();++i)src[i]=float(i+1)/32;
    dst.fill(1);check(!a.render(dst,4)&&!a.ready()&&a.fault()==RenderFault::none);
    for(unsigned i=0;i<8;++i)check(dst[i]==0);
    check(a.push(src,2)&&!a.ready());check(a.push(std::span(src).subspan(4),2)&&a.ready());
    check(a.render(dst,4));for(unsigned i=0;i<8;++i)check(dst[i]==src[i]);
    check(a.push(src,2));dst.fill(1);check(!a.render(dst,4)&&a.fault()==RenderFault::underrun);
    for(unsigned i=0;i<8;++i)check(dst[i]==0);
    check(!a.push(src,4)&&!a.render(dst,4));
    Bridge b;check(b.push(src,8)&&b.push(src,8));check(!b.push(src,1)&&b.fault()==RenderFault::overflow);
    dst.fill(1);check(!b.render(dst,8));for(float v:dst)check(v==0);
    Bridge c;check(c.push(src,4));c.device_lost();check(!c.render(dst,4)&&c.fault()==RenderFault::device_lost);
    Bridge d;check(!d.push(std::span(src).first(1),1)&&d.fault()==RenderFault::invalid_buffer);
    Bridge e;check(e.push(src,4));check(!e.render(std::span(dst).first(1),2)&&e.fault()==RenderFault::invalid_buffer&&dst[0]==0);
    std::cout<<"OK: priming, exact PCM, latched overflow/underrun/device-loss, no stale output\n";
}
