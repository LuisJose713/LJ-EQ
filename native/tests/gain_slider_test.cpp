#include <ljeq/gain_slider.hpp>
#include <iostream>
#include <limits>
#include <stdexcept>
int main(){
    unsigned checks=0;
    auto check=[&](bool ok){if(!ok)throw std::runtime_error("gain slider");++checks;};
    using namespace ljeq;
    for(int i=0;i<=gain_slider_max;++i){
        const auto db=gain_slider_db(i);
        check(db>=-24&&db<=0);check(gain_slider_position(db)==i);
        if(i)check(db>gain_slider_db(i-1));
    }
    for(int i=-24000;i<=0;++i){const double db=i/1000.;check(std::abs(gain_slider_db(gain_slider_position(db))-db)<=.0500000001);}
    check(gain_slider_db(-1)==-24);check(gain_slider_db(241)==0);
    check(gain_slider_position(-100)==0);check(gain_slider_position(100)==240);
    check(gain_slider_position(std::numeric_limits<double>::quiet_NaN())==0);
    check(gain_slider_position(std::numeric_limits<double>::infinity())==0);
    std::cout<<"PASS: "<<checks<<" gain slider checks\n";
}
