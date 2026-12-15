#include <ljeq/headroom.hpp>
#include <ljeq/curve_readout.hpp>
#include <limits>
#include <stdexcept>
#include <iostream>
#include <memory>
#include <numbers>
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
// Validate suggested attenuation through the actual C ABI DSP, not just
// the plotted curve. A coherent steady-state tone is not a true-peak bound.
void check_hires_overlap(){
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u}){
        ljeq_settings_v1 s{};
        check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
        s.count=16;
        s.bands[2].hz=1000;s.bands[2].gain_db=6;
        s.bands[3]=s.bands[2];
        Headroom advice{};
        check(estimate_headroom(s,rate,advice)&&!advice.limited&&std::abs(advice.peak_db-12)<1e-6&&advice.preamp_db<=-13);
        s.preamp_db=advice.preamp_db;
        ljeq_engine* raw=nullptr;
        check(ljeq_create(rate,2,&s,&raw)==LJEQ_OK);
        std::unique_ptr<ljeq_engine,decltype(&ljeq_destroy)> engine(raw,ljeq_destroy);
        std::array<float,1024> block{};
        double in=0,out=0,peak=0;
        for(unsigned start=0;start<rate;){
            const unsigned frames=std::min(512u,rate-start);
            for(unsigned j=0;j<frames;++j){
                const unsigned n=start+j;
                const double ramp=std::min(1.,double(n)/(rate*.1));
                const float x=static_cast<float>(.95*ramp*std::sin(2*std::numbers::pi*1000*n/rate));
                block[2*j]=x;block[2*j+1]=0;
                if(n>=rate/2)in+=double(x)*x;
            }
            check(ljeq_process(engine.get(),block.data(),frames)==LJEQ_OK);
            for(unsigned j=0;j<frames;++j){
                check(std::isfinite(block[2*j])&&block[2*j+1]==0);
                if(start+j>=rate/2){
                    const double y=block[2*j];out+=y*y;peak=std::max(peak,std::abs(y));
                }
            }
            start+=frames;
        }
        check(in>0&&out>0&&peak<=.9);
        check(std::abs(10*std::log10(out/in)-(12+advice.preamp_db))<.002);
    }
}
int main(){
    check_readout();
    check_hires_overlap();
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
