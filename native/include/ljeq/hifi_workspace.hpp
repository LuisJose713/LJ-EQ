#pragma once
#include <ljeq/hifi_storage.hpp>
namespace ljeq::hifi {
// Offline workspace: no Engine, no audio endpoints, no stereo settings.
// Each layout has its own draft, and each role its own selected band.
class Workspace {
    std::array<Config,6> drafts{};
    std::array<std::array<unsigned,7>,6> selections{};
    unsigned layout=0,role=6;
    std::array<bool,6> dirty{};
    bool restored=false;
    std::uint64_t epoch=1;
    void advance()noexcept{if(++epoch==0)++epoch;}
    const ljeq::Settings& curve()const noexcept{
        const auto& c=drafts[layout];return role==6?c.master_eq:c.channels[role].eq;
    }
    ljeq::Settings& curve()noexcept{
        auto& c=drafts[layout];return role==6?c.master_eq:c.channels[role].eq;
    }
public:
    Workspace(){for(unsigned i=0;i<6;++i)drafts[i]=defaults(static_cast<Mode>(i));}
    enum class Field : unsigned { gain,hz,q,kind,enabled,preamp,bypass,slope };
    Config snapshot()const noexcept{return drafts[layout];}
    std::uint64_t selection_epoch()const noexcept{return epoch;}
    unsigned mode()const noexcept{return layout;}
    unsigned target()const noexcept{return role;}
    unsigned band()const noexcept{return selections[layout][role];}
    unsigned roles()const noexcept{return active_roles(drafts[layout]);}
    bool select_mode(unsigned value)noexcept{
        if(value>=6)return false;if(layout!=value){layout=value;if(role<6&&!(roles()&(1u<<role)))role=6;advance();}return true;
    }
    bool select_role(unsigned value)noexcept{
        if(value>6||(value<6&&!(roles()&(1u<<value))))return false;
        if(role!=value){role=value;advance();}return true;
    }
    bool select_band(unsigned value)noexcept{if(value>=16)return false;if(band()!=value){selections[layout][role]=value;advance();}return true;}
    ljeq::Settings inspect()const noexcept{return curve();}
    // Field-only edits merge into the latest selected curve. The selection
    // token invalidates delayed callbacks after navigation, reset or load.
    bool edit(std::uint64_t token,Field field,double value)noexcept{
        if(token!=epoch||!std::isfinite(value))return false;
        auto next=curve();auto& b=next.bands[band()];
        switch(field){
        case Field::gain:b.gain=value;break;
        case Field::hz:b.hz=value;break;
        case Field::q:b.q=value;break;
        case Field::slope:if(b.kind==Kind::bell)return false;b.slope=value;break;
        case Field::kind:if(value!=0&&value!=1&&value!=2)return false;b.kind=static_cast<ljeq::Kind>(static_cast<unsigned>(value));break;
        case Field::enabled:if(value!=0&&value!=1)return false;b.enabled=value!=0;break;
        case Field::preamp:next.preamp=value;break;
        case Field::bypass:if(value!=0&&value!=1)return false;next.bypass=value!=0;break;
        default:return false;
        }
        ljeq::Prepared p{};if(!ljeq::prepare(next,48000,p))return false;
        curve()=next;dirty[layout]=true;return true;
    }
    bool set_gain(unsigned expected_mode,unsigned expected_role,unsigned expected_band,double db)noexcept{
        return expected_mode==layout&&expected_role==role&&expected_band==band()&&edit(epoch,Field::gain,db);
    }
    bool reset_curve(unsigned expected_mode,unsigned expected_role)noexcept{
        if(expected_mode!=layout||expected_role!=role)return false;
        curve()=flat_eq(role==sub1||role==sub2);dirty[layout]=true;advance();return true;
    }
    bool current_unsaved()const noexcept{return dirty[layout];}
    bool has_unsaved()const noexcept{return std::any_of(dirty.begin(),dirty.end(),[](bool v){return v;});}
    // Only dirty layouts are written. Keep failures dirty for retry, without
    // losing successfully saved independent layouts or changing selection.
    bool save_dirty(const std::filesystem::path& directory){
        if(!has_unsaved())return true;
        if(directory.empty())return false;
        bool ok=true;
        for(unsigned i=0;i<6;++i)if(dirty[i]){
            if(save_hifi_profile(directory/("HiFi-"+std::to_string(i)+".ljeqhifi"),48000,drafts[i]))dirty[i]=false;
            else ok=false;
        }
        return ok;
    }
    bool restore_initial(const std::filesystem::path& directory){
        if(restored)return true;
        if(directory.empty())return false;
        bool clean=true;
        for(unsigned i=0;i<6;++i){
            if(dirty[i])continue;
            Config next{};
            auto s=recover_hifi_profile(directory/("HiFi-"+std::to_string(i)+".ljeqhifi"),48000,next);
            if(s==RecoveryState::primary||s==RecoveryState::backup){
                if(static_cast<unsigned>(next.mode)!=i){clean=false;continue;}
                drafts[i]=next;
            }
            if(s==RecoveryState::backup||s==RecoveryState::blocked)clean=false;
        }
        restored=true;advance();return clean;
    }
    bool save(const std::filesystem::path& directory){
        if(directory.empty()||!save_hifi_profile(directory/("HiFi-"+std::to_string(layout)+".ljeqhifi"),48000,drafts[layout]))return false;
        dirty[layout]=false;return true;
    }
    RecoveryState load(const std::filesystem::path& directory,bool discard_unsaved=false){
        if(directory.empty()||(dirty[layout]&&!discard_unsaved))return RecoveryState::blocked;
        Config next{};
        auto s=recover_hifi_profile(directory/("HiFi-"+std::to_string(layout)+".ljeqhifi"),48000,next);
        if(s==RecoveryState::primary||s==RecoveryState::backup){
            if(static_cast<unsigned>(next.mode)!=layout)return RecoveryState::blocked;
            drafts[layout]=next;dirty[layout]=false;advance();
        }
        return s;
    }
};
}
