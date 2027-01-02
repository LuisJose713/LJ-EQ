#include <ljeq/crossfeed_side.hpp>
#include <iostream>
#include <stdexcept>
#include <cstring>
// API-shaped value fixture; tests the exact template used by the profile
// adapter, independently of the operating system or playback engine.
struct Band {double hz,gain_db,q,slope;unsigned kind,enabled;};
struct Settings {unsigned count,bypass;double preamp_db;Band bands[LJEQ_MAX_BANDS];};
bool same(const Band& a,const Band& b){return a.hz==b.hz&&a.gain_db==b.gain_db&&a.q==b.q&&a.slope==b.slope&&a.kind==b.kind&&a.enabled==b.enabled;}
int main(){
    unsigned checks=0;auto check=[&](bool b){if(!b)throw std::runtime_error("crossfeed side");++checks;};
    for(unsigned count=5;count<=LJEQ_MAX_BANDS;++count)for(unsigned level=1;level<=3;++level){
        Settings s{};s.count=count;s.preamp_db=-4.5;
        for(unsigned i=0;i<LJEQ_MAX_BANDS;++i)s.bands[i]={100.+i*100.,2.,1.,.85,1,1};
        s.bands[6].gain_db=0;
        const auto original=s;Settings side{};unsigned selected=99;
        check(ljeq::build_crossfeed_side(s,level,0,side,selected));
        const unsigned expected=count==LJEQ_MAX_BANDS?6:count;
        check(selected==expected);check(side.count==(count==LJEQ_MAX_BANDS?LJEQ_MAX_BANDS:count+1));
        check(side.preamp_db==s.preamp_db&&side.bypass==s.bypass);
        for(unsigned i=0;i<LJEQ_MAX_BANDS;++i){
            check(same(s.bands[i],original.bands[i]));
            if(i==expected)check(same(side.bands[i],Band{700.,-3.*level,1.,.85,0,1}));
            else check(same(side.bands[i],s.bands[i]));
        }
        for(unsigned invalid:{0u,4u,~0u}){
            Settings previous=side;const auto slot=selected;
            check(!ljeq::build_crossfeed_side(s,invalid,0,side,selected));
            check(selected==slot&&side.count==previous.count&&side.preamp_db==previous.preamp_db);
            for(unsigned i=0;i<LJEQ_MAX_BANDS;++i)check(same(side.bands[i],previous.bands[i]));
        }
    }
    Settings full{};full.count=LJEQ_MAX_BANDS;for(auto& b:full.bands)b={700,1,1,.85,1,1};
    full.bands[0].gain_db=0;full.bands[0].enabled=0;
    Settings out{};out.count=7;unsigned slot=99;
    check(!ljeq::build_crossfeed_side(full,1,0,out,slot)&&out.count==7&&slot==99);
    for(unsigned invalid:{0u,4u,LJEQ_MAX_BANDS+1,~0u}){full.count=invalid;check(!ljeq::build_crossfeed_side(full,1,0,out,slot)&&out.count==7&&slot==99);}
    std::cout<<"PASS: "<<checks<<" crossfeed side checks\n";
}
