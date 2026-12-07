#pragma once
#include <algorithm>
namespace ljeq {
struct ConsoleRect {int x,y,w,h;};
struct ConsoleLayout {
    int width,height;
    constexpr bool enabled()const noexcept{return width>=1200&&height>=760;}
    constexpr ConsoleRect navigation()const noexcept{return {20,82,140,height-218};}
    constexpr ConsoleRect panel()const noexcept{return {172,82,width-478,height-218};}
    constexpr ConsoleRect inspector()const noexcept{return {width-290,82,270,height-218};}
    constexpr ConsoleRect bank()const noexcept{const auto p=panel();return {p.x+12,p.y+p.h-106,p.w-24,96};}
    constexpr ConsoleRect fader(unsigned index,unsigned count)const noexcept{
        if(count<5||count>16||index>=count)return {};
        const auto b=bank();const int x=b.x+b.w*int(index)/int(count),next=b.x+b.w*int(index+1)/int(count);
        return {x+2,b.y+3,next-x-4,b.h-26};
    }
    constexpr ConsoleRect value(unsigned index,unsigned count)const noexcept{auto f=fader(index,count);if(!f.w)return {};return {f.x,f.y+f.h,f.w,19};}
    constexpr ConsoleRect gain()const noexcept{return {20,height-126,280,34};}
};
}
