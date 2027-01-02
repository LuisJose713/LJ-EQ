#include <ljeq/crossfeed_plan.hpp>
#include <array>
#include <complex>
#include <numbers>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
struct Band {double hz,gain_db;unsigned enabled;};
std::complex<double> shelf(CrossfeedPlan p,double fs,double hz){
    const double a=std::pow(10.,p.gain_db/40.),w=2*std::numbers::pi*p.hz/fs,c=std::cos(w),t=std::sin(w);
    const double beta=std::sqrt(a)*t*std::sqrt((a+1/a)*(1/p.slope-1)+2),plus=a+1,minus=a-1;
    const auto z=std::polar(1.,-2*std::numbers::pi*hz/fs),z2=z*z;
    return a*((plus-minus*c+beta)+2*(minus-plus*c)*z+(plus-minus*c-beta)*z2)/((plus+minus*c+beta)-2*(minus+plus*c)*z+(plus+minus*c-beta)*z2);
}
int main(){
    unsigned checks=0;auto check=[&](bool ok){if(!ok)throw std::runtime_error("crossfeed");++checks;};
    std::array<Band,LJEQ_MAX_BANDS> bands{};for(auto& b:bands)b={1000,2,1};
    CrossfeedPlan p{99,99,99,99,99};
    check(!plan_crossfeed(std::span<const Band>(bands),1,p)&&p.slot==99);
    bands[3]={600,0,0};check(!plan_crossfeed(std::span<const Band>(bands),1,p)&&p.slot==99);
    bands[4]={700,0,1};bands[5]={1400,0,1};
    check(plan_crossfeed(std::span<const Band>(bands),1,p)&&p.slot==4&&p.count==LJEQ_MAX_BANDS);
    for(unsigned n=5;n<LJEQ_MAX_BANDS;++n)for(unsigned level=1;level<=3;++level){
        check(plan_crossfeed(std::span<const Band>(bands.data(),n),level,p)&&p.slot==n&&p.count==n+1&&p.gain_db==-3.*level);
    }
    for(unsigned bad:{0u,4u,~0u}){const auto before=p;check(!plan_crossfeed(std::span<const Band>(bands),bad,p)&&p.slot==before.slot&&p.gain_db==before.gain_db);}
    for(unsigned level=1;level<=3;++level)for(double fs:{44100.,48000.,96000.,192000.}){
        check(plan_crossfeed(std::span<const Band>(bands),level,p));
        for(unsigned i=0;i<=1000;++i){
            const double hz=20*std::pow(1000.,i/1000.);const auto h=shelf(p,fs,hz),direct=(1.+h)*.5,opposite=(1.-h)*.5;
            check(std::abs(direct+opposite-1.)<1e-12);check(std::abs(h)<=1+1e-10);
            check(std::norm(direct)+std::norm(opposite)<=1+1e-10);
        }
        check(std::abs(shelf(p,fs,0.)-std::pow(10.,p.gain_db/20.))<1e-9);
        check(std::abs(shelf(p,fs,fs*.5)-1.)<1e-9);
    }
    std::cout<<"PASS: "<<checks<<" crossfeed plan checks\n";
}
