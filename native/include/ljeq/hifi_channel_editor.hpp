#pragma once
#include <ljeq/hifi_multichannel.hpp>
#include <limits>
namespace ljeq::hifi {
// Control/UI-thread only. Selection and inspection never submit DSP updates.
// An editor handle is valid only during the bound engine generation. Unbind
// before destroying the engine. Multiple editors must share one control owner.
class ChannelEditor {
    Engine* engine=nullptr;
    std::uint64_t generation=0;
    unsigned selected=6; // 6 = master, 0..5 = individual logical outputs
    bool bound()const noexcept{
        return engine&&engine->channels()!=0&&engine->control_generation()==generation;
    }
    bool available(unsigned role)const noexcept{
        return bound()&&(role==6||(role<6&&(engine->configured_roles()&(1u<<role))));
    }
public:
    bool bind(Engine& e)noexcept{
        if(!e.channels())return false;
        engine=&e;generation=e.control_generation();selected=6;return true;
    }
    void unbind()noexcept{engine=nullptr;generation=0;selected=6;}
    bool select(unsigned role)noexcept{
        if(!available(role))return false;
        selected=role;return true;
    }
    unsigned selection()const noexcept{return selected;}
    // Return a copy, not a mutable reference to live settings.
    bool inspect(ljeq::Settings& out)const noexcept{
        return available(selected)&&engine->read_eq_target(selected,out);
    }
    // Reject stale editors after another control action has changed the EQ.
    // The caller obtains a fresh revision and curve when opening an edit.
    bool inspect(ljeq::Settings& out,std::uint64_t& revision)const noexcept{
        if(!inspect(out))return false;
        revision=engine->accepted_eq_revision();return true;
    }
    // The role is captured at the start of the gesture, NOT re-read from
    // selection. A late event cannot change a newly selected speaker.
    bool replace(unsigned role,std::uint64_t expected,const ljeq::Settings& value)noexcept{
        return available(role)&&role==selected&&engine->replace_eq_target(role,expected,value);
    }
    bool set_band(unsigned role,std::uint64_t expected,unsigned band,const ljeq::Band& value)noexcept{
        ljeq::Settings s{};
        if(!available(role)||role!=selected||band>=16||engine->accepted_eq_revision()!=expected||
           !engine->read_eq_target(role,s))return false;
        s.bands[band]=value;
        return replace(role,expected,s);
    }
    bool reset(unsigned role,std::uint64_t expected)noexcept{
        return replace(role,expected,flat_eq(role==sub1||role==sub2));
    }
};
}
