#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace ljeq {
struct RoomMix {
    unsigned front{},rear{},room{};
    bool operator==(const RoomMix&)const=default;
    bool valid()const noexcept{return front<=100&&rear<=100&&room<=100;}
};
// Single UI producer and a single render consumer. A whole block sees one mix.
class RoomControl {
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::atomic<unsigned> word{0};
public:
    bool publish(RoomMix v) noexcept {
        if(!v.valid())return false;
        word.store(v.front|(v.rear<<8)|(v.room<<16),std::memory_order_relaxed);
        return true;
    }
    RoomMix read()const noexcept {
        const auto w=word.load(std::memory_order_relaxed);
        return {w&255,(w>>8)&255,w>>16};
    }
};
// Stereo headphone rendering. The difference signal supplies virtual
// surrounds, not discrete channel data. Delay taps are in seconds.
class SpatialRoom {
    static constexpr unsigned capacity=8192;
    static_assert(capacity>192000*.037);
    struct Pair {double l,r;};
    std::array<Pair,capacity> line{};
    unsigned cursor=0,filled=0;
    unsigned ear,near_rear,far_rear,wall1,wall2,wall3;
    double shadow,step,front=0,rear=0,room=0;
    Pair filtered{};
    Pair tap(unsigned delay)const noexcept {
        return delay>filled?Pair{}:line[(cursor+capacity-delay)%capacity];
    }
    void ramp(double& gain,unsigned percent)const noexcept {
        const double target=percent*.01;
        gain+=std::clamp(target-gain,-step,step);
        if(std::abs(target-gain)<1.e-12)gain=target;
    }
public:
    explicit SpatialRoom(unsigned rate) noexcept {
        rate=std::clamp(rate,44100u,192000u);
        const auto samples=[rate](double ms){return unsigned(ms*.001*rate+.5);};
        ear=samples(.32);near_rear=samples(8.5);far_rear=samples(9.08);
        wall1=samples(13.7);wall2=samples(22.3);wall3=samples(36.6);
        shadow=1.-std::exp(-2.*std::numbers::pi*1650./rate);
        step=1./samples(20);
    }
    void reset() noexcept {
        filled=cursor=0;front=rear=room=0;filtered={};
    }
    void process(float* pcm,std::size_t frames,RoomMix target) noexcept {
        if(!pcm||!target.valid())return;
        if(target==RoomMix{}&&front==0&&rear==0&&room==0)return;
        for(std::size_t n=0;n<frames;++n,pcm+=2){
            ramp(front,target.front);ramp(rear,target.rear);ramp(room,target.room);
            if(front==0&&rear==0&&room==0){reset();return;}
            const double l=std::isfinite(pcm[0])?pcm[0]:0.,r=std::isfinite(pcm[1])?pcm[1]:0.;
            const auto cross=tap(ear),a=tap(near_rear),b=tap(far_rear);
            const auto x=tap(wall1),y=tap(wall2),z=tap(wall3);
            line[cursor]={l,r};cursor=(cursor+1)%capacity;filled=std::min(capacity,filled+1);
            filtered.l+=shadow*(cross.l-filtered.l);
            filtered.r+=shadow*(cross.r-filtered.r);
            if(std::abs(filtered.l)<1.e-25)filtered.l=0;
            if(std::abs(filtered.r)<1.e-25)filtered.r=0;
            // Contralateral shadow, delayed side pair and early reflections.
            // Feed-forward only. Normalize by the worst-case absolute tap sum.
            const double side=rear*(.16*(a.l-a.r)-.06*(b.l-b.r));
            const double norm=1./(1.+.32*front+.44*rear+.36*room);
            pcm[0]=float(norm*(l+.32*front*filtered.r+side+room*(.17*x.r+.12*y.l+.07*z.r)));
            pcm[1]=float(norm*(r+.32*front*filtered.l-side+room*(.17*x.l+.12*y.r+.07*z.l)));
        }
    }
};
}
