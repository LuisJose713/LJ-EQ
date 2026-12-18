#pragma once
#include <windows.h>

namespace studio_ui {
// Test the child's own visibility bit, not IsWindowVisible: the parent
// may be hidden during initial layout or minimized.
inline void show_child_if_changed(HWND h,bool visible) noexcept {
    if(h&&((GetWindowLongPtrW(h,GWL_STYLE)&WS_VISIBLE)!=0)!=visible)
        ShowWindow(h,visible?SW_SHOWNA:SW_HIDE);
}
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
    // MoveWindow(TRUE) calls UpdateWindow on each child mid-layout. Leave
    // the dirty regions queued until the parent has positioned all siblings.
    // Discard old pixels when a control changes size or position.
    return SetWindowPos(h,nullptr,left,top,width,height,
                        SWP_NOZORDER|SWP_NOACTIVATE|SWP_DEFERERASE|SWP_NOCOPYBITS)!=FALSE;
}
}
