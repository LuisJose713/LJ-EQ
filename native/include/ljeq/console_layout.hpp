#pragma once
#include <algorithm>
#include <array>

namespace ljeq {
struct ConsoleRect {int x,y,w,h;};
inline constexpr int studio_margin=0,studio_panel_gap=2,studio_workspace_top=56,studio_header_inset=8,studio_footer_height=52;

// Logical pixels. The analyser and the faders share a single working width.
// The inspector spans the window below them, even when L/R meters are visible.
struct ConsoleLayout {
    int width,height;
    bool show_meters=true;
    constexpr bool enabled()const noexcept{return width>=1100&&height>=650;}
    constexpr int toolbar_height()const noexcept{return 38;}
    constexpr int content_top()const noexcept{return studio_workspace_top+toolbar_height();}
    constexpr ConsoleRect navigation()const noexcept{return {0,studio_workspace_top,width,toolbar_height()};}
    constexpr ConsoleRect navigation_item(unsigned index)const noexcept{
        constexpr std::array<int,8> widths{122,76,104,76,134,96,82,98};
        if(index>=widths.size())return {};
        int x=8;
        for(unsigned i=0;i<index;++i)x+=widths[i]+((i==3||i==5)?16:4);
        return {x,studio_workspace_top+3,widths[index],32};
    }
    constexpr ConsoleRect bypass()const noexcept{return {width-132,studio_workspace_top+4,116,30};}
    constexpr ConsoleRect history(unsigned index)const noexcept{
        // Compare already has its own navigation command. Keep Save A nearby.
        if(index==3)return {bypass().x-102,studio_workspace_top+4,94,30};
        if(width<1280||index>1)return {};
        return {bypass().x-102-(2-int(index))*88,studio_workspace_top+4,82,30};
    }
    constexpr ConsoleRect footer()const noexcept{return {0,height-studio_footer_height,width,studio_footer_height};}
    constexpr ConsoleRect gain()const noexcept{return {16,footer().y+18,std::clamp(width/5,214,350),28};}
    constexpr ConsoleRect preamp()const noexcept{return {gain().x+gain().w+12,footer().y+15,94,26};}
    constexpr ConsoleRect status()const noexcept{
        const int x=preamp().x+preamp().w+36;
        return {x,footer().y+19,width-x-16,26};
    }
    constexpr ConsoleRect inspector()const noexcept{
        const int h=height>=850?106:94;
        return {0,footer().y-studio_panel_gap-h,width,h};
    }
    constexpr int panel_height()const noexcept{return inspector().y-studio_panel_gap-content_top();}
    constexpr bool meters()const noexcept{return enabled()&&show_meters&&width>=1200;}
    constexpr ConsoleRect meter()const noexcept{
        return meters()?ConsoleRect{width-122,content_top(),122,panel_height()}:ConsoleRect{};
    }
    constexpr ConsoleRect panel()const noexcept{
        return {0,content_top(),width-(meters()?meter().w+studio_panel_gap:0),panel_height()};
    }
    constexpr ConsoleRect bank()const noexcept{
        const auto p=panel();
        const int h=std::min(p.h*49/100,520);
        return {0,p.y+p.h-h,p.w,h};
    }
    constexpr ConsoleRect lane(unsigned index,unsigned count)const noexcept{
        if(count<5||count>16||index>=count)return {};
        const auto b=bank();
        const int span=b.w-56;
        const int x=44+span*int(index)/int(count),next=44+span*int(index+1)/int(count);
        return {x,b.y,next-x,b.h};
    }
    constexpr ConsoleRect frequency(unsigned index,unsigned count)const noexcept{
        const auto r=lane(index,count);
        return r.w?ConsoleRect{r.x+2,r.y+3,r.w-4,28}:ConsoleRect{};
    }
    constexpr ConsoleRect fader(unsigned index,unsigned count)const noexcept{
        const auto r=lane(index,count);
        return r.w?ConsoleRect{r.x+2,r.y+32,r.w-4,r.h-62}:ConsoleRect{};
    }
    constexpr ConsoleRect value(unsigned index,unsigned count)const noexcept{
        const auto r=lane(index,count);
        return r.w?ConsoleRect{r.x+2,r.y+r.h-29,r.w-4,26}:ConsoleRect{};
    }
    // Filter identity, then three dial + numeric pairs, then three command pairs.
    constexpr int commands_x()const noexcept{return width-16-3*std::clamp(width/10,110,152)-16;}
    constexpr int filter_width()const noexcept{return std::clamp(width/7,156,236);}
    constexpr ConsoleRect filter()const noexcept{return {16,inspector().y+inspector().h/2-1,filter_width(),30};}
    constexpr ConsoleRect parameter(unsigned i)const noexcept{
        if(i>2)return {};
        const int left=filter().x+filter_width()+16,span=commands_x()-left-12;
        const int x=left+span*int(i)/3;
        return {x,inspector().y,left+span*int(i+1)/3-x,inspector().h};
    }
    constexpr ConsoleRect dial(unsigned i)const noexcept{
        const auto p=parameter(i);
        const int size=std::min(p.h-14,64);
        return p.w?ConsoleRect{p.x+6,p.y+(p.h-size)/2,size,size}:ConsoleRect{};
    }
    constexpr ConsoleRect field(unsigned i)const noexcept{
        const auto p=parameter(i);
        const int x=dial(i).x+dial(i).w+5;
        return p.w?ConsoleRect{x,p.y+p.h/2,std::min(p.x+p.w-x-12,174),26}:ConsoleRect{};
    }
    constexpr ConsoleRect command(unsigned i)const noexcept{
        if(i>=6)return {};
        const int w=std::clamp(width/10,110,152);
        return {commands_x()+int(i%3)*(w+8),inspector().y+inspector().h/2-34+int(i/3)*38,w,30};
    }
};
}
