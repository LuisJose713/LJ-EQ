#pragma once
#include <ljeq/api.h>
#include <array>

// Run the same signal expectations in the portable native host and the
// Windows system-CLSID fixture. No expected gain comes from the DSP under test.
namespace ljeq::test {
inline constexpr std::array<double,16> apo_centres{20,30,50,80,125,200,315,500,
    800,1250,2000,3150,5000,8000,12500,20000};
inline bool apo_flat(ljeq_settings_v1& flat){
    if(ljeq_defaults(&flat,sizeof(flat))!=LJEQ_OK)return false;
    flat.count=static_cast<uint32_t>(apo_centres.size());
    for(unsigned i=0;i<flat.count;++i)
        flat.bands[i]={apo_centres[i],0.,1.,.85,LJEQ_BELL,1};
    return true;
}
template<class Publish,class Measure,class Reset,class Relock>
bool check_apo_bands(const ljeq_settings_v1& flat,Publish publish,Measure measure,Reset reset,Relock relock){
    for(unsigned i=0;i<apo_centres.size();++i){
        const double hz=apo_centres[i];
        if(!publish(flat,flat)||!measure(hz,0.,0.,.05))return false;
        for(double gain:{6.,-6.}){
            auto left=flat,right=flat;
            left.bands[i].gain_db=gain;right.bands[i].gain_db=-gain;
            // One channel peaks at +6 dB. Both receive 7 dB of trim.
            // Swapping the boosts must still invert the 12 dB difference.
            if(!publish(left,right)||!measure(hz,gain-7.,-gain-7.,.05))return false;
            // With 7 dB already reserved in the preamp, the measured
            // response must be identical. A second trim would fail here.
            left.preamp_db=right.preamp_db=-7.;
            if(!publish(left,right)||!measure(hz,gain-7.,-gain-7.,.05))return false;
        }
    }
    auto bass=flat;
    for(unsigned i:{1u,2u})bass.bands[i]={50.,18.,2.,1.,LJEQ_BELL,1};
    return publish(bass,bass)&&measure(50.,-1.,-1.,.7)&&
        reset()&&measure(50.,-1.,-1.,.7)&&relock()&&measure(50.,-1.,-1.,.7);
}
}
