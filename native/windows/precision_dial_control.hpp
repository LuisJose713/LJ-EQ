#pragma once
#include "studio_chrome.hpp"
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <ljeq/precision_dial.hpp>
#include <array>
#include <new>
#include <numbers>
#include "studio_render.hpp"
namespace studio_ui {
// Native trackbar accessibility and keyboard behavior, rotary appearance.
// Drag vertically relative to the initial position (no click-to-jump).
struct DialGesture {int start_y=0,start_tick=0;unsigned dpi=96;bool active=false,fine=false;};
inline LRESULT CALLBACK dial_drag(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    auto* g=reinterpret_cast<DialGesture*>(data);
    auto finish=[&](){
        if(!g->active)return;
        g->active=false;
        SendMessageW(GetParent(h),WM_VSCROLL,MAKEWPARAM(TB_ENDTRACK,0),reinterpret_cast<LPARAM>(h));
    };
    if(msg==WM_NCDESTROY){
        g->active=false;
        RemoveWindowSubclass(h,dial_drag,id);delete g;
        return DefSubclassProc(h,msg,wp,lp);
    }
    if(msg==WM_LBUTTONDOWN&&IsWindowEnabled(h)){
        SetFocus(h);g->start_y=GET_Y_LPARAM(lp);
        g->dpi=GetDpiForWindow(h);g->fine=(wp&MK_SHIFT)!=0;
        g->start_tick=static_cast<int>(SendMessageW(h,TBM_GETPOS,0,0));
        SetCapture(h);g->active=GetCapture()==h;return 0;
    }
    // Windows puede agrupar los movimientos. Usar también la posición final
    // del botón, sin reinterpretar Mayús si se soltó durante el arrastre.
    if((msg==WM_MOUSEMOVE||msg==WM_LBUTTONUP)&&g->active&&GetCapture()==h){
        const int tick=ljeq::dial_drag_tick(g->start_tick,GET_Y_LPARAM(lp)-g->start_y,g->dpi,g->fine);
        if(tick!=SendMessageW(h,TBM_GETPOS,0,0)){
            SendMessageW(h,TBM_SETPOS,TRUE,tick);
            SendMessageW(GetParent(h),WM_VSCROLL,MAKEWPARAM(TB_THUMBTRACK,tick),reinterpret_cast<LPARAM>(h));
        }
        if(msg==WM_LBUTTONUP){finish();if(GetCapture()==h)ReleaseCapture();}
        return 0;
    }
    if(msg==WM_CAPTURECHANGED||msg==WM_CANCELMODE||(msg==WM_ENABLE&&!wp)){
        finish();if(GetCapture()==h)ReleaseCapture();
    }
    if(msg==WM_LBUTTONDBLCLK)return 0;
    return DefSubclassProc(h,msg,wp,lp);
}
inline bool install_dial_drag(HWND h) noexcept {
    auto* state=new(std::nothrow) DialGesture{};
    if(!state)return false;
    if(!SetWindowSubclass(h,dial_drag,1,reinterpret_cast<DWORD_PTR>(state))){delete state;return false;}
    install_hover_control(h);
    return true;
}
// Draw the same logical arc geometry as the native fallback, but in
// floating-point DIPs with antialiased curves, round strokes and DirectWrite.
inline bool paint_precision_dial_vector(const NMCUSTOMDRAW& d,COLORREF background,COLORREF ink,bool bipolar) {
    const auto h=d.hdr.hwndFrom;RECT r{};GetClientRect(h,&r);
    const unsigned dpi=GetDpiForWindow(h)?GetDpiForWindow(h):96;
    const int pw=r.right-r.left,ph=r.bottom-r.top;
    if(pw<=0||ph<=0)return false;
    const float w=pw*96.f/dpi,height=ph*96.f/dpi;
    const float cx=w*.5f,cy=height*.5f;
    const float radius=std::min(w*.5f-7.f,cy-7.f);
    if(radius<6.f)return false;
    static thread_local Canvas canvas;
    static thread_local BackBuffer buffer;
    // This surface is shared by the three small dials. At fractional DPI
    // neighbouring rectangles can round to different physical dimensions.
    auto dc=buffer.acquire_at_least(d.hdc,pw,ph);
    if(!dc||!canvas.begin(dc,r,dpi))return false;
    const bool enabled=IsWindowEnabled(h)!=FALSE;
    const COLORREF accent=enabled?ink:palette::disabled;
    const COLORREF edge=enabled&&GetFocus()==h?accent:palette::outline,body=enabled?hover_color(h,palette::raised,palette::hover):palette::raised;
    const double u=1.-std::clamp(double(SendMessageW(h,TBM_GETPOS,0,0))/ljeq::dial_ticks,0.,1.);
    const auto at=[&](double t,float rad){
        const double a=(135.+270.*t)*std::numbers::pi/180.;
        return D2D1::Point2F(cx+rad*static_cast<float>(std::cos(a)),cy+rad*static_cast<float>(std::sin(a)));
    };
    canvas.clear(background);
    const auto arc=[&](double start,double end,COLORREF color,float stroke){
        if(end==start)return;
        std::array<D2D1_POINT_2F,65> points{};
        const auto segments=std::max(2u,static_cast<unsigned>(std::ceil(std::abs(end-start)*64.)));
        for(unsigned i=0;i<=segments;++i)points[i]=at(std::lerp(start,end,double(i)/segments),radius);
        canvas.menu_path(std::span<const D2D1_POINT_2F>(points.data(),segments+1),color,stroke);
    };
    for(unsigned j=0;j<=12;++j){
        const auto from=at(j/12.,radius+3.f),to=at(j/12.,radius+(j%3?4.6f:6.f));
        canvas.line(from.x,from.y,to.x,to.y,j==6?palette::ink:j%3?palette::steel:palette::muted,1.f);
    }
    arc(0.,1.,palette::outline,2.f);arc(bipolar?.5:0.,u,accent,3.3f);
    const float inner=radius-5.f;
    canvas.circle(cx,cy+1,inner+1.f,palette::raised,edge,1.f);
    canvas.circle(cx,cy,inner,body,enabled?palette::ink:palette::steel,1.f);
    if(enabled)canvas.dial_face(cx,cy,inner-.5f,body);
    const auto tail=at(u,inner*.33f),tip=at(u,inner-2.f);
    canvas.line(tail.x,tail.y,tip.x,tip.y,enabled?scope::ink:palette::disabled,2.5f);
    const auto end=at(u,radius);
    canvas.circle(end.x,end.y,2.2f,accent,accent,.5f);

    if(!canvas.end()||!BitBlt(d.hdc,0,0,pw,ph,dc,0,0,SRCCOPY))return false;
    if(GetFocus()==h){InflateRect(&r,-1,-1);DrawFocusRect(d.hdc,&r);}
    return true;
}
inline LRESULT draw_precision_dial(const NMCUSTOMDRAW& d,COLORREF background,COLORREF ink=palette::primary,bool bipolar=false) noexcept {
    if(d.dwDrawStage!=CDDS_PREPAINT)return CDRF_DODEFAULT;
    try{if(paint_precision_dial_vector(d,background,ink,bipolar))return CDRF_SKIPDEFAULT;}catch(...){}
    const auto h=d.hdr.hwndFrom;RECT r{};GetClientRect(h,&r);
    const auto dpi=GetDpiForWindow(h);const auto px=[&](int v){return std::max(1,MulDiv(v,dpi?dpi:96,96));};
    const bool enabled=IsWindowEnabled(h)!=FALSE;
    const COLORREF accent=enabled?ink:palette::disabled,edge=enabled&&GetFocus()==h?accent:palette::outline;
    auto fill=CreateSolidBrush(background);if(fill){FillRect(d.hdc,&r,fill);DeleteObject(fill);}
    const int cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2;
    const int radius=std::min(int(r.right-r.left)/2-px(5),cy-px(5));
    if(radius<px(6))return CDRF_SKIPDEFAULT;
    const double u=1.-std::clamp(double(SendMessageW(h,TBM_GETPOS,0,0))/ljeq::dial_ticks,0.,1.);
    const auto at=[&](double t,int rad){const double a=(135.+270.*t)*std::numbers::pi/180.;return POINT{cx+LONG(std::lround(rad*std::cos(a))),cy+LONG(std::lround(rad*std::sin(a)))};};
    const auto arc=[&](double start,double end,COLORREF color){
        std::array<POINT,49> points{};for(unsigned i=0;i<points.size();++i)points[i]=at(std::lerp(start,end,double(i)/(points.size()-1)),radius);
        auto pen=CreatePen(PS_SOLID,px(2),color);if(!pen)return;
        auto old=SelectObject(d.hdc,pen);Polyline(d.hdc,points.data(),static_cast<int>(points.size()));SelectObject(d.hdc,old);DeleteObject(pen);
    };
    arc(0.,1.,palette::outline);arc(bipolar?.5:0.,u,accent);
    const int inner=radius-px(5);
    auto pen=CreatePen(PS_SOLID,px(1),edge);auto body=CreateSolidBrush(enabled?hover_color(h,palette::raised,palette::hover):palette::raised);
    if(pen&&body){
        auto oldpen=SelectObject(d.hdc,pen),oldbrush=SelectObject(d.hdc,body);
        Ellipse(d.hdc,cx-inner,cy-inner,cx+inner,cy+inner);
        SelectObject(d.hdc,oldbrush);SelectObject(d.hdc,oldpen);
    }
    if(pen)DeleteObject(pen);if(body)DeleteObject(body);
    auto pointer=CreatePen(PS_SOLID,px(2),enabled?palette::ink:palette::disabled);
    if(pointer){auto old=SelectObject(d.hdc,pointer);auto a=at(u,inner/3),b=at(u,std::max(1,inner-px(3)));MoveToEx(d.hdc,a.x,a.y,nullptr);LineTo(d.hdc,b.x,b.y);SelectObject(d.hdc,old);DeleteObject(pointer);}
    if(GetFocus()==h){InflateRect(&r,-px(1),-px(1));DrawFocusRect(d.hdc,&r);}
    return CDRF_SKIPDEFAULT;
}
}
