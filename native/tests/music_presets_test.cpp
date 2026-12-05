#include <ljeq/music_presets.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("music preset regression");}
int main(){
    unsigned cases=0;
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned n=5;n<=LJEQ_MAX_BANDS;++n){
        ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);s.mode=LJEQ_SWAP;s.balance=10;s.width=120;
        EditorModel model;check(model.bind(rate,s)&&model.new_flat_layout(n));
        for(unsigned p=0;p<music_presets.size();++p){
            check(apply_music_preset(model,p));const auto& v=model.draft();check(v.count==n&&v.mode==LJEQ_SWAP&&v.balance==10&&v.width==120);
            check(v.preamp_db>=-24&&v.preamp_db<=0);std::array<double,601> curve{};check(model.curve(curve));
            for(double d:curve)check(std::isfinite(d));
            for(unsigned i=0;i<n;++i){check(v.bands[i].enabled&&v.bands[i].gain_db>=-12&&v.bands[i].gain_db<=12);if(i)check(v.bands[i].hz>v.bands[i-1].hz);if(n==5)check(v.bands[i].gain_db==music_presets[p].gain[i]);}
            if(p==0){check(v.preamp_db==0);for(double d:curve)check(std::abs(d)<1e-12);}++cases;
        }
        const auto before=model.draft();check(!apply_music_preset(model,99)&&model.draft().preamp_db==before.preamp_db);
    }
    std::cout<<"OK: "<<cases<<" genre/rate/layout combinations, flat response, legacy anchors and validation\n";
}
