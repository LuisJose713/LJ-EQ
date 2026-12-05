#pragma once
#include <ljeq/music_presets.hpp>
namespace ljeq {
struct EquipmentPreset {const wchar_t* name;std::array<double,8> gain;double preamp;};
inline constexpr std::array<EquipmentPreset,6> equipment_presets{{
    {L"Laptop / small PC",{-6,-3,-2,0,1,2,1,0},-6},
    {L"Desktop speakers",{-3,-1,-1,0,1,1,0,0},-4},
    {L"Hi-Fi headphones",{0,0,0,0,0,0,0,0},0},
    {L"2.1 system / EQ only",{0,-1,-1,0,0,1,0,0},-3},
    {L"Outdoor / PA",{-4,-2,-1,0,1,1,0,0},-6},
    {L"Hi-Fi reference",{0,0,0,0,0,0,0,0},0}
}};
inline bool apply_equipment_preset(EditorModel& model,unsigned index) noexcept {
    if(index>=equipment_presets.size())return false;
    // Reuse the legacy frequency layout but replace the gains, not routing.
    auto candidate=model;if(!apply_music_preset(candidate,0))return false;
    auto s=candidate.draft();const auto& p=equipment_presets[index];
    constexpr std::array<double,8> hz{40,100,250,630,1600,4000,8000,16000};
    double total=0;
    for(unsigned i=0;i<s.count;++i){
        auto& b=s.bands[i];double g=p.gain.back();
        if(b.hz<=hz.front())g=p.gain.front();else for(unsigned j=1;j<hz.size();++j)if(b.hz<=hz[j]){
            const double t=std::log(b.hz/hz[j-1])/std::log(hz[j]/hz[j-1]);g=p.gain[j-1]+t*(p.gain[j]-p.gain[j-1]);break;
        }
        b.gain_db=g;total+=std::max(0.,g);
    }
    s.preamp_db=p.preamp==0?0:std::clamp(std::min(p.preamp,-std::ceil((total+1)*10)/10),-24.,0.);
    return model.edit(s);
}
}
