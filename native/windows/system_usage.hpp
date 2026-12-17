#pragma once
#include <windows.h>
#include <ljeq/system_usage.hpp>
namespace studio_ui {
struct SystemUsage {
    int battery=-1,ac=-1,cpu=-1,ram=-1; // battery -2 means no battery
    bool operator==(const SystemUsage&)const noexcept=default;
};
class SystemUsageSampler {
    ljeq::SystemCpuTimes previous{};
    bool have_cpu=false;
    static std::uint64_t ticks(const FILETIME& t)noexcept {
        return (std::uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;
    }
public:
    void reset()noexcept{have_cpu=false;}
    SystemUsage sample()noexcept{
        SystemUsage result{};
        SYSTEM_POWER_STATUS power{};
        if(GetSystemPowerStatus(&power)){
            if(power.BatteryFlag!=255){
                if(power.BatteryFlag&128)result.battery=-2;
                else if(power.BatteryLifePercent<=100)result.battery=power.BatteryLifePercent;
            }
            if(power.ACLineStatus<=1)result.ac=power.ACLineStatus;
        }
        MEMORYSTATUSEX mem{};mem.dwLength=sizeof(mem);
        if(GlobalMemoryStatusEx(&mem)&&mem.dwMemoryLoad<=100)result.ram=int(mem.dwMemoryLoad);
        FILETIME idle{},kernel{},user{};
        if(GetSystemTimes(&idle,&kernel,&user)){
            const ljeq::SystemCpuTimes now{ticks(idle),ticks(kernel),ticks(user)};
            if(have_cpu)result.cpu=ljeq::system_cpu_percent(previous,now);
            previous=now;have_cpu=true;
        }else have_cpu=false;
        return result;
    }
};
}
