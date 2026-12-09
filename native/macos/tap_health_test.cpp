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
    RevisionHealth r(0);
    check(r.observe(0,1,0)&&r.observe(1000,30,0)&&r.observe(1999,100,0));
    check(!r.observe(2000,101,0)&&!r.observe(2001,101,101));
    RevisionHealth active(0);
    check(active.observe(0,1,0)&&active.observe(1500,50,1));
    check(active.observe(3000,100,50)&&active.observe(4500,100,100));
    check(active.observe(10000,100,100)&&active.observe(20000,101,100));
    check(active.observe(21999,102,100)&&!active.observe(22000,102,100));
    RevisionHealth invalid(0);check(!invalid.observe(1,2,3));
    RevisionHealth regression(0);check(regression.observe(1,5,4)&&!regression.observe(2,5,3));
    RevisionHealth clock(10);check(!clock.observe(9,0,0));
    // Simulate 24 hours of callback progress, including silent PCM.
    // The watchdog must not confuse elapsed session time with a fault.
    TapHealth long_run(0);RevisionHealth long_revision(0);
    uint64_t frames=0,revision=1;
    const uint64_t end=24ull*60*60*1000;
    for(uint64_t ms=50;ms<=end;ms+=50){
        frames+=2400;
        if(ms%10000==0)++revision;
        check(long_run.observe(ms,frames,false,true)==TapFault::none);
        // A new revision is pending for 50 ms before callback acknowledgment.
        const uint64_t processed=ms%10000==0?revision-1:revision;
        check(long_revision.observe(ms,revision,processed));
    }
    check(frames==4147200000ull&&revision==8641);
    check(long_run.observe(end+1499,frames,false,true)==TapFault::none);
    check(long_run.observe(end+1500,frames,false,true)==TapFault::stalled);
    TapHealth unplug(0);check(unplug.observe(50,2400,false,true)==TapFault::none);
    check(unplug.observe(100,4800,false,false)==TapFault::output_changed);
    check(stopped_route_result(0)==3&&stopped_route_result(3)==3);
    for(int result:{1,2,4,99})check(stopped_route_result(result)==1);
    check(fresh_analysis_frame(48000,24000,48000));
    check(!fresh_analysis_frame(48001,24000,48000));
    check(!fresh_analysis_frame(100,101,48000));
    check(!fresh_analysis_frame(100,0,48000));
    check(!fresh_analysis_frame(100,100,0));
    check(fresh_analysis_frame(UINT64_MAX,UINT64_MAX-100,48000));
    check(!fresh_analysis_frame(UINT64_MAX,1,48000));
    std::cout<<"OK: 24 simulated hours, 1728000 observations, 8640 edits, stall and route fault checks\n";
}
