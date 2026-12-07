#pragma once
#include <ljeq/audio_fifo.hpp>
#include <span>
namespace ljeq::macos {
// Same-clock, preallocated SPSC handoff of already processed Float32 PCM.
// Producer = capture callback; consumer = render callback. No I/O or locks.
// Faults latch until both callbacks stop and a fresh route is constructed.
// Not a resampler: independent physical clocks need a separate drift solution.
enum class RenderFault : std::uint32_t { none, invalid_buffer, overflow, underrun, device_lost, dsp_failure };
template<std::size_t Capacity=16384,std::size_t Channels=2,std::size_t Prime=512,std::size_t MaxBlock=8192>
class RenderBridge {
    static_assert(Prime>0&&Prime<=Capacity&&MaxBlock>0&&MaxBlock<=Capacity);
    static_assert(std::atomic<RenderFault>::is_always_lock_free);
    AudioFifo<Capacity,Channels> fifo;
    std::atomic<RenderFault> fault_{RenderFault::none};
    std::atomic<bool> primed{false};
    std::size_t startup=0; // producer only; saturated at Prime
    void fail(RenderFault f) noexcept {
        auto expected=RenderFault::none;
        fault_.compare_exchange_strong(expected,f,std::memory_order_acq_rel);
    }
public:
    RenderFault fault() const noexcept {return fault_.load(std::memory_order_acquire);}
    bool ready() const noexcept {return fault()==RenderFault::none&&primed.load(std::memory_order_acquire);}
    void device_lost() noexcept {fail(RenderFault::device_lost);}
    void invalid_buffer() noexcept {fail(RenderFault::invalid_buffer);}
    void dsp_failed() noexcept {fail(RenderFault::dsp_failure);}
    bool push(std::span<const float> pcm,std::size_t frames) noexcept {
        if(fault()!=RenderFault::none)return false;
        if(frames>MaxBlock||frames>pcm.size()/Channels){fail(RenderFault::invalid_buffer);return false;}
        if(!frames)return true;
        if(fifo.push(pcm.data(),frames)!=frames){fail(RenderFault::overflow);return false;}
        if(startup<Prime){startup+=std::min(frames,Prime-startup);if(startup==Prime)primed.store(true,std::memory_order_release);}
        return fault()==RenderFault::none;
    }
    // Returns true only for a complete fresh block; otherwise zeroes the
    // valid output extent, including startup and terminal fault conditions.
    bool render(std::span<float> pcm,std::size_t frames) noexcept {
        if(frames>MaxBlock||frames>pcm.size()/Channels){fail(RenderFault::invalid_buffer);std::fill(pcm.begin(),pcm.end(),0.f);return false;}
        if(!frames)return ready();
        const auto out=pcm.first(frames*Channels);
        if(!ready()){std::fill(out.begin(),out.end(),0.f);return false;}
        if(fifo.render(out.data(),frames)!=frames)fail(RenderFault::underrun);
        if(fault()!=RenderFault::none){std::fill(out.begin(),out.end(),0.f);return false;}
        return true;
    }
    auto stats() const noexcept {return fifo.stats();}
};
}
