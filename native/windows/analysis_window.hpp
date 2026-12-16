#pragma once
#include "studio_chrome.hpp"
#include "studio_render.hpp"
#include "studio_theme.hpp"
#include "analysis_paint.hpp"

namespace studio_ui::analysis_view {
// Preserve readable instruments when a Direct2D target is unavailable.
// GDI uses opaque strokes and omits the translucent spectrum fill.
class Gdi {
    HDC dc;
    int saved;
    HFONT fonts[4]{};
    static int px(float x){return int(std::lround(x));}
public:
    enum Text{caption,body,value,title};
    Gdi(HDC h,unsigned scale):dc(h),saved(SaveDC(h)){
        SetMapMode(dc,MM_ANISOTROPIC);SetWindowExtEx(dc,96,96,nullptr);SetViewportExtEx(dc,scale,scale,nullptr);
        SetBkMode(dc,TRANSPARENT);SelectObject(dc,GetStockObject(DC_PEN));SelectObject(dc,GetStockObject(DC_BRUSH));
    }
    ~Gdi(){RestoreDC(dc,saved);for(auto f:fonts)if(f)DeleteObject(f);}
    void box(float x,float y,float w,float h,COLORREF ink){
        RECT b{px(x),px(y),px(x+w),px(y+h)};
        SetDCBrushColor(dc,ink);FillRect(dc,&b,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    void line(float x,float y,float xx,float yy,COLORREF ink,float=1){
        SetDCPenColor(dc,ink);MoveToEx(dc,px(x),px(y),nullptr);LineTo(dc,px(xx),px(yy));
    }
    void surface(float x,float y,float w,float h,COLORREF fill,COLORREF edge,float radius=10){
        SetDCBrushColor(dc,fill);SetDCPenColor(dc,edge);
        RoundRect(dc,px(x),px(y),px(x+w),px(y+h),px(2*radius),px(2*radius));
    }
    void circle(float x,float y,float r,COLORREF fill,COLORREF edge,float){
        SetDCBrushColor(dc,fill);SetDCPenColor(dc,edge);Ellipse(dc,px(x-r),px(y-r),px(x+r),px(y+r));
    }
    void path(std::span<const D2D1_POINT_2F> p,COLORREF ink,bool fill,float,float=1.f){
        if(fill||p.empty())return;
        SetDCPenColor(dc,ink);MoveToEx(dc,px(p[0].x),px(p[0].y),nullptr);
        for(auto pt:p.subspan(1))LineTo(dc,px(pt.x),px(pt.y));
    }
    void label(const wchar_t* text,float x,float y,float w,float h,COLORREF ink,Text font,bool center=false){
        constexpr int sizes[]={12,14,20,27};
        if(!fonts[font])fonts[font]=CreateFontW(-sizes[font],0,0,0,font>=value?600:400,0,0,0,
            DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        SelectObject(dc,fonts[font]);SetTextColor(dc,ink);
        RECT b{px(x),px(y),px(x+w),px(y+h)};
        DrawTextW(dc,text,-1,&b,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|(center?DT_CENTER:DT_LEFT));
    }
};

// These native controls live inside the editor. No owned analysis window,
// duplicate timer, independent hold state or secondary audio reader.
inline constexpr UINT base=6480,freeze=6,reset=7;
inline constexpr const wchar_t* captions[]{L"L",L"R",L"Todo",L"Graves",L"Medios",L"Agudos",L"Congelar",L"Reiniciar picos"};
inline bool owns(UINT id){return id>=base&&id<base+std::size(captions);}
inline bool selected(const ljeq::analysis::SpectrumView& view,UINT id){
    if(!owns(id))return false;
    const unsigned i=id-base;
    return i<2?(view.channels&(1u<<i))!=0:i<freeze?i==2+view.range:i==freeze&&view.held;
}
}
