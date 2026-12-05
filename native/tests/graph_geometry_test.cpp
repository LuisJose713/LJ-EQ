#include <ljeq/graph_geometry.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("graph geometry regression");}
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
    std::cout<<"OK: log frequency, gain inversion, resize, drag bounds and overlapping-node selection\n";
}
