#pragma once
#include <algorithm>
#include <array>
namespace ljeq {
struct ConsoleRect {int x,y,w,h;};
// Edge-to-edge workspace in logical DIPs. Keep only the narrow internal
// panel dividers and a small inset for controls in the compact header.
inline constexpr int studio_margin=0,studio_panel_gap=2,studio_workspace_top=56,studio_header_inset=8,studio_footer_height=48;
struct ConsoleLayout {
    int width,height;
    constexpr bool enabled()const noexcept{return width>=1200&&height>=760;}
    // Horizontal tool shelf. All eight existing commands stay accessible,
    // while the graph recovers the full width of the former navigation rail.
    constexpr int toolbar_height()const noexcept{return 34;}
    constexpr int content_top()const noexcept{return studio_workspace_top+toolbar_height();}
    constexpr int panel_height()const noexcept{return footer().y-studio_panel_gap-content_top();}
    constexpr ConsoleRect navigation()const noexcept{return {studio_margin,studio_workspace_top,width-2*studio_margin,toolbar_height()};}
    constexpr ConsoleRect navigation_item(unsigned index)const noexcept{
        if(index>=8)return {};
        const auto n=navigation();
        // Natural label widths, with extra separation at workflow boundaries.
        constexpr std::array<int,8> widths{122,76,104,76,132,98,82,98};
        int x=n.x+8;
        for(unsigned i=0;i<index;++i)x+=widths[i]+((i==3||i==5)?16:4);
        return {x,n.y+2,widths[index],30};
    }
    constexpr bool meters()const noexcept{return enabled()&&width>=1440;}
    constexpr int meter_space()const noexcept{return meters()?104+studio_panel_gap:0;}
    constexpr ConsoleRect panel()const noexcept{
        const int x=studio_margin;
        return {x,content_top(),inspector().x-studio_panel_gap-x,panel_height()};
    }
    constexpr ConsoleRect inspector()const noexcept{return {width-studio_margin-270-meter_space(),content_top(),270,panel_height()};}
    constexpr ConsoleRect meter()const noexcept{return meters()?ConsoleRect{width-studio_margin-104,content_top(),104,panel_height()}:ConsoleRect{};}
    constexpr ConsoleRect bank()const noexcept{const auto p=panel();const int h=std::clamp(p.h/3,160,240);return {p.x+12,p.y+p.h-h-10,p.w-24,h};}
    constexpr ConsoleRect fader(unsigned index,unsigned count)const noexcept{
        if(count<5||count>16||index>=count)return {};
        const auto b=bank();const int x=b.x+b.w*int(index)/int(count),next=b.x+b.w*int(index+1)/int(count);
        return {x+2,b.y+3,next-x-4,b.h-42};
    }
    constexpr ConsoleRect value(unsigned index,unsigned count)const noexcept{auto f=fader(index,count);if(!f.w)return {};return {f.x,f.y+f.h,f.w,35};}
    constexpr ConsoleRect footer()const noexcept{return {studio_margin,height-studio_margin-studio_footer_height,width-2*studio_margin,studio_footer_height};}
    constexpr ConsoleRect gain()const noexcept{const auto f=footer();return {f.x+8,f.y+17,280,26};}
    constexpr ConsoleRect status()const noexcept{const auto f=footer();return {f.x+304,f.y+17,f.w-316,26};}
};
}
