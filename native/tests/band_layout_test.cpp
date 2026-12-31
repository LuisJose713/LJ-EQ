#include <ljeq/band_layout.hpp>
#include <ljeq/music_presets.hpp>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace ljeq;
namespace {
void check(bool ok,const std::string& what){if(!ok)throw std::runtime_error(what);}
using Response=std::array<double,601>;
// Filters alone: the preamp may give way to a higher peak.
Response filters(const EditorModel& m){
    Response r{};check(m.curve(r),"curve");
    for(auto& v:r)v-=m.draft().preamp_db;
    return r;
}
double difference(const EditorModel& a,const EditorModel& b){
    const auto x=filters(a),y=filters(b);double worst=0;
    for(unsigned i=0;i<x.size();++i){
        const double hz=20*std::pow(1000.,double(i)/600);
        if(hz>=24&&hz<=18000)worst=std::max(worst,std::abs(x[i]-y[i]));
    }
    return worst;
}
double peak(const EditorModel& m){Response r{};check(m.curve(r),"curve");return *std::max_element(r.begin(),r.end());}
EditorModel start(unsigned rate,unsigned count){
    ljeq_settings_v1 s{};EditorModel m;
    check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK&&m.bind(rate,s)&&m.new_flat_layout(count),"model");
    return m;
}
// Sorted, covering the spectrum, with no crowd: every octave has its share.
void check_spread(const EditorModel& m,const std::string& what){
    const auto& s=m.draft();
    check(s.bands[0].hz<=45&&s.bands[s.count-1].hz>=12000,what+": both ends");
    const double even=std::log(400.)/(s.count-1);
    for(unsigned i=1;i<s.count;++i){
        const double gap=std::log(s.bands[i].hz/s.bands[i-1].hz);
        check(gap>0&&gap<even*2.1,what+": gap before band "+std::to_string(i+1));
    }
}
}
int main(){
    try{
        for(unsigned rate:{44100u,48000u,96000u,192000u}){
            // The case that was reported: 31 bands cut down to 18 kept only the bass.
            auto wide=start(rate,31);check(apply_music_preset(wide,1),"preset");
            for(unsigned count:{12u,16u,18u,24u,28u}){
                auto m=wide;BandSpread r;
                const auto name="31 to "+std::to_string(count);
                check(spread_bands(m,count,&r)&&r.spread&&m.draft().count==count,name);
                check_spread(m,name);
                check(difference(wide,m)<.9&&std::abs(difference(wide,m)-r.error_db)<.15,name+": same sound");
                check(peak(m)<=peak(wide)+.15,name+": not louder");
            }
            auto narrow=start(rate,12);check(apply_music_preset(narrow,2),"preset");
            for(unsigned count:{16u,18u,24u,31u}){
                auto m=narrow;
                const auto name="12 to "+std::to_string(count);
                check(spread_bands(m,count),name);
                check_spread(m,name);
                check(difference(narrow,m)<.4,name+": same sound");
            }
        }
        // Crowded bands, as in the picture of the report.
        auto crowd=start(48000,18);
        auto s=crowd.draft();s.preamp_db=-8.3;
        const double gain[]={1,1,1,1,1,1,1,.9,.8,.7,5.1,5.3,3,5.9,2.4,2.2};
        for(unsigned i=0;i<16;++i)s.bands[i]={third_octave[i],gain[i],4.3,.85,std::uint32_t(i?LJEQ_BELL:LJEQ_LOW),1};
        s.bands[16]={6200,4.3,1,.74,LJEQ_HIGH,1};s.bands[17]={2700,4.4,.8,.85,LJEQ_BELL,1};
        check(crowd.edit(s),"crowded curve");
        for(unsigned count:{18u,24u,31u}){
            auto m=crowd;BandSpread r;
            check(spread_bands(m,count,&r)&&r.spread,"crowd");
            check(m.draft().bands[count-1].hz>=12000&&difference(crowd,m)<1.1,"crowd: "+std::to_string(count));
            check(peak(m)<=peak(crowd)+.15,"crowd: not louder");
        }
        // Cuts, notches and surgical bands stay where they were put.
        auto surgery=start(48000,12);
        s=surgery.draft();
        s.bands[0]={30,0,.71,.85,LJEQ_HPF24,1};s.bands[3]={205,5,1,.85,LJEQ_BELL,1};
        s.bands[6]={1000,0,9,.85,LJEQ_NOTCH,1};s.bands[8]={3150,-7,8,.85,LJEQ_BELL,1};
        s.bands[5].enabled=0;s.bands[5].gain_db=3;
        check(surgery.edit(s),"surgery");
        const auto holds=[](const EditorModel& m,const ljeq_band_v1& b){
            const auto& d=m.draft();
            return std::any_of(d.bands,d.bands+d.count,[&](const ljeq_band_v1& x){
                return x.hz==b.hz&&x.q==b.q&&x.kind==b.kind&&x.enabled==b.enabled&&x.gain_db==b.gain_db;});
        };
        for(unsigned count:{12u,16u,24u,31u}){
            auto m=surgery;
            check(spread_bands(m,count),"surgery count");
            check(holds(m,s.bands[0])&&holds(m,s.bands[6])&&holds(m,s.bands[5]),"cuts, notches and resting bands are kept");
            check(difference(surgery,m)<.6,"surgery: same sound "+std::to_string(difference(surgery,m)));
        }
        // Nine saved edits, all muted, used to disappear even at the same count.
        auto bank=start(48000,12);
        s=bank.draft();
        for(unsigned i=0;i<9;++i)s.bands[i]={third_octave[i],double(i+1),2.4,.65,LJEQ_BELL,0};
        s.bands[0].kind=LJEQ_NOTCH;
        check(bank.edit(s),"muted bank");
        for(unsigned count:{12u,31u}){
            auto m=bank;
            check(spread_bands(m,count)&&difference(bank,m)<1.e-9,"silent edits do not change sound");
            for(unsigned i=0;i<9;++i)check(holds(m,s.bands[i]),"preserve each muted band");
        }
        s.bands[9]={320,0,.71,.85,LJEQ_HPF,1};
        s.bands[10]={6000,0,.71,.85,LJEQ_LPF24,1};
        s.bands[11]={910,-8,9,.85,LJEQ_BELL,1};
        check(bank.edit(s),"full bank");
        auto full=bank;
        check(spread_bands(full,12)&&difference(bank,full)<.36,"one active slot remains usable");
        for(unsigned i=0;i<11;++i)check(holds(full,s.bands[i]),"all reserved slots kept");
        BandSpread refused{};
        check(!spread_bands(bank,11,&refused)&&refused.insufficient_slots&&bank.draft().count==12,
              "refuse to discard the only active gain");
        auto many=start(48000,31);
        auto all=many.draft();
        for(unsigned i=0;i<all.count;++i)all.bands[i].enabled=0;
        check(many.edit(all)&&spread_bands(many,31),"all muted at the same count");
        check(!spread_bands(many,12,&refused)&&refused.insufficient_slots&&many.draft().count==31,
              "refuse to discard muted bands on reduction");
        for(unsigned i=0;i<31;++i)check(holds(many,all.bands[i]),"rejected reduction is atomic");
        auto pins=start(48000,12);
        auto pinned=pins.draft();pinned.bands[2].hz=401.5;pinned.bands[2].gain_db=4;
        pinned.bands[3]=pinned.bands[2];pinned.bands[9].hz=7878.1;
        check(pins.edit(pinned),"create two identical pins and a neutral pin");
        uint32_t mask=(1u<<2)|(1u<<3)|(1u<<9);
        for(auto count:{12u,5u,31u,8u}){
            BandSpread r;check(spread_bands(pins,count,&r,mask),"spread locked");
            mask=r.locked;unsigned twins=0,zeros=0;
            for(unsigned i=0;i<count;++i)if(mask&(1u<<i)){
                twins+=identical_band(pinned.bands[2],pins.draft().bands[i]);
                zeros+=identical_band(pinned.bands[9],pins.draft().bands[i]);
            }
            check(twins==2&&zeros==1,"locks follow exact filters");
        }
        check(!spread_bands(pins,5,&refused,63)&&refused.insufficient_slots&&pins.draft().count==8,"atomic lock refusal");
        // Without anything to keep it is the even flat layout.
        auto flat=start(48000,12);
        check(spread_bands(flat,18)&&difference(flat,start(48000,18))<1e-9,"flat");
        check_spread(flat,"flat");
        check(!spread_bands(flat,4)&&!spread_bands(flat,LJEQ_MAX_BANDS+1)&&flat.draft().count==18,"limits");
        std::cout<<"OK: bands spread over the spectrum with the same curve\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
