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
// The knob of both themes: tick ring, recessed track, value arc, metal rim,
// domed cap and pointer, drawn in a 76 x 71 design frame with the centre at
// (38,38). Only the arc and pointer colors change with the theme.
inline bool paint_precision_dial_vector(const NMCUSTOMDRAW& d,COLORREF background,COLORREF ink,bool bipolar) {
    const auto h=d.hdr.hwndFrom;RECT r{};GetClientRect(h,&r);
    const unsigned dpi=GetDpiForWindow(h)?GetDpiForWindow(h):96;
    const int pw=r.right-r.left,ph=r.bottom-r.top;
    if(pw<=0||ph<=0)return false;
    const float w=pw*96.f/dpi,height=ph*96.f/dpi;
    const float k=std::min(w/76.f,height/71.f);
    if(k<.5f)return false;
    const float cx=w*.5f,cy=(height-71.f*k)*.5f+38.f*k;
    static thread_local Canvas canvas;
    static thread_local BackBuffer buffer;
    // This surface is shared by the three small dials. At fractional DPI
    // neighbouring rectangles can round to different physical dimensions.
    auto dc=buffer.acquire_at_least(d.hdc,pw,ph);
    if(!dc||!canvas.begin(dc,r,dpi))return false;
    const bool enabled=IsWindowEnabled(h)!=FALSE;
    const bool hot=enabled&&hovered(h),focus=enabled&&GetFocus()==h;
    const COLORREF accent=enabled?ink:palette::disabled;
    const double u=1.-std::clamp(double(SendMessageW(h,TBM_GETPOS,0,0))/ljeq::dial_ticks,0.,1.);
    const auto at=[&](double t,float rad){
        const double a=(135.+270.*t)*std::numbers::pi/180.;
        return D2D1::Point2F(cx+rad*k*static_cast<float>(std::cos(a)),cy+rad*k*static_cast<float>(std::sin(a)));
    };
    canvas.clear(background);
    const auto arc=[&](double start,double end,COLORREF color,float radius,float stroke){
        if(std::abs(end-start)<.001)return;
        if(end<start)std::swap(start,end);
        std::array<D2D1_POINT_2F,65> points{};
        const auto segments=std::max(2u,static_cast<unsigned>(std::ceil((end-start)*64.)));
        for(unsigned i=0;i<=segments;++i)points[i]=at(std::lerp(start,end,double(i)/segments),radius);
        canvas.menu_path(std::span<const D2D1_POINT_2F>(points.data(),segments+1),color,stroke*k);
    };
    const COLORREF tick=blend(background,palette::ink,.24);
    for(unsigned j=0;j<=10;++j){
        const auto from=at(j/10.,29.5f),to=at(j/10.,33.f);
        canvas.line(from.x,from.y,to.x,to.y,tick,std::max(1.f,.7f*k));
    }
    arc(0.,1.,RGB(6,8,11),26.f,3.2f);
    const double zero=bipolar?.5:0.;
    arc(zero,u,accent,28.f,2.2f);
    // Drop shadow, metal rim and domed cap.
    canvas.ellipse(cx,cy+4.f*k,21.f*k,20.f*k,RGB(0,0,0),.45f);
    canvas.gradient(cx-22.f*k,cy-22.f*k,44.f*k,44.f*k,
        {{0.f,hot?RGB(146,155,170):RGB(121,129,143)},{.5f,RGB(38,43,53)},{1.f,RGB(10,12,16)}},22.f*k);
    canvas.radial(cx,cy,19.f*k,19.f*k,
        {{0.f,enabled?RGB(90,98,114):RGB(62,68,78)},{.55f,RGB(42,48,59)},{1.f,RGB(21,25,32)}},-4.6f*k,-8.4f*k);
    if(focus)canvas.ring(cx,cy,22.f*k,accent,1.4f,.9f);
    const auto tail=at(u,8.f),tip=at(u,18.f);
    const std::array<D2D1_POINT_2F,2> needle{tail,tip};
    canvas.menu_path(needle,enabled?theme_colors.art.needle:palette::disabled,2.2f*k);
    if(!canvas.end()||!BitBlt(d.hdc,0,0,pw,ph,dc,0,0,SRCCOPY))return false;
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
