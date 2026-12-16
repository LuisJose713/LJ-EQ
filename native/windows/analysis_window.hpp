#pragma once
#include "studio_chrome.hpp"
#include "studio_render.hpp"
#include "studio_theme.hpp"
#include "analysis_paint.hpp"
#include <ljeq/studio_session.hpp>
#include <windowsx.h>
#include <memory>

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
    void clear(COLORREF ink){box(0,0,width,height,ink);}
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
    void instrument_number(const wchar_t* s,float x,float y,float w,float h,COLORREF ink){
        label(s,x,y,w,h,ink,value,true);
    }
};

// A single modeless window per editor. All data arrives from the editor's
// existing UI pump. No timer, capture client, FFT worker or DSP of its own.
class Window {
    HWND window=nullptr;
    static constexpr DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    static constexpr unsigned base=100;
    std::unique_ptr<Display> data;
    signal::Levels* live=nullptr;
    unsigned scale=96;
    Canvas renderer;
    BackBuffer back;
    int px(int v) const {return MulDiv(v,int(scale),96);}
    RECT bounds(RECT anchor,unsigned dpi){
        MONITORINFO mi{sizeof(mi)};
        if(!GetMonitorInfoW(MonitorFromRect(&anchor,MONITOR_DEFAULTTONEAREST),&mi))
            SystemParametersInfoW(SPI_GETWORKAREA,0,&mi.rcWork,0);
        const RECT area=mi.rcWork;
        RECT frame{};
        AdjustWindowRectExForDpi(&frame,style,FALSE,WS_EX_CONTROLPARENT,dpi);
        const int border=frame.right-frame.left,caption=frame.bottom-frame.top;
        scale=unsigned(std::max(48,std::min({int(dpi),int(area.right-area.left-border-12)*96/width,
                                             int(area.bottom-area.top-caption-12)*96/height})));
        const int w=px(width)+border,h=px(height)+caption;
        const LONG x=std::clamp((anchor.left+anchor.right-w)/2,area.left,std::max(area.left,area.right-w));
        const LONG y=std::clamp((anchor.top+anchor.bottom-h)/2,area.top,std::max(area.top,area.bottom-h));
        return {x,y,x+w,y+h};
    }
    bool place_controls(bool create){
        for(unsigned i=0;i<std::size(controls);++i){
            const auto& b=controls[i];
            if(create){
                if(!CreateWindowExW(0,L"BUTTON",data->name(i),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
                    px(b.x),px(b.y),px(b.w),px(b.h),window,reinterpret_cast<HMENU>(UINT_PTR(base+i)),
                    GetModuleHandleW(nullptr),nullptr))return false;
            }else MoveWindow(GetDlgItem(window,base+i),px(b.x),px(b.y),px(b.w),px(b.h),TRUE);
        }
        return true;
    }
    void sync(){
        SetDlgItemTextW(window,base+freeze,data->name(freeze));
        EnableWindow(GetDlgItem(window,base+freeze),data->active());
        EnableWindow(GetDlgItem(window,base+reset),data->levels.frames&&!data->frozen);
        for(unsigned i=0;i<std::size(controls);++i)if(auto h=GetDlgItem(window,base+i))InvalidateRect(h,nullptr,FALSE);
    }
    void command(unsigned i){
        if(i>=trace)data->toggle_trace(i);
        else if(i<freeze){data->band=i;data->cursor=-1;}
        else if(i==freeze&&data->active())data->frozen=!data->frozen;
        else if(i==reset&&!data->frozen&&live){
            live->reset_peaks();data->levels=*live;
            InvalidateRect(GetWindow(window,GW_OWNER),nullptr,FALSE);
        }
        sync();InvalidateRect(window,nullptr,FALSE);
    }
    void pointer(double x,double y){
        const bool inside=x>=left&&x<=right&&y>=top&&y<=bottom;
        const double pos=inside?(x-left)/(right-left):-1;
        if(pos==data->cursor)return;
        if(inside&&data->cursor<0){
            TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window,0};TrackMouseEvent(&track);
        }
        data->cursor=pos;InvalidateRect(window,nullptr,FALSE);
    }
    template<class Draw>
    void render(HDC dc,RECT r,Draw draw){
        if(renderer.begin(dc,r,scale)){
            draw(renderer);
            if(renderer.end())return;
        }
        Gdi g(dc,scale);draw(g);
    }
    LRESULT handle(UINT msg,WPARAM wp,LPARAM lp){
        switch(msg){
        case WM_CREATE:if(!place_controls(true))return -1;sync();return 0;
        case WM_DPICHANGED:{
            const auto b=bounds(*reinterpret_cast<const RECT*>(lp),LOWORD(wp));
            SetWindowPos(window,nullptr,b.left,b.top,b.right-b.left,b.bottom-b.top,SWP_NOZORDER|SWP_NOACTIVATE);
            place_controls(false);InvalidateRect(window,nullptr,FALSE);return 0;
        }
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps{};auto dc=BeginPaint(window,&ps);
            RECT r{};GetClientRect(window,&r);
            auto mem=back.acquire(dc,r.right,r.bottom);
            render(mem?mem:dc,r,[&](auto& c){paint(c,*data);});
            if(mem)BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY);
            EndPaint(window,&ps);return 0;
        }
        case WM_DRAWITEM:{
            auto& item=*reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
            if(item.CtlType!=ODT_BUTTON||item.CtlID<base||item.CtlID>=base+std::size(controls))break;
            render(item.hDC,item.rcItem,[&](auto& c){
                const auto i=item.CtlID-base;
                c.clear(i==freeze||i==reset?palette::rail:palette::panel);
                button(c,*data,i,0,0,item.itemState&ODS_FOCUS,item.itemState&ODS_SELECTED,
                       !(item.itemState&ODS_DISABLED),studio_ui::hovered(item.hwndItem));
            });return TRUE;
        }
        case WM_MOUSEMOVE:pointer(GET_X_LPARAM(lp)*96./scale,GET_Y_LPARAM(lp)*96./scale);return 0;
        case WM_MOUSELEAVE:pointer(-1,-1);return 0;
        case WM_COMMAND:
            if(LOWORD(wp)==IDCANCEL){DestroyWindow(window);return 0;}
            if(LOWORD(wp)>=base&&LOWORD(wp)<base+std::size(controls)&&HIWORD(wp)==BN_CLICKED){
                command(LOWORD(wp)-base);return 0;
            }break;
        case WM_NCDESTROY:{
            auto h=window;SetWindowLongPtrW(h,GWLP_USERDATA,0);
            window=nullptr;live=nullptr;back.release();data.reset();
            return DefWindowProcW(h,msg,wp,lp);
        }
        }
        return DefWindowProcW(window,msg,wp,lp);
    }
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
        if(msg==WM_NCCREATE){
            auto self=static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->window=h;SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));
        }
        auto self=reinterpret_cast<Window*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        return self?self->handle(msg,wp,lp):DefWindowProcW(h,msg,wp,lp);
    }
public:
    ~Window(){if(window)DestroyWindow(window);}
    bool visible() const noexcept {return window&&!IsIconic(window)&&!data->frozen;}
    bool dialog_message(MSG& msg) const {
        if(!window||(msg.hwnd!=window&&!IsChild(window,msg.hwnd)))return false;
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){DestroyWindow(window);return true;}
        return IsDialogMessageW(window,&msg)!=FALSE;
    }
    bool show(HWND owner,signal::Levels& levels){
        if(window){ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);return true;}
        WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=proc;
        wc.lpszClassName=L"LJEQSignalAnalysis";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
        data.reset(new(std::nothrow) Display);if(!data)return false;
        live=&levels;
        RECT anchor{};GetWindowRect(owner,&anchor);
        const auto b=bounds(anchor,GetDpiForWindow(owner));
        auto h=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"LJ-EQ Studio · Análisis de señal",style,
            b.left,b.top,b.right-b.left,b.bottom-b.top,owner,nullptr,wc.hInstance,this);
        if(!h)return false;
        install_studio_chrome(h);ShowWindow(h,SW_SHOW);return true;
    }
    void clear(){
        if(!window)return;
        data->frozen=false;data->cursor=-1;data->source=L"Sin señal";data->endpoint[0]=0;
        data->levels={};data->fft={};data->loud={};data->correlation=0;
        sync();InvalidateRect(window,nullptr,FALSE);
    }
    void publish(const ljeq::StudioSession::Reading& r,const ljeq_spectrum_v1* spectrum_frame,const wchar_t* source,const wchar_t* endpoint){
        if(!visible())return;
        const bool was_active=data->active(),had_levels=data->levels.frames!=0;
        data->levels=*live;data->source=source;
        wcsncpy_s(data->endpoint,endpoint,_TRUNCATE);
        data->correlation=r.meter.audio.audio.correlation;
        data->loud=r.running&&r.analysis.loudness_status==LJEQ_OK?r.analysis.loudness:ljeq_loudness_v1{};
        if(!spectrum_frame){if(data->fft.end_frame)data->fft={};}
        else if(spectrum_frame->end_frame!=data->fft.end_frame||spectrum_frame->rate!=data->fft.rate)
            data->fft=*spectrum_frame;
        if(was_active!=data->active()||had_levels!=(data->levels.frames!=0))sync();
        InvalidateRect(window,nullptr,FALSE);
    }
};
}
