#include "studio_bridge.h"
#include <ljeq/hifi_workspace.hpp>
#include <ljeq/advanced_profile.hpp>
#include <ljeq/direct_effect.hpp>
#include <ljeq/edit_history.hpp>
#include <ljeq/headroom.hpp>
#include <ljeq/curve_readout.hpp>
#include <ljeq/audio_advisor.hpp>
#include <ljeq/spectrum_advisor.hpp>
#include <ljeq/dpi_geometry.hpp>
#include <ljeq/graph_geometry.hpp>
#include <algorithm>
#include <cmath>
#include <new>
#include <numbers>
#include <optional>
#include <ljeq/music_presets.hpp>
#include <ljeq/vocal_presets.hpp>
#include <ljeq/crossfeed_profile.hpp>
#include <ljeq/precision_dial.hpp>
#include <limits>
#include <ljeq/ab_profile_level.hpp>
#include <ljeq/equipment_presets.hpp>
#include <memory>
#include <cstring>
struct LJStudio {
    ljeq::AdvancedProfile profile{};
    ljeq::EditorModel model;
    ljeq::EditorCurveCache curve_cache;
    ljeq::EditHistory<ljeq::AdvancedProfile> history;
    std::optional<ljeq::AdvancedProfile> reference;
    static constexpr unsigned rate=48000;
    bool reset(){
        ljeq_settings_v1 settings{};
        if(ljeq_defaults(&settings,sizeof(settings))!=LJEQ_OK||!model.bind(rate,settings)||!model.new_flat_layout(16))return false;
        profile={};profile.first=profile.second=model.draft();return true;
    }
    bool change(const ljeq_settings_v1& settings,bool record=true){
        if(!model.edit(settings))return false;
        if(record)history.record(profile);
        if(profile.domain&&profile.active)profile.second=settings;
        else profile.first=settings;
        return true;
    }
    bool restore(const ljeq::AdvancedProfile& next){
        if(!model.bind(rate,next.domain&&next.active?next.second:next.first))return false;
        profile=next;return true;
    }
};
struct LJHiFiWorkspace {
    ljeq::hifi::Workspace model;
    ljeq::EditorCurveCache curve_cache;
};
extern "C" {
LJHiFiWorkspace* ljhifi_create(){try{return new LJHiFiWorkspace;}catch(...){return nullptr;}}
void ljhifi_destroy(LJHiFiWorkspace* p){delete p;}
int ljhifi_select_mode(LJHiFiWorkspace* p,uint32_t i){return p&&p->model.select_mode(i);}
int ljhifi_select_role(LJHiFiWorkspace* p,uint32_t i){return p&&p->model.select_role(i);}
int ljhifi_select_band(LJHiFiWorkspace* p,uint32_t i){return p&&p->model.select_band(i);}
uint32_t ljhifi_mode(const LJHiFiWorkspace* p){return p?p->model.mode():0;}
uint32_t ljhifi_role(const LJHiFiWorkspace* p){return p?p->model.target():6;}
uint32_t ljhifi_roles(const LJHiFiWorkspace* p){return p?p->model.roles():0;}
uint32_t ljhifi_band(const LJHiFiWorkspace* p){return p?p->model.band():0;}
int ljhifi_get(const LJHiFiWorkspace* p,uint32_t i,LJBand* out){
    if(!p||!out||i>=16)return 0;auto s=p->model.inspect();const auto& b=s.bands[i];
    *out={b.hz,b.gain,b.q,b.slope,static_cast<uint32_t>(b.kind),unsigned(b.enabled)};return 1;
}
int ljhifi_render_curve(LJHiFiWorkspace* p,double* db,uint32_t n){
    if(!p||!db||n<2||n>4096)return 0;
    ljeq::Prepared response{};
    if(!ljeq::prepare(p->model.inspect(),LJStudio::rate,response))return 0;
    return p->curve_cache.render(response,{db,n},{});
}
void ljhifi_release_curve_cache(LJHiFiWorkspace* p){if(p)p->curve_cache.release();}
int ljhifi_gain(LJHiFiWorkspace* p,uint32_t m,uint32_t r,uint32_t i,double db){return p&&p->model.set_gain(m,r,i,db);}
uint64_t ljhifi_epoch(const LJHiFiWorkspace* p){return p?p->model.selection_epoch():0;}
double ljhifi_preamp(const LJHiFiWorkspace* p){return p?p->model.inspect().preamp:0;}
uint32_t ljhifi_bypass(const LJHiFiWorkspace* p){return p&&p->model.inspect().bypass;}
int ljhifi_edit(LJHiFiWorkspace* p,uint64_t token,uint32_t field,double value){
    return p&&field<=6&&p->model.edit(token,static_cast<ljeq::hifi::Workspace::Field>(field),value);
}
int ljhifi_reset(LJHiFiWorkspace* p,uint32_t m,uint32_t r){return p&&p->model.reset_curve(m,r);}
int ljhifi_save(LJHiFiWorkspace* p,const char* directory){try{return p&&directory&&*directory&&p->model.save(directory);}catch(...){return 0;}}
int ljhifi_restore(LJHiFiWorkspace* p,const char* directory){try{return p&&directory&&*directory&&p->model.restore_initial(directory);}catch(...){return 0;}}
int ljhifi_flush(LJHiFiWorkspace* p,const char* directory){try{return p&&p->model.save_dirty(directory?std::filesystem::path(directory):std::filesystem::path{});}catch(...){return 0;}}
uint32_t ljhifi_dirty(const LJHiFiWorkspace* p){return p&&p->model.current_unsaved();}
uint32_t ljhifi_export(const LJHiFiWorkspace* p,char* bytes,uint32_t capacity){
    if(!p||!bytes||!capacity)return 0;
    try{
        std::string raw;
        if(!ljeq::hifi::encode_profile(p->model.snapshot(),48000,raw)||raw.size()>capacity)return 0;
        std::memcpy(bytes,raw.data(),raw.size());return static_cast<uint32_t>(raw.size());
    }catch(...){return 0;}
}
int ljhifi_load(LJHiFiWorkspace* p,const char* directory){try{
    if(!p||!directory||!*directory)return 0;
    const auto s=p->model.load(directory);
    return s==ljeq::hifi::RecoveryState::primary?1:s==ljeq::hifi::RecoveryState::backup?2:0;
}catch(...){return 0;}}

// Match the Windows studio PCM test. The input is a private profile snapshot,
// never the UI-owned engine or a device. Poll synchronously between blocks on
// a background task, so no output stream, timer or analysis thread is needed.
int ljstudio_reference_pcm(const char* bytes,uint32_t length,LJReferenceMeters* out,float* db,uint32_t count){
    if(!bytes||!length||length>ljeq::AdvancedProfileCodec::max_bytes||!out||!db||count<2||count>4096)return 0;
    try {
        constexpr unsigned rate=48000,frames=2400,blocks=88;
        ljeq::AdvancedProfile profile{};
        if(!ljeq::AdvancedProfileCodec::decode({bytes,length},rate,profile))return 0;
        ljeq::DirectEffect effect;
        const auto lock=profile.domain?effect.lock_split(rate,frames,profile.domain,profile.first,profile.second)
                                      :effect.lock(rate,2,frames,profile.first);
        if(lock!=LJEQ_OK)return 0;
        for(unsigned i=0;i<profile.dynamic.size();++i){
            const auto& band=profile.dynamic[i];
            if(band.struct_size&&effect.configure_dynamic_band(i,band)!=LJEQ_OK)return 0;
        }
        if(effect.configure_spectrum(2048)!=LJEQ_OK||effect.configure_loudness(1)!=LJEQ_OK)return 0;
        std::array<float,frames*2> input{},output{};
        ljeq_spectrum_v1 fft{};
        ljeq_loudness_v1 loud{};
        for(unsigned block=0;block<blocks;++block){
            for(unsigned i=0;i<frames;++i){
                const double t=double((block*frames+i)%rate)/rate;
                const auto tone=[t](double hz){return std::sin(2*std::numbers::pi*hz*t);};
                const float sample=static_cast<float>(.03*tone(80)+.06*tone(997)+.02*tone(6000));
                input[2*i]=sample;input[2*i+1]=.8f*sample;
            }
            const auto rc=effect.process(input,output,frames).status;
            if(rc!=LJEQ_OK&&rc!=LJEQ_CLIPPED)return 0;
            ljeq_spectrum_v1 next{};
            for(;;){
                const auto status=effect.spectrum_poll(next);
                if(status==LJEQ_BUSY)break;
                if(status!=LJEQ_OK)return 0;
                fft=next;
            }
            ljeq_loudness_v1 reading{};
            const auto status=effect.loudness_poll(reading);
            if(status==LJEQ_OK)loud=reading;
            else if(status!=LJEQ_BUSY)return 0;
        }
        ljeq_meter_v1 meter{};
        if(effect.meter(meter)!=LJEQ_OK||!meter.frames||fft.rate!=rate||fft.fft_size!=2048||
           fft.bins!=1025||fft.dropped_frames||fft.gaps||(loud.flags&LJEQ_LOUD_LOSS))return 0;
        const auto level=[](double v){return v>0?20*std::log10(v):-std::numeric_limits<double>::infinity();};
        for(unsigned i=0;i<count;++i){
            const double hz=20*std::pow(1000.,double(i)/(count-1));
            const double bin=hz*fft.fft_size/rate;
            const auto j=static_cast<unsigned>(bin);
            const double a=std::max(fft.left[j],fft.right[j]);
            const double b=std::max(fft.left[j+1],fft.right[j+1]);
            db[i]=static_cast<float>(std::clamp(level(a+(b-a)*(bin-j)),-100.,0.));
        }
        *out={level(meter.peak_l),level(meter.peak_r),level(std::max(meter.rms_l,meter.rms_r)),
              loud.momentary,loud.short_term,loud.integrated,loud.range,loud.flags};
        return 1;
    }catch(...){return 0;}
}
LJStudio* ljstudio_create(){try{auto p=std::make_unique<LJStudio>();if(!p->reset())return nullptr;return p.release();}catch(...){return nullptr;}}
void ljstudio_destroy(LJStudio* p){delete p;}
int ljstudio_dynamic_get(const LJStudio* p,uint32_t i,LJDynamicBand* out){
    if(!p||!out||i>=p->profile.dynamic.size())return 0;
    auto b=p->profile.dynamic[i];
    if(!b.struct_size){
        if(i>=p->model.draft().count)return 0;
        const auto& s=p->model.draft().bands[i];b=ljeq::default_dynamic_band(s.hz,s.q);
    }
    *out={b.hz,b.q,b.threshold_db,b.range_db,b.attack_ms,b.release_ms,b.enabled};return 1;
}
int ljstudio_dynamic_set(LJStudio* p,uint32_t i,LJDynamicBand v){
    if(!p||i>=p->profile.dynamic.size())return 0;
    ljeq_dynamic_band_v1 b{sizeof(b),v.enabled,v.hz,v.q,v.threshold,v.range,v.attack,v.release};
    ljeq::DynamicEq::PreparedBand prepared{};
    if(!ljeq::DynamicEq::prepare(LJStudio::rate,i,b,prepared))return 0;
    p->history.record(p->profile);p->profile.dynamic[i]=b;return 1;
}
uint32_t ljstudio_preset_count(uint32_t family){
    return family==0?ljeq::music_presets.size():family==1?ljeq::equipment_presets.size():0;
}
int ljstudio_preset(LJStudio* p,uint32_t family,uint32_t index){
    if(!p||index>=ljstudio_preset_count(family))return 0;
    auto candidate=p->model;
    if(!(family==0?ljeq::apply_music_preset(candidate,index):ljeq::apply_equipment_preset(candidate,index)))return 0;
    auto s=candidate.draft(); // Preserve explicit bypass, as Windows does.
    // Preserve routing, dynamic bank and the other independently edited curve.
    return p->change(s);
}
int ljstudio_vocal_preset(LJStudio* p,uint32_t mode,uint32_t selected){
    if(!p||mode>3)return 0;
    const ljeq::VocalFocus modes[]={ljeq::VocalFocus::reduce_center,ljeq::VocalFocus::focus_center,ljeq::VocalFocus::reduce_natural,ljeq::VocalFocus::focus_natural};
    ljeq::AdvancedProfile next{};
    if(!ljeq::vocal_preset(p->model.draft(),LJStudio::rate,selected,modes[mode],next))return 0;
    const auto before=p->profile;
    if(!p->restore(next))return 0;
    p->history.record(before);return 1;
}
int ljstudio_vocal_intensity(LJStudio* p,uint32_t mode,uint32_t selected,uint32_t intensity){
    if(!p||mode<2||mode>3||!intensity||intensity>100)return 0;
    ljeq::AdvancedProfile next{};
    if(!ljeq::vocal_preset(p->model.draft(),LJStudio::rate,selected,mode==2?ljeq::VocalFocus::reduce_natural:ljeq::VocalFocus::focus_natural,next,intensity))return 0;
    const auto before=p->profile;
    if(!p->restore(next))return 0;
    p->history.record(before);return 1;
}
int ljstudio_crossfeed(LJStudio* p,uint32_t level,uint32_t selected,uint32_t* side_selected){
    if(!p||!side_selected)return 0;
    ljeq::AdvancedProfile next{};
    if(!ljeq::crossfeed_profile(p->profile,LJStudio::rate,selected,level,next))return 0;
    const auto before=p->profile;
    if(!p->restore(next))return 0;
    p->history.record(before);*side_selected=next.second_selected;return 1;
}
int32_t ljstudio_dial_position(uint32_t kind,double value){
    if(kind>3||!std::isfinite(value))return -1;
    return ljeq::dial_position(static_cast<ljeq::DialKind>(kind),value);
}
double ljstudio_dial_value(uint32_t kind,int32_t tick){
    if(kind>3)return std::numeric_limits<double>::quiet_NaN();
    return ljeq::dial_value(static_cast<ljeq::DialKind>(kind),tick);
}
int32_t ljstudio_dial_drag(int32_t start,double dy,uint32_t fine){
    if(start<0||start>ljeq::dial_ticks||!std::isfinite(dy)||fine>1)return -1;
    // SwiftUI ya entrega puntos lógicos, incluso en pantallas Retina.
    const double step=fine?1.:ljeq::dial_ticks/180.;
    return static_cast<int32_t>(std::lround(std::clamp(start-dy*step,0.,double(ljeq::dial_ticks))));
}
uint32_t ljstudio_count(const LJStudio* p){return p?p->model.draft().count:0;}
int ljstudio_resize_bands(LJStudio* p,uint32_t count){
    if(!p)return 0;
    if(count==ljstudio_count(p))return 1;
    auto resized=p->model;
    if(!resized.resize_bands(count)||!p->change(resized.draft()))return 0;
    auto& selected=p->profile.active?p->profile.second_selected:p->profile.first_selected;
    if(selected>=count)selected=count-1;
    return 1;
}
uint32_t ljstudio_selected(const LJStudio* p){
    if(!p)return 0;
    return p->profile.active?p->profile.second_selected:p->profile.first_selected;
}
int ljstudio_select_band(LJStudio* p,uint32_t index){
    if(!p||index>=ljstudio_count(p))return 0;
    // Cada curva recuerda su propio filtro. La selección no cambia el audio ni el historial.
    if(p->profile.active)p->profile.second_selected=index;
    else p->profile.first_selected=index;
    return 1;
}
int ljstudio_get(const LJStudio* p,uint32_t i,LJBand* out){
    if(!p||!out||i>=ljstudio_count(p))return 0;
    const auto& b=p->model.draft().bands[i];*out={b.hz,b.gain_db,b.q,b.slope,b.kind,b.enabled};return 1;
}
int ljstudio_set_grouped(LJStudio* p,uint32_t i,LJBand band,uint32_t record){
    if(!p||i>=ljstudio_count(p)||record>1)return 0;
    auto s=p->model.draft();s.bands[i]={band.hz,band.gain,band.q,band.slope,band.kind,band.enabled};return p->change(s,record!=0);
}
int ljstudio_set(LJStudio* p,uint32_t i,LJBand band){return ljstudio_set_grouped(p,i,band,1);}
int ljstudio_stereo_get(const LJStudio* p,uint32_t* mode,int32_t* balance,uint32_t* width){
    if(!p||!mode||!balance||!width||p->profile.domain)return 0;
    const auto& s=p->model.draft();*mode=s.mode;*balance=s.balance;*width=s.width;return 1;
}
int ljstudio_stereo_set(LJStudio* p,uint32_t mode,int32_t balance,uint32_t width){
    if(!p||p->profile.domain)return 0;
    auto s=p->model.draft();s.mode=mode;s.balance=balance;s.width=width;return p->change(s);
}
int ljstudio_stereo_matrix(uint32_t mode,int32_t balance,uint32_t width,double* gains,uint32_t capacity){
    if(!gains||capacity<4||mode>LJEQ_SWAP||width>150)return 0;
    const ljeq::Stereo stereo{static_cast<ljeq::Channels>(mode),balance,static_cast<int>(width)};
    if(!stereo.valid())return 0;
    for(unsigned output=0;output<2;++output){
        gains[output*2]=stereo.route(output,2,1,0);
        gains[output*2+1]=stereo.route(output,2,0,1);
    }
    return 1;
}
int ljstudio_headroom(LJStudio* p){return ljstudio_headroom_at_rate(p,LJStudio::rate);}
int ljstudio_headroom_at_rate(LJStudio* p,uint32_t rate){
    LJPreampResult result{};
    return ljstudio_auto_preamp(p,rate,&result);
}
int ljstudio_auto_preamp(LJStudio* p,uint32_t rate,LJPreampResult* result){
    if(!p||!result||rate<44100||rate>192000)return 0;
    auto s=p->model.draft();ljeq::Headroom h{};
    if(!ljeq::estimate_headroom(s,rate,h))return 0;
    const bool changed=s.preamp_db!=h.preamp_db;
    if(changed){
        s.preamp_db=h.preamp_db;
        if(!p->change(s))return 0;
    }
    *result={h.preamp_db,h.limited,changed};
    return 1;
}
LJCurveReadout ljstudio_curve_readout(const LJStudio* p,const double* db,uint32_t count){
    if(!p||!db||count<2||count>4096)return {};
    const auto& s=p->model.draft();
    const auto r=ljeq::curve_readout({db,count},s.preamp_db,s.bypass!=0);
    return {r.peak_db,r.hz,r.valid,r.boost,r.limited};
}
int ljstudio_advisor(const LJStudio* p,uint32_t rate,LJAudioAdvice* out){
    if(!p||!out||p->profile.domain||rate<44100||rate>192000)return 0;
    const auto& s=p->model.draft();
    if(s.bypass||s.mode!=LJEQ_STEREO||s.width!=100||s.balance!=0||!s.count||s.count>LJEQ_MAX_BANDS)return 0;
    ljeq::Headroom headroom{};
    if(!ljeq::estimate_headroom(s,rate,headroom))return 0;
    std::array<ljeq::AdvisorBand,LJEQ_MAX_BANDS> bands{};
    for(unsigned i=0;i<s.count;++i){const auto& b=s.bands[i];bands[i]={b.hz,b.gain_db,b.enabled!=0};}
    ljeq::AudioAdvice report{};
    if(!ljeq::audio_advice(headroom.peak_db,s.preamp_db,std::span<const ljeq::AdvisorBand>(bands.data(),s.count),report))return 0;
    *out={report.eq_peak_db,report.current_preamp_db,report.recommended_preamp_db,report.strongest_boost_hz,report.strongest_boost_db,report.margin_limited?1u:0u};
    return 1;
}
void ljstudio_clear_history(LJStudio* p){if(p)p->history={};}
int ljstudio_can_undo(const LJStudio* p){return p&&p->history.can_undo();}
int ljstudio_can_redo(const LJStudio* p){return p&&p->history.can_redo();}
int ljstudio_undo(LJStudio* p){if(!p)return 0;auto next=p->history.undo(p->profile);return next&&p->restore(*next);}
int ljstudio_redo(LJStudio* p){if(!p)return 0;auto next=p->history.redo(p->profile);return next&&p->restore(*next);}
double ljstudio_preamp(const LJStudio* p){return p?p->model.draft().preamp_db:0;}
int ljstudio_set_preamp_grouped(LJStudio* p,double gain,uint32_t record){if(!p||record>1)return 0;auto s=p->model.draft();if(s.preamp_db==gain)return 1;s.preamp_db=gain;return p->change(s,record!=0);}
int ljstudio_set_preamp(LJStudio* p,double gain){return ljstudio_set_preamp_grouped(p,gain,1);}
uint32_t ljstudio_bypass(const LJStudio* p){return p?p->model.draft().bypass:0;}
int ljstudio_set_bypass(LJStudio* p,uint32_t value){if(!p)return 0;auto s=p->model.draft();s.bypass=value;return p->change(s);}
uint32_t ljstudio_curve_samples(double physical_width){return ljeq::response_samples(physical_width);}
LJGraphPlot ljstudio_graph_plot(double width,double height){
    if(!std::isfinite(width)||!std::isfinite(height)||width<=28||height<=28)return {};
    return {14,14,width-14,height-14};
}
double ljstudio_graph_x(LJGraphPlot p,double hz){
    const ljeq::GraphGeometry g{p.left,p.top,p.right,p.bottom};
    return g.valid()&&std::isfinite(hz)?g.x(hz):0;
}
double ljstudio_graph_y(LJGraphPlot p,double db){
    const ljeq::GraphGeometry g{p.left,p.top,p.right,p.bottom};
    return g.valid()&&std::isfinite(db)?g.y(db):0;
}
double ljstudio_graph_drag_delta(LJGraphPlot p,double dy){
    const ljeq::GraphGeometry g{p.left,p.top,p.right,p.bottom};
    return g.valid()&&std::isfinite(dy)?dy*(2*ljeq::GraphGeometry::range)/(g.bottom-g.top):0;
}
double ljstudio_graph_drag_gain(LJGraphPlot p,double start,double dy,uint32_t fine){
    constexpr double limit=LJEQ_MAX_BAND_GAIN_DB;
    if(!std::isfinite(start)||!std::isfinite(dy)||std::abs(start)>limit||fine>1)
        return std::numeric_limits<double>::quiet_NaN();
    const double delta=ljstudio_graph_drag_delta(p,dy)/(fine?5.:1.);
    // Al volver al origen se recupera también la precisión de un perfil importado.
    if(std::abs(delta)<0.05)return start;
    return std::round(std::clamp(start-delta,-limit,limit)*10.)/10.;
}
int ljstudio_curve(const LJStudio* p,double* out,uint32_t n){return p&&out&&n>=2&&n<=4096&&p->model.curve({out,n});}
int ljstudio_curve_phase(const LJStudio* p,double* db,double* phase,uint32_t n){return p&&db&&phase&&db!=phase&&n>=2&&n<=4096&&p->model.curve({db,n},{phase,n});}
static int curve_at_rate(const LJStudio* p,uint32_t rate,double* db,double* phase,uint32_t n,ljeq::EditorCurveCache* cache){
    if(!p||!db||db==phase||n<2||n>4096||rate<44100||rate>192000)return 0;
    const auto angles=phase?std::span<double>{phase,n}:std::span<double>{};
    if(rate==LJStudio::rate)return p->model.curve({db,n},angles,cache);
    ljeq::EditorModel response;
    if(!response.bind(rate,p->model.draft()))return 0;
    return response.curve({db,n},angles,cache);
}
int ljstudio_curve_at_rate(const LJStudio* p,uint32_t rate,double* db,double* phase,uint32_t n){
    return curve_at_rate(p,rate,db,phase,n,nullptr);
}
int ljstudio_render_curve(LJStudio* p,uint32_t rate,double* db,double* phase,uint32_t n){
    return p&&curve_at_rate(p,rate,db,phase,n,&p->curve_cache);
}
int ljstudio_band_curve(const LJStudio* p,uint32_t rate,uint32_t index,double* db,uint32_t n){
    if(!p||!db||n<2||n>4096||rate<44100||rate>192000||index>=ljstudio_count(p))return 0;
    const auto& draft=p->model.draft();
    ljeq::Prepared response{};
    if(draft.bypass||!draft.bands[index].enabled||
       !ljeq::EditorModel::coefficients(draft,rate,response))return 0;
    if(response.stages[index]==ljeq::Coeff{}){
        std::fill_n(db,n,0.);
        return 1;
    }
    for(uint32_t i=0;i<n;++i){
        const double hz=20*std::pow(1000.,double(i)/(n-1));
        const auto point=ljeq::ResponsePoint::at(2*std::numbers::pi*hz/rate);
        ljeq::ResponseValue value{};
        if(!ljeq::evaluate_biquad(response.stages[index],point,false,value))return 0;
        db[i]=value.db;
    }
    return 1;
}
void ljstudio_release_curve_cache(LJStudio* p){if(p)p->curve_cache.release();}
int ljstudio_store_reference(LJStudio* p){if(!p)return 0;p->reference=p->profile;return 1;}
int ljstudio_has_reference(const LJStudio* p){return p&&p->reference.has_value();}
int ljstudio_reference_curve(const LJStudio* p,uint32_t rate,double* db,uint32_t count,
                             uint32_t* domain,uint32_t* active){
    if(!p||!p->reference||!db||!domain||!active||count<2||count>4096||rate<44100||rate>192000)return 0;
    const auto& a=*p->reference;
    ljeq::EditorModel view;
    if(!view.bind(rate,a.domain&&a.active?a.second:a.first)||!view.curve({db,count}))return 0;
    *domain=a.domain;
    *active=a.active;
    return 1;
}
int ljstudio_spectrum_advice(const float* left,const float* right,uint32_t count,LJSpectrumAdvice* out){
    if(!left||!right||!out||count!=ljeq::advisor_bins)return 0;
    ljeq::SpectrumAdvice report{};
    if(!ljeq::spectrum_advice({left,count},{right,count},report))return 0;
    *out={report.left_db,report.right_db,report.lo_hz,report.hi_hz,report.signal?1u:0u};
    return 1;
}
int ljstudio_estimate_ab(const LJStudio* p,uint32_t rate,LJABLevel* out){
    if(!p||!p->reference||!out)return 0;
    ljeq::ABLevel report{};
    if(!ljeq::estimate_ab_profiles(*p->reference,p->profile,rate,report))return 0;
    *out={report.b_db-report.a_db,report.a_preamp,report.b_preamp,report.feasible?1u:0u};
    return 1;
}
int ljstudio_compare_reference(LJStudio* p){
    if(!p||!p->reference)return 0;
    const auto before=p->profile;
    if(!p->restore(*p->reference))return 0;
    p->history.record(before);p->reference=before;return 1;
}
int ljstudio_reset(LJStudio* p){if(!p)return 0;const auto before=p->profile;if(!p->reset())return 0;p->history.record(before);return 1;}
uint32_t ljstudio_domain(const LJStudio* p){return p?p->profile.domain:0;}
uint32_t ljstudio_active(const LJStudio* p){return p?p->profile.active:0;}
int ljstudio_set_domain(LJStudio* p,uint32_t domain){
    if(!p||domain>LJEQ_EQ_MS)return 0;
    if(domain==p->profile.domain)return 1;
    auto next=p->profile;
    // Match Windows: clone the linked curve on entry, retain both independent
    // curves when switching LR/MS, and retain the primary when linking.
    if(!next.domain&&domain){
        next.first.mode=LJEQ_STEREO;next.first.balance=0;next.first.width=100;
        next.second=next.first;next.second_selected=next.first_selected;
    }
    next.domain=domain;next.active=0;
    if(!domain){next.second=next.first;next.second_selected=next.first_selected;}
    const auto before=p->profile;
    if(!p->restore(next))return 0;
    p->history.record(before);return 1;
}
int ljstudio_select_domain(LJStudio* p,uint32_t index){
    if(!p||index>1||(!p->profile.domain&&index))return 0;
    if(!p->model.bind(LJStudio::rate,index?p->profile.second:p->profile.first))return 0;
    p->profile.active=index;return 1;
}
uint32_t ljstudio_export(const LJStudio* p,char* out,uint32_t cap){
    if(!p||!out)return 0;
    try{auto raw=ljeq::AdvancedProfileCodec::encode(p->profile,LJStudio::rate);if(raw.empty()||raw.size()>cap)return 0;
        std::memcpy(out,raw.data(),raw.size());return static_cast<uint32_t>(raw.size());}catch(...){return 0;}
}
int ljstudio_import(LJStudio* p,const char* bytes,uint32_t n){
    if(!p||!bytes||!n||n>ljeq::AdvancedProfileCodec::max_bytes)return 0;
    try{ljeq::AdvancedProfile next{};if(!ljeq::AdvancedProfileCodec::decode({bytes,n},LJStudio::rate,next))return 0;
        const auto before=p->profile;if(!p->restore(next))return 0;
        p->history.record(before);return 1;}catch(...){return 0;}
}
}
