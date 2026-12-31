#pragma once
// Spread the bands over the whole spectrum according to how many there are,
// and find the gains that keep the sound of the curve. UI thread only.
#include <ljeq/editor_model.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace ljeq {
struct BandSpread {
    double error_db=0;      // largest difference with the previous curve
    unsigned anchored=0;    // bands that keep their own frequency
    bool spread=false;      // false: the bands stay and new ones fill the gaps
    bool insufficient_slots=false;
    uint32_t locked=0;
};
// Even places on the logarithmic axis; 31 bands use the ISO third octaves.
inline double spread_hz(unsigned i,unsigned count) noexcept {
    if(count==third_octave.size())return third_octave[i];
    const double hz=40*std::pow(400.,double(i)/(count-1));
    const double unit=std::pow(10.,std::floor(std::log10(hz))-2);
    return std::round(hz/unit)*unit; // three digits, as shown on screen
}
namespace band_layout {
inline constexpr unsigned points=169;
using Curve=std::array<double,points>;
struct Grid {
    double rate=0;
    std::array<double,points> hz{};
    std::array<ResponsePoint,points> at{};
    explicit Grid(double fs):rate(fs){
        for(unsigned k=0;k<points;++k){
            hz[k]=20*std::pow(1000.,double(k)/(points-1));
            at[k]=ResponsePoint::at(2*std::numbers::pi*hz[k]/rate);
        }
    }
    // Response of one band alone, enabled or not.
    bool band(const ljeq_band_v1& b,double gain,Curve& out)const noexcept{
        out.fill(0);
        Settings v{};v.count=5;v.preamp=0;v.bypass=false;
        for(auto& x:v.bands)x={Kind::bell,1000,0,1,.85,true};
        v.bands[0]={static_cast<Kind>(b.kind),b.hz,gain,b.q,b.slope,true};
        Prepared p{};
        if(!prepare(v,rate,p))return false;
        for(std::size_t j=0;j<p.count;++j){
            if(j&&j<5)continue; // the neutral ones
            for(unsigned k=0;k<points;++k){
                ResponseValue value{};
                if(!evaluate_biquad(p.stages[j],at[k],false,value))return false;
                out[k]+=std::max(value.db,-120.);
            }
        }
        return true;
    }
};
struct Slot {ljeq_band_v1 band{};bool exact=false,anchored=false;};
using Slots=std::vector<Slot>;
// Largest and average difference where it can be heard.
struct Score {double worst=0,mean=0;unsigned where=0;};
inline Score compare(const Grid& g,const Curve& target,const Curve& have) noexcept {
    Score s;unsigned n=0;
    for(unsigned k=0;k<points;++k){
        if(g.hz[k]<24||g.hz[k]>18000)continue;
        const double d=std::abs(target[k]-have[k]);
        s.mean+=d*d;++n;
        if(d>s.worst){s.worst=d;s.where=k;}
    }
    s.mean=std::sqrt(s.mean/n);
    return s;
}
// Damped least squares on the gains. Decibel responses of a cascade add up.
inline bool fit(const Grid& g,Slots& slots,const Curve& target,unsigned rounds,Curve& have){
    std::vector<unsigned> free;
    for(unsigned i=0;i<slots.size();++i)if(!slots[i].exact)free.push_back(i);
    const std::size_t n=free.size();
    std::vector<Curve> slope(n);
    std::vector<double> a(n*n),v(n);
    const auto total=[&]{
        have.fill(0);Curve one;
        for(const auto i:free){
            if(!g.band(slots[i].band,slots[i].band.gain_db,one))return false;
            for(unsigned k=0;k<points;++k)have[k]+=one[k];
        }
        return true;
    };
    constexpr double step=.5,damping=.08;
    for(unsigned round=0;round<rounds;++round){
        if(!total())return false;
        for(std::size_t i=0;i<n;++i){
            const auto& b=slots[free[i]].band;Curve up,down;
            const double centre=std::clamp(b.gain_db,-LJEQ_MAX_BAND_GAIN_DB+step,LJEQ_MAX_BAND_GAIN_DB-step);
            if(!g.band(b,centre+step,up)||!g.band(b,centre-step,down))return false;
            for(unsigned k=0;k<points;++k)slope[i][k]=(up[k]-down[k])/(2*step);
        }
        for(std::size_t i=0;i<n;++i){
            v[i]=-damping*slots[free[i]].band.gain_db;
            for(unsigned k=0;k<points;++k)v[i]+=slope[i][k]*(target[k]-have[k]);
            for(std::size_t j=0;j<=i;++j){
                double sum=i==j?damping:0;
                for(unsigned k=0;k<points;++k)sum+=slope[i][k]*slope[j][k];
                a[i*n+j]=sum;
            }
        }
        // Cholesky, in place.
        for(std::size_t i=0;i<n;++i)for(std::size_t j=0;j<=i;++j){
            double sum=a[i*n+j];
            for(std::size_t k=0;k<j;++k)sum-=a[i*n+k]*a[j*n+k];
            if(i!=j)a[i*n+j]=sum/a[j*n+j];
            else{if(!(sum>0))return false;a[i*n+i]=std::sqrt(sum);}
        }
        for(std::size_t i=0;i<n;++i){for(std::size_t k=0;k<i;++k)v[i]-=a[i*n+k]*v[k];v[i]/=a[i*n+i];}
        for(std::size_t i=n;i-->0;){for(std::size_t k=i+1;k<n;++k)v[i]-=a[k*n+i]*v[k];v[i]/=a[i*n+i];}
        for(std::size_t i=0;i<n;++i){
            auto& gain=slots[free[i]].band.gain_db;
            gain=std::clamp(gain+v[i],-LJEQ_MAX_BAND_GAIN_DB,LJEQ_MAX_BAND_GAIN_DB);
        }
    }
    return total();
}
// Puts a band in the nearest place that is still free.
inline bool anchor(Slots& slots,const ljeq_band_v1& band,bool exact){
    std::size_t best=slots.size();double distance=1e9;
    for(std::size_t i=0;i<slots.size();++i){
        if(slots[i].anchored)continue;
        const double d=std::abs(std::log(slots[i].band.hz/band.hz));
        if(d<distance){distance=d;best=i;}
    }
    if(best==slots.size())return false;
    slots[best]={band,exact,true};
    return true;
}
}
// `count` bands over the whole spectrum with the sound of the current curve.
// Cuts, notches and disabled bands keep their settings; so does any band that
// the even places cannot replace. The caller records the undo step.
inline bool identical_band(const ljeq_band_v1& a,const ljeq_band_v1& b) noexcept {
    return a.hz==b.hz&&a.gain_db==b.gain_db&&a.q==b.q&&a.slope==b.slope&&a.kind==b.kind&&a.enabled==b.enabled;
}
inline bool spread_bands(EditorModel& model,unsigned count,BandSpread* report=nullptr,uint32_t locked=0){
    using namespace band_layout;
    if(report)*report={};
    const auto old=model.draft();
    if((locked>>old.count)||!model.sample_rate()||count<5||count>LJEQ_MAX_BANDS)return false;
    const Grid g(model.sample_rate());
    Curve target{},fixed{},one{};
    std::vector<ljeq_band_v1> sources,exact,resting;
    for(unsigned i=0;i<old.count;++i){
        const auto& b=old.bands[i];
        if(!b.enabled){resting.push_back(b);continue;}
        const bool pin=fixed_gain(b.kind)||(locked&(1u<<i));
        if(!pin&&b.gain_db==0)continue;
        if(!g.band(b,b.gain_db,one))return false;
        auto& sum=pin?fixed:target;
        for(unsigned k=0;k<points;++k)sum[k]+=one[k];
        (pin?exact:sources).push_back(b);
    }
    // Reserve disabled settings just like cuts and notches. Never trade them
    // for more fitting slots, even when the requested count is unchanged.
    const auto reserved=exact.size()+resting.size();
    if(reserved>count||(reserved==count&&!sources.empty())){
        if(report)report->insufficient_slots=true;
        return false;
    }

    const double spacing=count==third_octave.size()?std::cbrt(2.):std::pow(400.,1./(count-1));
    const double matched=1./(2.*std::sinh(std::log(spacing)/2.));
    const auto place=[&](double q){
        Slots slots(count);
        for(unsigned i=0;i<count;++i)
            slots[i].band={spread_hz(i,count),0,std::round(std::clamp(q,.3,8.)*100)/100,.85,
                           std::uint32_t(i==0?LJEQ_LOW:i==count-1?LJEQ_HIGH:LJEQ_BELL),1};
        for(const auto& b:exact)anchor(slots,b,true);
        for(const auto& b:resting)anchor(slots,b,true);
        return slots;
    };
    Slots best;Curve have{};Score score{1e9,1e9,0};
    if(sources.empty()){best=place(count>16?std::sqrt(count/16.):1.);score={};}
    else for(const double share:{.35,.5,.7,1.}){
        auto slots=place(matched*share);Curve now{};
        if(!fit(g,slots,target,4,now))continue;
        const auto s=compare(g,target,now);
        if(s.worst+s.mean<score.worst+score.mean){best=std::move(slots);have=now;score=s;}
    }
    if(best.empty())return false;
    // Where the difference could be heard, keep the band that made the shape.
    std::vector<char> used(sources.size(),0);
    for(unsigned tries=0;tries<sources.size()&&score.worst>.35;++tries){
        std::size_t next=sources.size();double distance=std::log(2.);
        for(std::size_t i=0;i<sources.size();++i){
            if(used[i])continue;
            const double side=std::log(g.hz[score.where]/sources[i].hz);
            // A shelf also shapes everything beyond its corner.
            const bool reach=(sources[i].kind==LJEQ_LOW&&side<0)||(sources[i].kind==LJEQ_HIGH&&side>0);
            const double d=reach?std::min(.6,std::abs(side)):std::abs(side);
            if(d<distance){distance=d;next=i;}
        }
        if(next==sources.size())break;
        used[next]=1;
        auto slots=best;Curve now{};
        if(!anchor(slots,sources[next],false)||!fit(g,slots,target,3,now))continue;
        const auto s=compare(g,target,now);
        if(s.worst+s.mean<(score.worst+score.mean)*.97){best=std::move(slots);have=now;score=s;}
    }
    auto next=old;next.count=count;
    for(auto& s:best)if(!s.exact){
        s.band.gain_db=std::round(s.band.gain_db*10)/10;
        if(s.band.gain_db==0)s.band.gain_db=0; // no negative zero
    }
    std::stable_sort(best.begin(),best.end(),[](const Slot& a,const Slot& b){return a.band.hz<b.band.hz;});
    for(unsigned i=0;i<count;++i)next.bands[i]=best[i].band;
    // Never louder than before: the difference goes to the preamp.
    double peak=-1e9,previous=-1e9;have.fill(0);
    for(const auto& s:best)if(!s.exact){
        if(!g.band(s.band,s.band.gain_db,one))return false;
        for(unsigned k=0;k<points;++k)have[k]+=one[k];
    }
    for(unsigned k=0;k<points;++k){
        peak=std::max(peak,have[k]+fixed[k]);previous=std::max(previous,target[k]+fixed[k]);
    }
    if(old.preamp_db<0&&peak>previous+.05)
        next.preamp_db=std::max(-24.,std::floor((old.preamp_db-(peak-previous))*10)/10);
    score=compare(g,target,have);
    BandSpread result{score.worst,0,true};
    for(const auto& s:best)result.anchored+=s.anchored;
    // With few free slots an approximation may be worse than keeping the
    // original filters. If they all fit, only redistribute the neutral ones.
    if(reserved&&reserved+sources.size()<=count&&score.worst>.35){
        auto slots=place(1.);
        for(const auto& b:sources)if(!anchor(slots,b,true))return false;
        std::stable_sort(slots.begin(),slots.end(),[](const Slot& a,const Slot& b){return a.band.hz<b.band.hz;});
        for(unsigned i=0;i<count;++i)next.bands[i]=slots[i].band;
        next.preamp_db=old.preamp_db;
        result={0,static_cast<unsigned>(reserved+sources.size()),true};
    }
    // More bands must never cost accuracy: keep them and fill the gaps.
    else if(count>old.count&&score.worst>1.){
        auto expanded=model;
        if(!expanded.resize_bands(count))return false;
        next=expanded.draft();
        std::stable_sort(next.bands,next.bands+count,[](const auto& a,const auto& b){return a.hz<b.hz;});
        result={};
    }
    // A frequency alone cannot identify a band. Match duplicates one at a time.
    for(unsigned i=0;i<old.count;++i)if(locked&(1u<<i)){
        unsigned j=0;
        while(j<count&&((result.locked&(1u<<j))||!identical_band(old.bands[i],next.bands[j])))++j;
        if(j==count)return false;
        result.locked|=1u<<j;
    }
    if(!model.edit(next))return false;
    if(report)*report=result;
    return true;
}
}
