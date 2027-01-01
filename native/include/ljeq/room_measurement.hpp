#pragma once
#include <ljeq/editor_model.hpp>
#include <ljeq/spectrum.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace ljeq {
// Relative response, not an SPL measurement. A capture thread keeps half-second
// band powers only. The source signal is whatever is already playing.
inline constexpr std::array<double,15> room_centres{
    80,100,125,160,200,250,315,400,500,630,800,1000,1250,1600,2000};
inline constexpr unsigned room_seconds=8,room_epochs=room_seconds*2;
struct RoomPowers {
    std::array<std::array<double,room_centres.size()>,room_epochs> power{};
    std::array<unsigned,room_epochs> windows{};
    bool clipped=false;
};
class RoomAnalyzer {
    Spectrum fft;
    Spectrum::Frame frame{};
    std::array<float,Spectrum::max_size*2> block{};
    unsigned rate=0,channels=0,used=0,frames=0;
    RoomPowers data{};
    bool analyze() noexcept {
        constexpr unsigned n=Spectrum::max_size;
        if(!fft.analyze(std::span(block).first(n*channels),channels,frame))return false;
        const unsigned epoch=unsigned((uint64_t(frames-n/2)*2)/rate);
        if(epoch>=room_epochs)return false;
        auto& dest=data.power[epoch];
        ++data.windows[epoch];
        constexpr double half_width=1.122462048309373; // 2^(1/6)
        const double step=double(rate)/n;
        for(unsigned b=0;b<dest.size();++b){
            const double lo=room_centres[b]/half_width/step,hi=room_centres[b]*half_width/step;
            for(unsigned k=unsigned(lo);k<=std::ceil(hi);++k){
                const double weight=std::min(hi,k+.5)-std::max(lo,k-.5);
                if(weight<=0)continue;
                const double l=frame.left[k],r=frame.right[k];
                dest[b]+=weight*(l*l+r*r)/3.; // Hann bandwidth 1.5 bins, mean stereo power
            }
        }
        return true;
    }
public:
    bool start(unsigned hz,unsigned count) noexcept {
        if((count!=1&&count!=2)||!fft.configure(hz,Spectrum::max_size))return false;
        rate=hz;channels=count;data={};used=frames=0;return true;
    }
    bool done() const noexcept {return rate&&frames>=rate*room_seconds;}
    bool push(std::span<const float> pcm) noexcept {
        if(!rate||pcm.size()%channels)return false;
        while(!pcm.empty()&&!done()){
            const auto take=std::min({unsigned(pcm.size()/channels),Spectrum::max_size-used,rate*room_seconds-frames});
            const auto inputs=pcm.first(take*channels);
            for(float v:inputs){
                if(!std::isfinite(v))return false;
                if(std::abs(v)>=.999f)data.clipped=true;
            }
            std::copy(inputs.begin(),inputs.end(),block.begin()+used*channels);
            used+=take;frames+=take;pcm=pcm.subspan(inputs.size());
            if(used==Spectrum::max_size){
                if(!analyze())return false;
                used=0;
            }
        }
        return true;
    }
    const RoomPowers& powers() const noexcept {return data;}
};

struct RoomCorrection {
    ljeq_settings_v1 settings{};
    std::array<ljeq_band_v1,3> cuts{};
    unsigned count=0;
};
enum class RoomResult { ok, incompatible, clipped, weak, balanced, no_slots, capture_failed };
namespace room_detail {
inline double median(std::array<double,room_epochs> v,unsigned n) noexcept {
    std::sort(v.begin(),v.begin()+n);
    return .5*(v[(n-1)/2]+v[n/2]);
}
// Match envelope changes in the same frequency range, not overall volume.
// Reject steady background noise, low SNR, dropouts and unrelated audio.
inline bool relative_gain(const RoomPowers& source,const RoomPowers& mic,unsigned band,double& gain) noexcept {
    std::array<double,room_epochs> delta{};
    unsigned n=0;
    double x=0,y=0,xx=0,yy=0,xy=0;
    for(unsigned k=0;k<room_epochs;++k){
        if(!source.windows[k]||!mic.windows[k])continue;
        const double p=source.power[k][band]/source.windows[k],q=mic.power[k][band]/mic.windows[k];
        if(!(p>1e-7&&q>1e-8&&std::isfinite(p)&&std::isfinite(q)))continue;
        const double a=10*std::log10(p),b=10*std::log10(q);
        x+=a;y+=b;xx+=a*a;yy+=b*b;xy+=a*b;
        delta[n++]=b-a;
    }
    if(n<12)return false;
    const double vx=xx-x*x/n,vy=yy-y*y/n;
    if(vx<n||vy<n||(xy-x*y/n)<.72*std::sqrt(vx*vy))return false;
    gain=median(delta,n);
    for(unsigned i=0;i<n;++i)delta[i]=std::abs(delta[i]-gain);
    return median(delta,n)<=2.;
}
}

inline bool room_supported(const ljeq_settings_v1& current,unsigned rate) noexcept {
    Prepared valid{};
    return !current.bypass&&current.mode==LJEQ_STEREO&&current.width==100&&!current.balance&&
        EditorModel::coefficients(current,rate,valid);
}

// The middle octave range establishes a relative reference. Only cut stable
// excess bass. Never invert a null, touch a muted filter or raise the preamp.
inline RoomResult room_correction(const RoomPowers& source,const RoomPowers& mic,
        const ljeq_settings_v1& current,unsigned rate,RoomCorrection& out) noexcept {
    if(!room_supported(current,rate))return RoomResult::incompatible;
    if(source.clipped||mic.clipped)return RoomResult::clipped;
    std::array<double,room_epochs> reference{};
    std::array<double,8> bass{};bass.fill(-1000);
    unsigned lows=0,mids=0;
    for(unsigned i=0;i<room_centres.size();++i){
        double gain=0;
        if(!room_detail::relative_gain(source,mic,i,gain))continue;
        if(i<bass.size()){bass[i]=gain;++lows;}
        else reference[mids++]=gain;
    }
    if(lows<4||mids<4)return RoomResult::weak;
    const double centre=room_detail::median(reference,mids);
    RoomCorrection candidate{};candidate.settings=current;
    auto& s=candidate.settings;
    while(candidate.count<candidate.cuts.size()){
        auto peak=std::max_element(bass.begin(),bass.end());
        const double db=*peak-centre;
        if(db<3.)break;
        const auto index=static_cast<unsigned>(peak-bass.begin());
        const double hz=room_centres[index];
        const double cut=-std::min(3.,std::round((db-1.)*5.)/10.);
        unsigned slot=s.count;
        for(unsigned k=0;k<s.count;++k){
            const auto& b=s.bands[k];
            if(!b.enabled||fixed_gain(b.kind)||b.gain_db!=0)continue;
            if(slot==s.count||std::abs(std::log(b.hz/hz))<std::abs(std::log(s.bands[slot].hz/hz)))slot=k;
        }
        if(slot==s.count){
            if(s.count==LJEQ_MAX_BANDS){
                if(!candidate.count)return RoomResult::no_slots;
                break;
            }
            ++s.count;
        }
        s.bands[slot]=candidate.cuts[candidate.count++]={hz,cut,2.8,.85,LJEQ_BELL,1};
        *peak=-1000;
        if(index)bass[index-1]=-1000;
        if(index+1<bass.size())bass[index+1]=-1000;
    }
    if(!candidate.count)return RoomResult::balanced;
    std::sort(s.bands,s.bands+s.count,[](auto a,auto b){return a.hz<b.hz;});
    if(!room_supported(s,rate))return RoomResult::incompatible;
    out=candidate;return RoomResult::ok;
}
}
