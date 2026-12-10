#pragma once
#include "studio_chrome.hpp"
#include <windows.h>
#include <dwmapi.h>
#include "studio_resources.h"
namespace studio_ui {
namespace message_detail {
inline constexpr COLORREF bg=RGB(16,18,22),panel=RGB(25,28,33),edge=RGB(48,53,59),fg=RGB(228,231,235),muted=RGB(160,168,176),accent=RGB(128,203,183),warning=RGB(245,184,104);
struct State{
    const wchar_t* title;const wchar_t* body;const wchar_t* primary;const wchar_t* secondary;bool cautious;
    HBRUSH background=CreateSolidBrush(bg);HFONT heading=nullptr;
    ~State(){if(heading)DeleteObject(heading);if(background)DeleteObject(background);}
};
inline INT_PTR CALLBACK proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        auto* s=reinterpret_cast<State*>(lp);SetWindowLongPtrW(dlg,DWLP_USER,lp);
        BOOL dark=TRUE;DwmSetWindowAttribute(dlg,20,&dark,sizeof(dark));
        studio_ui::install_studio_chrome(dlg);
        install_studio_scroll(GetDlgItem(dlg,IDC_MESSAGE_BODY));
        const auto dpi=GetDpiForWindow(dlg);
        s->heading=CreateFontW(-MulDiv(22,dpi?dpi:96,96),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");
        if(s->heading)SendDlgItemMessageW(dlg,IDC_MESSAGE_TITLE,WM_SETFONT,reinterpret_cast<WPARAM>(s->heading),TRUE);
        SetDlgItemTextW(dlg,IDC_MESSAGE_TITLE,s->title);SetDlgItemTextW(dlg,IDC_MESSAGE_BODY,s->body);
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
        auto dc=reinterpret_cast<HDC>(wp);SetBkColor(dc,bg);SetTextColor(dc,GetDlgCtrlID(reinterpret_cast<HWND>(lp))==IDC_MESSAGE_TITLE?(s->cautious?warning:fg):muted);
        return reinterpret_cast<INT_PTR>(s->background);
    }
    if(msg==WM_DRAWITEM&&lp){
        const auto& d=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if(d.CtlID!=IDOK&&d.CtlID!=IDCANCEL)return FALSE;
        RECT r=d.rcItem;FillRect(d.hDC,&r,s->background);
        const bool primary=d.CtlID==IDOK,pressed=(d.itemState&ODS_SELECTED)!=0;
        const auto color=primary?(pressed?RGB(99,166,150):s->cautious?warning:accent):pressed?edge:panel;
        auto brush=CreateSolidBrush(color);auto pen=CreatePen(PS_SOLID,1,primary?color:edge);
        if(brush&&pen){auto b=SelectObject(d.hDC,brush),p=SelectObject(d.hDC,pen);RoundRect(d.hDC,r.left,r.top,r.right,r.bottom,10,10);SelectObject(d.hDC,p);SelectObject(d.hDC,b);}
        if(brush)DeleteObject(brush);if(pen)DeleteObject(pen);
        wchar_t label[128]{};GetWindowTextW(d.hwndItem,label,128);
        SetBkMode(d.hDC,TRANSPARENT);SetTextColor(d.hDC,primary?bg:fg);
        auto f=reinterpret_cast<HFONT>(SendMessageW(d.hwndItem,WM_GETFONT,0,0));auto old=f?SelectObject(d.hDC,f):nullptr;
        DrawTextW(d.hDC,label,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        if(old)SelectObject(d.hDC,old);
        if(d.itemState&ODS_FOCUS){InflateRect(&r,-4,-4);DrawFocusRect(d.hDC,&r);}
        return TRUE;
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
