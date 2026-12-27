#include <ljeq/band_preview.hpp>
#include <ljeq/editor_model.hpp>
#include <iostream>
#include <stdexcept>
#include <limits>
#include <vector>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("editor model regression");}

namespace {
void check_band_preview(){
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        ljeq_settings_v1 settings{};
        check(ljeq_defaults(&settings,sizeof(settings))==LJEQ_OK);
        settings.preamp_db=-7;
        for(unsigned i=0;i<settings.count;++i){
            settings.bands[i].enabled=1;settings.bands[i].gain_db=i%2?3.5:-1.8;
        }
        EditorModel source;
        check(source.bind(rate,settings));
        std::array<double,321> combined{},one{},sum{};
        check(source.curve(combined));
        sum.fill(settings.preamp_db);
        for(unsigned i=0;i<settings.count;++i){
            check(band_preview(source,i,one));
            for(unsigned k=0;k<one.size();++k)sum[k]+=one[k];
        }
        for(unsigned k=0;k<sum.size();++k)check(std::abs(sum[k]-combined[k])<1e-9);
        check(!source.dirty()&&source.draft().preamp_db==settings.preamp_db);
        check(!band_preview(source,settings.count,one));
        settings.bands[1].enabled=0;
        check(source.edit(settings)&&!band_preview(source,1,one)&&band_preview(source,0,one));
        std::vector<BandTrace> traces;
        check(active_band_previews(source,traces)&&traces.size()==settings.count-1);
        check(traces.front()==one&&band_preview(source,2,one)&&traces[1]==one);
        sum.fill(settings.preamp_db);
        for(const auto& trace:traces)
            for(unsigned k=0;k<trace.size();++k)sum[k]+=trace[k];
        check(source.curve(combined));
        for(unsigned k=0;k<sum.size();++k)check(std::abs(sum[k]-combined[k])<1e-9);
        check(source.dirty()&&source.queued().bands[1].enabled&&!source.draft().bands[1].enabled);
        settings.bypass=1;
        check(source.edit(settings)&&!band_preview(source,0,one));
        check(active_band_previews(source,traces)&&traces.empty());
    }
}
void check_cached_curve(){
    EditorCurveCache cache;
    EditorModel model;
    std::vector<double> db(4096),phase(4096),reference_db(4096),reference_phase(4096);
    const auto compare=[&](std::size_t n,bool show_phase){
        const auto amplitude=std::span(db).first(n);
        const auto angles=std::span(phase).first(show_phase?n:0);
        check(model.curve(std::span(reference_db).first(n),std::span(reference_phase).first(n)));
        check(model.curve(amplitude,angles,&cache));
        for(std::size_t i=0;i<n;++i){
            check(std::abs(amplitude[i]-reference_db[i])<1e-10);
            if(show_phase)check(std::abs(std::remainder(angles[i]-reference_phase[i],360.))<1e-9);
        }
    };
    check(!model.curve(db,phase,&cache));
    for(unsigned fs:{44100u,48000u,96000u,192000u}){
        ljeq_settings_v1 s{};
        check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK&&model.bind(fs,s)&&model.new_flat_layout(16));
        s=model.draft();
        for(unsigned i=0;i<s.count;++i){
            s.bands[i].gain_db=i%2?12:-9;
            s.bands[i].q=i%2?10:.25;
        }
        s.bands[0].hz=20;
        s.bands[15].hz=20000;
        check(model.edit(s));
        compare(601,false);
        compare(601,true);
        for(unsigned i=0;i<s.count;++i){
            s.bands[i].gain_db=i%2?-24:24;
            check(model.edit(s));
            compare(601,i%2==0);
        }
        compare(601,true);
        s.preamp_db=-15.3;
        s.bands[1].enabled=0;
        s.bands[4].gain_db=0;
        check(model.edit(s));
        compare(601,true);
        compare(4096,false);
        compare(4096,true);
        check(model.resize_bands(5));
        compare(4096,true);
        s.bypass=1;
        check(model.edit(s));
        compare(4096,true);
        s.bypass=0;
        check(model.edit(s));
        compare(4096,false);
        cache.release();
        compare(601,true);
        check(!model.curve(std::span(db).first(1),{},&cache));
        check(!model.curve(db,std::span(phase).first(1),&cache));
    }
    std::cout<<"OK: 16 bandas, cambios de fase, formato, tamaño y bypass con caché\n";
}
}
int main(){
    check_band_preview();
    check_cached_curve();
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
        check(!m.resize_bands(4)&&!m.resize_bands(LJEQ_MAX_BANDS+1)&&m.new_flat_layout(16));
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
