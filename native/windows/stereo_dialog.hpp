#pragma once
#include "studio_chrome.hpp"
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <algorithm>
#include <initializer_list>
#include <cwchar>
#include <ljeq/api.h>
#include "studio_resources.h"

namespace studio_ui {
namespace stereo_detail {
inline const COLORREF &bg=palette::canvas,&panel=palette::panel,&edge=palette::rule,&fg=palette::ink,&muted=palette::muted,&accent=palette::primary;
inline constexpr const wchar_t* channel_names[]={L"Estéreo",L"Mono (L+R)",L"Solo izquierda",L"Solo derecha",L"Intercambiar L/R"};
struct State {
    ljeq_settings_v1* output;
    unsigned mode;
    int balance,width;
    HBRUSH background=CreateSolidBrush(bg);
    HFONT title=nullptr;
    explicit State(ljeq_settings_v1& s):output(&s),mode(s.mode),balance(s.balance),width(static_cast<int>(s.width)){}
    ~State(){if(background)DeleteObject(background);if(title)DeleteObject(title);}
    State(const State&)=delete;
    State& operator=(const State&)=delete;
};
inline int px(HWND h,int value){return chrome::px(h,value);}
inline void fill(HDC dc,const RECT& r,COLORREF color){
    if(auto b=CreateSolidBrush(color)){FillRect(dc,&r,b);DeleteObject(b);}
}
inline void rounded(HDC dc,RECT r,COLORREF color,COLORREF border,int radius){
    HBRUSH b=CreateSolidBrush(color);HPEN p=CreatePen(PS_SOLID,1,border);
    if(b&&p){auto ob=SelectObject(dc,b),op=SelectObject(dc,p);RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);SelectObject(dc,op);SelectObject(dc,ob);}
    if(b)DeleteObject(b);if(p)DeleteObject(p);
}
inline void text(HDC dc,RECT r,const wchar_t* label,COLORREF color,UINT format){
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
    DrawTextW(dc,label,-1,&r,format|DT_NOPREFIX);
}
inline void update_values(HWND dlg,State& s){
    wchar_t label[64]{};
    if(s.balance==0)wcscpy_s(label,L"Centro");
    else swprintf_s(label,L"%ls %d%%",s.balance<0?L"Izq.":L"Der.",s.balance<0?-s.balance:s.balance);
    const auto changed=[&](int id){
        wchar_t current[64]{};
        GetDlgItemTextW(dlg,id,current,64);
        if(std::wcscmp(current,label)!=0)SetDlgItemTextW(dlg,id,label);
    };
    changed(IDC_BALANCE_VALUE);
    swprintf_s(label,L"%d%%",s.width);changed(IDC_WIDTH_VALUE);
}
inline void set_values(HWND dlg,State& s,unsigned mode,int balance,int width){
    s.mode=mode;s.balance=balance;s.width=width;
    SendDlgItemMessageW(dlg,IDC_BALANCE,TBM_SETPOS,TRUE,balance);
    SendDlgItemMessageW(dlg,IDC_WIDTH,TBM_SETPOS,TRUE,width);
    update_values(dlg,s);
    for(unsigned i=0;i<5;++i)InvalidateRect(GetDlgItem(dlg,IDC_MODE_STEREO+i),nullptr,FALSE);
}
inline bool draw_button(const DRAWITEMSTRUCT& d,const State& s){
    const bool mode=d.CtlID>=IDC_MODE_STEREO&&d.CtlID<=IDC_MODE_SWAP;
    if(!mode&&d.CtlID!=IDOK&&d.CtlID!=IDCANCEL&&d.CtlID!=IDC_STEREO_RESET)return false;
    const bool chosen=mode&&s.mode==d.CtlID-IDC_MODE_STEREO;
    return dialog_action(d,d.CtlID==IDOK,chosen);
}
inline bool draw_slider(HWND dlg,NMCUSTOMDRAW& d){
    const HWND h=d.hdr.hwndFrom;
    const auto id=GetDlgCtrlID(h);
    const bool tone=(id>=IDC_ROOM_FRONT&&id<=IDC_ROOM_WALLS)||id==IDC_TONE_BASS||id==IDC_TONE_DETAIL;
    if((!tone&&id!=IDC_BALANCE&&id!=IDC_WIDTH)||d.dwDrawStage!=CDDS_PREPAINT)return false;
    RECT all{},track{},thumb{};GetClientRect(h,&all);
    SendMessageW(h,TBM_GETCHANNELRECT,0,reinterpret_cast<LPARAM>(&track));
    SendMessageW(h,TBM_GETTHUMBRECT,0,reinterpret_cast<LPARAM>(&thumb));
    const auto dc=d.hdc;fill(dc,all,bg);
    // The native thumb does not grow with the dialog: keep the whole knob visible.
    const int radius=std::max(4,px(h,7));
    const int cy=std::clamp<int>((thumb.top+thumb.bottom)/2,radius+1,std::max<int>(radius+1,all.bottom-radius-1));
    const int inset=std::max(0,int(thumb.right-thumb.left)/2);
    const int x1=track.left+inset,x2=std::max(x1,int(track.right)-inset);
    const int point=(thumb.left+thumb.right)/2;
    const int half=std::max(2,px(h,2));
    RECT rail{x1,cy-half,x2,cy+half};
    const auto rail_color=current_theme==Theme::porcelana?palette::steel:edge;
    rounded(dc,rail,rail_color,rail_color,2*half);
    const int neutral=tone?x1:id==IDC_BALANCE?(x1+x2)/2:x1+(x2-x1)*2/3;
    RECT active{std::max(x1,std::min(neutral,point)),cy-half,std::min(x2,std::max(neutral,point)),cy+half};
    if(active.right>active.left)rounded(dc,active,accent,accent,2*half);
    const int mark=std::max(1,px(h,1));
    // One graduation per 25 percentage points, with a longer neutral marker.
    const int steps=tone?4:id==IDC_BALANCE?8:6;
    for(int i=0;i<=steps;++i){
        if(i==(tone?0:4))continue;
        const int x=x1+MulDiv(x2-x1,i,steps);
        fill(dc,{x,cy+half+mark,x+mark,cy+half+px(h,i%2?3:5)},i%2?rail_color:muted);
    }
    RECT reference{neutral-mark,cy-px(h,7),neutral+mark,cy+px(h,7)};fill(dc,reference,muted);
    RECT knob{point-radius,cy-radius,point+radius+1,cy+radius+1};
    rounded(dc,knob,palette::inset,fg,2*radius);
    const int center=std::max(2,px(h,3));
    rounded(dc,{point-center,cy-center,point+center+1,cy+center+1},accent,accent,center*2);
    if(GetFocus()==h&&!(SendMessageW(h,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)){RECT f=all;InflateRect(&f,-1,-1);DrawFocusRect(dc,&f);}
    SetWindowLongPtrW(dlg,DWLP_MSGRESULT,CDRF_SKIPDEFAULT);return true;
}
inline INT_PTR CALLBACK proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        auto* s=reinterpret_cast<State*>(lp);SetWindowLongPtrW(dlg,DWLP_USER,lp);
        BOOL dark=TRUE;DwmSetWindowAttribute(dlg,20,&dark,sizeof(dark));
        studio_ui::install_studio_chrome(dlg);
        studio_heading(dlg,IDC_STEREO_TITLE);
        s->title=fonts::ui_font(px(dlg,23),FW_SEMIBOLD);
        if(s->title)SendDlgItemMessageW(dlg,IDC_STEREO_TITLE,WM_SETFONT,reinterpret_cast<WPARAM>(s->title),TRUE);
        for(int id:{IDC_BALANCE,IDC_WIDTH})install_trackbar_paint(GetDlgItem(dlg,id));
        SendDlgItemMessageW(dlg,IDC_BALANCE,TBM_SETRANGE,TRUE,MAKELONG(static_cast<WORD>(-100),100));
        SendDlgItemMessageW(dlg,IDC_WIDTH,TBM_SETRANGE,TRUE,MAKELONG(0,150));
        for(int id:{IDC_BALANCE,IDC_WIDTH}){
            SendDlgItemMessageW(dlg,id,TBM_SETLINESIZE,0,1);SendDlgItemMessageW(dlg,id,TBM_SETPAGESIZE,0,10);
        }
        set_values(dlg,*s,s->mode,s->balance,s->width);
        SetFocus(GetDlgItem(dlg,IDC_MODE_STEREO+s->mode));return FALSE;
    }
    auto* s=reinterpret_cast<State*>(GetWindowLongPtrW(dlg,DWLP_USER));if(!s)return FALSE;
    switch(msg){
    case WM_ERASEBKGND:{RECT r{};GetClientRect(dlg,&r);FillRect(reinterpret_cast<HDC>(wp),&r,s->background);return TRUE;}
    case WM_CTLCOLORDLG:return reinterpret_cast<INT_PTR>(s->background);
    case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:{
        const auto dc=reinterpret_cast<HDC>(wp);const int id=GetDlgCtrlID(reinterpret_cast<HWND>(lp));
        SetBkColor(dc,bg);SetBkMode(dc,OPAQUE);SetTextColor(dc,id==IDC_BALANCE_VALUE||id==IDC_WIDTH_VALUE||id==IDC_STEREO_SUBTITLE||id==IDC_SECTION_HEADING?accent:id==IDC_STEREO_TITLE?fg:muted);
        return reinterpret_cast<INT_PTR>(s->background);
    }
    case WM_DRAWITEM:if(lp&&draw_button(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),*s))return TRUE;break;
    case WM_NOTIFY:if(lp&&reinterpret_cast<NMHDR*>(lp)->code==NM_CUSTOMDRAW&&draw_slider(dlg,*reinterpret_cast<NMCUSTOMDRAW*>(lp)))return TRUE;break;
    case WM_HSCROLL:{
        const auto h=reinterpret_cast<HWND>(lp);
        if(h==GetDlgItem(dlg,IDC_BALANCE))s->balance=static_cast<int>(SendMessageW(h,TBM_GETPOS,0,0));
        else if(h==GetDlgItem(dlg,IDC_WIDTH))s->width=static_cast<int>(SendMessageW(h,TBM_GETPOS,0,0));
        else break;
        update_values(dlg,*s);InvalidateRect(h,nullptr,FALSE);return TRUE;
    }
    case WM_COMMAND:{
        const unsigned id=LOWORD(wp);
        if(id>=IDC_MODE_STEREO&&id<=IDC_MODE_SWAP&&HIWORD(wp)==BN_CLICKED){
            s->mode=id-IDC_MODE_STEREO;for(unsigned i=0;i<5;++i)InvalidateRect(GetDlgItem(dlg,IDC_MODE_STEREO+i),nullptr,FALSE);return TRUE;
        }
        if(id==IDC_STEREO_RESET){set_values(dlg,*s,LJEQ_STEREO,0,100);return TRUE;}
        if(id==IDCANCEL){EndDialog(dlg,IDCANCEL);return TRUE;}
        if(id==IDOK){
            // Read final control positions, not just the last notification.
            s->balance=static_cast<int>(SendDlgItemMessageW(dlg,IDC_BALANCE,TBM_GETPOS,0,0));
            s->width=static_cast<int>(SendDlgItemMessageW(dlg,IDC_WIDTH,TBM_GETPOS,0,0));
            if(s->mode>LJEQ_SWAP||s->balance<-100||s->balance>100||s->width<0||s->width>150)return TRUE;
            s->output->mode=s->mode;s->output->balance=s->balance;s->output->width=static_cast<unsigned>(s->width);EndDialog(dlg,IDOK);return TRUE;
        }
        break;
    }
    case WM_CLOSE:EndDialog(dlg,IDCANCEL);return TRUE;
    }
    return FALSE;
}
}
inline bool edit_stereo(HWND owner,ljeq_settings_v1& s){
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_BAR_CLASSES};
    if(!InitCommonControlsEx(&controls))return false;
    stereo_detail::State state(s);
    if(!state.background)return false;
    return DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_STEREO),owner,stereo_detail::proc,reinterpret_cast<LPARAM>(&state))==IDOK;
}
}
