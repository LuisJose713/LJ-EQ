#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <algorithm>

namespace ljeq {
// SPSC interleaved float PCM bridge. Capacity is in frames, not samples.
// One producer and one consumer. No reset or destruction while active.
// Overflow drops newest input frames; underrun renders zero, never stale data.
template<std::size_t Capacity, std::size_t Channels=2>
class AudioFifo {
    static_assert(Capacity>=2 && (Capacity&(Capacity-1))==0);
    static_assert(Channels==1||Channels==2);
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    std::array<float,Capacity*Channels> data{};
    alignas(64) std::atomic<std::uint64_t> write{0};
    alignas(64) std::atomic<std::uint64_t> read{0};
    alignas(64) std::atomic<std::uint64_t> dropped{0},missing{0};
public:
    struct Stats { std::uint64_t dropped_frames, missing_frames; };
    std::size_t push(const float* input,std::size_t frames) noexcept {
        if(!input||!frames)return 0;
        const auto w=write.load(std::memory_order_relaxed),r=read.load(std::memory_order_acquire);
        const auto n=std::min(frames,Capacity-static_cast<std::size_t>(w-r));
        // At most two contiguous copies, avoiding ring-mask arithmetic for each frame.
        const auto offset=static_cast<std::size_t>(w)&(Capacity-1);
        const auto first=std::min(n,Capacity-offset);
        if(first)std::copy_n(input,first*Channels,data.data()+offset*Channels);
        if(n>first)std::copy_n(input+first*Channels,(n-first)*Channels,data.data());
        write.store(w+n,std::memory_order_release);
        if(n<frames)dropped.fetch_add(frames-n,std::memory_order_relaxed);
        return n;
    }
    std::size_t render(float* output,std::size_t frames) noexcept {
        if(!output||!frames)return 0;
        const auto r=read.load(std::memory_order_relaxed),w=write.load(std::memory_order_acquire);
        const auto n=std::min(frames,static_cast<std::size_t>(w-r));
        const auto offset=static_cast<std::size_t>(r)&(Capacity-1);
        const auto first=std::min(n,Capacity-offset);
        if(first)std::copy_n(data.data()+offset*Channels,first*Channels,output);
        if(n>first)std::copy_n(data.data(),(n-first)*Channels,output+first*Channels);
        read.store(r+n,std::memory_order_release);
        if(n<frames)std::fill_n(output+n*Channels,(frames-n)*Channels,0.f);
        if(n<frames)missing.fetch_add(frames-n,std::memory_order_relaxed);
        return n;
    }
    Stats stats() const noexcept {return {dropped.load(std::memory_order_relaxed),missing.load(std::memory_order_relaxed)};}
};
}
