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
std::cout<<"PASS: "<<n<<" precision dial checks\n";
}
