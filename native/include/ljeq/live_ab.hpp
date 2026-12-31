#pragma once
#include <ljeq/ab_profile_level.hpp>
#include <ljeq/loudness.hpp>
#include <ljeq/tone_controls.hpp>
#include <atomic>
#include <memory>

namespace ljeq {
// Measure both protected curves on the SAME captured PCM. No playback, file
// storage or extra latency in the output path. One producer (capture), one
// consumer (editor). Freeze the result instead of riding gain during a song.
class LiveAB {
    struct Side {
        Engine bank;
        Loudness level;
        bool prepare(const ljeq_settings_v1& s,unsigned hz){
            Prepared p{};
            if(!EditorModel::coefficients(s,hz,p)||s.bypass||!AdvancedProfileCodec::neutral(s))return false;
            p.gain*=std::pow(10.,-playback_attenuation(s,nullptr,hz)/20.);
            return level.configure(hz,2)&&bank.reset(p,2);
        }
        bool process(std::span<const float> pcm) noexcept {
            std::array<float,512> copy;
            while(!pcm.empty()){
                const auto n=std::min(copy.size(),pcm.size());
                std::copy_n(pcm.begin(),n,copy.begin());
                if(bank.process(copy.data(),n/2)||!level.push(std::span(copy).first(n)))return false;
                pcm=pcm.subspan(n);
            }
            return true;
        }
    };
    struct Banks {Side left,right;};
    std::unique_ptr<Banks> banks=std::make_unique<Banks>();
    const unsigned rate;
    const ljeq_settings_v1 a,b;
    unsigned frames=0;
    ABLevel result{};
    std::atomic<bool> ready{false};
public:
    LiveAB(unsigned hz,const ljeq_settings_v1& first,const ljeq_settings_v1& second):rate(hz),a(first),b(second){}
    static std::shared_ptr<LiveAB> start(unsigned hz,const ljeq_settings_v1& a,const ljeq_settings_v1& b){
        auto pair=std::make_shared<LiveAB>(hz,a,b);
        if(!pair->banks->left.prepare(a,hz)||!pair->banks->right.prepare(b,hz))return {};
        return pair;
    }
    bool matches(unsigned hz,const ljeq_settings_v1& first,const ljeq_settings_v1& second)const noexcept{
        return rate==hz&&same_curve(a,first)&&same_curve(b,second);
    }
    bool read(ABLevel& value)const noexcept{
        if(!ready.load(std::memory_order_acquire))return false;
        value=result;return true;
    }
    void push(std::span<const float> pcm,unsigned hz,bool gap=false) noexcept {
        if(ready.load(std::memory_order_relaxed)||hz!=rate||pcm.empty()||pcm.size()%2)return;
        auto& left=banks->left;
        auto& right=banks->right;
        if(gap){frames=0;left.level.reset();right.level.reset();}
        if(!frames&&std::none_of(pcm.begin(),pcm.end(),[](float x){return x!=0;}))return;
        if(!left.process(pcm)||!right.process(pcm)){
            frames=0;left.level.reset();right.level.reset();return;
        }
        frames+=static_cast<unsigned>(pcm.size()/2);
        if(frames<3*rate)return;
        const auto x=left.level.read_integrated(),y=right.level.read_integrated();
        if(x.ready&&y.ready&&x.accepted>=12&&y.accepted>=12&&std::isfinite(x.lufs)&&std::isfinite(y.lufs)){
            result.a_db=x.lufs;result.b_db=y.lufs;
            banks.reset(); // Only the two settings and two frozen levels are needed now.
            ready.store(true,std::memory_order_release);
        }else{
            frames=0;left.level.reset();right.level.reset();
        }
    }
};
}
