#include <ljeq/headroom.hpp>
#include <stdexcept>
#include <iostream>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("headroom regression");}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    Headroom r{};check(estimate_headroom(s,48000,r)&&r.preamp_db==-1&&!r.limited);
    s.bands[3].hz=1000;s.bands[3].gain_db=12;
    check(estimate_headroom(s,48000,r)&&std::abs(r.peak_db-12)<1e-6&&r.preamp_db<=-13&&!r.limited);
    s.preamp_db=-20;check(estimate_headroom(s,48000,r)&&r.preamp_db==-20);
    s.bands[4]=s.bands[3];s.bands[4].gain_db=-12;s.preamp_db=0;
    check(estimate_headroom(s,48000,r)&&r.peak_db<1e-6&&r.preamp_db>=-1.1);
    s.bands[4].gain_db=24;s.bands[3].gain_db=24;
    check(estimate_headroom(s,48000,r)&&r.peak_db>47.9&&r.limited&&r.preamp_db==-24);
    s.bands[4].enabled=0;check(estimate_headroom(s,48000,r)&&r.limited&&r.peak_db<24.01);
    s.bypass=1;check(!estimate_headroom(s,48000,r));s.bypass=0;
    s.bands[3].gain_db=25;check(!estimate_headroom(s,48000,r));
    std::cout<<"OK: combined EQ response, cancellation, existing attenuation, insufficient headroom and bypass\n";
}
