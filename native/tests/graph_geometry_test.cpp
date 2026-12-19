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
int main(){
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
