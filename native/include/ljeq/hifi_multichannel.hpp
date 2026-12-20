#pragma once
#include <ljeq/smooth_transition.hpp>
#include <ljeq/hifi_crossover.hpp>
#include <ljeq/hifi_meter.hpp>
#include <ljeq/hifi_mixer.hpp>
#include <ljeq/hifi_bass_phase.hpp>
#include <ljeq/control.hpp>
#include <atomic>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <limits>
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
enum class BassFeed { summed_mono, stereo_pair };
struct Config {
    Mode mode=Mode::stereo;
    unsigned outputs=2;
    std::array<Channel,6> channels{};
    double cutoff=80,ceiling_db=-1,rear_db=-6;
    unsigned crossover_slope=24;
    BassFeed bass_feed=BassFeed::summed_mono;
    std::array<double,2> bass_phase_deg{},subsonic_hz{};
    MixerSettings mixer{};
    ljeq::Settings master_eq=flat_eq();
    // Signed stereo weights per logical output. Mains receive the high
    // branch when subs are active; subs receive only the low branch.
    bool custom_matrix=false;
    std::array<std::array<double,2>,6> matrix{};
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
// Factory starting points; never overwrite an existing custom configuration.
// No acoustic measurement or speaker-specific calibration is implied.
enum class ListeningPreset { reference, nearfield, living_room, outdoor };
inline bool listening_preset(Mode mode,ListeningPreset preset,Config& out)noexcept{
    auto c=defaults(mode);
    if(!c.outputs)return false;
    switch(preset){
        case ListeningPreset::reference:break;
        case ListeningPreset::nearfield:c.cutoff=90;c.rear_db=-12;c.ceiling_db=-2;break;
        case ListeningPreset::living_room:c.cutoff=80;c.rear_db=-9;c.ceiling_db=-2;break;
        case ListeningPreset::outdoor:c.cutoff=100;c.rear_db=-6;c.ceiling_db=-3;c.crossover_slope=48;break;
        default:return false;
    }
    out=c;return true;
}
// Convert measured listener distances to relative delay. No microphone or
// automatic room measurement. Reject the entire edit if outside capacity.
inline bool align_distances(Config& c,const std::array<double,6>& metres)noexcept{
    double farthest_metres=0;
    for(unsigned i=0;i<6;++i)if(c.channels[i].slot!=unused){
        const double d=metres[i];if(!std::isfinite(d)||d<0||d>10)return false;
        farthest_metres=std::max(farthest_metres,d);
    }
    auto next=c;
    for(unsigned i=0;i<6;++i)if(c.channels[i].slot!=unused){
        const double ms=(farthest_metres-metres[i])*1000./343.;
        if(ms>30)return false;
        next.channels[i].delay_ms=ms;
    }
    c=next;return true;
}
// Editor-owned full snapshot. A group changes only the selected band gain;
// individual frequencies, Q, filter types, bypass and other bands stay intact.
struct EqSettings {
    ljeq::Settings master=flat_eq();
    std::array<ljeq::Settings,6> channels{};
};
inline EqSettings eq_settings(const Config& c)noexcept{
    EqSettings s{};s.master=c.master_eq;
    for(unsigned i=0;i<6;++i)s.channels[i]=c.channels[i].eq;
    return s;
}
inline unsigned active_roles(const Config& c)noexcept{
    unsigned mask=0;
    for(unsigned i=0;i<6;++i)if(c.channels[i].slot!=unused)mask|=1u<<i;
    return mask;
}
// Start editing from the effective default matrix, not six silent rows.
inline void enable_matrix(Config& c)noexcept{
    if(c.custom_matrix)return;
    const double rear=std::pow(10.,c.rear_db/20.);
    c.matrix={};
    if(c.channels[front_l].slot!=unused)c.matrix[front_l]={1,0};
    if(c.channels[front_r].slot!=unused)c.matrix[front_r]={0,1};
    if(c.channels[rear_l].slot!=unused)c.matrix[rear_l]={rear,0};
    if(c.channels[rear_r].slot!=unused)c.matrix[rear_r]={0,rear};
    if(c.channels[sub1].slot!=unused)c.matrix[sub1]=c.bass_feed==BassFeed::stereo_pair?std::array<double,2>{1,0}:std::array<double,2>{.5,.5};
    if(c.channels[sub2].slot!=unused)c.matrix[sub2]=c.bass_feed==BassFeed::stereo_pair?std::array<double,2>{0,1}:std::array<double,2>{.5,.5};
    c.custom_matrix=true;
}
inline bool group_band_gain(EqSettings& s,const Config& route,unsigned mask,unsigned band,double db)noexcept{
    if(!mask||(mask&~active_roles(route))||band>=16||!std::isfinite(db)||std::abs(db)>LJEQ_MAX_BAND_GAIN_DB)return false;
    for(unsigned i=0;i<6;++i)if((mask&(1u<<i))&&s.channels[i].count!=16)return false;
    for(unsigned i=0;i<6;++i)if(mask&(1u<<i))s.channels[i].bands[band].gain=db;
    return true;
}
// Captured on the single control thread, never by the audio callback.
// Accepted settings and DSP acknowledgement are deliberately distinguished.
struct SessionSnapshot {
    Config settings{};
    unsigned rate=0;
    std::uint64_t generation=0,eq_revision=0,mixer_revision=0;
    bool settled=false;
};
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
    // Slots 6 and 7 are the two independent histories of the linked master EQ.
    std::array<OutputEq,8> equalizers{},next_eq{};
    EqSettings submitted_eq{}; // control producer only, latest accepted full state
    struct EqUpdate {
        std::array<ljeq::Prepared,8> eq{};
        std::uint64_t revision=0;
    };
    ljeq::LatestSnapshot<EqUpdate> mailbox;
    EqUpdate pending{};
    bool has_pending=false;
    std::array<bool,8> changed{};
    unsigned rate_=0,warm=0,fade=0,drain=0,max_delay=0;
    std::uint64_t last_submitted=0,transition_revision=0,generation=0;
    std::atomic<std::uint64_t> processed{0};
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    static bool same(const OutputEq& a,const OutputEq& b) noexcept {
        return a.count==b.count&&a.gain==b.gain&&a.stages==b.stages;
    }
    static bool prepare_eq(const ljeq::Settings& s,unsigned rate,ljeq::Prepared& out)noexcept{
        return s.count==16&&s.stereo.mode==ljeq::Channels::stereo&&
            s.stereo.balance==0&&s.stereo.width==100&&ljeq::prepare(s,rate,out);
    }
    void take_update()noexcept{
        EqUpdate update{};
        if(mailbox.pop(update)){pending=update;has_pending=true;}
        if(!has_pending||warm||fade||drain)return;
        bool any=false;
        for(unsigned i=0;i<8;++i){
            next_eq[i].install(pending.eq[i]);
            changed[i]=(i>=6||config.channels[i].slot!=unused)&&!same(equalizers[i],next_eq[i]);
            any|=changed[i];
        }
        transition_revision=pending.revision;has_pending=false;
        // Warm the replacement filters with real incoming PCM before
        // crossfading. Keep the current filter state on unchanged outputs.
        if(any){warm=rate_/10;fade=rate_/20;}
        else drain=max_delay+1;
    }
    double equalize(unsigned i,double x)noexcept{
        const double old=equalizers[i].process(x);
        if(!changed[i]||(!warm&&!fade))return old;
        const double next=next_eq[i].process(x);
        if(warm)return old;
        const double mix=ljeq::smooth_transition(rate_/20-fade+1,rate_/20);
        return old+(next-old)*mix;
    }
    void advance_update()noexcept{
        if(warm){--warm;return;}
        if(fade){
            if(!--fade){
                for(unsigned i=0;i<8;++i)if(changed[i])equalizers[i]=next_eq[i];
                changed.fill(false);
                drain=max_delay+1;
            }
            return;
        }
        if(drain&&!--drain)processed.store(transition_revision,std::memory_order_release);
    }
    HiFiCrossover crossover;
    std::array<BassPhase,2> phase{};
    std::array<Subsonic,2> subsonic{};
    OutputMeter meter;
    Mixer mixer;
    std::uint64_t total_frames=0;
    Config config{};unsigned head=0,mains=0,subs=0;
    double ceiling=1,gain=1,release=0,rear=1;
    std::atomic<bool> ready{false};
    static_assert(std::atomic<bool>::is_always_lock_free);
    static bool valid(double x,double lo,double hi) noexcept{return std::isfinite(x)&&x>=lo&&x<=hi;}
public:
    bool configure(unsigned rate,const Config& c,bool confirmed) noexcept {
        const unsigned m=static_cast<unsigned>(c.mode);
        if(!confirmed||m>=layouts.size()||rate<44100||rate>192000||c.outputs<2||c.outputs>6||
            !valid(c.cutoff,40,200)||!valid(c.ceiling_db,-12,0)||!valid(c.rear_db,-24,0))return false;
        const auto [main_count,sub_count]=layouts[m];
        if(c.outputs<main_count+sub_count||
            (c.bass_feed!=BassFeed::summed_mono&&c.bass_feed!=BassFeed::stereo_pair)||
            (c.bass_feed==BassFeed::stereo_pair&&sub_count!=2))return false;
        std::array<BassPhase,2> next_phase{};std::array<Subsonic,2> next_subsonic{};
        for(unsigned i=0;i<2;++i){
            if(i>=sub_count&&(c.bass_phase_deg[i]!=0||c.subsonic_hz[i]!=0))return false;
            if(!next_phase[i].configure(rate,c.cutoff,c.bass_phase_deg[i])||!next_subsonic[i].configure(rate,c.subsonic_hz[i]))return false;
        }
        unsigned seen=0,active_mask=0;
        std::array<ljeq::Prepared,8> prepared{};
        if(!prepare_eq(c.master_eq,rate,prepared[6]))return false;
        prepared[7]=prepared[6];
        for(unsigned i=0;i<6;++i){
            const bool active=i<main_count||(i>=sub1&&i<sub1+sub_count);
            const auto& p=c.channels[i];
            const auto& row=c.matrix[i];
            if(!std::isfinite(row[0])||!std::isfinite(row[1])||std::abs(row[0])+std::abs(row[1])>1.||
               (!active&&(row[0]!=0||row[1]!=0)))return false;
            if(!active){if(p.slot!=unused)return false;continue;}
            if(p.slot>=c.outputs||(seen&(1u<<p.slot))||!valid(p.trim_db,-24,6)||!valid(p.delay_ms,0,30))return false;
            if(!prepare_eq(p.eq,rate,prepared[i]))return false;
            seen|=1u<<p.slot;active_mask|=1u<<i;
        }
        HiFiCrossover next;if(!next.configure(rate,c.cutoff,c.crossover_slope))return false;
        if(!mixer.configure(rate,active_mask,c.mixer))return false;
        config=c;crossover=next;phase=next_phase;subsonic=next_subsonic;mains=main_count;subs=sub_count;
        for(unsigned i=0;i<8;++i)equalizers[i].install(prepared[i]);
        submitted_eq=eq_settings(c);
        ceiling=std::pow(10.,c.ceiling_db/20.);rear=std::pow(10.,c.rear_db/20.);
        release=-std::expm1(-1./(.1*rate));
        for(unsigned i=0;i<6;++i){const auto& p=c.channels[i];if(p.slot!=unused){trim[i]=std::pow(10.,p.trim_db/20.)*(p.invert?-1.:1.);delay[i]=unsigned(std::lround(p.delay_ms*rate/1000.));}}
        // Clear the delay lines in place. Aggregate assignment can materialize
        // a 270 KiB temporary in a Windows debug build.
        for(auto& channel:history)channel.fill(0.);
        head=0;gain=1;
        rate_=rate;max_delay=0;
        for(unsigned i=0;i<6;++i)if(c.channels[i].slot!=unused)max_delay=std::max(max_delay,delay[i]);
        mailbox.clear();has_pending=false;changed.fill(false);warm=fade=drain=0;
        last_submitted=transition_revision=0;processed.store(0,std::memory_order_relaxed);
        total_frames=0;meter.publish({});
        if(++generation==0)++generation;
        ready.store(true,std::memory_order_release);return true;
    }
    unsigned channels()const noexcept{return ready.load(std::memory_order_acquire)?config.outputs:0;}
    // Control-thread getters; configure/destroy require quiescent owners.
    std::uint64_t control_generation()const noexcept{return generation;}
    std::uint64_t accepted_eq_revision()const noexcept{return last_submitted;}
    unsigned configured_rate()const noexcept{return rate_;}
    unsigned configured_roles()const noexcept{return active_roles(config);}
    // One producer; immutable physical routing for this generation. Entire
    // EQ snapshot is validated before publication; obsolete edits coalesce.
    bool submit_eq(const EqSettings& settings,std::uint64_t revision)noexcept{
        if(!ready.load(std::memory_order_acquire)||!revision||revision<=last_submitted)return false;
        EqUpdate update{};update.revision=revision;
        if(!prepare_eq(settings.master,rate_,update.eq[6]))return false;
        update.eq[7]=update.eq[6];
        for(unsigned i=0;i<6;++i)if(config.channels[i].slot!=unused&&!prepare_eq(settings.channels[i],rate_,update.eq[i]))return false;
        mailbox.push(update);submitted_eq=settings;last_submitted=revision;return true;
    }
    // Existing channel-only callers retain the latest accepted master curve.
    bool submit_eq(const std::array<ljeq::Settings,6>& settings,std::uint64_t revision)noexcept{
        return submit_eq(EqSettings{submitted_eq.master,settings},revision);
    }
    // Scoped optimistic edit. Never rebuild a snapshot from stale UI copies.
    // A stale revision is rejected, preserving all newer accepted settings.
    bool read_eq_target(unsigned role,ljeq::Settings& out)const noexcept{
        if(!ready.load(std::memory_order_acquire)||role>6||
           (role<6&&config.channels[role].slot==unused))return false;
        out=role==6?submitted_eq.master:submitted_eq.channels[role];return true;
    }
    bool replace_eq_target(unsigned role,std::uint64_t expected,const ljeq::Settings& value)noexcept{
        if(!ready.load(std::memory_order_acquire)||role>6||
           (role<6&&config.channels[role].slot==unused)||expected!=last_submitted||
           expected==std::numeric_limits<std::uint64_t>::max())return false;
        auto next=submitted_eq;
        if(role==6)next.master=value;else next.channels[role]=value;
        return submit_eq(next,expected+1);
    }
    std::uint64_t processed_revision()const noexcept{return processed.load(std::memory_order_acquire);}
    bool submit_mixer(const MixerSettings& settings,std::uint64_t revision)noexcept{
        return ready.load(std::memory_order_acquire)&&mixer.submit(settings,revision);
    }
    bool inspect_mixer(MixerSettings& out,std::uint64_t& rev)const noexcept{
        return ready.load(std::memory_order_acquire)&&mixer.inspect(out,rev);
    }
    bool edit_mixer(Mixer::Field field,unsigned role,std::uint64_t expected,double value)noexcept{
        return ready.load(std::memory_order_acquire)&&mixer.edit(field,role,expected,value);
    }
    std::uint64_t mixer_revision()const noexcept{return mixer.processed_revision();}
    // Read-only, latest accepted session including edits not yet consumed by
    // the audio thread. Never save the original configure() copy as live state.
    // Only active curves are copied: unused channels retain valid defaults
    // rather than unchecked values from legacy full-array submissions.
    bool capture_session(SessionSnapshot& out)const noexcept{
        if(!ready.load(std::memory_order_acquire))return false;
        SessionSnapshot next{};
        next.settings=config;next.rate=rate_;next.generation=generation;
        next.settings.master_eq=submitted_eq.master;
        for(unsigned i=0;i<6;++i)if(config.channels[i].slot!=unused)
            next.settings.channels[i].eq=submitted_eq.channels[i];
        if(!mixer.inspect(next.settings.mixer,next.mixer_revision))return false;
        next.eq_revision=last_submitted;
        next.settled=processed_revision()==next.eq_revision&&mixer_revision()==next.mixer_revision;
        if(!ready.load(std::memory_order_acquire))return false;
        out=next;return true;
    }
    bool read_meter(MeterReading& out)const noexcept{return ready.load(std::memory_order_acquire)&&meter.read(out);}
    // No allocation, locks, device changes or logging. Separate buffers.
    bool process(std::span<const float> input,std::span<float> output,unsigned frames) noexcept {
        if(!ready||frames>8192||frames>input.size()/2||frames>output.size()/config.outputs)return false;
        if(!frames)return true;
        const auto a=reinterpret_cast<std::uintptr_t>(input.data()),b=reinterpret_cast<std::uintptr_t>(output.data());
        if(a<=b?b-a<std::size_t(frames)*2*sizeof(float):a-b<std::size_t(frames)*config.outputs*sizeof(float))return false;
        take_update();mixer.begin_block();
        MeterReading reading{};reading.outputs=config.outputs;
        std::array<double,6> energy{};
        const auto clean=[](float x){return std::isfinite(x)?std::clamp(double(x),-16.,16.):0.;};
        for(unsigned f=0;f<frames;++f){
            double l=equalize(6,clean(input[f*2])),r=equalize(7,clean(input[f*2+1]));
            if(!std::isfinite(l)||!std::isfinite(r)){
                ready.store(false,std::memory_order_release);
                std::fill_n(output.data(),std::size_t(frames)*config.outputs,0.f);return false;
            }
            std::array<double,2> bass{},low{};
            if(subs){
                const auto s=crossover.process(l,r);l=s.main[0];r=s.main[1];low=s.bass;
                if(config.bass_feed==BassFeed::stereo_pair)bass=low;
                else bass.fill(.5*(low[0]+low[1]));
            }
            std::array<double,6> v{l,r,l*rear,r*rear,bass[0],bass[1]};
            if(config.custom_matrix){
                for(unsigned i=0;i<6;++i){
                    const auto& row=config.matrix[i];
                    v[i]=i<sub1?row[0]*l+row[1]*r:row[0]*low[0]+row[1]*low[1];
                }
            }
            for(unsigned i=0;i<subs;++i)v[sub1+i]=phase[i].process(subsonic[i].process(v[sub1+i]));
            double peak=0;
            auto* dst=output.data()+std::size_t(f)*config.outputs;std::fill_n(dst,config.outputs,0.f);
            for(unsigned i=0;i<6;++i)if(config.channels[i].slot!=unused){
                // EQ precedes the delay and shared peak guard. No per-output
                // hard clipping. A numerical failure silences the entire block and
                // invalidates this generation until quiescent reconfiguration.
                const double filtered=equalize(i,v[i])*trim[i];
                if(!std::isfinite(filtered)){
                    ready.store(false,std::memory_order_release);
                    std::fill_n(output.data(),std::size_t(frames)*config.outputs,0.f);return false;
                }
                history[i][head]=filtered;v[i]=history[i][(head+capacity-delay[i])%capacity];
                // Peak protection evaluates the post-fader signal below.
            }
            head=(head+1)%capacity;
            mixer.process(v);
            for(unsigned i=0;i<6;++i)if(config.channels[i].slot!=unused){
                // A nonfinite post-mixer sample must never reach a physical
                // channel or contaminate the linked limiter's state.
                if(!std::isfinite(v[i])){
                    ready.store(false,std::memory_order_release);
                    std::fill_n(output.data(),std::size_t(frames)*config.outputs,0.f);return false;
                }
                peak=std::max(peak,std::abs(v[i]));
            }
            const double target=peak>ceiling?ceiling/peak:1.;gain=std::min(target,gain+(1.-gain)*release);
            for(unsigned i=0;i<6;++i)if(config.channels[i].slot!=unused)
                dst[config.channels[i].slot]=static_cast<float>(std::clamp(v[i]*gain,-ceiling,ceiling));
            for(unsigned i=0;i<config.outputs;++i){
                reading.peak[i]=std::max(reading.peak[i],std::abs(dst[i]));
                energy[i]+=double(dst[i])*dst[i];
            }
            reading.limiter_gain=std::min(reading.limiter_gain,static_cast<float>(gain));
            advance_update();
        }
        total_frames+=frames;reading.frames=total_frames;
        for(unsigned i=0;i<config.outputs;++i)reading.rms[i]=static_cast<float>(std::sqrt(energy[i]/frames));
        meter.publish(reading);mixer.finish_block();return true;
    }
};
}
