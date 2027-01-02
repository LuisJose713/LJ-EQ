#pragma once
#include <cstdint>
#include <limits>
namespace ljeq {
// The read-only default-output monitor may retry indefinitely. Unlike an
// audible route, it never resumes an authorization or writes audio settings.
// Bound rapid invalidation/reopen cycles while keeping genuine changes fast.
class MonitorRetry {
    unsigned rapid_=0;
public:
    constexpr unsigned delay_ms(bool failed,bool normal_exit,std::uint64_t elapsed_ms) noexcept {
        if(normal_exit){rapid_=0;return 0;}
        if(elapsed_ms>=3000)rapid_=0;
        const unsigned delay=100u<<rapid_;
        if(rapid_<5)++rapid_;
        const unsigned capped=delay>2000u?2000u:delay;
        return failed&&capped<1000u?1000u:capped;
    }
};
class RecoveryBudget {
    unsigned failures_=0;
    std::uint64_t next_=0;
public:
    static constexpr unsigned max_attempts=4;
    bool allowed(std::uint64_t now)const noexcept{return failures_<max_attempts&&now>=next_;}
    bool exhausted()const noexcept{return failures_>=max_attempts;}
    unsigned failures()const noexcept{return failures_;}
    std::uint64_t wait_ms(std::uint64_t now)const noexcept{return !exhausted()&&next_>now?next_-now:0;}
    void failure(std::uint64_t now)noexcept{
        if(exhausted())return;
        ++failures_;
        const std::uint64_t delay=1000ull<<(failures_-1);
        const auto max=std::numeric_limits<std::uint64_t>::max();
        next_=now>max-delay?max:now+delay;
    }
    void reset()noexcept{failures_=0;next_=0;}
};
}
