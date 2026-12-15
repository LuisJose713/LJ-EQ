#pragma once
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include "studio_render.hpp"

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
    const COLORREF track=RGB(13,15,17),accent=enabled?RGB(184,155,119):RGB(81,85,91);
    const int cy=(thumb.top+thumb.bottom)/2;
    const int cx=(thumb.left+thumb.right)/2;
    if(GetWindowLongPtrW(h,GWL_STYLE)&TBS_VERT){
        const int top=static_cast<int>(client.top)+px(9),bottom=static_cast<int>(client.bottom)-px(9);
        if(bottom>top){
            const int x=(client.left+client.right)/2,y=std::clamp(cy,top,bottom),zero=(top+bottom)/2;
            // Preserve native thumb position and hit testing. A vector cap and
            // fine center mark communicate the actual gain at every DPI.
            static thread_local Canvas canvas;
            static thread_local BackBuffer buffer;
            const int w=client.right-client.left,hh=client.bottom-client.top;
            auto mem=buffer.acquire(d.hdc,w,hh);
            bool painted=false;
            if(mem&&canvas.begin(mem,client,dpi?dpi:96)){
                const float q=96.f/static_cast<float>(dpi?dpi:96);
                const float xx=x*q,yy=y*q,zz=zero*q,t=top*q,b=bottom*q;
                canvas.clear(background);
                canvas.menu_fill(xx-1.5f,t,3.f,b-t,track,1.5f);
                canvas.menu_fill(xx-1.5f,std::min(yy,zz),3.f,std::abs(yy-zz),accent,1.5f);
                canvas.line(xx-9.f,zz,xx-4.f,zz,RGB(93,102,112),1.f);
                canvas.line(xx+4.f,zz,xx+9.f,zz,RGB(93,102,112),1.f);
                const bool focused=enabled&&GetFocus()==h;
                const auto cap=focused?RGB(200,169,127):enabled?RGB(91,96,104):RGB(48,51,57);
                const auto edge=focused?RGB(225,196,158):enabled?RGB(133,138,145):RGB(65,69,74);
                for(int i=0;i<=12;++i){const float tick=t+(b-t)*i/12.f;canvas.line(xx-12.f,tick,xx-(i%3==0?6.f:9.f),tick,RGB(69,73,78),.7f);}
                canvas.surface(xx-12.f,yy-6.f,24.f,12.f,cap,edge,2.f);
                canvas.line(xx-8.f,yy,xx+8.f,yy,focused?RGB(82,67,47):RGB(184,187,192),1.f);
                painted=canvas.end()&&BitBlt(d.hdc,0,0,w,hh,mem,0,0,SRCCOPY);
            }
            if(!painted){
                fill(RECT{x-px(2),top,x+px(2),bottom},track);
                fill(RECT{x-px(2),std::min(y,zero),x+px(2),std::max(y,zero)},accent);
                fill(RECT{x-px(12),y-px(6),x+px(12),y+px(6)},enabled?(GetFocus()==h?RGB(200,169,127):RGB(91,96,104)):RGB(48,51,57));
            }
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
