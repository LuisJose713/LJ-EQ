#include <ljeq/crossover.hpp>
#include <complex>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("LR4 crossover regression");}
int main(){
    unsigned cases=0;double worst=0;
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(double fc:{40.,80.,250.}){
        Crossover x;check(x.configure(rate,fc));
        for(double factor:{.25,.5,1.,2.,4.,10.}){
            x.reset();const double f=fc*factor,w=2*std::numbers::pi*f/rate;
            const auto skip=static_cast<unsigned>(rate*.5),n=rate*2;
            std::complex<double> in{},lo{},hi{};
            for(unsigned i=0;i<skip+n;++i){const double a=.25*std::sin(w*i);auto y=x.process(a,0);check(y.bass[1]==0&&y.main[1]==0);
                if(i>=skip){const auto ph=std::polar(1.,-w*i);in+=a*ph;lo+=y.bass[0]*ph;hi+=y.main[0]*ph;}}
            const double ratio=std::tan(std::numbers::pi*f/rate)/std::tan(std::numbers::pi*fc/rate);
            const double expected=1./(1.+std::pow(ratio,4));
            check(std::abs(std::abs(lo/in)-expected)<.002&&std::abs(std::abs(hi/in)-(1-expected))<.002);
            const double err=std::abs(20*std::log10(std::abs((lo+hi)/in)));worst=std::max(worst,err);check(err<.03);
            if(factor==1){check(std::abs(lo/hi-std::complex<double>(1,0))<.002);}
            ++cases;
        }
        check(!x.configure(rate,251)&&!x.configure(rate,std::numeric_limits<double>::quiet_NaN()));
        x.reset();Crossover::Split y{};for(unsigned i=0;i<rate/2;++i)y=x.process(.25,-.5);
        check(std::abs(y.bass[0]-.25)<1e-7&&std::abs(y.bass[1]+.5)<1e-7&&std::abs(y.main[0])<1e-7&&std::abs(y.main[1])<1e-7);
        x.reset();y=x.process(std::numeric_limits<double>::quiet_NaN(),0);check(y.bass[0]==0&&y.main[0]==0);
    }
    std::cout<<"OK: "<<cases<<" LR4 responses, max summed magnitude error "<<worst<<" dB, phase, isolation and DC\n";
}
