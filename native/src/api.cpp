#include <ljeq/api.h>
#include <ljeq/control.hpp>
#include <new>

struct ljeq_engine {
    ljeq::RealtimeControl control;
    uint32_t rate;
};
namespace {
bool convert(const ljeq_settings_v1* s,uint32_t rate,ljeq::Prepared& prepared) noexcept {
    if(!s||s->abi_version!=LJEQ_ABI_VERSION||s->struct_size!=sizeof(*s)||s->reserved||s->count<5||s->count>LJEQ_MAX_BANDS||s->bypass>1||s->mode>LJEQ_SWAP||s->width>150||s->balance < -100||s->balance>100)return false;
    ljeq::Settings v{};v.count=s->count;v.bypass=s->bypass!=0;v.preamp=s->preamp_db;
    v.stereo={static_cast<ljeq::Channels>(s->mode),s->balance,static_cast<int>(s->width)};
    for(uint32_t i=0;i<s->count;++i){const auto& b=s->bands[i];if(b.kind>LJEQ_HIGH||b.enabled>1)return false;v.bands[i]={static_cast<ljeq::Kind>(b.kind),b.hz,b.gain_db,b.q,b.slope,b.enabled!=0};}
    return ljeq::prepare(v,rate,prepared);
}
}
uint32_t ljeq_abi_version(void){return LJEQ_ABI_VERSION;}
int32_t ljeq_defaults(ljeq_settings_v1* s,uint32_t bytes){
    if(!s||bytes!=sizeof(*s))return LJEQ_INVALID;
    *s={};s->abi_version=LJEQ_ABI_VERSION;s->struct_size=sizeof(*s);s->count=8;s->width=100;
    constexpr double hz[]={40,100,250,630,1600,4000,8000,16000,16000,16000,16000,16000};
    for(uint32_t i=0;i<LJEQ_MAX_BANDS;++i)s->bands[i]={hz[i],0,1,.85,i==0?LJEQ_LOW:i==7?LJEQ_HIGH:LJEQ_BELL,1};
    return LJEQ_OK;
}
int32_t ljeq_create(uint32_t rate,uint32_t channels,const ljeq_settings_v1* s,ljeq_engine** out){
    if(!out)return LJEQ_INVALID;
    *out=nullptr;ljeq::Prepared p{};
    if(channels<1||channels>2||!convert(s,rate,p))return LJEQ_INVALID;
    auto* e=new(std::nothrow) ljeq_engine{};if(!e)return LJEQ_NO_MEMORY;
    e->rate=rate;if(!e->control.reset(p,channels)){delete e;return LJEQ_INVALID;}
    *out=e;return LJEQ_OK;
}
void ljeq_destroy(ljeq_engine* e){delete e;}
int32_t ljeq_submit(ljeq_engine* e,const ljeq_settings_v1* s){
    ljeq::Prepared p{};if(!e||!convert(s,e->rate,p))return LJEQ_INVALID;
    return e->control.submit(p)?LJEQ_OK:LJEQ_BUSY;
}
int32_t ljeq_process(ljeq_engine* e,float* samples,uint32_t frames){
    if(!e||!samples||frames>LJEQ_MAX_BLOCK_FRAMES)return LJEQ_INVALID;
    return e->control.process(samples,frames)?LJEQ_CLIPPED:LJEQ_OK;
}
