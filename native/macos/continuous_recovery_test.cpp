#include "continuous_recovery.hpp"
#include <stdexcept>
#include <iostream>
using namespace ljeq::macos;
void check(bool v){if(!v)throw std::runtime_error("continuous recovery");}
int main(){
    OutputIdentity original{1,2,48000,"usb-original",true,true,false,2};
    auto candidate=original;candidate.id=8;candidate.stream=9;candidate.rate=96000;candidate.planar=true;
    check(ContinuousRecovery::accepts(original,candidate)&&!original.matches(candidate));
    candidate.uid="other-device";check(!ContinuousRecovery::accepts(original,candidate));
    candidate=original;candidate.channels=6;check(!ContinuousRecovery::accepts(original,candidate));
    candidate=original;candidate.alive=false;check(!ContinuousRecovery::accepts(original,candidate));
    candidate=original;candidate.rate=0;check(!ContinuousRecovery::accepts(original,candidate));
    ContinuousRecovery p;
    check(!p.begin(false,TapFault::output_changed,true,false));
    check(!p.begin(true,TapFault::output_changed,false,false));
    check(!p.begin(true,TapFault::output_changed,true,true));
    for(auto fault:{TapFault::none,TapFault::stalled,TapFault::invalid_pcm,TapFault::clock_regressed})
        check(!p.begin(true,fault,true,false));
    check(p.attempts()==0);
    check(p.begin(true,TapFault::output_changed,true,false));
    check(p.begin(true,TapFault::output_changed,true,false));
    check(!p.begin(true,TapFault::output_changed,true,false)&&p.attempts()==2);
    std::cout<<"OK: same UID, new stream/rate, stop/cleanup gates and bounded retries\n";
}
