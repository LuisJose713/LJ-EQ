#pragma once
#include <ljeq/crossover.hpp>
#include <ljeq/engine.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
namespace ljeq::hifi {
enum class Mode { stereo, stereo_sub, stereo_dual, quad, quad_sub, quad_dual };
enum Role : unsigned { front_l,front_r,rear_l,rear_r,sub1,sub2 };
inline constexpr unsigned unused=255;
inline constexpr std::array<std::array<unsigned,2>,6> layouts{{{2,0},{2,1},{2,2},{4,0},{4,1},{4,2}}};
// All six logical outputs own a full 16-band parametric EQ. Default
// filters are neutral, with frequency layouts appropriate to the speaker.
inline ljeq::Settings flat_eq(bool sub=false) noexcept {
    ljeq::Settings s{};s.count=16;
    for(unsigned i=0;i<16;++i){
        const double hz=sub?20.*std::pow(10.,i/15.):20.*std::pow(1000.,i/15.);
        s.bands[i]={ljeq::Kind::bell,hz,0,1,.85,true};
    }
    return s;
}
struct Channel {
    unsigned slot=unused;double trim_db=0,delay_ms=0;bool invert=false;
    ljeq::Settings eq=flat_eq();
};
struct Config {
    Mode mode=Mode::stereo;
    unsigned outputs=2;
    std::array<Channel,6> channels{};
    double cutoff=80,ceiling_db=-1,rear_db=-6;
};
inline Config defaults(Mode mode) noexcept {
    Config c{};c.mode=mode;
    const auto m=static_cast<unsigned>(mode);if(m>=layouts.size()){c.outputs=0;return c;}
    const auto [mains,subs]=layouts[m];c.outputs=mains+subs;
    c.channels[front_l].slot=0;c.channels[front_r].slot=1;
    if(mains==4){c.channels[rear_l].slot=2;c.channels[rear_r].slot=3;}
    if(subs){c.channels[sub1].slot=mains;c.channels[sub1].trim_db=-6;c.channels[sub1].eq=flat_eq(true);}
    if(subs==2){c.channels[sub2].slot=mains+1;c.channels[sub2].trim_db=-6;c.channels[sub2].eq=flat_eq(true);}
    return c;
}
// Stereo source, explicit physical output slots. Never guess hardware channel
// mapping. The host must independently confirm a single-clock PCM route.
class Engine {
    static constexpr unsigned capacity=5761;
    std::array<std::array<double,capacity>,6> history{};
    std::array<double,6> trim{};
    std::array<unsigned,6> delay{};
    // Reuse the shared validated coefficient generator, not the stereo
    // processor's routing or clipping. Six independent filter histories.
    struct OutputEq {
        std::array<ljeq::Coeff,16> stages{};
        std::array<double,16> z1{},z2{};
        unsigned count=0;double gain=1;
        void install(const ljeq::Prepared& p)noexcept{
            *this={};gain=p.gain;
            for(unsigned i=0;i<p.count;++i)if(!(p.stages[i]==ljeq::Coeff{}))stages[count++]=p.stages[i];
        }
        double process(double x)noexcept{
            for(unsigned i=0;i<count;++i){
                const auto& c=stages[i];const double y=c.b0*x+z1[i];
                z1[i]=c.b1*x-c.a1*y+z2[i];z2[i]=c.b2*x-c.a2*y;
                if(std::abs(z1[i])<1e-30)z1[i]=0;
                if(std::abs(z2[i])<1e-30)z2[i]=0;
                x=y;
            }
            return x*gain;
        }
    };
    std::array<OutputEq,6> equalizers{};
    Crossover crossover;
    Config config{};unsigned head=0,mains=0,subs=0;
    double ceiling=1,gain=1,release=0,rear=1;
    bool ready=false;
    static bool valid(double x,double lo,double hi) noexcept{return std::isfinite(x)&&x>=lo&&x<=hi;}
public:
    bool configure(unsigned rate,const Config& c,bool confirmed) noexcept {
        const unsigned m=static_cast<unsigned>(c.mode);
        if(!confirmed||m>=layouts.size()||rate<44100||rate>192000||c.outputs<2||c.outputs>6||
            !valid(c.cutoff,40,200)||!valid(c.ceiling_db,-12,0)||!valid(c.rear_db,-24,0))return false;
        const auto [main_count,sub_count]=layouts[m];
        if(c.outputs<main_count+sub_count)return false;
        unsigned seen=0;
        std::array<ljeq::Prepared,6> prepared{};
        for(unsigned i=0;i<6;++i){
            const bool active=i<main_count||(i>=sub1&&i<sub1+sub_count);
            const auto& p=c.channels[i];
            if(!active){if(p.slot!=unused)return false;continue;}
            if(p.slot>=c.outputs||(seen&(1u<<p.slot))||!valid(p.trim_db,-24,6)||!valid(p.delay_ms,0,30))return false;
            if(p.eq.count!=16||p.eq.stereo.mode!=ljeq::Channels::stereo||
                p.eq.stereo.balance!=0||p.eq.stereo.width!=100||
                !ljeq::prepare(p.eq,rate,prepared[i]))return false;
            seen|=1u<<p.slot;
        }
        Crossover next;if(!next.configure(rate,c.cutoff))return false;
        config=c;crossover=next;mains=main_count;subs=sub_count;
        for(unsigned i=0;i<6;++i)equalizers[i].install(prepared[i]);
        ceiling=std::pow(10.,c.ceiling_db/20.);rear=std::pow(10.,c.rear_db/20.);
        release=-std::expm1(-1./(.1*rate));
        for(unsigned i=0;i<6;++i){const auto& p=c.channels[i];if(p.slot!=unused){trim[i]=std::pow(10.,p.trim_db/20.)*(p.invert?-1.:1.);delay[i]=unsigned(std::lround(p.delay_ms*rate/1000.));}}
        history={};head=0;gain=1;ready=true;return true;
    }
    unsigned channels()const noexcept{return ready?config.outputs:0;}
    // No allocation, locks, device changes or logging. Separate buffers.
    bool process(std::span<const float> input,std::span<float> output,unsigned frames) noexcept {
        if(!ready||frames>8192||frames>input.size()/2||frames>output.size()/config.outputs)return false;
        if(!frames)return true;
        const auto a=reinterpret_cast<std::uintptr_t>(input.data()),b=reinterpret_cast<std::uintptr_t>(output.data());
        if(a<=b?b-a<std::size_t(frames)*2*sizeof(float):a-b<std::size_t(frames)*config.outputs*sizeof(float))return false;
        const auto clean=[](float x){return std::isfinite(x)?std::clamp(double(x),-16.,16.):0.;};
        for(unsigned f=0;f<frames;++f){
            double l=clean(input[f*2]),r=clean(input[f*2+1]),bass=0;
            if(subs){const auto s=crossover.process(l,r);l=s.main[0];r=s.main[1];bass=.5*(s.bass[0]+s.bass[1]);}
            std::array<double,6> v{l,r,l*rear,r*rear,bass,bass};double peak=0;
            auto* dst=output.data()+std::size_t(f)*config.outputs;std::fill_n(dst,config.outputs,0.f);
            for(unsigned i=0;i<6;++i)if(config.channels[i].slot!=unused){
                // EQ precedes the delay and shared peak guard. No per-output
                // hard clipping. A numerical failure silences the frame and
                // invalidates this generation until quiescent reconfiguration.
                const double filtered=equalizers[i].process(v[i])*trim[i];
                if(!std::isfinite(filtered)){
                    ready=false;
                    std::fill_n(dst,std::size_t(frames-f)*config.outputs,0.f);return false;
                }
                history[i][head]=filtered;v[i]=history[i][(head+capacity-delay[i])%capacity];
                peak=std::max(peak,std::abs(v[i]));
            }
            head=(head+1)%capacity;
            const double target=peak>ceiling?ceiling/peak:1.;gain=std::min(target,gain+(1.-gain)*release);
            for(unsigned i=0;i<6;++i)if(config.channels[i].slot!=unused)dst[config.channels[i].slot]=static_cast<float>(v[i]*gain);
        }
        return true;
    }
};
}
