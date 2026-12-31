#include <ljeq/graph_geometry.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("graph geometry regression");}
void compare_segments(const GraphGeometry& g,unsigned samples,const ljeq_settings_v1& s){
    std::array<double,LJEQ_MAX_BANDS> centres{};
    for(unsigned i=0;i<s.count;++i)centres[i]=g.x(s.bands[i].hz);
    unsigned covered=0;
    response_band_runs(g,s,samples,[&](unsigned first,unsigned last,unsigned band){
        check(first==covered&&first<last&&last<samples&&band<s.count);
        for(unsigned segment=first;segment<last;++segment){
            const double x=g.left+(g.right-g.left)*(segment+.5)/(samples-1);
            unsigned expected=0;
            for(unsigned i=1;i<s.count;++i)
                if(std::abs(x-centres[i])<std::abs(x-centres[expected]))expected=i;
            check(expected==band);
        }
        covered=last;
    });
    check(covered==samples-1);
}
void check_drag(){
    // The eighth point at 503.2 Hz used to follow the pointer past 880 Hz
    // and 1.16 kHz, then back down to 77 Hz during the same gesture.
    const GraphGeometry g{216,286,1192,565};
    ljeq_settings_v1 s{};
    constexpr double centres[]={25,38,63,88,149,225,321,503.2,880,1160,1690,2930,4400,6070,10100,17400};
    s.count=16;
    for(unsigned i=0;i<s.count;++i)s.bands[i]={centres[i],0,1,.85,LJEQ_BELL,1};
    auto& b=s.bands[7];b.gain_db=6.1;
    const double x=g.x(b.hz)-4,y=g.y(b.gain_db)+3;
    auto vertical=GraphDrag::begin(g,s,7,x,y,false);
    check(!vertical.move(g,2000,y,b)&&!vertical.move(g,-100,y+1,b));
    check(vertical.move(g,g.x(1419.9),g.y(3.3)+3,b));
    check(b.hz==503.2&&std::abs(b.gain_db-3.3)<1.e-10);
    check(vertical.move(g,g.x(77.),g.y(14.5)+3,b));
    check(b.hz==503.2&&std::abs(b.gain_db-14.5)<1.e-10);
    check(vertical.move(g,-100,-100,b)&&b.gain_db==24&&b.hz==503.2);
    check(vertical.move(g,2000,2000,b)&&b.gain_db==-24&&b.hz==503.2);

    const double semitone=std::exp2(1./12.);
    auto horizontal=GraphDrag::begin(g,s,7,x,g.y(-24),true);
    check(!horizontal.move(g,x+1,0,b));
    check(horizontal.move(g,2000,-100,b)&&std::abs(b.hz-503.2*semitone)<1.e-9);
    for(unsigned i=0;i<100;++i)check(!horizontal.move(g,2000+i,100+i,b));
    check(horizontal.move(g,-100,-100,b)&&std::abs(b.hz-503.2/semitone)<1.e-9);
    check(horizontal.move(g,x,0,b)&&std::abs(b.hz-503.2)<1.e-9&&b.gain_db==-24);
    check(b.q==1&&b.slope==.85&&b.kind==LJEQ_BELL);
    for(unsigned i=0;i<s.count;++i)if(i!=7)check(s.bands[i].hz==centres[i]);

    // Screen neighbours need not be adjacent in the profile. A disabled
    // node also owns its space when it is re-enabled. Try repeated gestures.
    s.bands[1].hz=600;s.bands[1].enabled=0;
    s.bands[15].hz=410;
    for(double to:{20000.,20.}){
        for(unsigned i=0;i<100;++i){
            const auto range=graph_frequency_range(g,s,7);
            b.hz=range.limit(to);
            check(g.x(600)-g.x(b.hz)>=20.-1.e-9&&g.x(b.hz)-g.x(410)>=20.-1.e-9);
        }
        check(std::abs(std::abs(g.x(b.hz)-g.x(to==20.?410.:600.))-20.)<1.e-8);
    }
    b.hz=500;s.bands[1].hz=501;
    auto range=graph_frequency_range(g,s,7);
    check(range.high==500&&range.low<500);
    s.bands[15].hz=499;
    range=graph_frequency_range(g,s,7);
    check(range.low==500&&range.high==500);
    s.bands[1].hz=s.bands[15].hz=500;
    range=graph_frequency_range(g,s,7);
    check(range.low<500&&range.high>500);
    s.bands[0].hz=20;s.bands[15].hz=20000;
    check(graph_frequency_range(g,s,0).low==20&&graph_frequency_range(g,s,15).high==20000);
}
void check_zoomed_drag(){
    for(double limit:{6.,12.})for(double gain:{-20.,20.}){
        const GraphGeometry g{80,108,1400,1108,limit,-limit};
        ljeq_settings_v1 s{};s.count=1;
        auto& b=s.bands[0];b={800,gain,1,1,LJEQ_BELL,1};
        const double x=g.x(b.hz),y=g.node_y(gain);
        check(y>g.top&&y<g.bottom&&std::abs(y-g.y(gain))>13);
        check(nearest_band(g,s.bands,s.count,0,x,y,13)==0);
        auto drag=GraphDrag::begin(g,s,0,x,y,false);
        check(drag.move(g,x,y+10,b)&&std::abs(b.gain_db-(gain-.02*limit))<1.e-10);
        check(drag.move(g,x,y,b)&&std::abs(b.gain_db-gain)<1.e-10);
    }
}
void check_readout(){
    GraphGeometry plot{10,15,1090,685};
    constexpr std::array<BandPoint,4> dense{{{590,356},{634,346},{675,331},{718,322}}};
    const auto above=readout_top(plot,dense,356,461,258,27,11);
    check(above>=plot.top&&above+27<=322-14||above>=356+24);
    const std::array<double,5> attenuated{-5,-5,-5,-5,-5};
    const auto clear_line=readout_top(plot,dense,356,461,258,27,11,attenuated);
    check(clear_line+27<=322-14);
    const auto clear=readout_top(plot,dense,356,100,258,27,11);
    check(clear==356-24-27);
    check(readout_top(plot,dense,20,461,258,27,11)==44);
    check(readout_top(plot,dense,680,461,258,27,11)==629);
    constexpr std::array<BandPoint,4> both{{{500,310},{510,290},{520,395},{495,360}}};
    const double top=readout_top(plot,both,360,400,220,27,11);
    for(auto p:both)check(top+27<=p.y-14||top>=p.y+14);
}
int main(){
    check_drag();
    check_readout();
    check_zoomed_drag();
    for(auto g:{GraphGeometry{65,83,1000,400},GraphGeometry{65,83,700,287},GraphGeometry{0,0,2000,900}}){
        check(g.valid());
        for(double hz:{20.,40.,73.,800.,1000.,16000.,20000.})check(std::abs(g.hz(g.x(hz))-hz)<1e-8);
        for(double gain:{-24.,-18.,-12.,-6.,0.,3.,6.,12.,18.,24.})check(std::abs(g.gain(g.y(gain))-gain)<1e-10);
        check(g.hz(g.left-100)==20&&g.hz(g.right+100)==20000);
        check(g.gain(g.top-100)==24&&g.gain(g.bottom+100)==-24);
        check(g.x(20)==g.left&&g.x(20000)==g.right&&g.y(0)==(g.top+g.bottom)/2);
    }
    check(!GraphGeometry{1,1,1,4}.valid());
    struct Node{double hz,gain_db;};
    const Node nodes[]={{100,0},{100,0},{1000,6}};
    const GraphGeometry g{65,83,1000,400};
    check(nearest_band(g,nodes,3,1,g.x(100),g.y(0),13)==1);
    check(nearest_band(g,nodes,3,0,g.x(1000),g.y(6),13)==2);
    check(nearest_band(g,nodes,3,0,g.x(1000)+20,g.y(6),13)==3);
    check(nearest_band(GraphGeometry{0,0,0,1},nodes,3,0,0,0,13)==3);
    ljeq_settings_v1 settings{};
    constexpr double crossed[]={20000,20,20000,200,100,99.99,100.01,400,17000,180,60,60,5000,800,1200,1000};
    for(unsigned i=0;i<LJEQ_MAX_BANDS;++i)settings.bands[i].hz=crossed[i%std::size(crossed)];
    for(settings.count=1;settings.count<=LJEQ_MAX_BANDS;++settings.count)
        for(unsigned n:{2u,3u,6u,601u,1025u,4096u})compare_segments(g,n,settings);
    settings.count=LJEQ_MAX_BANDS;
    for(auto& band:settings.bands)band.hz=500.;
    compare_segments(g,4096,settings);
    response_band_runs(g,settings,1,[](unsigned,unsigned,unsigned){check(false);});
    std::cout<<"OK: log frequency, gain inversion, resize, drag bounds and overlapping-node selection\n";
}
