#pragma once
#include <cstdint>
namespace ljeq {
// WaitForMultipleObjects returns the lowest ready index. Rotate priority
// after a serviced event so a continuously signaled capture cannot starve render.
class StreamEventOrder {
    unsigned first_=0;
public:
    constexpr unsigned first()const noexcept{return first_;}
    constexpr unsigned second()const noexcept{return first_^1u;}
    constexpr unsigned service(unsigned wait_index)noexcept{
        const unsigned endpoint=first_^wait_index;
        first_=endpoint^1u;return endpoint;
    }
};
// Single worker; monotonic milliseconds from the host. A fault is latched
// until the entire route is destroyed and the user explicitly starts again.
enum class StreamFault { none, capture_stalled, render_stalled, excessive_underrun, overflow, device_lost, clock_regressed };
class StreamWatchdog {
    std::uint64_t capture_at,render_at,checked_at,timeout,missing_limit;
    StreamFault fault=StreamFault::none;
public:
    StreamWatchdog(std::uint64_t now,std::uint64_t timeout_ms,std::uint64_t max_missing_frames) noexcept:
        capture_at(now),render_at(now),checked_at(now),timeout(timeout_ms),missing_limit(max_missing_frames){}
    StreamFault status() const noexcept{return fault;}
    void fail(StreamFault reason) noexcept {if(fault==StreamFault::none)fault=reason;}
    StreamFault check(std::uint64_t now,std::uint64_t missing=0,std::uint64_t dropped=0) noexcept {
        if(fault!=StreamFault::none)return fault;
        if(now<checked_at||now<capture_at||now<render_at)fail(StreamFault::clock_regressed);
        else if(dropped)fail(StreamFault::overflow);
        else if(missing>missing_limit)fail(StreamFault::excessive_underrun);
        else if(now-capture_at>=timeout)fail(StreamFault::capture_stalled);
        else if(now-render_at>=timeout)fail(StreamFault::render_stalled);
        checked_at=now;return fault;
    }
    // Only successful nonempty transfers count as progress, including silent PCM.
    void captured(std::uint64_t now,std::uint32_t frames) noexcept {
        if(check(now)==StreamFault::none&&frames)capture_at=now;
    }
    void rendered(std::uint64_t now,std::uint32_t frames) noexcept {
        if(check(now)==StreamFault::none&&frames)render_at=now;
    }
};
}
