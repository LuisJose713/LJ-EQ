#pragma once
#include <ljeq/smooth_transition.hpp>
#include <ljeq/spatial_room.hpp>
#include <array>
#include <ljeq/api.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <algorithm>
#include <ljeq/peak_limiter.hpp>
#include <ljeq/lookahead_limiter.hpp>
#include <ljeq/intersample_guard.hpp>
#include <ljeq/dynamic_eq.hpp>
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace ljeq {
constexpr std::size_t max_bands=LJEQ_MAX_BANDS, max_channels=2;
// A 24 dB/octave cut uses two biquads but occupies one editable band.
// Keep all public structures and the first three wire identifiers unchanged.
constexpr std::size_t max_stages=2*max_bands;
enum class Kind { low, bell, high, high_pass, low_pass, notch, high_pass24, low_pass24 };
constexpr bool fixed_gain(unsigned kind) noexcept {return kind>=LJEQ_HPF&&kind<=LJEQ_LAST_FILTER;}
constexpr bool uses_q(unsigned kind) noexcept {return kind!=LJEQ_LOW&&kind!=LJEQ_HIGH;}
constexpr bool high_pass(unsigned kind) noexcept {return kind==LJEQ_HPF||kind==LJEQ_HPF24;}
constexpr bool low_pass(unsigned kind) noexcept {return kind==LJEQ_LPF||kind==LJEQ_LPF24;}
constexpr bool steep_cut(unsigned kind) noexcept {return kind==LJEQ_HPF24||kind==LJEQ_LPF24;}
constexpr double default_cut_q=std::numbers::sqrt2/2;
// At the nominal Q the two sections form a fourth-order Butterworth pair.
// Vary the resonance of the second section only.
constexpr double section_q(unsigned kind,double q,unsigned section) noexcept {
    return !steep_cut(kind)?q:section?1.3065629648763766*q/default_cut_q:.541196100146197;
}
enum class Channels { stereo, mono, left, right, swap };
struct Stereo {
    Channels mode=Channels::stereo; int balance=0,width=100;
    bool operator==(const Stereo&) const noexcept = default;
    bool valid() const noexcept {
        return (mode==Channels::stereo||mode==Channels::mono||mode==Channels::left||mode==Channels::right||mode==Channels::swap)&&balance>=-100&&balance<=100&&width>=0&&width<=150;
    }
    double route(std::size_t ch,std::size_t outputs,double l,double r) const noexcept {
        if(mode==Channels::stereo&&width==100&&balance==0)return ch==0?l:r;
        double a=0,other=0;
        switch(mode){
            case Channels::stereo:a=ch==0?l:r;other=ch==0?r:l;break;
            case Channels::swap:a=ch==0?r:l;other=ch==0?l:r;break;
            case Channels::mono:a=(l+r)*.5;break;
            case Channels::left:a=l;break;
            case Channels::right:a=r;break;
        }
        if(outputs==1)return a;
        if((mode==Channels::stereo||mode==Channels::swap)&&width!=100){double w=width/100.;a=((1+w)*a+(1-w)*other)/(2*std::max(1.,w));}
        return a*(ch==0?1-std::max(0,balance)/100.:1-std::max(0,-balance)/100.);
    }
};
struct Band { Kind kind=Kind::bell; double hz=1000, gain=0, q=1, slope=.85; bool enabled=true; };
struct Settings { std::array<Band,max_bands> bands{}; std::size_t count=8; double preamp=0; bool bypass=false; Stereo stereo{}; };
struct Coeff { double b0=1,b1=0,b2=0,a1=0,a2=0; bool operator==(const Coeff&) const noexcept = default; };
enum class EqDomain { linked, independent, mid_side };
struct Prepared {
    std::array<Coeff,max_stages> stages{}; std::size_t count=0; double gain=1;
    double rate=0; Stereo stereo{}; std::uint64_t revision=0;
    EqDomain domain=EqDomain::linked;
    std::array<Coeff,max_stages> second{};std::size_t second_count=0;double second_gain=1;
    // Volatile post-effect monitoring. Never included in a saved profile.
    double listen_gain=1,dry_gain=0;
    bool valid_domain(std::size_t channels)const noexcept {
        return domain==EqDomain::linked||((domain==EqDomain::independent||domain==EqDomain::mid_side)&&channels==2&&second_count>=5&&second_count<=max_stages);
    }
    bool same_channel_filters(const Prepared& p,std::size_t ch)const noexcept {
        // Gain and stereo routing follow the cascade and do not affect its state.
        if(domain!=p.domain)return false;
        if(ch==1&&domain!=EqDomain::linked)return second_count==p.second_count&&second==p.second;
        return count==p.count&&stages==p.stages;
    }
    bool same_filters(const Prepared& p)const noexcept {
        return same_channel_filters(p,0)&&(domain==EqDomain::linked||same_channel_filters(p,1));
    }
};
inline bool prepare(const Settings& s,double rate,Prepared& out) noexcept {
    if(!s.stereo.valid()||!std::isfinite(rate)||rate<44100||rate>192000||s.count<5||s.count>max_bands||!std::isfinite(s.preamp)||s.preamp < -24||s.preamp>0)return false;
    Prepared p{}; p.rate=rate;p.count=s.count;p.stereo=s.stereo;p.gain=s.bypass?1:std::pow(10.,s.preamp/20.);
    for(std::size_t i=0;i<s.count;++i){
        const auto& b=s.bands[i];
        if(static_cast<unsigned>(b.kind)>LJEQ_LAST_FILTER||!std::isfinite(b.hz)||b.hz<20||b.hz>20000||b.hz>=rate/2||!std::isfinite(b.gain)||std::abs(b.gain)>LJEQ_MAX_BAND_GAIN_DB||!std::isfinite(b.q)||b.q<.25||b.q>10||!std::isfinite(b.slope)||b.slope<.1||b.slope>1)return false;
        const unsigned kind=static_cast<unsigned>(b.kind);
        if(s.bypass||!b.enabled||(!fixed_gain(kind)&&b.gain==0))continue;
        if(fixed_gain(kind)){
            const double w=2*std::numbers::pi*b.hz/rate,c=std::cos(w),t=std::sin(w);
            for(unsigned j=0;j<(steep_cut(kind)?2u:1u);++j){
                const double alpha=t/(2*section_q(kind,b.q,j)),inv=1/(1+alpha);
                const double edge=high_pass(kind)?(1+c)*.5:(1-c)*.5;
                const double b0=kind==LJEQ_NOTCH?1.:edge;
                const double b1=kind==LJEQ_NOTCH?-2*c:high_pass(kind)?-2*edge:2*edge;
                p.stages[j?p.count++:i]={b0*inv,b1*inv,b0*inv,-2*c*inv,(1-alpha)*inv};
            }
            continue;
        }
        double w=2*std::numbers::pi*b.hz/rate,c=std::cos(w),t=std::sin(w),a=std::pow(10.,b.gain/40.),b0,b1,b2,a0,a1,a2;
        if(b.kind==Kind::bell){double alpha=t/(2*b.q);b0=1+alpha*a;b1=-2*c;b2=1-alpha*a;a0=1+alpha/a;a1=-2*c;a2=1-alpha/a;}
        else {double beta=std::sqrt(a)*t*std::sqrt((a+1/a)*(1/b.slope-1)+2),plus=a+1,minus=a-1;
            if(b.kind==Kind::low){b0=a*(plus-minus*c+beta);b1=2*a*(minus-plus*c);b2=a*(plus-minus*c-beta);a0=plus+minus*c+beta;a1=-2*(minus+plus*c);a2=plus+minus*c-beta;}
            else{b0=a*(plus+minus*c+beta);b1=-2*a*(minus+plus*c);b2=a*(plus+minus*c-beta);a0=plus-minus*c+beta;a1=2*(minus-plus*c);a2=plus-minus*c-beta;}}
        p.stages[i]={b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
    }
    out=p;return true;
}
// One audio-thread owner. Prepare on control thread; deliver validated snapshots at block boundaries.
// No allocation, locks, I/O, or coefficient calculation in process(). Float PCM in/out, double DSP.
class Engine {
    struct FilterState {
        // Adjacent L/R states keep linked stereo in two double lanes, including
        // the checkpoint replay path. Independent and M/S edits keep one lane.
        std::array<std::array<double,max_channels>,max_stages> z1{},z2{};
        void copy_prefix(const FilterState& source,std::size_t ch,std::size_t count) noexcept {
            for(std::size_t i=0;i<count;++i){
                z1[i][ch]=source.z1[i][ch];z2[i][ch]=source.z2[i][ch];
            }
        }
    };
    struct Bank : FilterState {
        Prepared p{};
        // Keep the original slot indices for checkpoint and prefix replay.
        // Compile each sparse cascade only once, outside the sample loop.
        struct Stages {
            std::array<unsigned,max_stages> index{};
            unsigned size=0;
            void bind(const std::array<Coeff,max_stages>& filters,std::size_t count) noexcept {
                size=0;
                for(unsigned i=0;i<count;++i)if(filters[i]!=Coeff{})index[size++]=i;
            }
        } primary,secondary_stages;
        void bind(const Prepared& value) noexcept {
            p=value;
            primary.bind(p.stages,p.count);
            if(p.domain!=EqDomain::linked)secondary_stages.bind(p.second,p.second_count);
        }
        double filter(double x,std::size_t ch) noexcept {
            const bool secondary=ch==1&&p.domain!=EqDomain::linked;
            const auto& stages=secondary?p.second:p.stages;
            const auto& active=secondary?secondary_stages:primary;
            for(unsigned j=0;j<active.size;++j){const auto i=active.index[j];const auto& c=stages[i];double y=c.b0*x+z1[i][ch];z1[i][ch]=c.b1*x-c.a1*y+z2[i][ch];z2[i][ch]=c.b2*x-c.a2*y;x=y;}
            return x;
        }
        void filter_pair(double l,double r,std::size_t channels,double& first,double& second) noexcept {
#if defined(_M_X64) || defined(__SSE2__)
            if(channels==2&&p.domain==EqDomain::linked){
                // Keep the same operation order as filter(), with no horizontal
                // reductions or cross-channel dependencies.
                auto x=_mm_set_pd(r,l);
                for(unsigned j=0;j<primary.size;++j){
                    const auto i=primary.index[j];const auto& c=p.stages[i];
                    const auto y=_mm_add_pd(_mm_mul_pd(_mm_set1_pd(c.b0),x),_mm_loadu_pd(z1[i].data()));
                    const auto u=_mm_sub_pd(_mm_mul_pd(_mm_set1_pd(c.b1),x),_mm_mul_pd(_mm_set1_pd(c.a1),y));
                    _mm_storeu_pd(z1[i].data(),_mm_add_pd(u,_mm_loadu_pd(z2[i].data())));
                    _mm_storeu_pd(z2[i].data(),_mm_sub_pd(_mm_mul_pd(_mm_set1_pd(c.b2),x),_mm_mul_pd(_mm_set1_pd(c.a2),y)));
                    x=y;
                }
                first=_mm_cvtsd_f64(x);second=_mm_cvtsd_f64(_mm_unpackhi_pd(x,x));return;
            }
#endif
            if(p.domain==EqDomain::mid_side){
                first=filter((l+r)*.5,0);second=filter((l-r)*.5,1);
            }else {
                first=filter(l,0);second=channels==2?filter(r,1):first;
            }
        }
        // Apply independent gains before the M/S reconstruction. Gain and
        // routing edits can reuse the same unscaled filter outputs.
        void output(double first,double second,double& left,double& right) const noexcept {
            first*=p.gain;
            second*=p.domain==EqDomain::linked?p.gain:p.second_gain;
            if(p.domain==EqDomain::mid_side){left=first+second;right=first-second;}
            else {left=first;right=second;}
        }
    };
    DynamicEq dynamic;
    PeakLimiter limiter;
    LookaheadLimiter lookahead;
    IntersampleGuard guard;
    bool use_lookahead=false,use_guard=false;
    double block_min_gain=1;
    Bank current{},next{};std::size_t channels=0,fade=0,fade_total=0;bool changing=false,shared_filters=false;
    // Inputs are sanitized float PCM. Store them losslessly at their original
    // precision, leaving room for double-precision filter state checkpoints.
    static constexpr std::size_t stride=128,max_history=192000/25+stride;
    std::array<std::array<float,max_history>,max_channels> history{};
    std::array<FilterState,max_history/stride> checkpoints{};
    std::size_t head=0,filled=0,history_size=0,history_frames=0,replay_pos=0,replay_pending=0;
    static constexpr std::size_t replay_per_frame=4;
    bool adaptive_replay=false;
    std::size_t replay_limit=replay_per_frame;
    // max_channels means both cascades need history. Otherwise this is
    // the only cascade being rebuilt in the current L/R or M/S domain.
    std::size_t replay_channel=max_channels;
    void advance(std::size_t& pos) const noexcept {if(++pos==history_size)pos=0;}
    // A small gain nudge must not restart a long bass resonance on every
    // pointer event. For a peaking biquad, -a1/(1+a2) is cos(omega),
    // (b0-b2)/(1-a2) is the linear gain at centre, and the product
    // (b0-b2)*(1-a2)/(1+a2)^2 is alpha^2, independent of that gain.
    // Match the shape without trigonometry or new coefficient storage.
    static bool bell_nudge(const Coeff& x,const Coeff& y) noexcept {
        if(x.b1!=x.a1||y.b1!=y.a1||x.a2>=1||y.a2>=1||
           x.a2<=-1||y.a2<=-1||(x.b0-1)*(y.b0-1)<=0)return false;
        const double a=1+x.a2,b=1+y.a2;
        if(std::abs(x.a1*b-y.a1*a)>1e-13*a*b)return false;
        const double u=x.b0-x.b2,v=y.b0-y.b2;
        if(u<=0||v<=0)return false;
        const double ax=u*(1-x.a2)*b*b,ay=v*(1-y.a2)*a*a;
        if(std::abs(ax-ay)>1e-9*std::max(ax,ay))return false;
        const double gx=u*(1-y.a2),gy=v*(1-x.a2);
        return std::max(gx,gy)<=1.12202*std::min(gx,gy); // about 1 dB
    }
    std::size_t reusable_prefix(std::size_t ch) const noexcept {
        const auto& a=current.p;
        const auto& b=next.p;
        if(a.domain!=b.domain||ch>=channels)return 0;
        const bool second=ch==1&&a.domain!=EqDomain::linked;
        const auto& before=second?a.second:a.stages;
        const auto& after=second?b.second:b.stages;
        const auto n=second?std::min(a.second_count,b.second_count):std::min(a.count,b.count);
        std::size_t count=0;
        for(std::size_t i=0;i<n;++i){
            if(before[i]!=after[i]){
                // Carry over the checkpoint only for one fine edit. Replay
                // through the new cascade, including its unchanged tail.
                if(bell_nudge(before[i],after[i])&&
                   std::equal(before.begin()+i+1,before.end(),after.begin()+i+1))return n;
                break;
            }
            if(before[i]!=Coeff{})count=i+1;
        }
        return count;
    }
    void start_replay() noexcept {
        replay_pos=(head+history_size-filled)%history_size;
        replay_pending=filled;
        if(!filled)return;
        const auto first=replay_channel==1?0:reusable_prefix(0);
        const auto second=replay_channel==0?0:reusable_prefix(1);
        if(!first&&!second)return;
        // Begin at the preceding checkpoint, keeping the full 40 ms history.
        // At most 127 extra frames, still subject to the same per-frame cap.
        const auto extra=replay_pos%stride;
        replay_pos-=extra;
        replay_pending+=extra;
        const auto& saved=checkpoints[replay_pos/stride];
        if(first)next.copy_prefix(saved,0,first);
        if(second)next.copy_prefix(saved,1,second);
    }
    void replay_history() noexcept {
        for(std::size_t j=0;j<replay_limit&&replay_pending;++j){
            if(replay_pos%stride==0){
                // A second edit may arrive before a whole new history window
                // has elapsed. Retain the rebuilt state at its original time.
                auto& saved=checkpoints[replay_pos/stride];
                if(replay_channel==max_channels)saved=next;
                else saved.copy_prefix(next,replay_channel,max_stages);
            }
            const double l=history[0][replay_pos],r=channels==2?history[1][replay_pos]:l;
            if(replay_channel==max_channels){
                double ignored_l=0,ignored_r=0;
                next.filter_pair(l,r,channels,ignored_l,ignored_r);
            }else{
                const bool side=replay_channel==1;
                const double x=next.p.domain==EqDomain::mid_side?
                    (side?(l-r)*.5:(l+r)*.5):(side?r:l);
                next.filter(x,replay_channel);
            }
            advance(replay_pos);--replay_pending;
        }
        if(!replay_pending&&replay_channel!=max_channels){
            // Copy immediately before the first fade sample. The live bank
            // kept advancing while the edited cascade caught up. Replaying
            // only 40 ms would truncate a long, unchanged bass resonance.
            const auto keep=1-replay_channel;
            next.copy_prefix(current,keep,max_stages);
        }
    }
public:
    bool reset(const Prepared& p,std::size_t ch) noexcept {
        if(!p.stereo.valid()||ch<1||ch>max_channels||!p.valid_domain(ch)||p.count<5||p.count>max_stages||!std::isfinite(p.rate)||p.rate<44100||p.rate>192000)return false;
        dynamic.reset();limiter=PeakLimiter{};lookahead.reset();guard.reset();use_lookahead=use_guard=false;block_min_gain=1;current={};current.bind(p);next={};channels=ch;fade=0;fade_total=static_cast<std::size_t>(p.rate/50);changing=false;head=filled=replay_pos=replay_pending=0;
        history_frames=static_cast<std::size_t>(p.rate/25);
        history_size=((history_frames+stride-1)/stride+1)*stride;
        return true;
    }
    // Mode changes only with processing/control quiescent; discard delayed audio.
    bool configure_dynamic(unsigned slot,const ljeq_dynamic_band_v1& band) noexcept {return channels&&dynamic.configure(current.p.rate,slot,band);}
    void install_dynamic(const DynamicEq::PreparedBand& p) noexcept {dynamic.install(p);}
    void offer_dynamic(const DynamicEq::PreparedBand& p) noexcept {dynamic.offer(p);}
    bool configure_limiter(bool enabled,double ceiling_db,double release_ms) noexcept {
        if(!channels||!limiter.configure(current.p.rate,enabled,ceiling_db,release_ms))return false;
        use_lookahead=use_guard=false;block_min_gain=1;return true;
    }
    bool configure_lookahead(double ceiling_db,double release_ms,double delay_ms) noexcept {
        if(!channels||!lookahead.configure(current.p.rate,true,ceiling_db,release_ms,delay_ms))return false;
        use_lookahead=true;use_guard=false;block_min_gain=1;return true;
    }
    bool configure_intersample(double ceiling,double release) noexcept {
        if(!channels||!guard.configure(current.p.rate,ceiling,release))return false;
        use_guard=true;use_lookahead=false;block_min_gain=1;return true;
    }
    std::size_t latency_frames() const noexcept {return use_guard?IntersampleGuard::delay_frames:use_lookahead?lookahead.delay_frames():0;}
    double min_gain() const noexcept {return block_min_gain;}
    double end_gain() const noexcept {return use_guard?guard.current_gain():use_lookahead?lookahead.current_gain():limiter.current_gain();}
    bool transitioning() const noexcept {return changing;}
    // Quiescent opt-in for the isolated native host only. A replay frame
    // costs one cascade per channel. Preserve the existing worst-case
    // stage-evaluation budget, cap history catch-up at eight frames, and
    // retain the full history and crossfade. No per-sample coefficient work.
    void enable_adaptive_replay() noexcept {adaptive_replay=true;}
    static std::size_t adaptive_replay_limit(const Prepared& p,std::size_t ch) noexcept {
        if(ch<1||ch>max_channels||p.count<5||p.count>max_stages||!p.valid_domain(ch))return replay_per_frame;
        const std::size_t stages=p.count+(ch==2?(p.domain==EqDomain::linked?p.count:p.second_count):0);
        return std::min<std::size_t>(8,replay_per_frame*max_bands*ch/stages);
    }
    // Returns false during warmup or fade; caller coalesces pending changes.
    // Bounded history replay: four historical frames by default; the
    // opt-in native policy budgets up to eight for smaller cascades.
    bool transition(const Prepared& p,bool dynamic_change=false) noexcept {
        if(!p.stereo.valid()||!channels||changing||p.rate!=current.p.rate||!p.valid_domain(channels)||p.count<5||p.count>max_stages)return false;
        const bool first_same=p.same_channel_filters(current.p,0);
        const bool second_same=p.domain==EqDomain::linked?first_same:p.same_channel_filters(current.p,1);
        shared_filters=first_same&&second_same;
        fade=0;
        if(shared_filters){
            // An equivalent revision needs one real PCM block, not another
            // fade. Dynamic changes still need the complete 20 ms interval.
            if(!dynamic_change&&p.gain==current.p.gain&&p.stereo==current.p.stereo&&
               p.listen_gain==current.p.listen_gain&&p.dry_gain==current.p.dry_gain&&
               (p.domain==EqDomain::linked||p.second_gain==current.p.second_gain)){
                current.p.revision=p.revision;
                return true;
            }
            next.p=p;replay_pending=0;
        }else {
            next={};next.bind(p);
            replay_limit=adaptive_replay?adaptive_replay_limit(p,channels):replay_per_frame;
            replay_channel=max_channels;
            if(first_same!=second_same){
                replay_channel=first_same?1:0;
                // At most 8 x 31 stages, the same bound as 4 stereo frames.
                if(adaptive_replay){
                    const auto length=first_same?p.second_count:p.count;
                    replay_limit=std::min<std::size_t>(8,2*replay_per_frame*max_bands/length);
                }
            }
            start_replay();
        }
        changing=true;return true;
    }
    bool process(float* samples,std::size_t frames,bool combined_profile=false,
                 SpatialRoom* spatial=nullptr,RoomMix mix_target={}) noexcept {
        if(!channels||!samples)return false;
        bool over=false;block_min_gain=1;
        for(std::size_t f=0;f<frames;++f){
            if(replay_pending)replay_history();
            const bool fading=changing&&replay_pending==0;
            const double mix=fading?smooth_transition(fade+1,fade_total):0;
            double l=samples[f*channels],r=channels==2?samples[f*channels+1]:l;
            if(!std::isfinite(l)){l=0;over=true;}if(!std::isfinite(r)){r=0;over=true;}
            if(head%stride==0)checkpoints[head/stride]=fading&&!shared_filters?next:current;
            history[0][head]=static_cast<float>(l);if(channels==2)history[1][head]=static_cast<float>(r);
            double first,second,old_l,old_r,new_l=0,new_r=0;
            current.filter_pair(l,r,channels,first,second);
            current.output(first,second,old_l,old_r);
            if(fading){
                if(!shared_filters)next.filter_pair(l,r,channels,first,second);
                next.output(first,second,new_l,new_r);
            }
            double routed[2]{};
            for(std::size_t ch=0;ch<channels;++ch){double y=current.p.stereo.route(ch,channels,old_l,old_r);if(fading)y+=mix*(next.p.stereo.route(ch,channels,new_l,new_r)-y);if(!std::isfinite(y)){y=0;over=true;}routed[ch]=y;}
            if(channels==1)routed[1]=routed[0];
            // A single profile must start both fades on the same sample.
            // Continue the current detector while warming the new filters.
            dynamic.process(routed[0],routed[1],!combined_profile||!replay_pending);
            // Keep nonfinite dynamic-EQ output out of limiter history and gain state.
            for(double& sample:routed)if(!std::isfinite(sample)){sample=0;over=true;}
            if(channels==1)routed[1]=0;
            else if(spatial)spatial->process_pair(routed[0],routed[1],mix_target,!replay_pending);
#if defined(LJEQ_STATIC_API)
            // Both paths still have the same clock here, before any limiter
            // lookahead. Fade the subtraction and the level trim together.
            if(combined_profile){
                double wet=current.p.listen_gain,dry=current.p.dry_gain;
                if(fading){
                    wet+=mix*(next.p.listen_gain-wet);
                    dry+=mix*(next.p.dry_gain-dry);
                }
                if(wet!=1||dry!=0){
                    routed[0]=routed[0]*wet-l*dry;
                    routed[1]=routed[1]*wet-r*dry;
                }
            }
#endif
            if(use_guard)guard.process(routed[0],routed[1]);
            else if(use_lookahead)lookahead.process(routed[0],routed[1]);
            else limiter.process(routed[0],routed[1]);
            // Validate again after the selected limiter, before PCM conversion.
            for(double& sample:routed)if(!std::isfinite(sample)){sample=0;over=true;}
            const double gain=end_gain();
            if(std::isfinite(gain)&&gain>=0&&gain<=1)block_min_gain=std::min(block_min_gain,gain);
            else {block_min_gain=0;over=true;}
            for(std::size_t ch=0;ch<channels;++ch){const double y=routed[ch];over|=std::abs(y)>1.;samples[f*channels+ch]=static_cast<float>(std::clamp(y,-1.,1.));}
            advance(head);if(filled<history_frames)++filled;
            if(changing&&!fading)++replay_pending; // live frame joins the history backlog
            if(fading&&++fade==fade_total){
                if(shared_filters)current.p=next.p;
                else current=next;
                changing=false;
            }
        }
        return over;
    }
};
}
