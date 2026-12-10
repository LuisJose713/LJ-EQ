#pragma once
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <array>
#include <algorithm>
#include <new>

namespace studio_ui {
namespace chrome {
inline constexpr COLORREF canvas=RGB(13,16,22),ink=RGB(240,244,249),muted=RGB(161,175,193),hover=RGB(36,57,65),line=RGB(23,28,37);
struct State {int hot=HTNOWHERE,pressed=HTNOWHERE;};
struct Geometry {
    RECT caption{},outer{},client{};std::array<RECT,3> buttons{};
    std::array<int,3> codes{HTMINBUTTON,HTMAXBUTTON,HTCLOSE};
    bool valid=false;
};
inline int px(HWND h,int value) noexcept {const auto dpi=GetDpiForWindow(h);return MulDiv(value,dpi?dpi:96,96);}
inline bool contains(RECT r,POINT p) noexcept {return PtInRect(&r,p)!=FALSE;}
inline Geometry geometry(HWND h) noexcept {
    Geometry g{};
    WINDOWINFO wi{};wi.cbSize=sizeof(wi);
    if(!GetWindowInfo(h,&wi)||!(wi.dwStyle&WS_CAPTION))return g;
    // Preserve USER32's client, menu and resize geometry; only replace title paint.
    const int w=wi.rcWindow.right-wi.rcWindow.left;
    int bottom=wi.rcClient.top-wi.rcWindow.top;
    if(GetMenu(h)){
        MENUBARINFO menu{};menu.cbSize=sizeof(menu);
        if(GetMenuBarInfo(h,OBJID_MENU,0,&menu))bottom=menu.rcBar.top-wi.rcWindow.top;
        else return g;
    }
    const int border=static_cast<int>(wi.cxWindowBorders);
    const int top=static_cast<int>(wi.cyWindowBorders);
    g.outer={0,0,w,wi.rcWindow.bottom-wi.rcWindow.top};
    g.client={wi.rcClient.left-wi.rcWindow.left,wi.rcClient.top-wi.rcWindow.top,
        wi.rcClient.right-wi.rcWindow.left,wi.rcClient.bottom-wi.rcWindow.top};
    g.caption={border,top,w-border,bottom};
    if(g.caption.right<=g.caption.left||g.caption.bottom<=g.caption.top)return g;
    int right=g.caption.right;
    const int bw=px(h,46);
    for(int i=2;i>=0;--i){
        const bool enabled=i==2?(wi.dwStyle&WS_SYSMENU)!=0:
            i==1?(wi.dwStyle&WS_MAXIMIZEBOX)!=0:(wi.dwStyle&WS_MINIMIZEBOX)!=0;
        if(!enabled)continue;
        const int left=std::max(static_cast<int>(g.caption.left),right-bw);
        g.buttons[i]={left,g.caption.top,right,g.caption.bottom};right=left;
    }
    g.valid=true;return g;
}
inline POINT relative(HWND h,POINT screen) noexcept {
    RECT r{};GetWindowRect(h,&r);return {screen.x-r.left,screen.y-r.top};
}
inline int button_at(const Geometry& g,POINT p) noexcept {
    if(g.valid)for(unsigned i=0;i<3;++i)if(contains(g.buttons[i],p))return g.codes[i];
    return HTNOWHERE;
}
inline void fill(HDC dc,RECT r,COLORREF color) noexcept {
    if(auto b=CreateSolidBrush(color)){FillRect(dc,&r,b);DeleteObject(b);}
}
inline void draw(HWND h,const State& state) noexcept {
    const auto g=geometry(h);if(!g.valid||IsIconic(h)||!IsWindowVisible(h))return;
    HDC dc=GetWindowDC(h);if(!dc)return;
    const int saved=SaveDC(dc);
    if(!saved){ReleaseDC(h,dc);return;}
    // Cover only non-client edge strips, never the menu or content area.
    fill(dc,RECT{0,0,g.outer.right,g.caption.top},canvas);
    fill(dc,RECT{0,g.caption.top,g.client.left,g.outer.bottom},canvas);
    fill(dc,RECT{g.client.right,g.caption.top,g.outer.right,g.outer.bottom},canvas);
    fill(dc,RECT{g.client.left,g.client.bottom,g.client.right,g.outer.bottom},canvas);
    // Recolor only the non-client divider under the native Studio menu.
    // Never extend this strip into the client or the menu item hit area.
    if(GetMenu(h)&&g.client.top>g.caption.bottom){
        MENUBARINFO menu{};menu.cbSize=sizeof(menu);
        RECT window{};
        if(GetMenuBarInfo(h,OBJID_MENU,0,&menu)&&GetWindowRect(h,&window)){
            const LONG menu_bottom=menu.rcBar.bottom-window.top;
            if(menu_bottom<g.client.top){
                fill(dc,RECT{g.client.left,std::max(menu_bottom,g.client.top-std::max(1,px(h,1))),g.client.right,g.client.top},RGB(38,47,58));
            }
        }
    }
    IntersectClipRect(dc,g.caption.left,g.caption.top,g.caption.right,g.caption.bottom);
    fill(dc,g.caption,canvas);
    RECT title=g.caption;title.left+=px(h,14);
    for(const auto& b:g.buttons)if(b.right>b.left)title.right=std::min(title.right,b.left);
    title.right-=px(h,10);
    wchar_t text[256]{};GetWindowTextW(h,text,256);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,GetActiveWindow()==h?ink:muted);
    HFONT font=CreateFontW(-px(h,13),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    if(font)SelectObject(dc,font);
    DrawTextW(dc,text,-1,&title,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    for(unsigned i=0;i<3;++i){
        const auto b=g.buttons[i];if(b.right<=b.left)continue;
        const bool selected=state.hot==g.codes[i]||state.pressed==g.codes[i];
        if(selected)fill(dc,b,i==2?RGB(148,46,58):hover);
        const int x=(b.left+b.right)/2,y=(b.top+b.bottom)/2,d=px(h,5);
        HPEN pen=CreatePen(PS_SOLID,std::max(1,px(h,1)),selected?ink:muted);
        if(!pen)continue;
        const auto old=SelectObject(dc,pen);const auto brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
        if(i==0){MoveToEx(dc,x-d,y+px(h,3),nullptr);LineTo(dc,x+d+1,y+px(h,3));}
        else if(i==1){
            if(IsZoomed(h)){Rectangle(dc,x-d+px(h,2),y-d,x+d+1,y+d-px(h,2)+1);fill(dc,RECT{x-d,y-d+px(h,2),x+d-px(h,2)+1,y+d+1},selected?hover:canvas);Rectangle(dc,x-d,y-d+px(h,2),x+d-px(h,2)+1,y+d+1);}
            else Rectangle(dc,x-d,y-d,x+d+1,y+d+1);
        }else{MoveToEx(dc,x-d,y-d,nullptr);LineTo(dc,x+d+1,y+d+1);MoveToEx(dc,x+d,y-d,nullptr);LineTo(dc,x-d-1,y+d+1);}
        SelectObject(dc,brush);SelectObject(dc,old);DeleteObject(pen);
    }
    RestoreDC(dc,saved);if(font)DeleteObject(font);ReleaseDC(h,dc);
}
inline LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    auto* state=reinterpret_cast<State*>(data);
    switch(msg){
    case WM_NCDESTROY:RemoveWindowSubclass(h,proc,id);delete state;return DefSubclassProc(h,msg,wp,lp);
    case WM_NCPAINT:{const auto r=DefSubclassProc(h,msg,wp,lp);draw(h,*state);return r;}
    case WM_NCACTIVATE:{const auto r=DefSubclassProc(h,msg,wp,static_cast<LPARAM>(-1));draw(h,*state);return r;}
    case WM_NCHITTEST:{
        const auto native=DefSubclassProc(h,msg,wp,lp);
        // Native edge/corner hit testing has precedence.
        if(native>=HTLEFT&&native<=HTBOTTOMRIGHT)return native;
        const auto g=geometry(h);const auto p=relative(h,{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});
        const int button=button_at(g,p);if(button!=HTNOWHERE)return button;
        if(g.valid&&contains(g.caption,p))return HTCAPTION;
        return native;
    }
    case WM_NCMOUSEMOVE:{
        const auto g=geometry(h);const int hot=button_at(g,relative(h,{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)}));
        if(hot!=state->hot){state->hot=hot;draw(h,*state);}
        TRACKMOUSEEVENT track{sizeof(track),TME_NONCLIENT|TME_LEAVE,h,0};TrackMouseEvent(&track);
        if(hot!=HTNOWHERE)return 0;
        break;
    }
    case WM_NCMOUSELEAVE:state->hot=HTNOWHERE;draw(h,*state);return 0;
    case WM_NCLBUTTONDOWN:
        if(wp==HTMINBUTTON||wp==HTMAXBUTTON||wp==HTCLOSE){
            state->pressed=static_cast<int>(wp);state->hot=state->pressed;SetCapture(h);draw(h,*state);return 0;
        }break;
    case WM_MOUSEMOVE:
        if(state->pressed!=HTNOWHERE){POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(h,&p);const int hot=button_at(geometry(h),relative(h,p));if(hot!=state->hot){state->hot=hot;draw(h,*state);}return 0;}break;
    case WM_LBUTTONUP:
        if(state->pressed!=HTNOWHERE){
            POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(h,&p);
            const int pressed=state->pressed,hot=button_at(geometry(h),relative(h,p));
            state->pressed=state->hot=HTNOWHERE;
            if(GetCapture()==h)ReleaseCapture();draw(h,*state);
            if(hot==pressed)PostMessageW(h,WM_SYSCOMMAND,pressed==HTCLOSE?SC_CLOSE:pressed==HTMINBUTTON?SC_MINIMIZE:IsZoomed(h)?SC_RESTORE:SC_MAXIMIZE,0);
            return 0;
        }break;
    case WM_CAPTURECHANGED:case WM_CANCELMODE:
        if(state->pressed!=HTNOWHERE){state->pressed=state->hot=HTNOWHERE;draw(h,*state);}break;
    case WM_SETTEXT:case WM_WINDOWPOSCHANGED:case WM_SHOWWINDOW:{
        const auto r=DefSubclassProc(h,msg,wp,lp);draw(h,*state);return r;
    }
    }
    return DefSubclassProc(h,msg,wp,lp);
}
}
// Draw the standard vertical scroll rail and thumb using its actual
// USER32 geometry. Keep native wheel, keyboard and thumb tracking.
inline void paint_studio_scroll(HWND h) noexcept {
    if(!IsWindowVisible(h)||!(GetWindowLongPtrW(h,GWL_STYLE)&WS_VSCROLL))return;
    SCROLLBARINFO info{};info.cbSize=sizeof(info);
    if(!GetScrollBarInfo(h,OBJID_VSCROLL,&info)||(info.rgstate[0]&0x00008000u))return; // invisible
    RECT window{};if(!GetWindowRect(h,&window))return;
    RECT rail=info.rcScrollBar;OffsetRect(&rail,-window.left,-window.top);
    if(rail.right<=rail.left||rail.bottom<=rail.top)return;
    auto dc=GetWindowDC(h);if(!dc)return;
    const int saved=SaveDC(dc);if(!saved){ReleaseDC(h,dc);return;}
    IntersectClipRect(dc,rail.left,rail.top,rail.right,rail.bottom);
    chrome::fill(dc,rail,chrome::canvas);
    const LONG inset=std::max(1,chrome::px(h,3));
    const LONG thumb_top=std::clamp(rail.top+static_cast<LONG>(info.xyThumbTop),rail.top,rail.bottom);
    const LONG thumb_bottom=std::clamp(rail.top+static_cast<LONG>(info.xyThumbBottom),thumb_top,rail.bottom);
    RECT thumb{rail.left+inset,thumb_top,rail.right-inset,thumb_bottom};
    if(thumb.right>thumb.left&&thumb.bottom>thumb.top)chrome::fill(dc,thumb,RGB(77,94,110));
    const int button=std::min<int>(info.dxyLineButton,(rail.bottom-rail.top)/2);
    if(button>0){
        const int x=(rail.left+rail.right)/2,d=chrome::px(h,3);
        if(auto p=CreatePen(PS_SOLID,1,chrome::muted)){
            auto old=SelectObject(dc,p);
            for(int direction:{-1,1}){
                const int y=direction<0?rail.top+button/2:rail.bottom-button/2;
                MoveToEx(dc,x-d,y-direction*d/2,nullptr);LineTo(dc,x,y+direction*d/2);
                LineTo(dc,x+d,y-direction*d/2);
            }
            SelectObject(dc,old);DeleteObject(p);
        }
    }
    RestoreDC(dc,saved);ReleaseDC(h,dc);
}
inline LRESULT CALLBACK studio_scroll_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
    if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,studio_scroll_proc,id);return DefSubclassProc(h,msg,wp,lp);}
    const auto result=DefSubclassProc(h,msg,wp,lp);
    if(msg==WM_PAINT||msg==WM_NCPAINT||msg==WM_VSCROLL||msg==WM_MOUSEWHEEL||
       msg==WM_KEYDOWN||msg==WM_NCLBUTTONDOWN||msg==WM_NCLBUTTONUP||
       msg==WM_NCMOUSEMOVE||msg==WM_SHOWWINDOW||msg==WM_SIZE)paint_studio_scroll(h);
    return result;
}
inline bool install_studio_scroll(HWND h) noexcept {
    HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
    if(!h||(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON)))return false;
    const bool installed=SetWindowSubclass(h,studio_scroll_proc,3,0)!=FALSE;
    if(installed)paint_studio_scroll(h);return installed;
}
inline void install_combo_scroll(HWND h) noexcept {
    COMBOBOXINFO info{};info.cbSize=sizeof(info);
    if(GetComboBoxInfo(h,&info)&&info.hwndList)install_studio_scroll(info.hwndList);
}
// Preserve native keyboard, selection and accessibility behavior while
// drawing the closed dropdown and check indicator with the Studio palette.
inline LRESULT CALLBACK studio_field_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR type){
    if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,studio_field_proc,id);return DefSubclassProc(h,msg,wp,lp);}
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT){
        PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);RECT r{};GetClientRect(h,&r);
        const bool combo=type==1,enabled=IsWindowEnabled(h)!=FALSE,focus=GetFocus()==h;
        const auto border=focus?RGB(68,222,194):RGB(43,52,65);
        chrome::fill(dc,r,combo?chrome::line:chrome::canvas);
        wchar_t label[1024]{};
        RECT text=r;
        if(combo){
            auto b=CreateSolidBrush(border);if(b){FrameRect(dc,&r,b);DeleteObject(b);}
            const auto index=SendMessageW(h,CB_GETCURSEL,0,0);
            if(index>=0){const auto length=SendMessageW(h,CB_GETLBTEXTLEN,index,0);if(length>=0&&length<1024)SendMessageW(h,CB_GETLBTEXT,index,reinterpret_cast<LPARAM>(label));}
            const int x=r.right-chrome::px(h,13),y=(r.top+r.bottom)/2,d=chrome::px(h,4);
            if(auto p=CreatePen(PS_SOLID,1,chrome::muted)){auto old=SelectObject(dc,p);MoveToEx(dc,x-d,y-d/2,nullptr);LineTo(dc,x,y+d/2);LineTo(dc,x+d,y-d/2);SelectObject(dc,old);DeleteObject(p);}
            text.left+=chrome::px(h,9);text.right-=chrome::px(h,25);
        }else{
            GetWindowTextW(h,label,1024);
            const int d=chrome::px(h,14),y=(r.top+r.bottom-d)/2;
            RECT box{r.left+2,y,r.left+2+d,y+d};
            const bool checked=SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED;
            chrome::fill(dc,box,checked?RGB(68,222,194):chrome::line);
            auto b=CreateSolidBrush(border);if(b){FrameRect(dc,&box,b);DeleteObject(b);}
            if(checked){if(auto p=CreatePen(PS_SOLID,2,chrome::canvas)){auto old=SelectObject(dc,p);MoveToEx(dc,box.left+d/5,box.top+d/2,nullptr);LineTo(dc,box.left+d*2/5,box.top+d*3/4);LineTo(dc,box.left+d*4/5,box.top+d/4);SelectObject(dc,old);DeleteObject(p);}}
            text.left=box.right+chrome::px(h,7);
            if(focus){RECT f=text;DrawFocusRect(dc,&f);}
        }
        auto font=reinterpret_cast<HFONT>(SendMessageW(h,WM_GETFONT,0,0));auto old=font?SelectObject(dc,font):nullptr;
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,enabled?chrome::ink:chrome::muted);
        DrawTextW(dc,label,-1,&text,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
        if(old)SelectObject(dc,old);EndPaint(h,&ps);return 0;
    }
    const auto result=DefSubclassProc(h,msg,wp,lp);
    if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_ENABLE||msg==WM_SETTEXT||msg==BM_SETCHECK||
       msg==CB_SETCURSEL||msg==CB_SHOWDROPDOWN||msg==WM_KEYDOWN||msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP)
        InvalidateRect(h,nullptr,FALSE);
    return result;
}
inline bool install_studio_field(HWND h,bool combo) noexcept {
    HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
    if(!h||(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON)))return false;
    const bool installed=SetWindowSubclass(h,studio_field_proc,2,combo?1:2)!=FALSE;
    if(installed&&combo)install_combo_scroll(h);
    return installed;
}
inline bool install_studio_chrome(HWND h) noexcept {
    HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
    if(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON))return false;
    auto* state=new(std::nothrow) chrome::State;
    if(!state)return false;
    if(!SetWindowSubclass(h,chrome::proc,1,reinterpret_cast<DWORD_PTR>(state))){delete state;return false;}
    const DWMNCRENDERINGPOLICY policy=DWMNCRP_DISABLED;
    if(FAILED(DwmSetWindowAttribute(h,DWMWA_NCRENDERING_POLICY,&policy,sizeof(policy)))){
        RemoveWindowSubclass(h,chrome::proc,1);delete state;return false;
    }
    RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME|RDW_UPDATENOW);
    return true;
}
}
