#pragma once
#include <ljeq/advanced_profile.hpp>
#include <ljeq/headroom.hpp>
#include <algorithm>
#include <array>

namespace ljeq {
// Music owns the existing Studio session. The other curves are starting
// points only, used once per mode or on an explicit reset.
struct ListeningMode {
    const wchar_t* name;
    const char* key;
    const wchar_t* hint;
    std::array<double,5> gain;
};
inline constexpr std::array<ListeningMode,4> listening_modes{{
    {L"Música","music",L"Sesión principal",{}},
    {L"Juego","game",L"Detalle y presencia",{-2.5,-1.5,.5,2.,.8}},
    {L"Películas","movies",L"Graves y diálogos",{2.5,-1.,.5,1.8,.5}},
    {L"Voz","voice",L"Pódcast y llamadas",{-4.,-1.5,1.,2.5,-1.5}}
}};

// Build a linked stereo curve independently of any previous boosts, channel
// split or dynamic processing. Extra bands remain editable at unity gain.
inline bool initial_listening_mode(unsigned mode,unsigned rate,unsigned count,AdvancedProfile& out) noexcept {
    if(!mode||mode>=listening_modes.size()||count<5||count>LJEQ_MAX_BANDS)return false;
    ljeq_settings_v1 s{};
    if(ljeq_defaults(&s,sizeof(s))!=LJEQ_OK)return false;
    constexpr double hz[]{85.,280.,1100.,3000.,8500.},q[]{1.,.85,.9,1.,1.};
    s.count=5;
    for(unsigned i=0;i<s.count;++i)
        s.bands[i]={hz[i],listening_modes[mode].gain[i],q[i],.8,i==0?LJEQ_LOW:i==4?LJEQ_HIGH:LJEQ_BELL,1};
    EditorModel model;
    if(!model.bind(rate,s)||!model.resize_bands(count))return false;
    s=model.draft();
    std::sort(s.bands,s.bands+s.count,[](const auto& a,const auto& b){return a.hz<b.hz;});
    Headroom margin{};
    if(!estimate_headroom(s,rate,margin)||margin.limited)return false;
    s.preamp_db=margin.preamp_db;
    out={};
    out.first=out.second=s;
    for(unsigned i=0;i<count;++i)if(s.bands[i].hz==hz[3])out.first_selected=out.second_selected=i;
    return true;
}
}
