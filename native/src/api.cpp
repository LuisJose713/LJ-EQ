#include <ljeq/api.h>
#include <ljeq/control.hpp>
#include <ljeq/band_audition.hpp>
#include <new>
#include <memory>
#include <ljeq/spectrum_tap.hpp>
#include <ljeq/loudness_tap.hpp>
#include <ljeq/meter.hpp>
#if defined(LJEQ_APO_RESIDENT_ENGINE)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <baseaudioprocessingobject.h>
#include <cstdio>
#include <cstdint>
#endif

struct ljeq_engine {
    ljeq::RealtimeControl control;
    ljeq::PlaybackControl* playback=nullptr;
#if defined(LJEQ_STATIC_API)
    // Part of the same allocation as the DSP, including on locked pages.
    ljeq::PlaybackControl native_playback;
#else
    std::unique_ptr<ljeq::PlaybackControl> owned_playback;
#endif
    ljeq::Meter meter;
    std::unique_ptr<ljeq::SpectrumTap> spectrum;
    std::unique_ptr<ljeq::LoudnessTap> loudness;
    uint32_t rate,channels;
#if defined(LJEQ_APO_RESIDENT_ENGINE)
    void* resident_base=nullptr;
#endif
};
namespace {
static_assert(ljeq::max_bands==LJEQ_MAX_BANDS);
bool convert(const ljeq_settings_v1* s,uint32_t rate,ljeq::Prepared& prepared) noexcept {
    if(!s||s->abi_version!=LJEQ_ABI_VERSION||s->struct_size!=sizeof(*s)||s->reserved||s->count<5||s->count>LJEQ_MAX_BANDS||s->bypass>1||s->mode>LJEQ_SWAP||s->width>150||s->balance < -100||s->balance>100)return false;
    ljeq::Settings v{};v.count=s->count;v.bypass=s->bypass!=0;v.preamp=s->preamp_db;
    v.stereo={static_cast<ljeq::Channels>(s->mode),s->balance,static_cast<int>(s->width)};
    for(uint32_t i=0;i<s->count;++i){const auto& b=s->bands[i];if(b.kind>LJEQ_LAST_FILTER||b.enabled>1)return false;v.bands[i]={static_cast<ljeq::Kind>(b.kind),b.hz,b.gain_db,b.q,b.slope,b.enabled!=0};}
    return ljeq::prepare(v,rate,prepared);
}
bool convert_split(uint32_t rate,uint32_t domain,const ljeq_settings_v1* first,const ljeq_settings_v1* second,ljeq::Prepared& out) noexcept {
    if(domain!=LJEQ_EQ_LR&&domain!=LJEQ_EQ_MS)return false;
    ljeq::Prepared p{},other{};
    if(!convert(first,rate,p)||!convert(second,rate,other))return false;
    const auto neutral=[](const ljeq::Stereo& stereo){return stereo.mode==ljeq::Channels::stereo&&stereo.balance==0&&stereo.width==100;};
    if(!neutral(p.stereo)||!neutral(other.stereo))return false;
    p.domain=domain==LJEQ_EQ_LR?ljeq::EqDomain::independent:ljeq::EqDomain::mid_side;
    p.second=other.stages;p.second_count=other.count;p.second_gain=other.gain;
    out=p;return true;
}
bool prepare_playback(const ljeq_playback_v1* p,uint32_t rate,uint32_t channels,
                      uint64_t revision,ljeq::PlaybackPacket& packet,double trim_db=0) noexcept {
    if(!std::isfinite(trim_db)||trim_db<0||trim_db>LJEQ_MAX_BANDS*LJEQ_MAX_BAND_GAIN_DB+2.)return false;
    if(!p||p->struct_size!=sizeof(*p)||(channels!=1&&channels!=2))return false;
    if(p->domain){
        if(channels!=2||!convert_split(rate,p->domain,&p->first,&p->second,packet.filters))return false;
    }else if(!convert(&p->first,rate,packet.filters))return false;
    // Same revision and crossfade as the filters. No gain computation on
    // the render thread and no change to the v1 profile or bypass contract.
    if(trim_db>0){
        const double gain=std::pow(10.,-trim_db/20.);
        if(!p->first.bypass)packet.filters.gain*=gain;
        if(p->domain&&!p->second.bypass)packet.filters.second_gain*=gain;
    }
    packet.filters.revision=revision;
    for(unsigned i=0;i<LJEQ_DYNAMIC_SLOTS;++i){
        const auto& b=p->dynamic_bands[i];
        auto& prepared=packet.bands[i];
        if(b.struct_size){
            if(!ljeq::DynamicEq::prepare(rate,i,b,prepared))return false;
        }else{
            if(b.enabled)return false;
            prepared.slot=i;prepared.fade_frames=rate/50;
        }
    }
    return true;
}
// Allocate/destroy only on quiescent control paths. The optional APO-only
// build uses the Windows audio engine's locked allocation, with explicit
// alignment for the 64-byte mailbox atomics. No fallback to pageable heap.
ljeq_engine* allocate_engine() noexcept {
#if defined(LJEQ_APO_RESIDENT_ENGINE)
#if defined(LJEQ_APO_VIRTUALLOCK_ENGINE)
    // Dedicated committed pages, never shared heap pages. Failure is fatal
    // to this experimental allocation; no pageable fallback.
    constexpr auto bytes=sizeof(ljeq_engine);
    void* base=VirtualAlloc(nullptr,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!base){
        std::fprintf(stderr,"APO VirtualAlloc failed: error=%lu bytes=%zu\n",GetLastError(),bytes);
        return nullptr;
    }
    if(reinterpret_cast<std::uintptr_t>(base)%alignof(ljeq_engine)||!VirtualLock(base,bytes)){
        const auto error=GetLastError();
        VirtualFree(base,0,MEM_RELEASE);
        std::fprintf(stderr,"APO VirtualLock failed: error=%lu bytes=%zu\n",error,bytes);
        return nullptr;
    }
    auto* engine=new(base) ljeq_engine{};engine->resident_base=base;return engine;
#else
    constexpr auto bytes=sizeof(ljeq_engine)+alignof(ljeq_engine)-1;
    void* base=nullptr;
    const HRESULT hr=AERT_Allocate(bytes,&base);
    if(FAILED(hr)||!base){
        // Lab-only non-RT diagnostic. Never log inside ljeq_process.
        std::fprintf(stderr,"APO AERT allocation failed: HRESULT=0x%08lx bytes=%zu\n",static_cast<unsigned long>(hr),bytes);
        return nullptr;
    }
    void* aligned=base;std::size_t space=bytes;
    if(!std::align(alignof(ljeq_engine),sizeof(ljeq_engine),aligned,space)){(void)AERT_Free(base);return nullptr;}
    auto* engine=new(aligned) ljeq_engine{};engine->resident_base=base;return engine;
#endif
#else
    return new(std::nothrow) ljeq_engine{};
#endif
}
void destroy_engine(ljeq_engine* e) noexcept {
#if defined(LJEQ_APO_RESIDENT_ENGINE)
    if(e){void* base=e->resident_base;e->~ljeq_engine();
#if defined(LJEQ_APO_VIRTUALLOCK_ENGINE)
        (void)VirtualUnlock(base,sizeof(ljeq_engine));
        (void)VirtualFree(base,0,MEM_RELEASE);
#else
        (void)AERT_Free(base);
#endif
    }
#else
    delete e;
#endif
}
int32_t make_engine(uint32_t rate,uint32_t channels,const ljeq::Prepared& p,ljeq_engine** out) noexcept {
    auto* e=allocate_engine();if(!e)return LJEQ_NO_MEMORY;
    e->rate=rate;e->channels=channels;if(!e->control.reset(p,channels)){destroy_engine(e);return LJEQ_INVALID;}
    *out=e;return LJEQ_OK;
}
}
uint32_t ljeq_abi_version(void){return LJEQ_ABI_VERSION;}
int32_t ljeq_defaults(ljeq_settings_v1* s,uint32_t bytes){
    if(!s||bytes!=sizeof(*s))return LJEQ_INVALID;
    *s={};s->abi_version=LJEQ_ABI_VERSION;s->struct_size=sizeof(*s);s->count=8;s->width=100;
    constexpr double hz[]={40,100,250,630,1600,4000,8000,16000};
    for(uint32_t i=0;i<LJEQ_MAX_BANDS;++i)s->bands[i]={i<8?hz[i]:16000.,0,1,.85,i==0?LJEQ_LOW:i==7?LJEQ_HIGH:LJEQ_BELL,1};
    return LJEQ_OK;
}
int32_t ljeq_create(uint32_t rate,uint32_t channels,const ljeq_settings_v1* s,ljeq_engine** out){
    if(!out)return LJEQ_INVALID;
    *out=nullptr;ljeq::Prepared p{};
    if(channels<1||channels>2||!convert(s,rate,p))return LJEQ_INVALID;
    return make_engine(rate,channels,p,out);
}
int32_t ljeq_create_split(uint32_t rate,uint32_t domain,const ljeq_settings_v1* first,const ljeq_settings_v1* second,ljeq_engine** out){
    if(!out)return LJEQ_INVALID;
    *out=nullptr;ljeq::Prepared p{};
    if(!convert_split(rate,domain,first,second,p))return LJEQ_INVALID;
    return make_engine(rate,2,p,out);
}
int32_t ljeq_create_playback(uint32_t rate,uint32_t channels,const ljeq_playback_v1* p,uint64_t revision,ljeq_engine** out){
    return ljeq_create_playback_trimmed(rate,channels,p,revision,0,out);
}
int32_t ljeq_create_playback_trimmed(uint32_t rate,uint32_t channels,const ljeq_playback_v1* p,uint64_t revision,double trim_db,ljeq_engine** out){
    if(!out)return LJEQ_INVALID;
    *out=nullptr;
    ljeq::PlaybackPacket initial{};
    if(!revision||!prepare_playback(p,rate,channels,revision,initial,trim_db))return LJEQ_INVALID;
#if !defined(LJEQ_STATIC_API)
    std::unique_ptr<ljeq::PlaybackControl> playback(new(std::nothrow) ljeq::PlaybackControl{});
    if(!playback)return LJEQ_NO_MEMORY;
#endif
    const auto status=make_engine(rate,channels,initial.filters,out);
    if(status!=LJEQ_OK)return status;
#if defined(LJEQ_STATIC_API)
    (*out)->playback=&(*out)->native_playback;
#else
    (*out)->owned_playback=std::move(playback);
    (*out)->playback=(*out)->owned_playback.get();
#endif
    // Use the same bounded replay policy for the playback API.
    // Only catch up faster when the cascade fits the same work budget.
    (*out)->control.enable_native_adaptive_replay();
    (*out)->control.initialize_playback(*(*out)->playback,initial);
    return LJEQ_OK;
}
#if defined(LJEQ_STATIC_API)
// The render owner supplies the protected filters for this exact revision.
int32_t ljeq_monitor_native(ljeq_engine* e,uint64_t base,bool delta,unsigned hundredths) noexcept {
    if(!e||!e->playback||!base||base!=e->playback->submitted||e->channels!=2||
       hundredths>2400||(!delta&&!hundredths))return LJEQ_INVALID;
    ljeq::PlaybackControl::Preview next{};
    next.filters.revision=base;next.frames=5*e->rate;
    next.listen=true;next.delta=delta;next.attenuation=std::pow(10.,-double(hundredths)/2000.);
    e->playback->preview.push(next);
    return LJEQ_OK;
}
// Solo always uses the confirmed filter, never untrusted input coefficients.
// Keep any existing preamp attenuation and the current output routing.
int32_t ljeq_solo_native(ljeq_engine* e,const ljeq_settings_v1& saved,uint64_t base,unsigned slot) noexcept {
    if(!e||!e->playback||!base||base!=e->playback->submitted||slot>=saved.count||
       slot>=LJEQ_MAX_BANDS||saved.bypass||!saved.bands[slot].enabled)return LJEQ_INVALID;
    ljeq::PlaybackControl::Preview next{};
    if(!ljeq::prepare_audition(saved.bands[slot],e->rate,next.filters))return LJEQ_INVALID;
    next.filters.stereo={static_cast<ljeq::Channels>(saved.mode),saved.balance,static_cast<int>(saved.width)};
    next.filters.gain*=std::pow(10.,saved.preamp_db/20.);
    next.filters.revision=base;next.frames=5*e->rate;
    e->playback->preview.push(next);return LJEQ_OK;
}
// Producer only. A null curve cancels an audition. Never change submitted,
// the dynamic bank, or the settings restored by a quiescent reset.
int32_t ljeq_preview_native(ljeq_engine* e,const ljeq_settings_v1* curve,uint64_t base,double trim) noexcept {
    if(!e||!e->playback||!base||base!=e->playback->submitted)return LJEQ_INVALID;
    ljeq::PlaybackControl::Preview next{};
    if(curve){
        if(curve->bypass||!convert(curve,e->rate,next.filters)||!std::isfinite(trim)||
           trim<0||trim>LJEQ_MAX_BANDS*LJEQ_MAX_BAND_GAIN_DB+2.)return LJEQ_INVALID;
        next.filters.gain*=std::pow(10.,-trim/20.);
        next.frames=5*e->rate;
    }
    next.filters.revision=base;
    e->playback->preview.push(next);
    return LJEQ_OK;
}
// Private system APO only. Bind the complete profile to the already locked
// engine. Zero is reserved for a neutral startup without a CAPX revision.
// Reset reuses those same pages and discards pending audio and control state.
int32_t ljeq_bind_native_playback(ljeq_engine* e,const ljeq_playback_v1& profile,
                                  uint64_t revision,bool reset,double trim_db,ljeq::RoomMix room) noexcept {
    if(!e||e->spectrum||e->loudness||bool(e->playback)!=reset)return LJEQ_INVALID;
    ljeq::PlaybackPacket initial{};
    if(!prepare_playback(&profile,e->rate,e->channels,revision,initial,trim_db))return LJEQ_INVALID;
    if(!room.valid()||(room!=ljeq::RoomMix{}&&!ljeq::room_supported(e->channels,profile.domain,profile.first,profile.second)))return LJEQ_INVALID;
    initial.room=room;
    // Format negotiation created the engine with the raw coefficients.
    // Install the protected gain before the first frame as well as on reset.
    if(!e->control.reset(initial.filters,e->channels))return LJEQ_INVALID;
    if(reset){e->meter.~Meter();new(&e->meter) ljeq::Meter{};}
    e->playback=&e->native_playback;
    e->control.enable_native_adaptive_replay();
    e->control.initialize_playback(*e->playback,initial);
    return LJEQ_OK;
}
#endif
int32_t ljeq_submit_playback(ljeq_engine* e,const ljeq_playback_v1* p,uint64_t revision){
    return ljeq_submit_playback_trimmed(e,p,revision,0);
}
static int32_t submit_packet(ljeq_engine* e,const ljeq_playback_v1* p,uint64_t revision,double trim_db,ljeq::RoomMix room) noexcept {
    if(!e||!e->playback||revision<=e->playback->submitted)return LJEQ_INVALID;
    ljeq::PlaybackPacket next{};
    if(!prepare_playback(p,e->rate,e->channels,revision,next,trim_db))return LJEQ_INVALID;
    if(!room.valid()||(room!=ljeq::RoomMix{}&&!ljeq::room_supported(e->channels,p->domain,p->first,p->second)))return LJEQ_INVALID;
    next.room=room;
    e->playback->mailbox.push(next);
    e->playback->submitted=revision;
    return LJEQ_OK;
}
int32_t ljeq_submit_playback_trimmed(ljeq_engine* e,const ljeq_playback_v1* p,uint64_t revision,double trim_db){
    return submit_packet(e,p,revision,trim_db,{});
}
#if defined(LJEQ_STATIC_API)
int32_t ljeq_submit_native_playback(ljeq_engine* e,const ljeq_playback_v1& p,uint64_t revision,double trim_db,ljeq::RoomMix room) noexcept {
    return submit_packet(e,&p,revision,trim_db,room);
}
#endif
void ljeq_destroy(ljeq_engine* e){destroy_engine(e);}
int32_t ljeq_check_format(const ljeq_engine* e,uint32_t rate,uint32_t channels){
    return e&&e->rate==rate&&e->channels==channels?LJEQ_OK:LJEQ_INVALID;
}
// Resident builds reuse their locked engine during a quiescent reset.
// Validated settings precede mutation; no second locked allocation or
// analysis-worker recreation. Not part of the public DLL ABI.
#if defined(LJEQ_APO_RESIDENT_ENGINE)
int32_t ljeq_reset_resident(ljeq_engine* e,uint32_t domain,const ljeq_settings_v1* first,const ljeq_settings_v1* second) noexcept {
    if(!e||e->spectrum||e->loudness)return LJEQ_INVALID;
    ljeq::Prepared p{};
    if(domain?(e->channels!=2||!convert_split(e->rate,domain,first,second,p)):!convert(first,e->rate,p))return LJEQ_INVALID;
    if(!e->control.reset(p,e->channels))return LJEQ_INVALID;
    e->meter.~Meter();new(&e->meter) ljeq::Meter{};
    return LJEQ_OK;
}
#endif

int32_t ljeq_configure_dynamic_band(ljeq_engine* e,uint32_t slot,const ljeq_dynamic_band_v1* band){return e&&!e->playback&&band&&e->control.configure_dynamic(slot,*band)?LJEQ_OK:LJEQ_INVALID;}
int32_t ljeq_submit_dynamic_band(ljeq_engine* e,uint32_t slot,const ljeq_dynamic_band_v1* band){
    ljeq::DynamicEq::PreparedBand p{};
    if(!e||e->playback||!band||!ljeq::DynamicEq::prepare(e->rate,slot,*band,p))return LJEQ_INVALID;
    return e->control.submit_dynamic(p)?LJEQ_OK:LJEQ_BUSY;
}
int32_t ljeq_configure_limiter(ljeq_engine* e,uint32_t enabled,double ceiling_db,double release_ms){
    return e&&enabled<=1&&e->control.configure_limiter(enabled!=0,ceiling_db,release_ms)?LJEQ_OK:LJEQ_INVALID;
}
int32_t ljeq_configure_lookahead(ljeq_engine* e,double ceiling_db,double release_ms,double delay_ms){
    return e&&e->control.configure_lookahead(ceiling_db,release_ms,delay_ms)?LJEQ_OK:LJEQ_INVALID;
}
int32_t ljeq_configure_intersample(ljeq_engine* e,double ceiling_db,double release_ms){
    return e&&e->control.configure_intersample(ceiling_db,release_ms)?LJEQ_OK:LJEQ_INVALID;
}
int32_t ljeq_latency_frames(ljeq_engine* e,uint32_t* frames){
    if(!e||!frames)return LJEQ_INVALID;
    *frames=static_cast<uint32_t>(e->control.latency_frames());return LJEQ_OK;
}
int32_t ljeq_enable_latest_control(ljeq_engine* e){
    if(!e||e->playback)return LJEQ_INVALID;
    e->control.enable_latest();
#if defined(LJEQ_APO_RESIDENT_ENGINE)
    // Only the experimental resident APO DLL, never the ordinary shared
    // Studio/cable DSP build. The latest-control call is quiescent.
    e->control.enable_native_adaptive_replay();
#endif
    return LJEQ_OK;
}
int32_t ljeq_submit(ljeq_engine* e,const ljeq_settings_v1* s){
    return ljeq_submit_revision(e,s,0);
}
int32_t ljeq_submit_revision(ljeq_engine* e,const ljeq_settings_v1* s,uint64_t revision){
    ljeq::Prepared p{};if(!e||e->playback||!convert(s,e->rate,p))return LJEQ_INVALID;
    p.revision=revision;
    return e->control.submit(p)?LJEQ_OK:LJEQ_BUSY;
}
int32_t ljeq_submit_split(ljeq_engine* e,uint32_t domain,const ljeq_settings_v1* first,const ljeq_settings_v1* second,uint64_t revision){
    if(!e||e->playback||e->channels!=2||(domain!=LJEQ_EQ_LR&&domain!=LJEQ_EQ_MS))return LJEQ_INVALID;
    ljeq::Prepared p{};
    if(!convert_split(e->rate,domain,first,second,p))return LJEQ_INVALID;
    p.revision=revision;
    return e->control.submit(p)?LJEQ_OK:LJEQ_BUSY;
}
int32_t ljeq_processed_revision(ljeq_engine* e,uint64_t* revision){
    if(!e||!revision)return LJEQ_INVALID;
    *revision=e->control.processed();return LJEQ_OK;
}
int32_t ljeq_process(ljeq_engine* e,float* samples,uint32_t frames){
    if(!e||!samples||frames>LJEQ_MAX_BLOCK_FRAMES)return LJEQ_INVALID;
    const bool clipped=e->control.process(samples,frames,e->playback);
    e->meter.publish(samples,frames,e->channels,clipped,static_cast<float>(e->control.min_gain()),static_cast<float>(e->control.end_gain()));
    if(e->spectrum)e->spectrum->push({samples,std::size_t(frames)*e->channels},frames);
    if(e->loudness)e->loudness->push({samples,std::size_t(frames)*e->channels},frames);
    return clipped?LJEQ_CLIPPED:LJEQ_OK;
}
int32_t ljeq_meter_read(ljeq_engine* e,ljeq_meter_v1* out,uint32_t bytes){
    if(!e||!out||bytes!=sizeof(*out))return LJEQ_INVALID;
    ljeq::Meter::Snapshot s{};if(!e->meter.snapshot(s))return LJEQ_BUSY;
    *out={s.peak_l,s.peak_r,s.rms_l,s.rms_r,s.correlation,0,s.frames,s.clip_blocks};return LJEQ_OK;
}
int32_t ljeq_meter_read_v2(ljeq_engine* e,ljeq_meter_v2* out,uint32_t bytes){
    if(!e||!out||bytes!=sizeof(*out))return LJEQ_INVALID;
    ljeq::Meter::Snapshot s{};if(!e->meter.snapshot(s))return LJEQ_BUSY;
    *out={{s.peak_l,s.peak_r,s.rms_l,s.rms_r,s.correlation,0,s.frames,s.clip_blocks},s.min_gain,s.end_gain};return LJEQ_OK;
}
int32_t ljeq_configure_peak_meter(ljeq_engine* e,uint32_t enabled){
    if(!e||enabled>1)return LJEQ_INVALID;
    e->meter.configure_peak(enabled!=0);return LJEQ_OK;
}
int32_t ljeq_meter_read_v3(ljeq_engine* e,ljeq_meter_v3* out,uint32_t bytes){
    if(!e||!out||bytes!=sizeof(*out))return LJEQ_INVALID;
    ljeq::Meter::Snapshot s{};if(!e->meter.snapshot(s))return LJEQ_BUSY;
    *out={{{s.peak_l,s.peak_r,s.rms_l,s.rms_r,s.correlation,0,s.frames,s.clip_blocks},s.min_gain,s.end_gain},s.peak_flags,(s.peak_flags&1u)?ljeq::OversampledPeak::delay_frames:0u,s.reconstructed_l,s.reconstructed_r};return LJEQ_OK;
}
int32_t ljeq_configure_spectrum(ljeq_engine* e,uint32_t size){
    if(!e)return LJEQ_INVALID;
    if(!size){e->spectrum.reset();return LJEQ_OK;}
    if(size<1024||size>8192||(size&(size-1)))return LJEQ_INVALID;
    std::unique_ptr<ljeq::SpectrumTap> next(new(std::nothrow) ljeq::SpectrumTap{});
    if(!next)return LJEQ_NO_MEMORY;
    if(!next->configure(e->rate,size,e->channels))return LJEQ_INVALID;
    e->spectrum=std::move(next);return LJEQ_OK;
}
int32_t ljeq_spectrum_poll(ljeq_engine* e,ljeq_spectrum_v1* out,uint32_t bytes){
    if(!e||!e->spectrum||!out||bytes!=sizeof(*out))return LJEQ_INVALID;
    ljeq::SpectrumTap::Result s{};if(!e->spectrum->poll(s))return LJEQ_BUSY;
    out->fft_size=s.spectrum.size;out->rate=s.spectrum.rate;out->bins=s.spectrum.bins;out->reserved=0;
    out->end_frame=s.end_frame;out->dropped_frames=s.dropped;out->gaps=s.gaps;
    std::copy(s.spectrum.left.begin(),s.spectrum.left.end(),out->left);std::copy(s.spectrum.right.begin(),s.spectrum.right.end(),out->right);return LJEQ_OK;
}
int32_t ljeq_spectrum_discard_pending(ljeq_engine* e){
    return e&&e->spectrum&&e->spectrum->discard_pending()?LJEQ_OK:LJEQ_INVALID;
}
int32_t ljeq_configure_loudness(ljeq_engine* e,uint32_t enabled){
    if(!e||enabled>1)return LJEQ_INVALID;
    if(!enabled){e->loudness.reset();return LJEQ_OK;}
    std::unique_ptr<ljeq::LoudnessTap> next(new(std::nothrow) ljeq::LoudnessTap{});
    if(!next)return LJEQ_NO_MEMORY;
    if(!next->configure(e->rate,e->channels))return LJEQ_INVALID;
    e->loudness=std::move(next);return LJEQ_OK;
}
int32_t ljeq_loudness_poll(ljeq_engine* e,ljeq_loudness_v1* out,uint32_t bytes){
    if(!e||!e->loudness||!out||bytes!=sizeof(*out))return LJEQ_INVALID;
    ljeq::LoudnessTap::Result s{};if(!e->loudness->poll(s))return LJEQ_BUSY;
    const uint32_t flags=(s.local.momentary_ready?LJEQ_LOUD_M_READY:0)|(s.local.short_ready?LJEQ_LOUD_S_READY:0)|
        (s.integrated.ready?LJEQ_LOUD_I_READY:0)|(s.range.ready?LJEQ_LOUD_R_READY:0)|(s.range.stable?LJEQ_LOUD_R_60S:0)|
        (s.integrated.overflow||s.range.overflow?LJEQ_LOUD_OVERFLOW:0)|(s.dropped?LJEQ_LOUD_LOSS:0);
    *out={flags,0,s.end_frame,s.dropped,s.gaps,s.local.momentary,s.local.short_term,s.integrated.lufs,s.range.range,s.range.low,s.range.high};return LJEQ_OK;
}
