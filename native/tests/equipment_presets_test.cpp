#include <ljeq/equipment_presets.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("equipment preset regression");}
int main(){
    unsigned cases=0;
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned n=5;n<=LJEQ_MAX_BANDS;++n){
        ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);s.mode=LJEQ_SWAP;s.balance=-20;s.width=130;s.bypass=1;
        EditorModel m;check(m.bind(rate,s)&&m.new_flat_layout(n));
        for(unsigned i=0;i<equipment_presets.size();++i){check(apply_equipment_preset(m,i));const auto& v=m.draft();check(v.count==n&&v.mode==LJEQ_SWAP&&v.balance==-20&&v.width==130&&v.bypass==1&&v.preamp_db<=0&&v.preamp_db>=-24);
            for(unsigned j=0;j<n;++j){check(v.bands[j].enabled);if(n==8)check(v.bands[j].gain_db==equipment_presets[i].gain[j]);}
            const double ceiling=equipment_presets[i].preamp;
            check(v.preamp_db<=ceiling);
            auto a=v;a.bypass=0;check(m.edit(a));std::array<double,301> db{};check(m.curve(db));
            for(auto d:db)check(std::isfinite(d)&&(ceiling?d<=-.999:d==0.));
            if(n==31&&rate==48000&&ceiling){
                a.preamp_db=ceiling;Headroom reference{};
                check(estimate_headroom(a,rate,reference)&&!reference.limited);
                check(std::abs(v.preamp_db-reference.preamp_db)<.001);
                a=v;
            }
            a.bypass=1;check(m.edit(a));++cases;
        }
        check(!apply_equipment_preset(m,99));
    }
    std::cout<<"OK: "<<cases<<" equipment layouts, stereo/bypass preserved and legacy anchors\n";
}
