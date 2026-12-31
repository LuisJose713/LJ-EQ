#pragma once
#include <ljeq/api.h>
#include <ljeq/engine.hpp>
#include <complex>
#include <ljeq/editor_curve_cache.hpp>
#include <span>
namespace ljeq {
// UI-thread only. OK means queued, not necessarily audible.
inline constexpr unsigned studio_min_bands=12;
// Nominal one-third-octave centres, ordered from 20 Hz to 20 kHz.
inline constexpr std::array<double,31> third_octave{
    20,25,31.5,40,50,63,80,100,125,160,200,250,315,400,500,630,
    800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000,10000,12500,16000,20000};
// Keep the layout and filter parameters. A cut or notch ignores gain, so
// it must be switched off to obtain unity without bypassing the whole EQ.
inline void flatten_static_eq(ljeq_settings_v1& s) noexcept {
    for(unsigned i=0;i<s.count;++i){
        auto& b=s.bands[i];
        b.gain_db=0;
        if(fixed_gain(b.kind))b.enabled=0;
    }
    s.preamp_db=0;s.bypass=0;s.mode=LJEQ_STEREO;s.width=100;s.balance=0;
}
class EditorModel {
    ljeq_settings_v1 desired{},accepted{};
    unsigned rate=0;
    bool pending=false;
public:
    static bool coefficients(const ljeq_settings_v1& s,unsigned fs,Prepared& p) noexcept {
        if(s.abi_version!=LJEQ_ABI_VERSION||s.struct_size!=sizeof(s)||s.reserved||s.count<5||s.count>LJEQ_MAX_BANDS||s.mode>LJEQ_SWAP||s.width>150||s.balance< -100||s.balance>100||s.bypass>1)return false;
        Settings v{};v.count=s.count;v.preamp=s.preamp_db;v.bypass=s.bypass!=0;
        v.stereo={static_cast<Channels>(s.mode),s.balance,static_cast<int>(s.width)};
        for(unsigned i=0;i<s.count;++i){const auto& b=s.bands[i];if(b.kind>LJEQ_LAST_FILTER||b.enabled>1)return false;v.bands[i]={static_cast<Kind>(b.kind),b.hz,b.gain_db,b.q,b.slope,b.enabled!=0};}
        return prepare(v,fs,p);
    }
    // Initial settings must match the host's initial settings.
    bool bind(unsigned fs,const ljeq_settings_v1& initial) noexcept {
        Prepared p{};if(!coefficients(initial,fs,p))return false;
        rate=fs;desired=accepted=initial;pending=false;return true;
    }
    unsigned sample_rate() const noexcept {return rate;}
    const ljeq_settings_v1& draft() const noexcept {return desired;}
    const ljeq_settings_v1& queued() const noexcept {return accepted;}
    bool dirty() const noexcept {return pending;}
    bool edit(const ljeq_settings_v1& s) noexcept {
        Prepared p{};if(!rate||!coefficients(s,rate,p))return false;
        desired=s;pending=true;return true;
    }
    // Resize without resetting existing bands or global controls.
    // Removed bands are recoverable through the caller's edit history.
    // New bands are neutral, placed in the largest logarithmic frequency gaps.
    bool resize_bands(unsigned count) noexcept {
        if(!rate||count<5||count>LJEQ_MAX_BANDS)return false;
        if(count==desired.count)return true;
        auto s=desired;
        while(s.count<count){
            std::array<double,LJEQ_MAX_BANDS+2> hz{};
            hz[0]=20;hz[s.count+1]=20000;
            for(unsigned i=0;i<s.count;++i)hz[i+1]=s.bands[i].hz;
            std::sort(hz.begin(),hz.begin()+s.count+2);
            double gap=0,center=1000;
            for(unsigned i=0;i<=s.count;++i){
                const auto ratio=hz[i+1]/hz[i];
                if(ratio>gap){gap=ratio;center=std::sqrt(hz[i]*hz[i+1]);}
            }
            s.bands[s.count++]={center,0,1,.85,LJEQ_BELL,1};
        }
        s.count=count;return edit(s);
    }
    // Explicit destructive layout action: keep global settings, replace bands.
    bool new_flat_layout(unsigned count) noexcept {
        if(!rate||count<5||count>LJEQ_MAX_BANDS)return false;
        auto s=desired;s.count=count;
        for(unsigned i=0;i<LJEQ_MAX_BANDS;++i)s.bands[i]={1000,0,1,.85,LJEQ_BELL,1};
        for(unsigned i=0;i<count;++i)s.bands[i]={count==31?third_octave[i]:40*std::pow(400.,double(i)/(count-1)),0,count>16?std::sqrt(double(count)/16.):1.,.85,i==0?LJEQ_LOW:i==count-1?LJEQ_HIGH:LJEQ_BELL,1};
        return edit(s);
    }
    void discard() noexcept {desired=accepted;pending=false;}
    int32_t flush(ljeq_engine* engine) noexcept {
        if(!rate||!engine)return LJEQ_INVALID;
        if(!pending)return LJEQ_OK;
        const auto rc=ljeq_submit(engine,&desired);
        if(rc==LJEQ_OK){accepted=desired;pending=false;}
        return rc;
    }
    // Static EQ + preamp response, not measured output or limiter gain.
    // Logarithmic samples from 20 Hz to 20 kHz. UI thread only.
    bool curve(std::span<double> db,std::span<double> phase={},EditorCurveCache* cache=nullptr) const noexcept {
        if(db.size()<2||db.size()>4096||(!phase.empty()&&phase.size()!=db.size()))return false;
        Prepared p{};if(!rate||!coefficients(desired,rate,p))return false;
        // Si falta memoria para la caché, la gráfica sigue disponible.
        if(cache&&cache->render(p,db,phase))return true;
        for(std::size_t i=0;i<db.size();++i){
            const double hz=20*std::pow(1000.,double(i)/(db.size()-1));
            const auto point=ResponsePoint::at(2*std::numbers::pi*hz/rate);
            double gain=20*std::log10(p.gain),angle=0;
            for(unsigned j=0;j<p.count;++j){
                ResponseValue value{};
                if(!evaluate_biquad(p.stages[j],point,!phase.empty(),value))return false;
                gain+=value.db;
                angle+=value.phase;
            }
            db[i]=gain;
            if(!phase.empty())phase[i]=std::remainder(angle*180./std::numbers::pi,360.);
        }
        return true;
    }
};
}
