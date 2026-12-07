#pragma once
#include <ljeq/control.hpp>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
namespace ljeq::hifi {
// Logical channel order FL, FR, RL, RR, SUB1, SUB2. Mute overrides
// solo. Master mute overrides all. Faders are separate from setup trims.
struct MixerSettings {
    double master_db=0;
    bool master_mute=false;
    std::array<double,6> fader_db{};
    unsigned mute_mask=0,solo_mask=0;
};
class Mixer {
    struct Snapshot {std::array<double,6> target{};std::uint64_t revision=0;};
    ljeq::LatestSnapshot<Snapshot> mailbox;
    std::array<double,6> current{},target{},step{};
    unsigned active=0,ramp_frames=0,remaining=0;
    std::uint64_t submitted=0,revision=0;
    MixerSettings accepted{}; // single control owner
    std::atomic<std::uint64_t> applied{0};
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    static bool prepare(const MixerSettings& s,unsigned mask,Snapshot& out)noexcept{
        if(!std::isfinite(s.master_db)||s.master_db< -60||s.master_db>0||
           ((s.mute_mask|s.solo_mask)&~mask))return false;
        Snapshot next{};
        for(unsigned i=0;i<6;++i){
            if(!std::isfinite(s.fader_db[i])||s.fader_db[i]< -60||s.fader_db[i]>6)return false;
            const unsigned bit=1u<<i;
            if((mask&bit)&&!s.master_mute&&!(s.mute_mask&bit)&&(!s.solo_mask||(s.solo_mask&bit)))
                next.target[i]=std::pow(10.,(s.master_db+s.fader_db[i])/20.);
        }
        out=next;return true;
    }
public:
    static bool validate(const MixerSettings& s,unsigned mask)noexcept{Snapshot next{};return prepare(s,mask,next);}
    // Quiescent-only; active roles are immutable during the generation.
    bool configure(unsigned rate,unsigned mask,const MixerSettings& s)noexcept{
        Snapshot next{};
        if(rate<44100||rate>192000||!mask||(mask&~63u)||!prepare(s,mask,next))return false;
        active=mask;ramp_frames=rate/50;current=target=next.target;step={};remaining=0;
        accepted=s;submitted=revision=0;applied.store(0,std::memory_order_relaxed);mailbox.clear();return true;
    }
    // One control producer. All gains are prepared off the audio thread.
    bool submit(const MixerSettings& s,std::uint64_t rev)noexcept{
        if(!active||!rev||rev<=submitted)return false;
        Snapshot next{};if(!prepare(s,active,next))return false;
        next.revision=rev;mailbox.push(next);accepted=s;submitted=rev;return true;
    }
    // Control owner only. Each field-level write merges into the latest
    // accepted state. Stale full snapshots cannot be used by scoped controls.
    bool inspect(MixerSettings& out,std::uint64_t& rev)const noexcept{
        if(!active)return false;out=accepted;rev=submitted;return true;
    }
    enum class Field { fader, mute, solo, master_fader, master_mute };
    bool edit(Field field,unsigned role,std::uint64_t expected,double value)noexcept{
        if(!active||expected!=submitted||expected==std::numeric_limits<std::uint64_t>::max()||!std::isfinite(value))return false;
        const bool master=field==Field::master_fader||field==Field::master_mute;
        if(master?role!=6:(role>=6||!(active&(1u<<role))))return false;
        auto next=accepted;
        const unsigned bit=master?0:1u<<role;
        switch(field){
        case Field::fader:next.fader_db[role]=value;break;
        case Field::master_fader:next.master_db=value;break;
        case Field::mute:
        case Field::solo:{
            if(value!=0&&value!=1)return false;
            auto& mask=field==Field::mute?next.mute_mask:next.solo_mask;
            if(value==1)mask|=bit;else mask&=~bit;break;
        }
        case Field::master_mute:if(value!=0&&value!=1)return false;next.master_mute=value==1;break;
        default:return false;
        }
        return submit(next,expected+1);
    }
    void begin_block()noexcept{
        Snapshot next{};
        if(!mailbox.pop(next))return;
        target=next.target;revision=next.revision;remaining=ramp_frames;
        for(unsigned i=0;i<6;++i)step[i]=(target[i]-current[i])/ramp_frames;
    }
    void process(std::array<double,6>& samples)noexcept{
        if(remaining){
            --remaining;
            for(unsigned i=0;i<6;++i)current[i]=remaining?current[i]+step[i]:target[i];
        }
        for(unsigned i=0;i<6;++i)samples[i]*=current[i];
    }
    // Publish only after output PCM for a successful nonempty block exists.
    void finish_block()noexcept{if(!remaining&&revision)applied.store(revision,std::memory_order_release);}
    std::uint64_t processed_revision()const noexcept{return applied.load(std::memory_order_acquire);}
};
}
