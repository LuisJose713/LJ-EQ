#pragma once
#include <cstdint>
#include <limits>
namespace ljeq {
class RecoveryBudget {
    unsigned failures_=0;
    std::uint64_t next_=0;
public:
    static constexpr unsigned max_attempts=4;
    bool allowed(std::uint64_t now)const noexcept{return failures_<max_attempts&&now>=next_;}
    bool exhausted()const noexcept{return failures_>=max_attempts;}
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
