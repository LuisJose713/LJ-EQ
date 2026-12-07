#pragma once
#include <ljeq/hifi_storage.hpp>
namespace ljeq::hifi {
// Offline workspace: no Engine, no audio endpoints, no stereo settings.
// Each layout has its own draft, and each role its own selected band.
class Workspace {
    std::array<Config,6> drafts{};
    std::array<std::array<unsigned,7>,6> selections{};
    unsigned layout=0,role=6;
    const ljeq::Settings& curve()const noexcept{
        const auto& c=drafts[layout];return role==6?c.master_eq:c.channels[role].eq;
    }
    ljeq::Settings& curve()noexcept{
        auto& c=drafts[layout];return role==6?c.master_eq:c.channels[role].eq;
    }
public:
    Workspace(){for(unsigned i=0;i<6;++i)drafts[i]=defaults(static_cast<Mode>(i));}
    unsigned mode()const noexcept{return layout;}
    unsigned target()const noexcept{return role;}
    unsigned band()const noexcept{return selections[layout][role];}
    unsigned roles()const noexcept{return active_roles(drafts[layout]);}
    bool select_mode(unsigned value)noexcept{
        if(value>=6)return false;layout=value;if(role<6&&!(roles()&(1u<<role)))role=6;return true;
    }
    bool select_role(unsigned value)noexcept{
        if(value>6||(value<6&&!(roles()&(1u<<value))))return false;
        role=value;return true;
    }
    bool select_band(unsigned value)noexcept{if(value>=16)return false;selections[layout][role]=value;return true;}
    ljeq::Settings inspect()const noexcept{return curve();}
    bool set_gain(unsigned expected_mode,unsigned expected_role,unsigned expected_band,double db)noexcept{
        if(expected_mode!=layout||expected_role!=role||expected_band!=band()||!std::isfinite(db)||std::abs(db)>LJEQ_MAX_BAND_GAIN_DB)return false;
        auto next=curve();next.bands[expected_band].gain=db;
        ljeq::Prepared p{};if(!ljeq::prepare(next,48000,p))return false;
        curve()=next;return true;
    }
    bool reset_curve(unsigned expected_mode,unsigned expected_role)noexcept{
        if(expected_mode!=layout||expected_role!=role)return false;
        curve()=flat_eq(role==sub1||role==sub2);return true;
    }
    bool save(const std::filesystem::path& directory)const{
        return save_hifi_profile(directory/("HiFi-"+std::to_string(layout)+".ljeqhifi"),48000,drafts[layout]);
    }
    RecoveryState load(const std::filesystem::path& directory){
        Config next{};
        auto s=recover_hifi_profile(directory/("HiFi-"+std::to_string(layout)+".ljeqhifi"),48000,next);
        if(s==RecoveryState::primary||s==RecoveryState::backup){
            if(static_cast<unsigned>(next.mode)!=layout)return RecoveryState::blocked;
            drafts[layout]=next;
        }
        return s;
    }
};
}
