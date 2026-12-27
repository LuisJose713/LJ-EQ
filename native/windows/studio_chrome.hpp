#pragma once
#include "studio_theme.hpp"
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <array>
#include <algorithm>
#include <new>

namespace studio_ui {
namespace chrome {
inline constexpr COLORREF canvas=palette::inset,ink=palette::ink,muted=palette::muted,hover=palette::hover,line=palette::panel;
struct State {int hot=HTNOWHERE,pressed=HTNOWHERE;bool tracking=false;};
// USER32 can issue these legacy theme redraw messages independently of
// WM_NCPAINT. They are undocumented compatibility notifications; keep them
// local to our custom caption and never depend on them for normal painting.
inline constexpr UINT legacy_caption_redraw=0x00AE;
inline constexpr UINT legacy_frame_redraw=0x00AF;
inline constexpr bool caption_button(LRESULT hit) noexcept {
    return hit==HTMINBUTTON||hit==HTMAXBUTTON||hit==HTCLOSE;
}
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
    // Cover only the non-client edges, leaving native menu items untouched.
    fill(dc,RECT{0,0,g.outer.right,g.caption.top},canvas);
    fill(dc,RECT{0,g.caption.top,g.client.left,g.outer.bottom},canvas);
    fill(dc,RECT{g.client.right,g.caption.top,g.outer.right,g.outer.bottom},canvas);
    fill(dc,RECT{g.client.left,g.client.bottom,g.client.right,g.outer.bottom},canvas);
    // Match the bottom hairline to the menu surface.
    // The last physical row belongs to the non-client region, never content.
    if(const auto menu=GetMenu(h);menu&&g.client.top>g.caption.bottom){
        // Some themes ignore MIM_BACKGROUND after the last owner-drawn item.
        // Use USER32's actual item bounds, including wrapped and DPI-scaled bars.
        MENUINFO info{};info.cbSize=sizeof(info);info.fMask=MIM_BACKGROUND;
        const int count=GetMenuItemCount(menu);
        RECT last{},window{};
        if(count>0&&GetMenuInfo(menu,&info)&&info.hbrBack&&GetWindowRect(h,&window)&&
           GetMenuItemRect(h,menu,count-1,&last)){
            OffsetRect(&last,-window.left,-window.top);
            if(last.right>g.client.left&&last.right<g.client.right&&
               last.top>=g.caption.bottom&&last.bottom<=g.client.top&&last.bottom>last.top){
                const RECT tail{last.right,last.top,g.client.right,last.bottom};
                FillRect(dc,&tail,info.hbrBack);
            }
        }
        fill(dc,RECT{g.client.left,g.client.top-1,g.client.right,g.client.top},palette::rule);
    }
    IntersectClipRect(dc,g.caption.left,g.caption.top,g.caption.right,g.caption.bottom);
    fill(dc,g.caption,canvas);
    const int center=(g.caption.top+g.caption.bottom)/2;
    const int logo=g.caption.left+px(h,10);
    fill(dc,{logo,center-px(h,10),logo+px(h,20),center+px(h,10)},GetActiveWindow()==h?palette::primary:palette::steel);
    constexpr int bars[]={3,6,4};
    for(int i=0;i<3;++i){
        const int x=logo+px(h,5+i*4),dy=px(h,bars[i]);
        fill(dc,{x,center-dy,x+px(h,2),center+dy},palette::inset);
    }
    RECT title=g.caption;title.left+=px(h,40);
    for(const auto& b:g.buttons)if(b.right>b.left)title.right=std::min(title.right,b.left);
    title.right-=px(h,10);
    wchar_t text[256]{};GetWindowTextW(h,text,256);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,GetActiveWindow()==h?ink:muted);
    HFONT font=CreateFontW(-px(h,13),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    if(font)SelectObject(dc,font);
    DrawTextW(dc,text,-1,&title,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    for(unsigned i=0;i<3;++i){
        const auto b=g.buttons[i];if(b.right<=b.left)continue;
        const bool selected=state.hot==g.codes[i]&&(state.pressed==HTNOWHERE||state.pressed==g.codes[i]);
        const bool down=selected&&state.pressed==g.codes[i];
        const auto face=selected?(i==2?(down?RGB(118,34,45):RGB(148,46,58)):(down?palette::pressed_surface:hover)):canvas;
        if(selected)fill(dc,b,face);
        const int x=(b.left+b.right)/2,y=(b.top+b.bottom)/2,d=px(h,5);
        HPEN pen=CreatePen(PS_SOLID,std::max(1,px(h,1)),selected?(i==2?scope::ink:ink):muted);
        if(!pen)continue;
        const auto old=SelectObject(dc,pen);const auto brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
        if(i==0){MoveToEx(dc,x-d,y+px(h,3),nullptr);LineTo(dc,x+d+1,y+px(h,3));}
        else if(i==1){
            if(IsZoomed(h)){Rectangle(dc,x-d+px(h,2),y-d,x+d+1,y+d-px(h,2)+1);fill(dc,RECT{x-d,y-d+px(h,2),x+d-px(h,2)+1,y+d+1},face);Rectangle(dc,x-d,y-d+px(h,2),x+d-px(h,2)+1,y+d+1);}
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
    case WM_NCACTIVATE:{
        if(IsIconic(h)||!geometry(h).valid)break;
        if(!wp){state->hot=HTNOWHERE;state->tracking=false;}
        const auto r=DefSubclassProc(h,msg,wp,static_cast<LPARAM>(-1));draw(h,*state);return r;
    }
    case legacy_caption_redraw:
        if(!IsIconic(h)&&geometry(h).valid){draw(h,*state);return 0;}
        break;
    case legacy_frame_redraw:{
        // Preserve native menu/scrollbar/frame handling; finish with our paint.
        const auto r=DefSubclassProc(h,msg,wp,lp);draw(h,*state);return r;
    }
    case WM_SETCURSOR:
        if(reinterpret_cast<HWND>(wp)==h&&caption_button(LOWORD(lp))&&geometry(h).valid){
            SetCursor(LoadCursorW(nullptr,IDC_ARROW));return TRUE;
        }break;
    case WM_NCHITTEST:{
        const auto native=DefSubclassProc(h,msg,wp,lp);
        // Native edge/corner hit testing has precedence.
        if(native>=HTLEFT&&native<=HTBOTTOMRIGHT)return native;
        const auto g=geometry(h);const auto p=relative(h,{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});
        const int button=button_at(g,p);if(button!=HTNOWHERE)return button;
        if(g.valid&&contains(g.caption,p))return HTCAPTION;
        return native;
    }
    case WM_NCMOUSEMOVE:case WM_NCMOUSEHOVER:{
        const auto g=geometry(h);if(!g.valid)break;
        const auto p=relative(h,{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});
        const int hot=button_at(g,p);
        const bool changed=hot!=state->hot;state->hot=hot;
        if(!state->tracking){
            TRACKMOUSEEVENT track{sizeof(track),TME_NONCLIENT|TME_LEAVE,h,0};
            state->tracking=TrackMouseEvent(&track)!=FALSE;
        }
        // Do not let the legacy caption handler paint its own hover glyphs.
        // Leave resizing and native menu interaction to USER32.
        if(hot!=HTNOWHERE||caption_button(wp)||wp==HTCAPTION){
            if(changed||msg==WM_NCMOUSEHOVER)draw(h,*state);
            return 0;
        }
        const auto r=DefSubclassProc(h,msg,wp,lp);
        if(changed)draw(h,*state);
        return r;
    }
    case WM_NCMOUSELEAVE:
        state->tracking=false;state->hot=HTNOWHERE;draw(h,*state);return 0;
    case WM_NCLBUTTONDOWN:case WM_NCLBUTTONDBLCLK:
        if(caption_button(wp)&&geometry(h).valid){
            state->pressed=static_cast<int>(wp);state->hot=state->pressed;
            SetCapture(h);
            if(GetCapture()!=h)state->pressed=HTNOWHERE;
            draw(h,*state);return 0;
        }break;
    case WM_NCLBUTTONUP:
        if(caption_button(wp)&&geometry(h).valid){draw(h,*state);return 0;}
        break;
    case WM_MOUSEMOVE:
        if(state->pressed!=HTNOWHERE){POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(h,&p);const int hot=button_at(geometry(h),relative(h,p));if(hot!=state->hot){state->hot=hot;draw(h,*state);}return 0;}break;
    case WM_LBUTTONUP:
        if(state->pressed!=HTNOWHERE){
            POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(h,&p);
            const int pressed=state->pressed,hot=button_at(geometry(h),relative(h,p));
            state->pressed=HTNOWHERE;state->hot=hot;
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
    POINT pointer{};
    const bool over=GetCursorPos(&pointer)&&chrome::contains(info.rcScrollBar,pointer);
    if(thumb.right>thumb.left&&thumb.bottom>thumb.top)
        chrome::fill(dc,thumb,over?palette::muted:palette::steel);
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
// Retain the static control's accessible name and native dialog tab order.
inline LRESULT CALLBACK heading_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR caution){
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(h,heading_proc,id);
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT){
        PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);
        RECT r{};GetClientRect(h,&r);
        const int pad=chrome::px(h,20);
        const auto accent=caution?scope::warning:scope::signal;
        chrome::fill(dc,r,scope::canvas);
        const int middle=r.bottom/2;
        if(caution){
            chrome::fill(dc,{pad+chrome::px(h,9),middle-chrome::px(h,12),pad+chrome::px(h,13),middle+chrome::px(h,4)},accent);
            chrome::fill(dc,{pad+chrome::px(h,9),middle+chrome::px(h,8),pad+chrome::px(h,13),middle+chrome::px(h,12)},accent);
        }else{
            // Match the three strokes of the caption mark at dialog scale.
            constexpr int length[]={6,12,8};
            for(int i=0;i<3;++i){
                const int x=pad+chrome::px(h,3+i*7),dy=chrome::px(h,length[i]);
                chrome::fill(dc,{x,middle-dy,x+chrome::px(h,3),middle+dy},accent);
            }
        }
        wchar_t title[256]{};GetWindowTextW(h,title,256);
        const auto font=CreateFontW(-chrome::px(h,21),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        const auto old=font?SelectObject(dc,font):nullptr;
        r.left=pad+chrome::px(h,42);r.right-=pad;
        SetTextColor(dc,caution?accent:scope::ink);SetBkMode(dc,TRANSPARENT);
        DrawTextW(dc,title,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
        if(font){SelectObject(dc,old);DeleteObject(font);}
        EndPaint(h,&ps);return 0;
    }
    const auto result=DefSubclassProc(h,msg,wp,lp);
    if(msg==WM_SETTEXT)InvalidateRect(h,nullptr,FALSE);
    return result;
}
inline void studio_heading(HWND dlg,int id,bool caution=false){
    HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
    if(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON))return;
    if(auto h=GetDlgItem(dlg,id))SetWindowSubclass(h,heading_proc,10,caution);
}
// Native owner-drawn buttons retain their keyboard and click semantics.
// Animate only the affected control, for at most 120 ms per transition.
struct HoverState {
    bool hot=false,animating=false;
    unsigned from=0;
    ULONGLONG began=0;
};
inline constexpr UINT_PTR hover_timer=0x4c4a;
inline constexpr unsigned hover_duration=112;
inline unsigned hover_amount(const HoverState& s,ULONGLONG now) noexcept {
    const unsigned target=s.hot?100u:0u;
    if(!s.animating)return target;
    const auto elapsed=now-s.began;
    if(elapsed>=hover_duration)return target;
    // Ease out from the current colour. A reversal starts at exactly the
    // previous blend and never delays hit testing or input delivery.
    const auto remaining=hover_duration-elapsed;
    constexpr unsigned area=hover_duration*hover_duration;
    const auto weight=remaining*remaining;
    return static_cast<unsigned>((s.from*weight+target*(area-weight)+area/2)/area);
}
inline void hover_transition(HWND h,HoverState& s,bool hot) noexcept {
    if(s.hot==hot)return;
    const auto now=GetTickCount64();
    s.from=hover_amount(s,now);s.hot=hot;s.began=now;
    BOOL animate=FALSE;
    s.animating=s.from!=(hot?100u:0u)&&IsWindowVisible(h)&&
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animate,0)&&animate&&
        SetTimer(h,hover_timer,16,nullptr)!=0;
    if(!s.animating)KillTimer(h,hover_timer);
    InvalidateRect(h,nullptr,FALSE);
}
inline LRESULT CALLBACK studio_hover(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    auto* s=reinterpret_cast<HoverState*>(data);
    // Only full-surface owner-drawn buttons and precision dials use this hook.
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_NCDESTROY){
        KillTimer(h,hover_timer);RemoveWindowSubclass(h,studio_hover,id);delete s;
        return DefSubclassProc(h,msg,wp,lp);
    }
    if(msg==WM_MOUSEMOVE&&!s->hot&&IsWindowEnabled(h)){
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,h,0};
        if(TrackMouseEvent(&track))hover_transition(h,*s,true);
    }else if(msg==WM_MOUSELEAVE){
        hover_transition(h,*s,false);
    }else if(msg==WM_ENABLE||(msg==WM_SHOWWINDOW&&!wp)||msg==WM_CANCELMODE){
        s->hot=s->animating=false;KillTimer(h,hover_timer);InvalidateRect(h,nullptr,FALSE);
    }else if(msg==WM_TIMER&&wp==hover_timer){
        if(!IsWindowVisible(h)||!IsWindowEnabled(h)){
            s->hot=s->animating=false;KillTimer(h,hover_timer);
        }else{
            if(GetTickCount64()-s->began>=hover_duration){s->animating=false;KillTimer(h,hover_timer);}
            InvalidateRect(h,nullptr,FALSE);
        }
        return 0;
    }
    return DefSubclassProc(h,msg,wp,lp);
}
inline bool hovered(HWND h) noexcept {
    DWORD_PTR data=0;
    return GetWindowSubclass(h,studio_hover,42,&data)&&data&&
        reinterpret_cast<const HoverState*>(data)->hot&&IsWindowEnabled(h);
}
inline COLORREF hover_color(HWND h,COLORREF normal,COLORREF hot) noexcept {
    DWORD_PTR data=0;
    if(!IsWindowEnabled(h)||!GetWindowSubclass(h,studio_hover,42,&data)||!data)return normal;
    const unsigned p=hover_amount(*reinterpret_cast<const HoverState*>(data),GetTickCount64());
    const auto mix=[p](unsigned x,unsigned y){return (x*(100-p)+y*p+50)/100;};
    return RGB(mix(GetRValue(normal),GetRValue(hot)),mix(GetGValue(normal),GetGValue(hot)),mix(GetBValue(normal),GetBValue(hot)));
}
inline bool install_hover_control(HWND h) noexcept {
    DWORD_PTR data=0;
    if(GetWindowSubclass(h,studio_hover,42,&data))return true;
    auto* s=new(std::nothrow) HoverState{};
    if(!s)return false;
    if(!SetWindowSubclass(h,studio_hover,42,reinterpret_cast<DWORD_PTR>(s))){delete s;return false;}
    return true;
}
inline BOOL CALLBACK install_hover(HWND h,LPARAM){
    wchar_t name[16]{};
    if(GetClassNameW(h,name,16)&&lstrcmpiW(name,L"Button")==0&&
       (GetWindowLongPtrW(h,GWL_STYLE)&BS_TYPEMASK)==BS_OWNERDRAW)
        install_hover_control(h);
    return TRUE;
}
// Draw existing dialog buttons in their native device coordinates. The
// text, enabled state, default action and keyboard focus stay with USER32.
inline bool dialog_action(const DRAWITEMSTRUCT& d,bool primary,bool chosen=false,
                          COLORREF accent=palette::primary,COLORREF backdrop=palette::canvas){
    if(d.CtlType!=ODT_BUTTON)return false;
    auto r=d.rcItem;const auto dc=d.hDC;
    const bool disabled=(d.itemState&ODS_DISABLED)!=0;
    const bool pressed=(d.itemState&ODS_SELECTED)!=0;
    const bool hot=hovered(d.hwndItem);
    const auto primary_hot=accent==palette::warning?palette::overload:palette::strong;
    const auto face=disabled?palette::panel:primary?(pressed?primary_hot:hover_color(d.hwndItem,accent,primary_hot)):
                    pressed?palette::pressed_surface:hover_color(d.hwndItem,chosen?palette::active:palette::inset,palette::hover);
    const bool focused=(d.itemState&ODS_FOCUS)!=0;
    const auto edge=disabled?palette::rule:pressed?palette::pressed:focused?palette::strong:
        primary||chosen?accent:hot?palette::pressed:palette::rule;
    const auto ink=disabled?palette::disabled:primary?palette::inset:chosen?accent:palette::ink;
    chrome::fill(dc,r,backdrop);
    const int radius=chrome::px(d.hwndItem,10);
    const auto brush=CreateSolidBrush(face);const auto pen=CreatePen(PS_SOLID,1,edge);
    if(brush&&pen){
        const auto oldBrush=SelectObject(dc,brush),oldPen=SelectObject(dc,pen);
        RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);
        SelectObject(dc,oldPen);SelectObject(dc,oldBrush);
    }
    if(pen)DeleteObject(pen);
    if(brush)DeleteObject(brush);
    if(chosen&&!disabled){
        const int cy=(r.top+r.bottom)/2;
        chrome::fill(dc,{r.left+1,cy-chrome::px(d.hwndItem,7),r.left+chrome::px(d.hwndItem,4),cy+chrome::px(d.hwndItem,7)},ink);
    }
    const auto font=reinterpret_cast<HFONT>(SendMessageW(d.hwndItem,WM_GETFONT,0,0));
    auto old=font?SelectObject(dc,font):nullptr;
    if(pressed&&!disabled)OffsetRect(&r,0,chrome::px(d.hwndItem,1));
    wchar_t text[256]{};GetWindowTextW(d.hwndItem,text,256);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);
    DrawTextW(dc,text,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
    if(old)SelectObject(dc,old);
    if(d.itemState&ODS_FOCUS){
        const auto pad=chrome::px(d.hwndItem,3);InflateRect(&r,-pad,-pad);DrawFocusRect(dc,&r);
    }
    return true;
}
// Preserve native keyboard, selection and accessibility behavior while
// drawing the closed dropdown and check indicator with the Studio palette.
inline LRESULT CALLBACK studio_field_proc(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR type){
    if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,studio_field_proc,id);return DefSubclassProc(h,msg,wp,lp);}
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT){
        PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);RECT r{};GetClientRect(h,&r);
        const bool combo=type==1,enabled=IsWindowEnabled(h)!=FALSE,focus=GetFocus()==h;
        const bool opened=combo&&SendMessageW(h,CB_GETDROPPEDSTATE,0,0)!=0;
        const auto border=enabled&&(focus||opened)?palette::primary:palette::outline;
        chrome::fill(dc,r,combo?(opened&&enabled?palette::active:palette::inset):chrome::canvas);
        wchar_t label[1024]{};
        RECT text=r;
        if(combo){
            auto b=CreateSolidBrush(border);if(b){FrameRect(dc,&r,b);DeleteObject(b);}
            const auto index=SendMessageW(h,CB_GETCURSEL,0,0);
            if(index>=0){const auto length=SendMessageW(h,CB_GETLBTEXTLEN,index,0);if(length>=0&&length<1024)SendMessageW(h,CB_GETLBTEXT,index,reinterpret_cast<LPARAM>(label));}
            const int x=r.right-chrome::px(h,13),y=(r.top+r.bottom)/2,d=chrome::px(h,4);
            const int direction=opened?-1:1;
            if(auto p=CreatePen(PS_SOLID,std::max(1,chrome::px(h,1)),enabled?(opened?palette::primary:chrome::muted):palette::disabled)){auto old=SelectObject(dc,p);MoveToEx(dc,x-d,y-direction*d/2,nullptr);LineTo(dc,x,y+direction*d/2);LineTo(dc,x+d,y-direction*d/2);SelectObject(dc,old);DeleteObject(p);}
            text.left+=chrome::px(h,9);text.right-=chrome::px(h,25);
        }else{
            GetWindowTextW(h,label,1024);
            const int d=chrome::px(h,14),y=(r.top+r.bottom-d)/2;
            RECT box{r.left+2,y,r.left+2+d,y+d};
            const bool checked=SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED;
            chrome::fill(dc,box,checked?palette::primary:chrome::line);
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
// Custom dials and sliders draw beyond the native thumb's dirty strip.
// Leave the old frame in place until the entire new control can be painted.
inline LRESULT CALLBACK trackbar_paint(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT&&GetUpdateRect(h,nullptr,FALSE))InvalidateRect(h,nullptr,FALSE);
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(h,trackbar_paint,id);
    return DefSubclassProc(h,msg,wp,lp);
}
inline bool install_trackbar_paint(HWND h) noexcept {
    return h&&SetWindowSubclass(h,trackbar_paint,1,0)!=FALSE;
}
inline bool install_studio_chrome(HWND h) noexcept {
    HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
    if(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON))return false;
    EnumChildWindows(h,install_hover,0);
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
