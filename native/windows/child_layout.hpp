#pragma once
#include <windows.h>

namespace studio_ui {
// Ordinary child controls can skip redundant synchronous moves/repaints.
// Combo boxes must retain their requested dropdown height, which differs
// from the closed-face window rectangle. Keep that path unchanged.
inline bool place_child_pixels(HWND h,int left,int top,int width,int height,bool dropdown=false) noexcept {
    const auto parent=GetParent(h);
    if(parent&&!dropdown){
        RECT current{};
        if(GetWindowRect(h,&current)){
            POINT origin{current.left,current.top};
            if(ScreenToClient(parent,&origin)&&origin.x==left&&origin.y==top&&
               current.right-current.left==width&&current.bottom-current.top==height)return true;
        }
    }
    return MoveWindow(h,left,top,width,height,TRUE)!=FALSE;
}
}
