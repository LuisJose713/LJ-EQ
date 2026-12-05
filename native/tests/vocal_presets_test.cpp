#include <ljeq/vocal_presets.hpp>
#include <ljeq/direct_effect.hpp>
#include <ljeq/system_profile.hpp>
#include <iostream>
#include <cmath>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("vocal profile regression");}
int main(){
    for(unsigned fs:{44100u,48000u,96000u,192000u})for(unsigned count=5;count<=16;++count){
        ljeq_settings_v1 flat{};check(ljeq_defaults(&flat,sizeof(flat))==LJEQ_OK);
        EditorModel model;check(model.bind(fs,flat)&&model.new_flat_layout(count));
        auto reference=model.draft();reference.bands[0].gain_db=12;reference.bypass=1;reference.mode=LJEQ_MONO;
        for(auto mode:{VocalFocus::reduce_center,VocalFocus::focus_center}){
            AdvancedProfile p{};check(vocal_preset(reference,fs,count-1,mode,p)&&p.domain==LJEQ_EQ_MS);
            check(p.active==(mode==VocalFocus::reduce_center?1u:0u)&&p.first.count==count&&p.second.count==count);
            for(unsigned i=0;i<count;++i)check(p.first.bands[i].hz==reference.bands[i].hz&&p.first.bands[i].gain_db==0&&p.second.bands[i].gain_db==0);
            const auto raw=AdvancedProfileCodec::encode(p,fs);AdvancedProfile restored{};
            check(AdvancedProfileCodec::decode(raw,fs,restored));
            DirectEffect effect;check(effect.lock_split(fs,32,restored.domain,restored.first,restored.second)==LJEQ_OK);
            const double atten=std::pow(10.,-24./20.);
            const float in[]={.2f,.2f,.2f,-.2f},out_expected[]={float(.2*(mode==VocalFocus::reduce_center?atten:1)),float(.2*(mode==VocalFocus::reduce_center?atten:1)),float(.2*(mode==VocalFocus::focus_center?atten:1)),float(-.2*(mode==VocalFocus::focus_center?atten:1))};
            float out[4]{};check(effect.process(in,out,2).status==LJEQ_OK);
            for(unsigned i=0;i<4;++i)check(std::abs(out[i]-out_expected[i])<1e-6);
            const auto apo=system_profile(p,fs,2,"{99887766-5544-3322-1100-AABBCCDDEEFF}");
            check(apo.find("Preamp: -24.000000000000 dB")!=apo.npos);
        }
    }
    std::cout<<"OK: 96 editable vocal-focus profiles, stereo matrix response, persistence and APO export\n";
}
