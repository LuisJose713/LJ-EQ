#pragma once
#include "studio_chrome.hpp"
#include <windows.h>
#include <dwmapi.h>
#include "studio_resources.h"
namespace studio_ui {
namespace message_detail {
inline constexpr COLORREF bg=palette::canvas,panel=palette::panel,edge=palette::rule,fg=palette::ink,muted=palette::muted,accent=palette::primary,warning=palette::warning;
struct State{
    const wchar_t* title;const wchar_t* body;const wchar_t* primary;const wchar_t* secondary;bool cautious;
    HBRUSH background=CreateSolidBrush(bg);HFONT heading=nullptr;
    ~State(){if(heading)DeleteObject(heading);if(background)DeleteObject(background);}
};
inline INT_PTR CALLBACK proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        auto* s=reinterpret_cast<State*>(lp);SetWindowLongPtrW(dlg,DWLP_USER,lp);
        BOOL dark=FALSE;DwmSetWindowAttribute(dlg,20,&dark,sizeof(dark));
        studio_ui::install_studio_chrome(dlg);
        studio_heading(dlg,IDC_MESSAGE_TITLE,s->cautious);
        install_studio_scroll(GetDlgItem(dlg,IDC_MESSAGE_BODY));
        const auto dpi=GetDpiForWindow(dlg);
        s->heading=CreateFontW(-MulDiv(22,dpi?dpi:96,96),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");
        if(s->heading)SendDlgItemMessageW(dlg,IDC_MESSAGE_TITLE,WM_SETFONT,reinterpret_cast<WPARAM>(s->heading),TRUE);
        SetDlgItemTextW(dlg,IDC_MESSAGE_TITLE,s->title);SetDlgItemTextW(dlg,IDC_MESSAGE_BODY,s->body);
        const int inset=chrome::px(dlg,10);
        SendDlgItemMessageW(dlg,IDC_MESSAGE_BODY,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(inset,inset));
        SetDlgItemTextW(dlg,IDOK,s->primary);
        if(s->secondary)SetDlgItemTextW(dlg,IDCANCEL,s->secondary);
        else ShowWindow(GetDlgItem(dlg,IDCANCEL),SW_HIDE);
        const int initial=s->secondary?IDCANCEL:IDOK;
        SendMessageW(dlg,DM_SETDEFID,initial,0);
        SetFocus(GetDlgItem(dlg,initial));return FALSE;
    }
    auto* s=reinterpret_cast<State*>(GetWindowLongPtrW(dlg,DWLP_USER));if(!s)return FALSE;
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
