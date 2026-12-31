#pragma once
#include <ljeq/api.h>
#include <span>
#include <array>
#include <cstring>
#include <algorithm>
#include <cstddef>
#include <cstdint>

#if defined(LJEQ_APO_RESIDENT_ENGINE)
int32_t ljeq_reset_resident(ljeq_engine*,uint32_t,const ljeq_settings_v1*,const ljeq_settings_v1*) noexcept;
#endif
#if defined(LJEQ_STATIC_API)
#include <ljeq/playback_headroom.hpp>
#include <ljeq/spatial_room.hpp>
int32_t ljeq_preview_native(ljeq_engine*,const ljeq_settings_v1*,uint64_t,double) noexcept;
int32_t ljeq_monitor_native(ljeq_engine*,uint64_t,bool,unsigned) noexcept;
int32_t ljeq_solo_native(ljeq_engine*,const ljeq_settings_v1&,uint64_t,unsigned) noexcept;
int32_t ljeq_bind_native_playback(ljeq_engine*,const ljeq_playback_v1&,uint64_t,bool,double,ljeq::RoomMix) noexcept;
int32_t ljeq_submit_native_playback(ljeq_engine*,const ljeq_playback_v1&,uint64_t,double,ljeq::RoomMix) noexcept;
#endif

namespace ljeq {
// Single-clock float PCM adapter for a future host effect. One audio consumer,
// one settings producer. Lock/unlock/destruction only with both quiescent.
// No resampling, routing, heap allocation or blocking in process().
class DirectEffect {
    ljeq_engine* engine=nullptr;
    std::uint32_t rate=0,channels=0,maximum=0;
    ljeq_settings_v1 last{},last_second{};
    uint32_t last_domain=0;
    uint64_t last_revision=0;
    uint32_t peak_enabled=0,spectrum_size=0,loudness_enabled=0;
    std::array<ljeq_dynamic_band_v1,LJEQ_DYNAMIC_SLOTS> dynamic_bands{};
#if defined(LJEQ_STATIC_API)
    bool native_mode=false;
    RoomMix accepted_room{};
    double accepted_trim_db=0;
    using Bands=std::array<ljeq_dynamic_band_v1,LJEQ_DYNAMIC_SLOTS>;
    static ljeq_playback_v1 packet(uint32_t domain,const ljeq_settings_v1& a,
                                   const ljeq_settings_v1& b,const Bands& bands) noexcept {
        ljeq_playback_v1 p{};p.struct_size=sizeof(p);p.domain=domain;p.first=a;p.second=b;
        std::copy(bands.begin(),bands.end(),p.dynamic_bands);
        return p;
    }
    // The CAPX property always stores the editable curve. Compute one trim
    // for the actual mix rate on the producer, never in APOProcess.
    double native_trim(const ljeq_playback_v1& p) const noexcept {
        return playback_attenuation(p.first,p.domain?&p.second:nullptr,rate);
    }
    int32_t initialize_native(uint64_t revision,bool resetting,RoomMix room) noexcept {
        const auto p=packet(last_domain,last,last_second,dynamic_bands);
        // A reset reuses the most recently accepted revision, even when
        // PCM has not drained its mailbox. Avoid another frequency sweep.
        const double trim=resetting?accepted_trim_db:native_trim(p);
        const auto rc=ljeq_bind_native_playback(engine,p,revision,resetting,trim,room);
        if(rc!=LJEQ_OK)return rc;
        accepted_trim_db=trim;accepted_room=room;
        // Keep the selected intersample guard and its latency. Otherwise
        // catch transient overs at full scale with stereo-linked gain.
        // A neutral startup must pass in-range PCM, including +/-1, intact.
        return intersample?ljeq_configure_intersample(engine,limiter_ceiling,limiter_release):
            ljeq_configure_limiter(engine,1,0.,100.);
    }
#endif
    bool intersample=false,latest_control=false;
    uint32_t limiter_enabled=0;double limiter_ceiling=-1,limiter_release=100,lookahead_ms=0;
public:
    DirectEffect()=default;
    DirectEffect(const DirectEffect&)=delete;
    DirectEffect& operator=(const DirectEffect&)=delete;
    ~DirectEffect(){unlock();}
    int32_t lock(uint32_t rate,uint32_t ch,uint32_t max_frames,const ljeq_settings_v1& settings) noexcept {
        if(engine)return LJEQ_BUSY;
        if(!max_frames||max_frames>LJEQ_MAX_BLOCK_FRAMES)return LJEQ_INVALID;
        const auto result=ljeq_create(rate,ch,&settings,&engine);
        if(result==LJEQ_OK){this->rate=rate;channels=ch;maximum=max_frames;last=settings;last_revision=0;last_domain=0;}
        return result;
    }
    int32_t lock_split(uint32_t fs,uint32_t max_frames,uint32_t domain,const ljeq_settings_v1& first,const ljeq_settings_v1& second) noexcept {
        if(engine)return LJEQ_BUSY;
        if(!max_frames||max_frames>LJEQ_MAX_BLOCK_FRAMES)return LJEQ_INVALID;
        const auto rc=ljeq_create_split(fs,domain,&first,&second,&engine);
        if(rc==LJEQ_OK){rate=fs;channels=2;maximum=max_frames;last=first;last_second=second;last_domain=domain;last_revision=0;}
        return rc;
    }
    void unlock() noexcept {
        ljeq_destroy(engine);engine=nullptr;rate=channels=maximum=0;peak_enabled=spectrum_size=loudness_enabled=0;
        limiter_enabled=0;limiter_ceiling=-1;limiter_release=100;lookahead_ms=0;intersample=false;latest_control=false;dynamic_bands={};
#if defined(LJEQ_STATIC_API)
        native_mode=false;accepted_trim_db=0;accepted_room={};
#endif
    }
#if defined(LJEQ_STATIC_API)
    int32_t solo_native(unsigned slot,uint64_t base) noexcept {
        if(!native_mode||last_domain||last.bypass||base!=last_revision||slot>=last.count||
           !last.bands[slot].enabled)return LJEQ_INVALID;
        return ljeq_solo_native(engine,last,base,slot);
    }
    int32_t monitor_native(uint64_t base,bool delta,unsigned hundredths) noexcept {
        if(!native_mode||last_revision!=base||last.bypass||(last_domain&&last_second.bypass))return LJEQ_INVALID;
        return ljeq_monitor_native(engine,base,delta,hundredths);
    }
    int32_t preview_native(const ljeq_settings_v1* curve,uint64_t base) noexcept {
        if(!native_mode||(curve&&last_domain)||last.bypass||last_revision!=base)return LJEQ_INVALID;
        if(curve&&(curve->mode!=last.mode||curve->balance!=last.balance||curve->width!=last.width))
            return LJEQ_INVALID;
        return ljeq_preview_native(engine,curve,base,curve?playback_attenuation(*curve,nullptr,rate):0.);
    }
    // System host only. Called after quiescent startup configuration.
    int32_t bind_native(uint64_t revision,RoomMix room={}) noexcept {
        if(native_mode||latest_control||limiter_enabled||peak_enabled)return LJEQ_INVALID;
        const auto rc=initialize_native(revision,false,room);
        if(rc==LJEQ_OK){native_mode=true;last_revision=revision;}
        return rc;
    }
    int32_t submit_native(uint32_t domain,const ljeq_settings_v1& a,const ljeq_settings_v1& b,
                          const Bands& bands,uint64_t revision,RoomMix room={}) noexcept {
        if(!native_mode)return LJEQ_INVALID;
        const auto p=packet(domain,a,b,bands);
        const auto trim=native_trim(p);
        const auto rc=ljeq_submit_native_playback(engine,p,revision,trim,room);
        if(rc==LJEQ_OK){
            last=a;last_second=b;last_domain=domain;dynamic_bands=bands;
            last_revision=revision;accepted_trim_db=trim;accepted_room=room;
        }
        return rc;
    }
#endif
    int32_t enable_latest_control() noexcept {const auto rc=ljeq_enable_latest_control(engine);if(rc==LJEQ_OK)latest_control=true;return rc;}
    int32_t submit(const ljeq_settings_v1& settings,uint64_t revision=0) noexcept {
        const auto result=ljeq_submit_revision(engine,&settings,revision);
        if(result==LJEQ_OK){last=settings;last_revision=revision;last_domain=0;}return result;
    }
    int32_t submit_split(uint32_t domain,const ljeq_settings_v1& first,const ljeq_settings_v1& second,uint64_t revision=0) noexcept {
        const auto rc=ljeq_submit_split(engine,domain,&first,&second,revision);
        if(rc==LJEQ_OK){last=first;last_second=second;last_domain=domain;last_revision=revision;}
        return rc;
    }
    int32_t processed_revision(uint64_t& revision) const noexcept{return ljeq_processed_revision(engine,&revision);}
    // Configure only with processing and control threads quiescent.
    int32_t configure_dynamic_band(uint32_t slot,const ljeq_dynamic_band_v1& band) noexcept {
        if(slot>=dynamic_bands.size())return LJEQ_INVALID;
        const auto rc=ljeq_configure_dynamic_band(engine,slot,&band);
        if(rc==LJEQ_OK)dynamic_bands[slot]=band;
        return rc;
    }
    int32_t submit_dynamic_band(uint32_t slot,const ljeq_dynamic_band_v1& band) noexcept {
        if(slot>=dynamic_bands.size())return LJEQ_INVALID;
        const auto rc=ljeq_submit_dynamic_band(engine,slot,&band);
        if(rc==LJEQ_OK)dynamic_bands[slot]=band;
        return rc;
    }
    int32_t configure_limiter(uint32_t enabled,double ceiling,double release) noexcept {
        const auto rc=ljeq_configure_limiter(engine,enabled,ceiling,release);
        if(rc==LJEQ_OK){limiter_enabled=enabled;limiter_ceiling=ceiling;limiter_release=release;lookahead_ms=0;intersample=false;}return rc;
    }
    int32_t configure_lookahead(double ceiling,double release,double delay) noexcept {
        const auto rc=ljeq_configure_lookahead(engine,ceiling,release,delay);
        if(rc==LJEQ_OK){limiter_enabled=1;limiter_ceiling=ceiling;limiter_release=release;lookahead_ms=delay;intersample=false;}return rc;
    }
    int32_t configure_intersample(double ceiling,double release) noexcept {
        const auto rc=ljeq_configure_intersample(engine,ceiling,release);
        if(rc==LJEQ_OK){intersample=true;limiter_ceiling=ceiling;limiter_release=release;lookahead_ms=0;}return rc;
    }
    int32_t latency_frames(uint32_t& frames) const noexcept {return ljeq_latency_frames(engine,&frames);}
    int32_t configure_peak_meter(uint32_t enabled) noexcept {
        const auto rc=ljeq_configure_peak_meter(engine,enabled);if(rc==LJEQ_OK)peak_enabled=enabled;return rc;
    }
    // Quiesce the analysis worker too before changing configuration or resetting.
    int32_t configure_spectrum(uint32_t size) noexcept {
        const auto rc=ljeq_configure_spectrum(engine,size);if(rc==LJEQ_OK)spectrum_size=size;return rc;
    }
    int32_t spectrum_poll(ljeq_spectrum_v1& out) noexcept {return ljeq_spectrum_poll(engine,&out,sizeof(out));}
    int32_t configure_loudness(uint32_t enabled) noexcept {
        const auto rc=ljeq_configure_loudness(engine,enabled);if(rc==LJEQ_OK)loudness_enabled=enabled;return rc;
    }
    int32_t loudness_poll(ljeq_loudness_v1& out) noexcept {return ljeq_loudness_poll(engine,&out,sizeof(out));}
    // Non-RT only, with both threads quiescent. Preserve latest accepted settings,
    // replace the engine transactionally and clear filter history, meters and queue.
    int32_t reset() noexcept {
        if(!engine)return LJEQ_INVALID;
#if defined(LJEQ_STATIC_API)
        if(native_mode)return initialize_native(last_revision,true,accepted_room);
#endif
#if defined(LJEQ_APO_RESIDENT_ENGINE)
        // Reuse the current locked region rather than requiring two engines
        // worth of locked working-set capacity. The lab APO never enables
        // analysis workers. All parameters below were previously validated.
        if(spectrum_size||loudness_enabled)return LJEQ_INVALID;
        auto rc=ljeq_reset_resident(engine,last_domain,&last,&last_second);
        if(rc!=LJEQ_OK)return rc;
        rc=intersample?ljeq_configure_intersample(engine,limiter_ceiling,limiter_release):lookahead_ms>0?ljeq_configure_lookahead(engine,limiter_ceiling,limiter_release,lookahead_ms):ljeq_configure_limiter(engine,limiter_enabled,limiter_ceiling,limiter_release);
        if(rc!=LJEQ_OK)return rc;
        for(uint32_t i=0;i<dynamic_bands.size();++i)if(dynamic_bands[i].struct_size){
            rc=ljeq_configure_dynamic_band(engine,i,&dynamic_bands[i]);if(rc!=LJEQ_OK)return rc;
        }
        rc=ljeq_configure_peak_meter(engine,peak_enabled);if(rc!=LJEQ_OK)return rc;
        if(latest_control){rc=ljeq_enable_latest_control(engine);if(rc!=LJEQ_OK)return rc;}
        if(last_revision)return last_domain?ljeq_submit_split(engine,last_domain,&last,&last_second,last_revision):ljeq_submit_revision(engine,&last,last_revision);
        return LJEQ_OK;
#else
        ljeq_engine* replacement=nullptr;
        const auto result=last_domain?ljeq_create_split(rate,last_domain,&last,&last_second,&replacement):ljeq_create(rate,channels,&last,&replacement);
        if(result!=LJEQ_OK)return result;
        const auto rc=intersample?ljeq_configure_intersample(replacement,limiter_ceiling,limiter_release):lookahead_ms>0?ljeq_configure_lookahead(replacement,limiter_ceiling,limiter_release,lookahead_ms):ljeq_configure_limiter(replacement,limiter_enabled,limiter_ceiling,limiter_release);
        if(rc!=LJEQ_OK){ljeq_destroy(replacement);return rc;}
        for(uint32_t i=0;i<dynamic_bands.size();++i)if(dynamic_bands[i].struct_size){
            const auto dyn=ljeq_configure_dynamic_band(replacement,i,&dynamic_bands[i]);
            if(dyn!=LJEQ_OK){ljeq_destroy(replacement);return dyn;}
        }
        const auto peak_rc=ljeq_configure_peak_meter(replacement,peak_enabled);
        if(peak_rc!=LJEQ_OK){ljeq_destroy(replacement);return peak_rc;}
        const auto spectrum_rc=ljeq_configure_spectrum(replacement,spectrum_size);
        if(spectrum_rc!=LJEQ_OK){ljeq_destroy(replacement);return spectrum_rc;}
        const auto loud_rc=ljeq_configure_loudness(replacement,loudness_enabled);
        if(loud_rc!=LJEQ_OK){ljeq_destroy(replacement);return loud_rc;}
        if(latest_control){const auto latest=ljeq_enable_latest_control(replacement);if(latest!=LJEQ_OK){ljeq_destroy(replacement);return latest;}}
        if(last_revision){
            const auto tagged=last_domain?ljeq_submit_split(replacement,last_domain,&last,&last_second,last_revision):ljeq_submit_revision(replacement,&last,last_revision);
            if(tagged!=LJEQ_OK){ljeq_destroy(replacement);return tagged;}
        }
        ljeq_destroy(engine);engine=replacement;return LJEQ_OK;
#endif
    }
    int32_t meter(ljeq_meter_v1& out) noexcept {return ljeq_meter_read(engine,&out,sizeof(out));}
    int32_t meter(ljeq_meter_v2& out) noexcept {return ljeq_meter_read_v2(engine,&out,sizeof(out));}
    int32_t meter(ljeq_meter_v3& out) noexcept {return ljeq_meter_read_v3(engine,&out,sizeof(out));}
    struct Result {int32_t status;bool silent;};
    // Silent input may have no buffer. Feed zeros through DSP to preserve filter tails.
    // Accept exact alias and overlap via memmove. Invalid input produces silence
    // when the output range is valid; invalid output is left untouched.
    Result process(std::span<const float> input,std::span<float> output,uint32_t frames,bool silent_input=false) noexcept {
        if(!engine||frames>maximum||channels<1||channels>2)return {LJEQ_INVALID,false};
        // El bloqueo limita los cuadros a LJEQ_MAX_BLOCK_FRAMES y los canales a dos.
        const auto n=std::size_t(frames)*channels;
        if(n>output.size())return {LJEQ_INVALID,false};
        if(!n)return {LJEQ_OK,true};
        if(!silent_input&&input.size()<n){std::fill_n(output.data(),n,0.f);return {LJEQ_INVALID,true};}
        if(silent_input)std::fill_n(output.data(),n,0.f);
        else if(input.data()!=output.data())std::memmove(output.data(),input.data(),n*sizeof(float));
        const auto status=ljeq_process(engine,output.data(),frames);
        if(status<0)std::fill_n(output.data(),n,0.f);
        const bool silent=std::all_of(output.begin(),output.begin()+n,[](float v){return v==0.f;});
        return {status,silent};
    }
};
}
