#pragma once
#include <windows.h>
#include <array>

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
inline bool child_at_pixels(HWND h,int left,int top,int width,int height,bool dropdown) noexcept {
    const auto parent=GetParent(h);
    if(parent&&!dropdown){
        RECT current{};
        if(GetWindowRect(h,&current)){
            POINT origin{current.left,current.top};
            if(ScreenToClient(parent,&origin)&&origin.x==left&&origin.y==top&&
               current.right-current.left==width&&current.bottom-current.top==height)return true;
        }
    }
    return false;
}
inline constexpr UINT move_child_flags=SWP_NOZORDER|SWP_NOACTIVATE|SWP_DEFERERASE|SWP_NOCOPYBITS;
inline bool place_child_pixels(HWND h,int left,int top,int width,int height,bool dropdown=false) noexcept {
    if(child_at_pixels(h,left,top,width,height,dropdown))return true;
    // MoveWindow(TRUE) calls UpdateWindow on each child mid-layout. Leave
    // the dirty regions queued until the parent has positioned all siblings.
    // Discard old pixels when a control changes size or position.
    return SetWindowPos(h,nullptr,left,top,width,height,move_child_flags)!=FALSE;
}

// One frame of sibling moves. Keep the requested rectangles until Windows
// commits the batch: a failed DeferWindowPos invalidates the entire HDWP.
class ChildLayoutBatch {
    struct Move { HWND h; int x,y,w,height; };
    std::array<Move,96> moves;
    unsigned count=0;
public:
    void add(HWND h,int x,int y,int w,int height,bool dropdown=false) noexcept {
        if(!h||child_at_pixels(h,x,y,w,height,dropdown))return;
        if(count==moves.size())apply();
        moves[count++]={h,x,y,w,height};
    }
    void apply() noexcept {
        if(!count)return;
        const auto n=count;
        count=0;
        auto batch=BeginDeferWindowPos(static_cast<int>(n));
        for(unsigned i=0;batch&&i<n;++i){
            const auto& m=moves[i];
            batch=DeferWindowPos(batch,m.h,nullptr,m.x,m.y,m.w,m.height,move_child_flags|SWP_NOREDRAW);
        }
        const bool placed=batch&&EndDeferWindowPos(batch);
        for(unsigned i=0;i<n;++i){
            const auto& m=moves[i];
            if(!placed)SetWindowPos(m.h,nullptr,m.x,m.y,m.w,m.height,move_child_flags);
            // Do not erase the last good frame between the move and WM_PAINT.
            InvalidateRect(m.h,nullptr,FALSE);
        }
        // SWP_NOREDRAW also suppresses damage to the exposed parent surface.
        if(auto parent=GetParent(moves[0].h))InvalidateRect(parent,nullptr,FALSE);
    }
};
}
