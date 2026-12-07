#pragma once
#include <algorithm>
#include <cmath>
#include <span>
namespace ljeq {
// Equal weighting per log-frequency interval models ideal band-limited pink
// noise. This is a static energy estimate, not measured LUFS or loudness.
inline bool pink_response_db(std::span<const double> curve,double& out) noexcept {
    if(curve.size()<2||curve.size()>4096)return false;
    double peak=-1000;
    for(double db:curve){if(!std::isfinite(db)||db< -500||db>500)return false;peak=std::max(peak,db);}
    double sum=0,comp=0;
    for(unsigned i=0;i<curve.size();++i){
        const double power=std::pow(10.,(curve[i]-peak)/10.)*((i==0||i+1==curve.size())?.5:1.);
        const double y=power-comp,t=sum+y;comp=(t-sum)-y;sum=t;
    }
    const double result=peak+10*std::log10(sum/double(curve.size()-1));
    if(!std::isfinite(result))return false;
    out=result;return true;
}
struct ABLevel {double a_db=0,b_db=0,a_preamp=0,b_preamp=0;bool feasible=false;};
inline bool estimate_ab_level(std::span<const double> a,std::span<const double> b,double pa,double pb,ABLevel& out) noexcept {
    if(a.size()!=b.size()||!std::isfinite(pa)||!std::isfinite(pb)||pa< -24||pa>0||pb< -24||pb>0)return false;
    ABLevel next{};
    if(!pink_response_db(a,next.a_db)||!pink_response_db(b,next.b_db))return false;
    const double target=std::min(next.a_db,next.b_db);
    next.a_preamp=pa-(next.a_db-target);next.b_preamp=pb-(next.b_db-target);
    next.feasible=next.a_preamp>=-24&&next.b_preamp>=-24;
    out=next;return true;
}
}
