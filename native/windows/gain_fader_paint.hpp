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
            // A new bank often contains 30 identical neutral faders. Adjacent
            // lanes can differ by one pixel, so keep both widths available.
            struct Face {
                int width,height,position;
                UINT resolution;
                COLORREF base,ink;
                bool enabled,selected,highlight;
                bool operator==(const Face&)const noexcept=default;
            };
            struct Tile { BackBuffer buffer; Face face{}; bool valid=false; };
            static thread_local Tile tiles[2];
            const int w=client.right-client.left,hh=client.bottom-client.top;
            const Face face_key{w,hh,y,dpi,background,accent,enabled,selected,GetFocus()==h||hot};
            auto& tile=tiles[w&1];
            if(tile.face!=face_key)tile.valid=false;
            auto mem=tile.buffer.acquire_at_least(d.hdc,w,hh);
            bool painted=mem&&tile.valid&&BitBlt(d.hdc,0,0,w,hh,mem,0,0,SRCCOPY);
            if(!painted&&mem&&canvas.begin(mem,client,dpi?dpi:96)){
                tile.valid=false;
                const float q=96.f/static_cast<float>(dpi?dpi:96);
                const float xx=x*q,yy=y*q,zz=zero*q,t=top*q,b=bottom*q;
                canvas.clear(background);
                for(int i=0;i<=16;++i){
                    const float yy0=t+(b-t)*i/16.f;
                    const float outer=std::min(xx-1.f,i==8?20.f:i%4==0?15.f:10.f);
                    const auto tick=i==8?palette::muted:i%4==0?palette::steel:palette::outline;
                    canvas.line(xx-outer,yy0,xx-7,yy0,tick,1.f);
                    canvas.line(xx+7,yy0,xx+outer,yy0,tick,1.f);
                }
                canvas.menu_fill(xx-2,t-1,4,b-t+2,track,1);
                canvas.menu_fill(xx-1,std::min(yy,zz),2.f,std::abs(yy-zz),accent,0);
                const auto face=!enabled?palette::rule:face_key.highlight?palette::hover:palette::raised;
                const auto rim=selected||face_key.highlight?accent:palette::steel;
                const float grip=std::min(xx-1,13.f);
                canvas.surface(xx-grip,yy-8,2*grip,16,face,rim,2);
                canvas.line(xx-grip+3,yy-4,xx+grip-3,yy-4,palette::outline,.8f);
                canvas.line(xx-grip+3,yy+4,xx+grip-3,yy+4,palette::outline,.8f);
                canvas.line(xx-grip+1,yy,xx+grip-1,yy,enabled?accent:rim,2.f);
                tile.valid=canvas.end();
                if(tile.valid){
                    tile.face=face_key;
                    painted=BitBlt(d.hdc,0,0,w,hh,mem,0,0,SRCCOPY)!=FALSE;
                }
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
    // Both horizontal preamps span 24 dB. Map ticks to the native thumb
    // travel, not to the ends of the decorative channel, so the end marks
    // stay reachable at fractional DPI and with different Windows themes.
    const int w=client.right-client.left,height=client.bottom-client.top;
    const int half=std::max(1,int(thumb.right-thumb.left)/2);
    const int left=std::max(0,int(channel.left)+half);
    const int right=std::min(w,int(channel.right)-half);
    if(right<=left||height<px(14)){
        fill(client,background);
        return CDRF_SKIPDEFAULT;
    }
    const int x=std::clamp(cx,left,right);
    const bool focused=GetFocus()==h;
    const auto face=enabled?palette::silver:palette::steel;
    static thread_local Canvas master;
    static thread_local BackBuffer master_buffer;
    auto mem=master_buffer.acquire_at_least(d.hdc,w,height);
    bool painted=false;
    if(mem&&master.begin(mem,client,dpi?dpi:96)){
        const float q=96.f/float(dpi?dpi:96);
        const float xx=x*q,yy=cy*q,l=left*q,r=right*q;
        master.clear(background);
        for(int i=0;i<=24;++i){
            if((right-left)<px(180)&&i%2)continue;
            const float mark=l+(r-l)*i/24.f;
            const bool major=i%6==0;
            master.line(mark,yy-5.f,mark,yy-(major?10.f:7.f),major?palette::muted:palette::steel);
        }
        master.menu_fill(l-3.f,yy-3.f,r-l+6.f,6.f,track,3.f);
        master.menu_fill(l-1.5f,yy-1.5f,xx-l+3.f,3.f,accent,1.5f);
        master.surface(xx-5.5f,yy-9.f,11,18,face,focused?accent:palette::muted,1.5f);
        master.line(xx,yy-4,xx,yy+4,palette::inset,1.5f);
        painted=master.end()&&BitBlt(d.hdc,0,0,w,height,mem,0,0,SRCCOPY);
    }
    if(!painted){
        fill(client,background);
        for(int i=0;i<=4;++i){
            const int mark=left+(right-left)*i/4;
            fill(RECT{mark,cy-px(10),mark+px(1),cy-px(5)},palette::muted);
        }
        fill(RECT{left,cy-px(2),right,cy+px(2)},track);
        fill(RECT{left,cy-px(2),x,cy+px(2)},accent);
        fill(RECT{x-px(5),cy-px(9),x+px(5),cy+px(9)},face);
        fill(RECT{x-px(1),cy-px(4),x+px(1),cy+px(4)},track);
    }
    if(GetFocus()==h){RECT focus=client;InflateRect(&focus,-px(1),-px(1));DrawFocusRect(d.hdc,&focus);}
    return CDRF_SKIPDEFAULT;
}
}
