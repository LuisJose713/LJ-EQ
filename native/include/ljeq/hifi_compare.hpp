#pragma once
#include <ljeq/hifi_multichannel.hpp>
#include <limits>
namespace ljeq::hifi {
// Control-thread model. A/B stores EQ curves only, not physical channel
// mapping, crossover, volume faders, mute, solo, delays or protection.
// The host owns the Engine lifetime and must unbind before destruction.
enum class CompareSlot : unsigned { a,b };
enum class CompareStatus { unavailable, idle, pending, applied, superseded };
class EqComparison {
    Engine* engine=nullptr;
    std::uint64_t generation=0,requested=0;
    unsigned rate=0,mask=0;
    std::array<EqSettings,2> slots{};
    CompareSlot selected=CompareSlot::a;
    bool bound()const noexcept{
        return engine&&engine->channels()!=0&&engine->control_generation()==generation;
    }
    static bool valid_curve(const ljeq::Settings& s,unsigned rate)noexcept{
        ljeq::Prepared p{};
        return s.count==16&&s.stereo.mode==ljeq::Channels::stereo&&
            s.stereo.balance==0&&s.stereo.width==100&&ljeq::prepare(s,rate,p);
    }
    bool valid(const EqSettings& s)const noexcept{
        if(!valid_curve(s.master,rate))return false;
        for(unsigned i=0;i<6;++i)if((mask&(1u<<i))&&!valid_curve(s.channels[i],rate))return false;
        return true;
    }
public:
    void unbind()noexcept{engine=nullptr;generation=requested=0;rate=mask=0;}
    bool bind(Engine& e,const EqSettings& initial)noexcept{
        if(!e.channels())return false;
        EqComparison next;next.engine=&e;next.generation=e.control_generation();
        next.rate=e.configured_rate();next.mask=e.configured_roles();
        if(!next.valid(initial))return false;
        next.slots[0]=next.slots[1]=initial;*this=next;return true;
    }
    bool store(CompareSlot slot,const EqSettings& s)noexcept{
        const auto i=static_cast<unsigned>(slot);
        if(!bound()||i>=2||!valid(s))return false;
        // Editing a stored snapshot does not change live audio; previous
        // selection acknowledgement no longer describes this bank.
        if(slot==selected)requested=0;
        slots[i]=s;return true;
    }
    bool read(CompareSlot slot,EqSettings& out)const noexcept{
        const auto i=static_cast<unsigned>(slot);
        if(!bound()||i>=2)return false;
        out=slots[i];return true;
    }
    bool select(CompareSlot slot)noexcept{
        const auto i=static_cast<unsigned>(slot);
        if(!bound()||i>=2)return false;
        const auto last=engine->accepted_eq_revision();
        if(last==std::numeric_limits<std::uint64_t>::max())return false;
        if(!engine->submit_eq(slots[i],last+1))return false;
        selected=slot;requested=last+1;return true;
    }
    CompareSlot selection()const noexcept{return selected;}
    CompareStatus status()const noexcept{
        if(!bound())return CompareStatus::unavailable;
        if(!requested)return CompareStatus::idle;
        if(engine->accepted_eq_revision()!=requested)return CompareStatus::superseded;
        return engine->processed_revision()==requested?CompareStatus::applied:CompareStatus::pending;
    }
};
}
