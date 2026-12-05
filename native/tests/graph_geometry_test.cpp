#include <ljeq/graph_geometry.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("graph geometry regression");}
int main(){
    for(auto g:{GraphGeometry{65,83,1000,400},GraphGeometry{65,83,700,287},GraphGeometry{0,0,2000,900}}){
        check(g.valid());
        for(double hz:{20.,40.,73.,800.,1000.,16000.,20000.})check(std::abs(g.hz(g.x(hz))-hz)<1e-8);
        for(double gain:{-12.,-6.,0.,3.,6.,12.})check(std::abs(g.gain(g.y(gain))-gain)<1e-10);
        check(g.hz(g.left-100)==20&&g.hz(g.right+100)==20000);
        check(g.gain(g.top-100)==12&&g.gain(g.bottom+100)==-12);
        check(g.x(20)==g.left&&g.x(20000)==g.right&&g.y(0)==(g.top+g.bottom)/2);
    }
    check(!GraphGeometry{1,1,1,4}.valid());
    std::cout<<"OK: log frequency, gain inversion, resize and drag bounds\n";
}
