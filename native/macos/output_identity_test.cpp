#include "output_identity.hpp"
#include <iostream>
#include <stdexcept>
#include <limits>
using namespace ljeq::macos;
void check(bool ok){if(!ok)throw std::runtime_error("output identity regression");}
int main(){
    const OutputIdentity initial{19,24,48000,"device-A",true,true};
    check(initial.valid()&&initial.matches(initial));
    auto changed=initial;changed.uid="device-B";check(!initial.matches(changed));
    changed=initial;changed.stream=25;check(!initial.matches(changed));
    changed=initial;changed.id=20;check(!initial.matches(changed));
    changed=initial;changed.rate=96000;check(!initial.matches(changed));
    changed=initial;changed.alive=false;check(!initial.matches(changed));
    changed=initial;changed.format_ok=false;check(!initial.matches(changed));
    changed=initial;changed.planar=true;check(changed.valid()&&!initial.matches(changed));
    changed=initial;changed.uid.clear();check(!initial.matches(changed));
    changed=initial;changed.rate=std::numeric_limits<double>::quiet_NaN();check(!changed.valid());
    changed=initial;changed.rate=48000.5;check(!changed.valid());
    changed=initial;changed.channels=6;check(changed.valid()&&!initial.matches(changed));
    changed.channels=7;check(!changed.valid());
    changed.channels=1;check(!changed.valid());
    check(!OutputIdentity{}.matches(OutputIdentity{}));
    std::cout<<"OK: device identity, reuse, format and liveness gates\n";
}
