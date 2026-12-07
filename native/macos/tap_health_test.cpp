#include "tap_health.hpp"
#include <stdexcept>
#include <iostream>
using namespace ljeq::macos;
void check(bool v){if(!v)throw std::runtime_error("tap health regression");}
int main(){
    TapHealth a(0);
    check(a.observe(1000,480,false,true)==TapFault::none);
    check(a.observe(2499,480,false,true)==TapFault::none);
    check(a.observe(2500,480,false,true)==TapFault::stalled);
    check(a.observe(2600,960,false,true)==TapFault::stalled);
    check(retry_tap(TapFault::stalled,true,1)&&retry_tap(TapFault::output_changed,true,2));
    check(!retry_tap(TapFault::stalled,true,3)&&!retry_tap(TapFault::output_changed,false,1));
    TapHealth b(0);check(b.observe(50,0,true,true)==TapFault::invalid_pcm);
    check(!retry_tap(TapFault::invalid_pcm,true,1));
    TapHealth c(0);check(c.observe(50,480,false,false)==TapFault::output_changed);
    TapHealth d(100);check(d.observe(99,0,false,true)==TapFault::clock_regressed);
    TapHealth e(0);check(e.observe(100,480,false,true)==TapFault::none);
    check(e.observe(200,479,false,true)==TapFault::clock_regressed);
    std::cout<<"OK: bounded tap recovery, stalled callbacks, device change, invalid PCM and teardown gate\n";
}
