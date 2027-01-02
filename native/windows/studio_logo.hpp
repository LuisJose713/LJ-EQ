#pragma once
#include "design_gfx.hpp"
#include "studio_resources.h"

namespace studio_ui::brand {
// The negative space of the Q traces the response. Same 28-unit outline
// as the shell icon, with both halves tinted by the active Studio theme.
inline constexpr char crest[]=
    "M0 12.8C0.42 5.65 6.35 0 13.6 0C20.75 0 26.67 5.52 27.18 12.56"
    "C16.1 21.55 12.1 2.3 0 12.8Z";
inline constexpr char trough[]=
    "M0.12 15.7C11.35 6.25 15.68 25.35 27.08 15.4"
    "C26.75 18.03 25.69 20.42 24.08 22.35L27.83 27.1Q28.45 28 27.32 28"
    "H22.86L20.49 25.33C18.47 26.53 16.11 27.2 13.6 27.2C6.8 27.2 1.11 22.21 0.12 15.7Z";

inline void mark(gfx::Gfx& g,double x,double y,double size,const DesignTheme& theme){
    g.icon(crest,x,y,size/28.,theme.acc,0,true);
    const auto lower=theme.solid_curve?theme.acc_hi:theme.light?theme.c3:theme.c2;
    g.icon(trough,x,y,size/28.,lower,0,true);
}

inline void app_icon(HDC dc,int x,int y,int size){
    const auto icon=reinterpret_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),
        MAKEINTRESOURCEW(IDI_STUDIO_LOGO),IMAGE_ICON,size,size,LR_SHARED));
    if(icon)DrawIconEx(dc,x,y,icon,size,size,0,nullptr,DI_NORMAL);
}

inline void heading_mark(HDC dc,int y,int size){
    // Reuse the same outline and accent as the editor at the dialog's DPI.
    static thread_local gfx::Gfx painter;
    const RECT rect{0,y,size,y+size};
    if(painter.begin(dc,rect,1.)){
        painter.fill({0.,double(y),double(size),double(size)},design.bg1);
        mark(painter,0,y,size,design);
        if(painter.end())return;
    }
    app_icon(dc,0,y,size);
}
}
