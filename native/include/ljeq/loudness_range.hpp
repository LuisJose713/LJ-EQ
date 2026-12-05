#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
namespace ljeq {
// Worker-only LRA estimate: complete 3-second K-weighted windows, 100 ms hop.
// Fixed session capacity; percentile interpolation is linear in sorted LUFS.
class LoudnessRange {
public:
    static constexpr unsigned capacity=36000;
    struct Reading {
        bool ready=false,stable=false,overflow=false;
        unsigned windows=0,accepted=0;
        double low=-std::numeric_limits<double>::infinity(),high=low,range=0;
    };
private:
    std::array<double,capacity> energies{},scratch{};
    unsigned used=0;
    bool overflow=false;
    bool dirty=true;
    Reading cached{};
    double percentile(unsigned n,double fraction) const noexcept {
        const double i=(n-1)*fraction;const auto lo=static_cast<unsigned>(i);
        const auto hi=std::min(lo+1,n-1);return scratch[lo]+(i-lo)*(scratch[hi]-scratch[lo]);
    }
public:
    void reset() noexcept {used=0;overflow=false;dirty=true;}
    void push(double e) noexcept {
        if(overflow)return;
        dirty=true;
        if(used==capacity){overflow=true;return;}
        energies[used++]=std::isfinite(e)&&e>0?e:0.;
    }
    Reading read() noexcept {
        if(dirty){cached=compute();dirty=false;}
        return cached;
    }
private:
    Reading compute() noexcept {
        Reading r{};r.windows=used;r.overflow=overflow;if(overflow)return r;
        const double absolute=std::pow(10.,(-70.+.691)/10.);
        double sum=0;unsigned n=0;
        for(unsigned i=0;i<used;++i)if(energies[i]>absolute){sum+=energies[i];++n;}
        if(!n)return r;
        const double threshold=std::max(absolute,.01*sum/n);
        for(unsigned i=0;i<used;++i)if(energies[i]>threshold)scratch[r.accepted++]=-.691+10*std::log10(energies[i]);
        if(!r.accepted)return r;
        std::sort(scratch.begin(),scratch.begin()+r.accepted);
        r.low=percentile(r.accepted,.10);r.high=percentile(r.accepted,.95);r.range=r.high-r.low;
        r.ready=true;r.stable=used>=571;return r;
    }
};
}
