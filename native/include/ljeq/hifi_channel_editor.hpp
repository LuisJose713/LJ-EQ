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
    std::uint64_t selection_epoch=0;
    void advance_selection()noexcept{if(++selection_epoch==0)++selection_epoch;}
    unsigned selected=6; // 6 = master, 0..5 = individual logical outputs
    bool bound()const noexcept{
        return engine&&engine->channels()!=0&&engine->control_generation()==generation;
    }
    bool available(unsigned role)const noexcept{
        return bound()&&(role==6||(role<6&&(engine->configured_roles()&(1u<<role))));
    }
public:
    struct EditToken {std::uint64_t generation=0,selection_epoch=0,revision=0;unsigned role=6;};
    bool bind(Engine& e)noexcept{
        if(!e.channels())return false;
        engine=&e;generation=e.control_generation();selected=6;advance_selection();return true;
    }
    void unbind()noexcept{engine=nullptr;generation=0;selected=6;advance_selection();}
    bool select(unsigned role)noexcept{
        if(!available(role))return false;
        if(selected!=role){selected=role;advance_selection();}return true;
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
    // Strict UI token: rejects gestures from before an A -> B -> A
    // navigation cycle, rebinding, or another accepted EQ edit.
    bool begin_edit(ljeq::Settings& out,EditToken& token)const noexcept{
        std::uint64_t rev=0;if(!inspect(out,rev))return false;
        token={generation,selection_epoch,rev,selected};return true;
    }
    bool current(const EditToken& t)const noexcept{
        return bound()&&t.generation==generation&&t.selection_epoch==selection_epoch&&
            t.role==selected&&t.revision==engine->accepted_eq_revision();
    }
    bool replace(const EditToken& t,const ljeq::Settings& value)noexcept{
        return current(t)&&replace(t.role,t.revision,value);
    }
    bool set_band(const EditToken& t,unsigned band,const ljeq::Band& value)noexcept{
        return current(t)&&set_band(t.role,t.revision,band,value);
    }
    bool reset(const EditToken& t)noexcept{return current(t)&&reset(t.role,t.revision);}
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
