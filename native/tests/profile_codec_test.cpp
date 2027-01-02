#include <ljeq/profile_codec.hpp>
#include <ljeq/music_presets.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("profile codec regression");}
int main(){
    ljeq_settings_v1 initial{};check(ljeq_defaults(&initial,sizeof(initial))==LJEQ_OK);EditorModel m;check(m.bind(48000,initial));
    for(unsigned n=5;n<=LJEQ_MAX_BANDS;++n){check(m.new_flat_layout(n)&&apply_music_preset(m,2));auto v=m.draft();v.mode=LJEQ_SWAP;v.width=130;v.balance=-30;v.bypass=1;v.bands[1].enabled=0;v.bands[2].q=1.234567890123;v.bands[0].gain_db=-24;v.bands[n-1].gain_db=24;check(m.edit(v));
        const auto text=ProfileCodec::encode(v,n-1,48000);unsigned sel=99;ljeq_settings_v1 decoded{};
        check(ProfileCodec::decode(text,48000,decoded,sel)&&sel==n-1&&ProfileCodec::encode(decoded,sel,48000)==text);
        for(const auto& bad:{text+";",text+"junk",std::string(4097,'x'),std::string("4,0,true,CUSTOM,nan,STEREO,0,100")+text.substr(text.find(';'))}){check(!ProfileCodec::decode(bad,48000,decoded,sel)&&sel==n-1&&ProfileCodec::encode(decoded,sel,48000)==text);}
    }
    const std::string rows=";LOW,true,80.0,2.0,1.0,0.85;BELL,true,300.0,-1.5,1.0,0.85;BELL,true,1000.0,0.0,1.0,0.85;BELL,true,3600.0,2.0,1.0,0.85;HIGH,true,11500.0,1.0,1.0,0.85";
    for(const auto* head:{"1,2,false,ROCK","2,2,false,ROCK,-6.0","3,2,false,ROCK,-6.0,MONO","4,2,false,ROCK,-6.0,SWAP,-10,110"}){unsigned sel=0;ljeq_settings_v1 v{};check(ProfileCodec::decode(head+rows,48000,v,sel)&&sel==2&&v.count==5&&v.bands[1].gain_db==-1.5);}
    std::cout<<"OK: native round trips across all supported sizes, legacy v1-v4 profile import, malformed data rejected without mutation\n";
}
