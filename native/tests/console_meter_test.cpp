#include <ljeq/console_meter.hpp>
#include <iostream>
#include <stdexcept>
#include <limits>
int main(){using namespace ljeq;unsigned n=0;auto check=[&](bool ok){if(!ok)throw std::runtime_error("meter");++n;};
unsigned prev=0;for(int i=-1000;i<=120;++i){double db=i/10.;auto m=console_meter(db,true);check(m.valid&&m.lit<=40&&m.lit>=prev);check(m.overload==(db>=0));prev=m.lit;auto p=console_meter_linear(std::pow(10.,db/20.),true);check(p.valid&&std::abs(p.db-db)<1e-10);check(!console_meter(db,false).valid);}
check(console_meter_linear(0,true).valid&&console_meter_linear(0,true).lit==0);check(!console_meter_linear(-1,true).valid);check(!console_meter(INFINITY,true).valid);check(!console_meter(std::numeric_limits<double>::quiet_NaN(),true).valid);check(console_meter(-INFINITY,true).valid);check(console_meter(0,true).lit==40);std::cout<<"PASS: "<<n<<" meter checks\n";}
