#pragma once
#include <ljeq/api.h>
#include <array>
#include <algorithm>
#include <cmath>
#include <numbers>
namespace ljeq {
// Fixed stable filters; variable dry/wet interpolation rather than changing
// IIR coefficients per sample. At the center the maximum cut is range_db.
// Linked stereo detector listens to the unmodified input of this dynamic bank.
// A soft 6 dB activation range in detector power above threshold controls mix.
// Coefficients are prepared off the audio thread. Live updates crossfade each
// slot independently; no allocation, locks, logs or I/O in processing.
class DynamicEq {
    struct Filter {
        double b0=1,b1=0,b2=0,a1=0,a2=0;
        std::array<double,2> z1{},z2{};
        bool operator==(const Filter&) const noexcept = default;
        bool same(const Filter& f)const noexcept{return b0==f.b0&&b1==f.b1&&b2==f.b2&&a1==f.a1&&a2==f.a2;}
        double tick(double x,unsigned ch) noexcept {
            const double y=b0*x+z1[ch];
            z1[ch]=b1*x-a1*y+z2[ch];z2[ch]=b2*x-a2*y;
            // Suppress extremely small denormal tails without audible truncation.
            if(std::abs(z1[ch])<1e-30)z1[ch]=0;
            if(std::abs(z2[ch])<1e-30)z2[ch]=0;
            return y;
        }
    };
    struct Stage {
        bool operator==(const Stage&) const noexcept = default;
        bool enabled=false;Filter detector,cut;
        double threshold_power=1,attack=1,release=1,envelope=0,mix=0;
        void tick(double detector_l,double detector_r,double& left,double& right) noexcept {
            if(!enabled)return;
            const double dl=detector.tick(detector_l,0),dr=detector.tick(detector_r,1);
            const double power=std::max(dl*dl,dr*dr);
            // RMS-like averaged squared detector. Fast attack/slow release.
            envelope+=(power-envelope)*(power>envelope?attack:release);
            if(envelope<1e-60)envelope=0;
            const double target=std::clamp((envelope/threshold_power-1.)/3.,0.,1.);
            // Smooth the blend separately to reduce modulation at low frequencies.
            mix+=(target-mix)*(target>mix?attack:release);
            const double l=cut.tick(left,0),r=cut.tick(right,1);
            left+=mix*(l-left);right+=mix*(r-right);
        }
    };
public:
    struct PreparedBand {
        Stage stage{};unsigned slot=0,fade_frames=0;
        bool operator==(const PreparedBand&) const noexcept = default;
    };
private:
    struct Slot {
        Stage current{},next{},pending{};
        unsigned remaining=0,total=0,pending_frames=0;
        void offer(const PreparedBand& p) noexcept {pending=p.stage;pending_frames=p.fade_frames;}
        void tick(double dl,double dr,double& l,double& r,bool start_pending) noexcept {
            if(start_pending&&!remaining&&pending_frames){
                next=pending;total=remaining=pending_frames;pending_frames=0;
                if(current.enabled&&next.enabled){
                    if(next.detector.same(current.detector)){
                        next.detector=current.detector;next.envelope=current.envelope;next.mix=current.mix;
                    }
                    if(next.cut.same(current.cut))next.cut=current.cut;
                }
            }
            if(!remaining){current.tick(dl,dr,l,r);return;}
            double nl=l,nr=r;
            current.tick(dl,dr,l,r);next.tick(dl,dr,nl,nr);
            const double w=double(total-remaining+1)/total;
            l+=w*(nl-l);r+=w*(nr-r);
            if(!--remaining)current=next;
        }
        bool active()const noexcept{return current.enabled||remaining||pending_frames;}
    };
    std::array<Slot,LJEQ_DYNAMIC_SLOTS> stages{};
    unsigned active=0;
public:
    void reset() noexcept {stages={};active=0;}
    static bool valid_band(double fs,unsigned slot,const ljeq_dynamic_band_v1& b) noexcept {
        const auto valid=[](double x,double lo,double hi){return std::isfinite(x)&&x>=lo&&x<=hi;};
        return slot<LJEQ_DYNAMIC_SLOTS&&b.struct_size==sizeof(b)&&b.enabled<=1&&
            valid(fs,44100,192000)&&valid(b.hz,20,20000)&&b.hz<fs*.5&&
            valid(b.q,.25,10)&&valid(b.threshold_db,-80,-6)&&valid(b.range_db,-24,0)&&
            valid(b.attack_ms,1,200)&&valid(b.release_ms,10,2000);
    }
    static bool prepare(double fs,unsigned slot,const ljeq_dynamic_band_v1& b,PreparedBand& out) noexcept {
        if(!valid_band(fs,slot,b))return false;
        Stage next{};next.enabled=b.enabled&&b.range_db<0;
        const double w=2*std::numbers::pi*b.hz/fs,cs=std::cos(w),alpha=std::sin(w)/(2*b.q);
        const double d=1+alpha;
        next.detector={alpha/d,0,-alpha/d,-2*cs/d,(1-alpha)/d};
        const double a=std::pow(10.,b.range_db/40.),den=1+alpha/a;
        next.cut={(1+alpha*a)/den,-2*cs/den,(1-alpha*a)/den,-2*cs/den,(1-alpha/a)/den};
        next.threshold_power=std::pow(10.,b.threshold_db/10.);
        next.attack=-std::expm1(-1./(fs*b.attack_ms*.001));
        next.release=-std::expm1(-1./(fs*b.release_ms*.001));
        out={next,slot,static_cast<unsigned>(fs*.020)};return true;
    }
    void install(const PreparedBand& p) noexcept {
        if(p.slot>=stages.size())return;
        stages[p.slot]={};stages[p.slot].current=p.stage;
        active=0;for(unsigned i=0;i<stages.size();++i)if(stages[i].active())active=i+1;
    }
    void offer(const PreparedBand& p) noexcept {
        if(p.slot>=stages.size())return;
        stages[p.slot].offer(p);active=std::max(active,p.slot+1);
    }
    bool configure(double fs,unsigned slot,const ljeq_dynamic_band_v1& b) noexcept {
        PreparedBand p{};if(!prepare(fs,slot,b,p))return false;install(p);return true;
    }
    void process(double& left,double& right,bool start_pending=true) noexcept {
        if(!active)return;
        const auto dl=left,dr=right;
        for(unsigned i=0;i<active;++i)stages[i].tick(dl,dr,left,right,start_pending);
        while(active&&!stages[active-1].active())--active;
    }
};
}
