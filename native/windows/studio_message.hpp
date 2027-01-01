#pragma once
#include "studio_chrome.hpp"
#include <windows.h>
#include <dwmapi.h>
#include "studio_resources.h"
namespace studio_ui {
namespace message_detail {
inline const COLORREF &bg=palette::canvas,&panel=palette::panel,&edge=palette::rule,&fg=palette::ink,&muted=palette::muted,&accent=palette::primary,&warning=palette::warning;
struct State{
    const wchar_t* title;const wchar_t* body;const wchar_t* primary;const wchar_t* secondary;bool cautious;
    HBRUSH background=CreateSolidBrush(bg);HFONT heading=nullptr;
    ~State(){if(heading)DeleteObject(heading);if(background)DeleteObject(background);}
};
// Keep the full scrollable resource for long diagnostics. Measure the
// already wrapped text for short confirmations before dialog zoom is applied.
inline void fit_message(HWND dlg){
    const auto body=GetDlgItem(dlg,IDC_MESSAGE_BODY);
    const int line=control_line_height(body);
    const auto count=SendMessageW(body,EM_GETLINECOUNT,0,0);
    RECT box{},window{};
    if(line<=0||count<=0||!GetWindowRect(body,&box)||!GetWindowRect(dlg,&window))return;
    const int height=box.bottom-box.top;
    if(count>=height/line)return;
    const int target=(static_cast<int>(count)+1)*line+chrome::px(dlg,8);
    if(target>=height)return;
    const int delta=height-target;
    SetWindowPos(body,nullptr,0,0,box.right-box.left,target,SWP_NOZORDER|SWP_NOMOVE|SWP_NOACTIVATE);
    for(const int id:{IDOK,IDCANCEL}){
        const auto button=GetDlgItem(dlg,id);
        RECT r{};GetWindowRect(button,&r);
        MapWindowPoints(nullptr,dlg,reinterpret_cast<POINT*>(&r),2);
        SetWindowPos(button,nullptr,r.left,r.top-delta,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    SetWindowPos(dlg,nullptr,0,0,window.right-window.left,window.bottom-window.top-delta,
        SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
}
inline INT_PTR CALLBACK proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        auto* s=reinterpret_cast<State*>(lp);SetWindowLongPtrW(dlg,DWLP_USER,lp);
        BOOL dark=TRUE;DwmSetWindowAttribute(dlg,20,&dark,sizeof(dark));
        studio_ui::install_studio_chrome(dlg);
        studio_heading(dlg,IDC_MESSAGE_TITLE,s->cautious);
        install_studio_scroll(GetDlgItem(dlg,IDC_MESSAGE_BODY));
        const auto dpi=GetDpiForWindow(dlg);
        s->heading=fonts::ui_font(MulDiv(22,dpi?dpi:96,96),FW_SEMIBOLD);
        if(s->heading)SendDlgItemMessageW(dlg,IDC_MESSAGE_TITLE,WM_SETFONT,reinterpret_cast<WPARAM>(s->heading),TRUE);
        SetDlgItemTextW(dlg,IDC_MESSAGE_TITLE,s->title);SetDlgItemTextW(dlg,IDC_MESSAGE_BODY,s->body);
        const int inset=chrome::px(dlg,10);
        SendDlgItemMessageW(dlg,IDC_MESSAGE_BODY,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(inset,inset));
        SetDlgItemTextW(dlg,IDOK,s->primary);
        if(s->secondary)SetDlgItemTextW(dlg,IDCANCEL,s->secondary);
        else ShowWindow(GetDlgItem(dlg,IDCANCEL),SW_HIDE);
        fit_message(dlg);
        const int initial=s->secondary?IDCANCEL:IDOK;
        SendMessageW(dlg,DM_SETDEFID,initial,0);
        SetFocus(GetDlgItem(dlg,initial));return FALSE;
    }
    auto* s=reinterpret_cast<State*>(GetWindowLongPtrW(dlg,DWLP_USER));if(!s)return FALSE;
    if(msg==WM_SHOWWINDOW&&wp){
        const auto body=GetDlgItem(dlg,IDC_MESSAGE_BODY);
        const int line=control_line_height(body);
        const auto count=SendMessageW(body,EM_GETLINECOUNT,0,0);
        RECT r{};GetClientRect(body,&r);
        if(line>0&&count>0&&count*line+4<=r.bottom){
            ShowScrollBar(body,SB_VERT,FALSE);
            GetClientRect(body,&r);
            const int pad=(r.bottom-static_cast<int>(count)*line)/2;
            const int inset=chrome::px(dlg,10);
            r.left+=inset;r.right-=inset;r.top=std::max(0,pad);
            SendMessageW(body,EM_SETRECT,0,reinterpret_cast<LPARAM>(&r));
        }
    }
    if(msg==WM_ERASEBKGND){RECT r{};GetClientRect(dlg,&r);FillRect(reinterpret_cast<HDC>(wp),&r,s->background);return TRUE;}
    if(msg==WM_CTLCOLORDLG)return reinterpret_cast<INT_PTR>(s->background);
    if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORBTN){
        auto dc=reinterpret_cast<HDC>(wp);SetBkColor(dc,bg);SetTextColor(dc,GetDlgCtrlID(reinterpret_cast<HWND>(lp))==IDC_MESSAGE_TITLE?(s->cautious?warning:fg):fg);
        return reinterpret_cast<INT_PTR>(s->background);
    }
    if(msg==WM_DRAWITEM&&lp){
        const auto& d=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if(d.CtlID!=IDOK&&d.CtlID!=IDCANCEL)return FALSE;
        return dialog_action(d,d.CtlID==IDOK,false,s->cautious?warning:accent)?TRUE:FALSE;
    }
    if(msg==WM_CLOSE){EndDialog(dlg,IDCANCEL);return TRUE;}
    if(msg==WM_COMMAND&&(LOWORD(wp)==IDOK||LOWORD(wp)==IDCANCEL)){EndDialog(dlg,LOWORD(wp)==IDOK?IDYES:IDCANCEL);return TRUE;}
    return FALSE;
}
}
inline int message(HWND owner,const wchar_t* title,const wchar_t* body,const wchar_t* primary=L"Entendido",const wchar_t* secondary=nullptr,bool cautious=false){
    message_detail::State state{title,body,primary,secondary,cautious};
    if(!state.background)return IDCANCEL;
    const auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_STUDIO_MESSAGE),owner,message_detail::proc,reinterpret_cast<LPARAM>(&state));
    return result==IDYES?IDYES:IDCANCEL;
}
}
