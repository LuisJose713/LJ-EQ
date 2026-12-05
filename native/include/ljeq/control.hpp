#pragma once
#include <ljeq/engine.hpp>
#include <atomic>
#include <cstdint>

namespace ljeq {
// Single control producer, single audio consumer. No concurrent reset/destruction.
// Full queues reject new snapshots; producer retries outside the audio callback.
class ControlQueue {
    static constexpr std::size_t capacity=8;
    static_assert(std::atomic<std::size_t>::is_always_lock_free);
    std::array<Prepared,capacity> slots{};
    alignas(64) std::atomic<std::size_t> write{0};
    alignas(64) std::atomic<std::size_t> read{0};
public:
    bool push(const Prepared& p) noexcept {
        auto w=write.load(std::memory_order_relaxed),next=(w+1)%capacity;
        if(next==read.load(std::memory_order_acquire))return false;
        slots[w]=p;write.store(next,std::memory_order_release);return true;
    }
    bool pop(Prepared& p) noexcept {
        auto r=read.load(std::memory_order_relaxed);
        if(r==write.load(std::memory_order_acquire))return false;
        p=slots[r];read.store((r+1)%capacity,std::memory_order_release);return true;
    }
};
// Drain only a bounded number of queued updates at each block boundary.
// Use only prepared snapshots at the current sample rate.
class RealtimeControl {
    Engine engine;
    ControlQueue queue;
    Prepared pending{};
    bool has_pending=false;
public:
    bool reset(const Prepared& p,std::size_t channels) noexcept {
        if(!engine.reset(p,channels))return false;
        Prepared unused{};while(queue.pop(unused)){}has_pending=false;return true;
    }
    bool configure_limiter(bool enabled,double ceiling_db,double release_ms) noexcept {return engine.configure_limiter(enabled,ceiling_db,release_ms);}
    bool configure_lookahead(double ceiling,double release,double delay) noexcept {return engine.configure_lookahead(ceiling,release,delay);}
    std::size_t latency_frames() const noexcept {return engine.latency_frames();}
    double min_gain() const noexcept {return engine.min_gain();}
    double end_gain() const noexcept {return engine.end_gain();}
    bool submit(const Prepared& p) noexcept {return queue.push(p);}
    bool process(float* samples,std::size_t frames) noexcept {
        Prepared value{};
        for(std::size_t i=0;i<7&&queue.pop(value);++i){pending=value;has_pending=true;}
        if(has_pending&&!engine.transitioning()){engine.transition(pending);has_pending=false;}
        return engine.process(samples,frames);
    }
};
}
