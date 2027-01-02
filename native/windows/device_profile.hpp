#pragma once
#include "profile_dialog.hpp"
#include <ljeq/system_profile.hpp>
#include <ljeq/listening_mode.hpp>
#include <cstdint>

namespace studio_ui {
// Use the exact endpoint GUID, not its mutable friendly name. Keep these
// explicitly saved profiles separate from the shared autosave and manual files.
inline std::filesystem::path device_profile_path(const std::filesystem::path& session,std::string_view guid,unsigned mode=0){
    if(mode>=ljeq::listening_modes.size()||session.empty()||session.parent_path().empty()||!ljeq::endpoint_guid(guid))return {};
    std::wstring filename=L"DeviceProfile-";
    for(char ch:guid)filename+=static_cast<wchar_t>(ch>='A'&&ch<='F'?ch-'A'+'a':ch);
    // Music keeps the original filename so existing device profiles still load.
    if(mode){filename+=L".";for(const char* p=ljeq::listening_modes[mode].key;*p;++p)filename+=*p;}
    filename+=L".ljeq";
    return session.parent_path()/filename;
}

// Read-only preflight for automatic selection. Missing, corrupt or
// incompatible files leave the caller's current profile untouched. This
// helper never rewrites a primary, promotes a backup or publishes audio.
inline Recovery read_automatic_device_profile(const std::filesystem::path& session,
    std::string_view guid,unsigned rate,unsigned channels,ljeq::AdvancedProfile& output,unsigned mode=0){
    if(channels!=1&&channels!=2)return Recovery::incompatible;
    const auto path=device_profile_path(session,guid,mode);
    if(path.empty())return Recovery::unavailable;
    ljeq::AdvancedProfile candidate{};
    const auto result=recover_advanced_profile(path,rate,candidate);
    if(result!=Recovery::primary&&result!=Recovery::backup)return result;
    // Native profiles carry the complete dynamic bank. Only split EQ needs stereo.
    if(candidate.domain&&channels!=2)return Recovery::incompatible;
    output=candidate;
    return result;
}

// Independent, default-off preference; legacy preferences stay readable.
inline std::filesystem::path automatic_device_preference_path(std::filesystem::path session){
    if(!session.empty())session+=L".automatic-device-profile";
    return session;
}
inline bool automatic_device_preference(const std::filesystem::path& session){
    try{
        std::string raw;
        const auto path=automatic_device_preference_path(session);
        return !path.empty()&&read_profile_bytes(path,raw)&&raw=="LJEQ-AUTO-DEVICE-1\n1\n";
    }catch(...){return false;}
}
inline bool save_automatic_device_preference(const std::filesystem::path& session,bool enabled){
    try{return save_profile(automatic_device_preference_path(session),enabled?"LJEQ-AUTO-DEVICE-1\n1\n":"LJEQ-AUTO-DEVICE-1\n0\n");}
    catch(...){return false;}
}

// Pass the canonical path for an independently verified physical endpoint.
// Only stable, authorized observations may trigger one lookup. Temporary
// missing metadata or a same-endpoint format refresh must not reapply a
// saved curve over a user's unsaved edits.
class AutomaticDeviceProfileGate {
    std::filesystem::path attempted_,pending_;
    std::uint64_t pending_since_=0;
public:
    static constexpr std::uint64_t settle_ms=500;
    void reset(){attempted_.clear();pending_.clear();pending_since_=0;}
    void suspend(){pending_.clear();pending_since_=0;}
    bool resolved(const std::filesystem::path& identity)const{return !identity.empty()&&identity==attempted_;}
    // User gestures take precedence over automatic lookup.
    void keep_current(const std::filesystem::path& identity){if(!identity.empty()){attempted_=identity;suspend();}}
    bool observe(bool enabled,bool eligible,const std::filesystem::path& identity,std::uint64_t now){
        if(!enabled){reset();return false;}
        if(!eligible||identity.empty()||identity==attempted_){pending_.clear();return false;}
        if(identity!=pending_||now<pending_since_){
            pending_=identity;pending_since_=now;return false;
        }
        if(now-pending_since_<settle_ms)return false;
        attempted_=identity;pending_.clear();return true;
    }
};
}
