#include <ljeq/headroom.hpp>
#include <ljeq/curve_readout.hpp>
#include <limits>
#include <stdexcept>
#include <iostream>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("headroom regression");}
void check_readout(){
    std::array<double,4> curve{0,0,0,0};
    auto r=curve_readout(curve,0,false);
    check(r.valid&&!r.boost&&!r.limited&&r.hz==0&&r.peak_db==0);
    curve={-9,3,1,-3};
    r=curve_readout(curve,-6,false);
    check(r.boost&&!r.limited&&std::abs(r.hz-200)<1e-6&&r.peak_db==3);
    check(!curve_readout(curve,-6,true).valid);
    curve={-24,-20,-6,-1};
    r=curve_readout(curve,-24,false);
    check(!r.boost&&!r.limited&&r.hz==20000&&r.peak_db==-1);
    curve[0]=-0.25;
    r=curve_readout(curve,-24,false);
    check(!r.boost&&r.limited&&r.hz==20);
    curve[1]=std::numeric_limits<double>::quiet_NaN();
    check(!curve_readout(curve,-24,false).valid);
    check(!curve_readout({},0,false).valid);
}
int main(){
    check_readout();
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    Headroom r{};check(estimate_headroom(s,48000,r)&&r.preamp_db==-1&&!r.limited);
    s.bands[3].hz=1000;s.bands[3].gain_db=12;
    check(estimate_headroom(s,48000,r)&&std::abs(r.peak_db-12)<1e-6&&r.preamp_db<=-13&&!r.limited);
    s.preamp_db=-20;check(estimate_headroom(s,48000,r)&&r.preamp_db==-20);
    s.bands[4]=s.bands[3];s.bands[4].gain_db=-12;s.preamp_db=0;
    check(estimate_headroom(s,48000,r)&&r.peak_db<1e-6&&r.preamp_db>=-1.1);
    s.bands[4].gain_db=24;s.bands[3].gain_db=24;
    check(estimate_headroom(s,48000,r)&&r.peak_db>47.9&&r.limited&&r.preamp_db==-24);
    EditorModel model;
    std::array<double,601> graph{};
    s.preamp_db=-24;
    check(model.bind(48000,s)&&model.curve(graph));
    const auto readout=curve_readout(graph,s.preamp_db,false);
    check(readout.valid&&readout.limited&&readout.boost&&readout.peak_db>23.9&&std::abs(readout.hz-1000)<6);
    s.bands[4].enabled=0;check(estimate_headroom(s,48000,r)&&r.limited&&r.peak_db<24.01);
    s.bypass=1;check(!estimate_headroom(s,48000,r));s.bypass=0;
    s.bands[3].gain_db=25;check(!estimate_headroom(s,48000,r));
    std::cout<<"OK: combined EQ response, cancellation, existing attenuation, insufficient headroom and bypass\n";
}
