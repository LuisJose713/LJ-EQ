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

// Position and reveal each sibling in the same operation. Showing a control
// before its placement can briefly paint its old rectangle after compact mode.
class ChildLayoutBatch {
    struct Move { HWND h; int x,y,w,height; UINT flags; };
    std::array<Move,160> moves;
    unsigned count=0;
    Move* find(HWND h) noexcept {
        for(unsigned i=0;i<count;++i)if(moves[i].h==h)return &moves[i];
        return nullptr;
    }
    Move& insert(HWND h) noexcept {
        if(count==moves.size())apply();
        auto& m=moves[count++];
        m={h,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE};
        return m;
    }
public:
    void visible(HWND h,bool show) noexcept {
        if(!h)return;
        auto* pending=find(h);
        const bool current=(GetWindowLongPtrW(h,GWL_STYLE)&WS_VISIBLE)!=0;
        if(current==show&&!pending)return;
        auto& m=pending?*pending:insert(h);
        m.flags&=~(SWP_SHOWWINDOW|SWP_HIDEWINDOW);
        if(current!=show)m.flags|=show?SWP_SHOWWINDOW:SWP_HIDEWINDOW;
    }
    void add(HWND h,int x,int y,int w,int height,bool dropdown=false) noexcept {
        if(!h)return;
        auto* pending=find(h);
        if(child_at_pixels(h,x,y,w,height,dropdown)){
            if(pending)pending->flags|=SWP_NOMOVE|SWP_NOSIZE;
            return;
        }
        auto& m=pending?*pending:insert(h);
        m.x=x;m.y=y;m.w=w;m.height=height;
        m.flags&=~(SWP_NOMOVE|SWP_NOSIZE);
    }
    void apply() noexcept {
        unsigned n=0;
        for(unsigned i=0;i<count;++i)
            if(moves[i].flags!=(SWP_NOMOVE|SWP_NOSIZE))moves[n++]=moves[i];
        count=0;
        if(!n)return;
        auto batch=BeginDeferWindowPos(static_cast<int>(n));
        for(unsigned i=0;batch&&i<n;++i){
            const auto& m=moves[i];
            batch=DeferWindowPos(batch,m.h,nullptr,m.x,m.y,m.w,m.height,
                                 move_child_flags|SWP_NOREDRAW|m.flags);
        }
        const bool placed=batch&&EndDeferWindowPos(batch);
        // If even one DeferWindowPos fails its whole handle is invalid.
        // Replay every final request, including visibility, in that case.
        for(unsigned i=0;i<n;++i){
            const auto& m=moves[i];
            if(!placed)SetWindowPos(m.h,nullptr,m.x,m.y,m.w,m.height,move_child_flags|m.flags);
            if(!(m.flags&SWP_HIDEWINDOW))InvalidateRect(m.h,nullptr,FALSE);
        }
        if(auto parent=GetParent(moves[0].h))InvalidateRect(parent,nullptr,FALSE);
    }
};
}
