#pragma once
#include <algorithm>
namespace ljeq {
struct ConsoleRect {int x,y,w,h;};
struct ConsoleLayout {
    int width,height;
    constexpr bool enabled()const noexcept{return width>=1200&&height>=760;}
    constexpr ConsoleRect navigation()const noexcept{return {20,82,140,height-218};}
    constexpr bool meters()const noexcept{return enabled()&&width>=1440;}
    constexpr int meter_space()const noexcept{return meters()?116:0;}
    constexpr ConsoleRect panel()const noexcept{return {172,82,width-478-meter_space(),height-218};}
    constexpr ConsoleRect inspector()const noexcept{return {width-290-meter_space(),82,270,height-218};}
    constexpr ConsoleRect meter()const noexcept{return meters()?ConsoleRect{width-124,82,104,height-218}:ConsoleRect{};}
    constexpr ConsoleRect bank()const noexcept{const auto p=panel();return {p.x+12,p.y+p.h-106,p.w-24,96};}
    constexpr ConsoleRect fader(unsigned index,unsigned count)const noexcept{
        if(count<5||count>16||index>=count)return {};
        const auto b=bank();const int x=b.x+b.w*int(index)/int(count),next=b.x+b.w*int(index+1)/int(count);
        return {x+2,b.y+3,next-x-4,b.h-26};
    }
    constexpr ConsoleRect value(unsigned index,unsigned count)const noexcept{auto f=fader(index,count);if(!f.w)return {};return {f.x,f.y+f.h,f.w,19};}
    constexpr ConsoleRect footer()const noexcept{return {20,height-126,width-40,106};}
    constexpr ConsoleRect gain()const noexcept{return {28,height-90,280,34};}
    constexpr ConsoleRect status()const noexcept{return {324,height-90,width-356,34};}
};
}
