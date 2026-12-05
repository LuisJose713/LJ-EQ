#pragma once
#include <array>
#include <cstddef>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>
#include <ljeq/loudness_range.hpp>
namespace ljeq {
// Worker-only exact two-pass gate over complete 400 ms windows. Bounded session
// storage: never silently discard old windows or claim a full result on overflow.
class IntegratedGate {
public:
    static constexpr unsigned capacity=36000;
    struct Reading {
        bool ready=false,overflow=false;
        unsigned windows=0,accepted=0;
        double lufs=-std::numeric_limits<double>::infinity();
    };
private:
    std::array<double,capacity> energies{};
    unsigned used=0;
    bool overflow=false;
    mutable bool dirty=true;
    mutable Reading cached{};
public:
    void reset() noexcept {used=0;overflow=false;dirty=true;}
    void push(double energy) noexcept {
        if(overflow)return;
        dirty=true;
        if(used==capacity){overflow=true;return;}
        energies[used++]=std::isfinite(energy)&&energy>0?energy:0.;
    }
    Reading read() const noexcept {
        if(dirty){cached=compute();dirty=false;}
        return cached;
    }
private:
    Reading compute() const noexcept {
        Reading r{};r.windows=used;r.overflow=overflow;if(overflow)return r;
        const double absolute=std::pow(10.,(-70.+.691)/10.);
        double sum=0;unsigned count=0;
        for(unsigned i=0;i<used;++i)if(energies[i]>absolute){sum+=energies[i];++count;}
        if(!count)return r;
        const double threshold=std::max(absolute,.1*sum/count);
        sum=0;for(unsigned i=0;i<used;++i)if(energies[i]>threshold){sum+=energies[i];++r.accepted;}
        if(r.accepted){r.ready=true;r.lufs=-.691+10*std::log10(sum/r.accepted);}
        return r;
    }
};
// Worker-owned mono/stereo K-weighted loudness; 100 ms update cadence.
// Experimental BS.1770/EBU-style M/S/I, not a certified meter.
class Loudness {
    struct Coeff {double b0=1,b1=0,b2=0,a1=0,a2=0;};
    struct State {
        double z1=0,z2=0;
        double run(double x,const Coeff& c) noexcept {
            double y=c.b0*x+z1;z1=c.b1*x-c.a1*y+z2;z2=c.b2*x-c.a2*y;return y;
        }
    };
    Coeff shelf{},highpass{};
    std::array<std::array<State,2>,2> state{};
    std::array<double,30> blocks{};
    unsigned rate=0,channels=0,hop=0,pos=0,filled=0,count=0;
    double energy=0;
    IntegratedGate integrated;
    LoudnessRange range;
    static double level(double mean) noexcept {return mean>0?-.691+10*std::log10(mean):-std::numeric_limits<double>::infinity();}
    double mean(unsigned n) const noexcept {
        double sum=0;for(unsigned i=0;i<n;++i)sum+=blocks[(pos+30-1-i)%30];return sum/n;
    }
public:
    struct Reading {
        bool momentary_ready=false,short_ready=false;
        double momentary=-std::numeric_limits<double>::infinity(),short_term=-std::numeric_limits<double>::infinity();
    };
    bool configure(unsigned fs,unsigned ch) noexcept {
        if(fs<44100||fs>192000||fs%10||(ch!=1&&ch!=2))return false;
        // Bilinear K-weighting coefficients, with RLB numerator unchanged.
        const double k=std::tan(std::numbers::pi*1681.974450955533/fs),q=.7071752369554196;
        const double vh=std::pow(10.,3.999843853973347/20.),vb=std::pow(vh,.4996667741545416),a=1+k/q+k*k;
        shelf={(vh+vb*k/q+k*k)/a,2*(k*k-vh)/a,(vh-vb*k/q+k*k)/a,2*(k*k-1)/a,(1-k/q+k*k)/a};
        const double t=std::tan(std::numbers::pi*38.13547087602444/fs),r=.5003270373238773,b=1+t/r+t*t;
        highpass={1,-2,1,2*(t*t-1)/b,(1-t/r+t*t)/b};
        rate=fs;channels=ch;hop=fs/10;reset();return true;
    }
    void reset() noexcept {state={};blocks={};pos=filled=count=0;energy=0;integrated.reset();range.reset();}
    bool push(std::span<const float> pcm) noexcept {
        if(!rate||pcm.size()%channels)return false;
        for(std::size_t i=0;i<pcm.size();i+=channels){
            for(unsigned c=0;c<channels;++c){double x=pcm[i+c];if(!std::isfinite(x))x=0;
                const double y=state[c][1].run(state[c][0].run(x,shelf),highpass);energy+=y*y;}
            if(++count==hop){blocks[pos]=energy/hop;pos=(pos+1)%30;if(filled<30)++filled;count=0;energy=0;if(filled>=4)integrated.push(mean(4));if(filled==30)range.push(mean(30));}
        }
        return true;
    }
    LoudnessRange::Reading read_range() noexcept {return range.read();}
    IntegratedGate::Reading read_integrated() const noexcept {return integrated.read();}
    Reading read() const noexcept {
        Reading r{};if(filled>=4){r.momentary_ready=true;r.momentary=level(mean(4));}
        if(filled==30){r.short_ready=true;r.short_term=level(mean(30));}return r;
    }
};
}
