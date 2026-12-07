#include <ljeq/ab_level.hpp>
#include <array>
#include <limits>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
int main(){
    unsigned checks=0;auto check=[&](bool ok){if(!ok)throw std::runtime_error("A/B level");++checks;};
    std::array<double,601> a{},b{};ABLevel r{};
    for(int pa=-24;pa<=0;++pa)for(int pb=-24;pb<=0;++pb){
        a.fill(pa);b.fill(pb);
        check(estimate_ab_level(a,b,pa,pb,r));
        check(std::abs(r.a_db-pa)<1e-12&&std::abs(r.b_db-pb)<1e-12);
        check(r.feasible&&r.a_preamp==std::min(pa,pb)&&r.b_preamp==std::min(pa,pb));
    }
    for(int i=0;i<601;++i){a[i]=12*std::sin(i*.03)-6;b[i]=a[i]-3.25;}
    check(estimate_ab_level(a,b,-6,-9.25,r));
    check(std::abs(r.a_preamp+9.25)<1e-12&&r.b_preamp==-9.25&&r.feasible);
    a.fill(20);b.fill(-20);check(estimate_ab_level(a,b,0,-20,r)&&!r.feasible);
    a.fill(384);b.fill(-384);check(estimate_ab_level(a,b,0,0,r)&&!r.feasible&&std::abs(r.a_db-384)<1e-12);
    const auto prior=r;a[1]=std::numeric_limits<double>::quiet_NaN();
    check(!estimate_ab_level(a,b,0,0,r)&&r.a_db==prior.a_db);
    a.fill(0);check(!estimate_ab_level(a,b,1,0,r)&&r.a_db==prior.a_db);
    check(!estimate_ab_level(a,std::span<const double>(b.data(),600),0,0,r));
    check(!estimate_ab_level({}, {},0,0,r));
    std::array<double,3> c{0,10,0};double db=0;
    check(pink_response_db(c,db)&&std::abs(db-10*std::log10(5.5))<1e-12);
    std::cout<<"PASS: "<<checks<<" A/B level checks\n";
}
