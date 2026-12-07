#pragma once
#include <windows.h>
#include <commctrl.h>
#include <algorithm>

namespace studio_ui {
// Keep the native trackbar's keyboard, mouse, focus and accessibility behavior.
// Only replace its paint; both workspaces share the same LJ-EQ palette.
inline LRESULT draw_gain_fader(const NMCUSTOMDRAW& d,COLORREF background) noexcept {
    if(d.dwDrawStage!=CDDS_PREPAINT)return CDRF_DODEFAULT;
    const auto h=d.hdr.hwndFrom;
    RECT client{},thumb{},channel{};
    GetClientRect(h,&client);
    SendMessageW(h,TBM_GETTHUMBRECT,0,reinterpret_cast<LPARAM>(&thumb));
    SendMessageW(h,TBM_GETCHANNELRECT,0,reinterpret_cast<LPARAM>(&channel));
    const UINT dpi=GetDpiForWindow(h);
    const auto px=[&](int v){return std::max(1,MulDiv(v,dpi?dpi:96,96));};
    const auto fill=[&](RECT r,COLORREF color){
        if(r.right<=r.left||r.bottom<=r.top)return;
        if(auto brush=CreateSolidBrush(color)){FillRect(d.hdc,&r,brush);DeleteObject(brush);}
    };
    fill(client,background);
    const bool enabled=IsWindowEnabled(h)!=FALSE;
    const COLORREF track=RGB(48,53,59),accent=enabled?RGB(128,203,183):RGB(100,113,128);
    const int cy=(thumb.top+thumb.bottom)/2;
    const int cx=(thumb.left+thumb.right)/2;
    if(GetWindowLongPtrW(h,GWL_STYLE)&TBS_VERT){
        const int top=static_cast<int>(client.top)+px(9),bottom=static_cast<int>(client.bottom)-px(9);
        if(bottom>top){
            const int x=(client.left+client.right)/2,y=std::clamp(cy,top,bottom),zero=(top+bottom)/2;
            fill(RECT{x-px(2),top,x+px(2),bottom},track);
            fill(RECT{x-px(2),std::min(y,zero),x+px(2),std::max(y,zero)},accent);
            fill(RECT{x-px(7),y-px(3),x+px(7),y+px(3)},accent);
        }
        if(GetFocus()==h){RECT focus=client;InflateRect(&focus,-px(1),-px(1));DrawFocusRect(d.hdc,&focus);}
        return CDRF_SKIPDEFAULT;
    }
    const int left=std::clamp(static_cast<int>(channel.left),static_cast<int>(client.left),static_cast<int>(client.right));
    const int right=std::clamp(static_cast<int>(channel.right),left,static_cast<int>(client.right));
    if(right>left){
        const int x=std::clamp(cx,left,right);
        fill(RECT{left,cy-px(2),right,cy+px(2)},track);
        fill(RECT{left,cy-px(2),x,cy+px(2)},accent);
        fill(RECT{x-px(4),cy-px(8),x+px(4),cy+px(8)},accent);
        fill(RECT{x-px(1),cy-px(4),x+px(1),cy+px(4)},background);
    }
    if(GetFocus()==h){RECT focus=client;InflateRect(&focus,-px(1),-px(1));DrawFocusRect(d.hdc,&focus);}
    return CDRF_SKIPDEFAULT;
}
}
