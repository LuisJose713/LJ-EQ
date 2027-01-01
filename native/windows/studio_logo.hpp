#pragma once
#include "design_gfx.hpp"
#include "studio_resources.h"

namespace studio_ui::brand {
// 28 x 28 view box. The outer L and J frame the three floating EQ bars.
inline constexpr char monogram[]=
    "M0 9C0 7.895 0.895 7 2 7C3.105 7 4 7.895 4 9V24H10C11.105 24 12 24.895 12 26C12 27.105 11.105 28 10 28H2.5C1 28 0 27 0 25.5Z"
    "M6 13C6 11.895 6.895 11 8 11C9.105 11 10 11.895 10 13V20C10 21.105 9.105 22 8 22C6.895 22 6 21.105 6 20Z"
    "M12 2C12 0.895 12.895 0 14 0C15.105 0 16 0.895 16 2V20C16 21.105 15.105 22 14 22C12.895 22 12 21.105 12 20Z"
    "M18 11C18 9.895 18.895 9 20 9C21.105 9 22 9.895 22 11V20C22 21.105 21.105 22 20 22C18.895 22 18 21.105 18 20Z"
    "M24 9C24 7.895 24.895 7 26 7C27.105 7 28 7.895 28 9V21C28 25.2 25.2 28 21 28H18C16.895 28 16 27.105 16 26C16 24.895 16.895 24 18 24H21C22.9 24 24 22.9 24 21Z";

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
        painter.icon(monogram,0,y,size/28.,design.acc,0,true);
        if(painter.end())return;
    }
    app_icon(dc,0,y,size);
}
}
