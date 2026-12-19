#pragma once
#include <ljeq/editor_model.hpp>
namespace ljeq {
struct MusicPreset {const wchar_t* name;std::array<double,5> gain;};
// Legacy listening curves plus Salsa. These are starting points, not genre standards.
inline constexpr std::array<MusicPreset,13> music_presets{{
    {L"Flat",{0,0,0,0,0}}, {L"Rock",{2,-1.5,0,2,1}},
    {L"Metal",{1.5,-2,1,2,.5}}, {L"Salsa",{1,-1,1,1.5,1}},
    {L"Hip-Hop",{3,-1.5,0,1,.5}}, {L"Jazz",{1,.5,0,-.5,1.5}},
    {L"Classical",{0,-.5,0,.5,1}}, {L"Electronic",{2.5,-1.5,0,1.5,1.5}},
    {L"Reggaeton",{3,-1,-.5,1,1}}, {L"Blues",{1,1,1.5,.5,-.5}},
    {L"Vocals / Acoustic",{-1.5,-1,1,2,.5}}, {L"Soft contour",{4.5,-3,3.2,-2.4,3.5}},
    {L"Guitar detail",{-3,-2,1.5,3,.5}}
}};
inline bool apply_music_preset(EditorModel& model,unsigned index) noexcept {
    if(index>=music_presets.size())return false;
    auto s=model.draft();if(s.count<5||s.count>LJEQ_MAX_BANDS)return false;
    constexpr std::array<double,5> centres{80,300,1000,3600,11500};
    constexpr std::array<double,8> eight{40,100,250,630,1600,4000,8000,16000};
    constexpr std::array<double,12> twelve{30,55,100,180,330,600,1100,2000,3600,6500,11000,17000};
    constexpr std::array<double,16> sixteen{25,38,58,90,140,220,340,530,820,1250,1900,2900,4400,6700,10300,17000};
    const auto& g=music_presets[index].gain;double total=0;
    for(unsigned i=0;i<s.count;++i){
        const double hz=s.count==5?centres[i]:s.count==8?eight[i]:s.count==12?twelve[i]:s.count==16?sixteen[i]:s.count==31?third_octave[i]:std::round(30*std::pow(17000./30,i/double(s.count-1)));
        double gain=g.back();if(hz<=centres.front())gain=g.front();else for(unsigned j=1;j<centres.size();++j)if(hz<=centres[j]){
            const double t=std::log(hz/centres[j-1])/std::log(centres[j]/centres[j-1]);gain=std::floor((g[j-1]+t*(g[j]-g[j-1]))*10+.5)/10;break;
        }
        s.bands[i]={hz,gain,s.count>16?1./(2*std::sinh(std::log(1000.)/(2*(s.count-1)))):1.,.85,i==0?LJEQ_LOW:i==s.count-1?LJEQ_HIGH:LJEQ_BELL,1};total+=std::max(0.,gain);
    }
    // Conservative listening headroom, not a true-peak or clipping guarantee.
    s.preamp_db=index==0?0:std::clamp(-std::ceil((total+1)*10)/10,-24.,0.);
    return model.edit(s);
}
}
