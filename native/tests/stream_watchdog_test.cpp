#include <ljeq/stream_watchdog.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("watchdog regression");}
int main(){
    StreamEventOrder order;
    for(unsigned i=0;i<1000;++i){check(order.first()==i%2&&order.second()==1-i%2);check(order.service(0)==i%2);}
    check(order.service(1)==1&&order.first()==0); // only render ready
    check(order.service(1)==1&&order.first()==0); // render again, keep capture priority
    check(order.service(0)==0&&order.first()==1);
    check(order.service(1)==0&&order.first()==1); // only capture ready

    StreamWatchdog good(100,2000,24000);
    for(std::uint64_t t=110;t<100000;t+=10){good.captured(t,480);good.rendered(t,480);check(good.check(t)==StreamFault::none);}
    StreamWatchdog capture(0,2000,24000);capture.rendered(1000,480);capture.captured(1999,0);check(capture.check(2000)==StreamFault::capture_stalled);capture.captured(2001,480);check(capture.status()==StreamFault::capture_stalled);
    StreamWatchdog render(0,2000,24000);render.captured(1000,480);render.rendered(1999,0);check(render.check(2000)==StreamFault::render_stalled);
    StreamWatchdog loss(0,2000,24000);loss.fail(StreamFault::device_lost);loss.fail(StreamFault::overflow);check(loss.check(100)==StreamFault::device_lost);
    StreamWatchdog underrun(0,2000,24000);check(underrun.check(100,24000)==StreamFault::none);check(underrun.check(101,24001)==StreamFault::excessive_underrun);
    StreamWatchdog overflow(0,2000,24000);check(overflow.check(100,0,1)==StreamFault::overflow);
    StreamWatchdog clock(100,2000,24000);check(clock.check(99)==StreamFault::clock_regressed);
    StreamWatchdog fresh(3000,2000,24000);fresh.captured(3010,480);fresh.rendered(3010,480);check(fresh.status()==StreamFault::none);
    std::cout<<"OK: healthy progress, capture/render stall, fault latch, loss, underrun, overflow, clock and fresh restart\n";
}
