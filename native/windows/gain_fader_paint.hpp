#pragma once
#include "studio_theme.hpp"
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include "studio_render.hpp"

namespace studio_ui {
// Keep the native trackbar's keyboard, mouse, focus and accessibility behavior.
// Only replace its paint; both workspaces share the same LJ-EQ palette.
// A vertical trackbar can place its native thumb against the left edge.
// Translate the initial click on the visible cap, keeping native tracking,
// page clicks, keyboard increments, capture and accessibility intact.
inline LRESULT CALLBACK fader_hit(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
    // The native thumb can be left-aligned. Its dirty strip does not cover
    // our centered cap, shadow and zero-to-gain fill. Expand the update
    // region before the trackbar calls BeginPaint, for this child only.
    if(msg==WM_PAINT&&GetUpdateRect(h,nullptr,FALSE))InvalidateRect(h,nullptr,FALSE);
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(h,fader_hit,id);
    else {
        DWORD_PTR hot=0;
        if(GetWindowSubclass(h,fader_hit,id,&hot)){
            if(msg==WM_MOUSEMOVE&&!hot&&IsWindowEnabled(h)){
                TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,h,0};
                if(TrackMouseEvent(&track)&&SetWindowSubclass(h,fader_hit,id,1))InvalidateRect(h,nullptr,FALSE);
            }else if(hot&&(msg==WM_MOUSELEAVE||msg==WM_ENABLE||msg==WM_CANCELMODE||(msg==WM_SHOWWINDOW&&!wp))){
                if(SetWindowSubclass(h,fader_hit,id,0))InvalidateRect(h,nullptr,FALSE);
            }
        }
    }
    if(msg==WM_LBUTTONDOWN){
        RECT thumb{},r{};GetClientRect(h,&r);
        SendMessageW(h,TBM_GETTHUMBRECT,0,reinterpret_cast<LPARAM>(&thumb));
        const int dpi=GetDpiForWindow(h);
        const int dx=int(short(LOWORD(lp)))-int(r.right)/2;
        const int dy=int(short(HIWORD(lp)))-int(thumb.top+thumb.bottom)/2;
        if(std::abs(dx)<=MulDiv(16,dpi?dpi:96,96)&&std::abs(dy)<=MulDiv(8,dpi?dpi:96,96))
            lp=MAKELPARAM((thumb.left+thumb.right)/2,std::clamp<LONG>(short(HIWORD(lp)),thumb.top,std::max(thumb.top,thumb.bottom-1)));
    }
    return DefSubclassProc(h,msg,wp,lp);
}
inline LRESULT draw_gain_fader(const NMCUSTOMDRAW& d,COLORREF background,
                               COLORREF ink=palette::aqua,bool selected=false) noexcept {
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
    const bool enabled=IsWindowEnabled(h)!=FALSE;
    DWORD_PTR hover_state=0;
    const bool hot=enabled&&GetWindowSubclass(h,fader_hit,1,&hover_state)&&hover_state;
    const COLORREF track=palette::inset,accent=enabled?ink:palette::disabled;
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
            auto mem=buffer.acquire_at_least(d.hdc,w,hh);
            bool painted=false;
            if(mem&&canvas.begin(mem,client,dpi?dpi:96)){
                const float q=96.f/static_cast<float>(dpi?dpi:96);
                const float xx=x*q,yy=y*q,zz=zero*q,t=top*q,b=bottom*q;
                canvas.clear(background);
                const bool focus=GetFocus()==h;
                for(int i=0;i<=16;++i){
                    const float yy0=t+(b-t)*i/16.f;
                    const float outer=std::min(xx-1.f,i==8?20.f:i%4==0?15.f:10.f);
                    const auto tick=i==8?palette::muted:i%4==0?palette::steel:palette::outline;
                    canvas.line(xx-outer,yy0,xx-7,yy0,tick,1.f);
                    canvas.line(xx+7,yy0,xx+outer,yy0,tick,1.f);
                }
                canvas.menu_fill(xx-3,t-1,6,b-t+2,track,3);
                canvas.menu_fill(xx-1.5f,std::min(yy,zz),3.f,std::abs(yy-zz),accent,1.5f);
                const auto face=!enabled?palette::rule:selected?accent:palette::silver;
                const auto rim=!enabled?palette::outline:focus||hot?accent:selected?palette::selection:palette::muted;
                canvas.menu_fill(xx-13,yy-3,26,13,palette::inset,4);
                canvas.surface(xx-13,yy-6,26,12,face,rim,4);
                canvas.line(xx-8,yy,xx+8,yy,palette::inset,1.4f);
                painted=canvas.end()&&BitBlt(d.hdc,0,0,w,hh,mem,0,0,SRCCOPY);
            }
            if(!painted){
                fill(client,background);
                fill(RECT{x-px(2),top,x+px(2),bottom},track);
                fill(RECT{x-px(2),std::min(y,zero),x+px(2),std::max(y,zero)},accent);
                fill(RECT{x-px(15),y-px(7),x+px(15),y+px(7)},!enabled?palette::rule:selected?accent:hot?palette::muted:palette::steel);
                fill(RECT{x-px(12),y,x+px(12),y+px(1)},selected?track:palette::silver);
            }
        }else fill(client,background);
        if(GetFocus()==h){RECT focus=client;InflateRect(&focus,-px(1),-px(1));DrawFocusRect(d.hdc,&focus);}
        return CDRF_SKIPDEFAULT;
    }
    fill(client,background);
    const int left=std::clamp(static_cast<int>(channel.left),static_cast<int>(client.left),static_cast<int>(client.right));
    const int right=std::clamp(static_cast<int>(channel.right),left,static_cast<int>(client.right));
    if(right>left){
        const int x=std::clamp(cx,left,right);
        fill(RECT{left,cy-px(2),right,cy+px(2)},track);
        fill(RECT{left,cy-px(2),x,cy+px(2)},accent);
        fill(RECT{x-px(5),cy-px(9),x+px(5),cy+px(9)},accent);
        fill(RECT{x-px(1),cy-px(4),x+px(1),cy+px(4)},background);
    }
    if(GetFocus()==h){RECT focus=client;InflateRect(&focus,-px(1),-px(1));DrawFocusRect(d.hdc,&focus);}
    return CDRF_SKIPDEFAULT;
}
}
