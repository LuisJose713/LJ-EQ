#include <ljeq/advanced_profile.hpp>
#include <ljeq/direct_effect.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("advanced profile regression");}
int main(){
    ljeq_settings_v1 flat{};check(ljeq_defaults(&flat,sizeof(flat))==LJEQ_OK);
    EditorModel model;check(model.bind(48000,flat));
    for(unsigned count=5;count<=LJEQ_MAX_BANDS;++count){
        check(model.new_flat_layout(count));
        AdvancedProfile p{};p.first=model.draft();p.first.bands[0].gain_db=-24;p.first.bands[count-1].q=1.234567890123;
        p.first_selected=count-1;
        check(model.new_flat_layout(LJEQ_MAX_BANDS+5-count));p.second=model.draft();p.second.bands[2].gain_db=24;p.second.preamp_db=-7.3;p.second_selected=2;
        for(auto domain:{LJEQ_EQ_LR,LJEQ_EQ_MS}){
            p.domain=domain;p.active=count%2;
            const auto raw=AdvancedProfileCodec::encode(p,48000);check(!raw.empty());
            AdvancedProfile decoded{};check(AdvancedProfileCodec::decode(raw,48000,decoded));
            check(decoded.domain==domain&&decoded.active==p.active&&decoded.first.count==count&&decoded.second.count==LJEQ_MAX_BANDS+5-count);
            check(decoded.first.bands[0].gain_db==-24&&decoded.second.bands[2].gain_db==24);
            check(AdvancedProfileCodec::encode(decoded,48000)==raw);
            ljeq_settings_v1 legacy{};unsigned selected=0;check(!ProfileCodec::decode(raw,48000,legacy,selected));
            // Corruption, truncation, unknown version, oversized and extra data.
            auto corrupt=raw;corrupt[corrupt.find("CUSTOM")]='X';
            auto future=raw;future[future.find("/1")+1]='2';
            for(const auto& bad:{corrupt,future,raw.substr(0,raw.size()-1),raw+"\n",std::string(AdvancedProfileCodec::max_bytes+1,'x')}){
                check(!AdvancedProfileCodec::decode(bad,48000,decoded));
                check(AdvancedProfileCodec::encode(decoded,48000)==raw);
            }
            auto invalid=p;invalid.second.width=90;check(AdvancedProfileCodec::encode(invalid,48000).empty());
            invalid=p;invalid.active=2;check(AdvancedProfileCodec::encode(invalid,48000).empty());
        }
        p.domain=0;p.active=0;p.first.mode=LJEQ_SWAP;
        const auto legacy=ProfileCodec::encode(p.first,p.first_selected,48000);
        AdvancedProfile decoded{};check(AdvancedProfileCodec::decode(legacy,48000,decoded)&&decoded.domain==0);
        check(AdvancedProfileCodec::encode(decoded,48000)==legacy);
        // A v4 record with a whole row missing can still be syntactically
        // valid. Select the first band so the cursor cannot mask that error.
        p.first_selected=0;
        const auto saved=AdvancedProfileCodec::encode_for_storage(p,48000);
        check(saved.starts_with("4,0,false,CUSTOM_CRC_")&&AdvancedProfileCodec::decode(saved,48000,decoded));
        check(AdvancedProfileCodec::encode_for_storage(decoded,48000)==saved);
        if(count>5){
            const auto shorter=saved.substr(0,saved.rfind(';'));
            check(!AdvancedProfileCodec::decode(shorter,48000,decoded));
            check(decoded.first.count==count&&decoded.first_selected==0);
        }
        auto changed=saved;
        changed[2]='1';
        check(!AdvancedProfileCodec::decode(changed,48000,decoded));
        changed=saved;
        changed[changed.find("-24")+2]='3';
        check(!AdvancedProfileCodec::decode(changed,48000,decoded));
        check(AdvancedProfileCodec::encode_for_storage(decoded,48000)==saved);
        p.active=1;
        check(AdvancedProfileCodec::encode_for_storage(p,48000).empty());
    }
    // Restored document initializes both domains immediately, no transient linked mode.
    AdvancedProfile p{};p.domain=LJEQ_EQ_MS;p.first=p.second=flat;p.first.preamp_db=-6;p.second.preamp_db=-12;
    AdvancedProfile restored{};check(AdvancedProfileCodec::decode(AdvancedProfileCodec::encode(p,48000),48000,restored));
    DirectEffect effect;check(effect.lock_split(48000,64,restored.domain,restored.first,restored.second)==LJEQ_OK);
    float x[]={.25f,-.25f},y[2]{};check(effect.process(x,y,1).status==LJEQ_OK);
    check(std::abs(y[0]-.25*std::pow(10.,-.6))<1e-6&&std::abs(y[1]+y[0])<1e-6);
    p.dynamic[0]=default_dynamic_band(1000,4);p.dynamic[0].enabled=1;p.dynamic[15]=default_dynamic_band(60,2);
    const auto dyn=AdvancedProfileCodec::encode(p,48000);check(!dyn.empty()&&AdvancedProfileCodec::decode(dyn,48000,restored));
    check(restored.domain==LJEQ_EQ_MS&&restored.dynamic_enabled()&&same_dynamic_band(restored.dynamic[15],p.dynamic[15]));
    check(AdvancedProfileCodec::encode(restored,48000)==dyn);
    auto corrupted=dyn;corrupted[corrupted.find("CUSTOM")]='X';
    check(!AdvancedProfileCodec::decode(corrupted,48000,restored)&&AdvancedProfileCodec::encode(restored,48000)==dyn);
    p.locks={1u,1u<<(p.second.count-1)};
    const auto locked=AdvancedProfileCodec::encode_for_storage(p,48000);
    check(!locked.empty()&&AdvancedProfileCodec::decode(locked,48000,restored));
    check(restored.locks==p.locks&&restored.dynamic_enabled()&&restored.domain==p.domain);
    auto altered=locked;altered[altered.find('|')+1]='2';
    check(!AdvancedProfileCodec::decode(altered,48000,restored)&&restored.locks==p.locks);
    p.locks[0]=1u<<p.first.count;check(AdvancedProfileCodec::encode(p,48000).empty());
    p.locks={};
    p.dynamic[0].attack_ms=0;check(AdvancedProfileCodec::encode(p,48000).empty());
    std::cout<<"OK: 24 split profile round trips, legacy compatibility, CRC, failure atomicity and restored PCM\n";
}
