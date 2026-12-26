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
struct ABLevel {double a_db=0,b_db=0,a_preamp=0,b_preamp=0;bool feasible=false;double a_trim=0,b_trim=0;};
inline bool estimate_ab_level(std::span<const double> a,std::span<const double> b,double pa,double pb,ABLevel& out,
                              double trim_a=0,double trim_b=0) noexcept {
    if(!std::isfinite(trim_a)||!std::isfinite(trim_b)||trim_a<0||trim_b<0)return false;
    if(a.size()!=b.size()||!std::isfinite(pa)||!std::isfinite(pb)||pa< -24||pa>0||pb< -24||pb>0)return false;
    ABLevel next{};
    if(!pink_response_db(a,next.a_db)||!pink_response_db(b,next.b_db))return false;
    next.a_trim=trim_a;next.b_trim=trim_b;
    next.a_db-=trim_a;next.b_db-=trim_b;
    // Lowering an already protected bank first releases its automatic
    // attenuation. Move past that point to obtain the requested reduction.
    // Leave the quieter profile exactly as saved, including its trim.
    const double delta=next.b_db-next.a_db;
    next.a_preamp=delta< -1.e-8?pa-trim_a+delta:pa;
    next.b_preamp=delta>  1.e-8?pb-trim_b-delta:pb;
    next.feasible=next.a_preamp>=-24&&next.b_preamp>=-24;
    out=next;return true;
}
}
