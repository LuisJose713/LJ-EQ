#pragma once
#include <ljeq/advanced_profile.hpp>
#include <ljeq/headroom.hpp>
#include <algorithm>
#include <array>

namespace ljeq {
// Original static listening profiles. The centre and the difference signal
// use different curves, with the same preamp so their ratio is preserved.
struct ListeningScene {
    const wchar_t* name;
    std::array<double,5> mid,side;
    unsigned focus;
};
inline constexpr std::array<ListeningScene,4> listening_scenes{{
    {L"Hip-hop profundo", {4.,-1.4,.4,1.4,1.}, {-1.5,-1.,0.,1.,2.},0},
    {L"Cine y diálogos", {2.,-1.,.5,2.8,.5}, {-2.5,-.5,.5,1.2,3.},3},
    {L"Voz cercana", {-1.8,-1.2,.8,2.6,1.}, {-2.,-1.,-1.5,-2.5,.4},3},
    {L"Escena amplia", {0.,0.,0.,0.,0.}, {-3.,-.6,.7,2.,3.},4}
}};
inline constexpr std::array<const wchar_t*,3> scene_levels{L"Suave",L"Media",L"Intensa"};
inline constexpr std::array<double,5> scene_hz{85.,265.,1050.,3050.,8800.};

// Always rebuild from the scene definition. Repeated clicks never add boosts.
// The existing channel settings, active dynamics and bypass are not disposable.
inline bool listening_scene(const AdvancedProfile& source,unsigned rate,unsigned scene,
                            unsigned level,AdvancedProfile& out) noexcept {
    if(scene>=listening_scenes.size()||level>=scene_levels.size()||
       (source.domain&&source.domain!=LJEQ_EQ_MS)||source.active>(source.domain?1u:0u)||
       source.dynamic_enabled())return false;
    Prepared prepared{};
    const auto valid=[&](const ljeq_settings_v1& s){
        return !s.bypass&&AdvancedProfileCodec::neutral(s)&&EditorModel::coefficients(s,rate,prepared);
    };
    if(!valid(source.first)||(source.domain&&!valid(source.second)))return false;
    const auto& preset=listening_scenes[scene];
    const double amount=std::array{.4,.7,1.}[level];
    auto next=source;next.domain=LJEQ_EQ_MS;next.active=scene==3?1:0;
    double trim=source.domain?std::min(source.first.preamp_db,source.second.preamp_db):source.first.preamp_db;
    const auto build=[&](ljeq_settings_v1& dst,unsigned& selected,const auto& gains){
        auto s=source.first;
        const auto count=s.count;
        s.count=5;s.preamp_db=0;
        constexpr double q[]={1.,.9,.85,1.,1.};
        for(unsigned i=0;i<5;++i)
            s.bands[i]={scene_hz[i],gains[i]*amount,q[i],.8,i==0?LJEQ_LOW:i==4?LJEQ_HIGH:LJEQ_BELL,1};
        EditorModel model;
        if(!model.bind(rate,s)||!model.resize_bands(count))return false;
        dst=model.draft();
        std::sort(dst.bands,dst.bands+dst.count,[](const auto& a,const auto& b){return a.hz<b.hz;});
        for(unsigned i=0;i<count;++i)if(dst.bands[i].hz==scene_hz[preset.focus])selected=i;
        Headroom margin{};
        if(!estimate_headroom(dst,rate,margin)||margin.limited)return false;
        trim=std::min(trim,margin.preamp_db);
        return true;
    };
    if(!build(next.first,next.first_selected,preset.mid)||
       !build(next.second,next.second_selected,preset.side))return false;
    next.first.preamp_db=next.second.preamp_db=trim;
    out=next;
    return true;
}
}
