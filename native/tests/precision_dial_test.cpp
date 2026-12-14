#include <ljeq/precision_dial.hpp>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace ljeq;
int main(){unsigned n=0;auto check=[&](bool ok){if(!ok)throw std::runtime_error("dial mapping");++n;};
for(auto kind:{DialKind::frequency,DialKind::gain,DialKind::quality,DialKind::slope}){
    double previous=dial_value(kind,0);
    for(int i=0;i<=dial_ticks;++i){const auto value=dial_value(kind,i);check(std::isfinite(value));check(dial_position(kind,value)==i);check(i==0||value>previous);previous=value;}
    check(dial_value(kind,-1)==dial_value(kind,0));check(dial_value(kind,1001)==dial_value(kind,1000));
    check(dial_position(kind,std::numeric_limits<double>::quiet_NaN())==0);
    check(dial_position(kind,std::numeric_limits<double>::infinity())==0);
}
check(std::abs(dial_value(DialKind::frequency,500)-std::sqrt(20.*20000.))<1e-10);
check(dial_value(DialKind::gain,500)==0);
check(std::abs(dial_value(DialKind::quality,500)-std::sqrt(.25*10.))<1e-12);
for(unsigned dpi:{96u,120u,144u,192u,240u,288u}){
    const int pixels=static_cast<int>(36*dpi/96);
    check(dial_drag_tick(500,-pixels,dpi,false)==300);
    check(dial_drag_tick(500,pixels,dpi,false)==700);
    check(dial_drag_tick(500,-pixels,dpi,true)==464);
    check(dial_drag_tick(500,pixels,dpi,true)==536);
    check(dial_drag_tick(500,0,dpi,true)==500);
    check(dial_drag_tick(3,-pixels,dpi,true)==0);
    check(dial_drag_tick(999,pixels,dpi,true)==dial_ticks);
}
check(dial_drag_tick(500,-1,0,true)==499);
std::cout<<"PASS: "<<n<<" precision dial checks\n";
}
