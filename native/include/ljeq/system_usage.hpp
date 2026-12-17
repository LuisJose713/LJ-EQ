#pragma once
#include <cstdint>
namespace ljeq {
struct SystemCpuTimes {std::uint64_t idle=0,kernel=0,user=0;};
// Windows kernel time includes idle time. Reject resets, invalid samples
// and zero deltas instead of reporting a fabricated 0% reading.
inline int system_cpu_percent(SystemCpuTimes before,SystemCpuTimes after) noexcept {
    if(after.idle<before.idle||after.kernel<before.kernel||after.user<before.user)return -1;
    const auto idle=after.idle-before.idle,kernel=after.kernel-before.kernel,user=after.user-before.user;
    if(idle>kernel)return -1;
    const double total=double(kernel)+double(user);
    if(total<=0)return -1;
    return int(100.0*(double(kernel-idle)+double(user))/total+0.5);
}
}
