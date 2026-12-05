#include <ljeq/editor_model.hpp>
#include <iostream>
#include <stdexcept>
#include <limits>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("editor model regression");}
int main(){
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
        EditorModel m;std::array<double,301> db{};check(!m.curve(db)&&m.bind(rate,s));
        ljeq_engine* e=nullptr;check(ljeq_create(rate,2,&s,&e)==LJEQ_OK);
        for(unsigned n=5;n<=LJEQ_MAX_BANDS;++n){check(m.new_flat_layout(n)&&m.draft().count==n&&m.curve(db));for(double d:db)check(std::abs(d)<1e-12);for(unsigned j=1;j<n;++j)check(m.draft().bands[j].hz>m.draft().bands[j-1].hz);}
        auto resized=m.draft();resized.bands[2].gain_db=7;resized.bands[2].q=2;resized.preamp_db=-5;
        check(m.edit(resized)&&m.resize_bands(12)&&m.draft().count==12);
        check(m.draft().bands[2].gain_db==7&&m.draft().bands[2].q==2&&m.draft().preamp_db==-5);
        check(m.resize_bands(16)&&m.draft().count==16);
        for(unsigned i=12;i<16;++i)check(m.draft().bands[i].gain_db==0&&m.draft().bands[i].hz>=20&&m.draft().bands[i].hz<=20000);
        check(!m.resize_bands(4)&&!m.resize_bands(17)&&m.new_flat_layout(16));
        check(!m.new_flat_layout(LJEQ_MAX_BANDS+1));auto v=m.draft();v.bands[3].kind=LJEQ_BELL;v.bands[3].hz=2000;v.bands[3].gain_db=6;v.preamp_db=-3;
        std::array<double,301> phase{};
        check(m.edit(v)&&m.curve(db,phase)&&std::abs(db[200]-3)<1e-8);
        check(std::abs(phase[200])<1e-7&&phase[180]>1&&phase[220]<-1);
        check(!m.curve(db,std::span(phase).first(300)));
        auto inverse=v;inverse.bands[4]=v.bands[3];inverse.bands[4].gain_db=-6;
        check(m.edit(inverse)&&m.curve(db,phase));
        for(unsigned i=0;i<db.size();++i)check(std::abs(db[i]+3)<1e-7&&std::abs(phase[i])<1e-7);
        check(m.edit(v));
        auto bad=v;bad.bands[3].q=std::numeric_limits<double>::quiet_NaN();check(!m.edit(bad)&&m.draft().bands[3].gain_db==6);
        v.bypass=1;check(m.edit(v)&&m.curve(db,phase));for(double d:db)check(std::abs(d)<1e-12);for(double p:phase)check(std::abs(p)<1e-12);
        v.bypass=0;check(m.edit(v));
        unsigned submitted=0;int32_t rc=0;
        do {v.preamp_db=-double(submitted%24);check(m.edit(v));rc=m.flush(e);if(rc==LJEQ_OK)++submitted;}while(rc==LJEQ_OK&&submitted<32);
        check(rc==LJEQ_BUSY&&m.dirty()&&m.queued().preamp_db!=m.draft().preamp_db);
        v.preamp_db=-20;check(m.edit(v)&&m.flush(e)==LJEQ_BUSY&&m.dirty());
        std::array<float,1024> pcm{};check(ljeq_process(e,pcm.data(),512)==LJEQ_OK);
        check(m.flush(e)==LJEQ_OK&&!m.dirty()&&m.queued().preamp_db==-20);
        v.preamp_db=-12;check(m.edit(v));m.discard();check(!m.dirty()&&m.draft().preamp_db==-20);
        ljeq_destroy(e);
    }
    std::cout<<"OK: 48 layouts, actual DSP response, invalid edits, busy coalescing and discard\n";
}
