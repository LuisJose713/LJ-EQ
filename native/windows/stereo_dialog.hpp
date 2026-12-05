#pragma once
#include <windows.h>
#include <cwchar>
#include <cwctype>
#include <cerrno>
#include <ljeq/api.h>
#include "studio_resources.h"
namespace studio_ui {
inline constexpr const wchar_t* channel_names[]={L"Estéreo",L"Mono (L+R)",L"Solo izquierda",L"Solo derecha",L"Intercambiar L/R"};
inline bool stereo_integer(HWND dlg,int id,long low,long high,long& out){
    wchar_t value[32]{};auto h=GetDlgItem(dlg,id);const int len=GetWindowTextLengthW(h);
    if(len<=0||len>=32||GetWindowTextW(h,value,32)!=len)return false;
    wchar_t* end=nullptr;errno=0;const long n=std::wcstol(value,&end,10);
    if(end==value||errno==ERANGE||n<low||n>high)return false;
    while(*end&&std::iswspace(*end))++end;if(*end)return false;out=n;return true;
}
inline void stereo_fields(HWND dlg,uint32_t mode,int32_t balance,uint32_t width){
    SendDlgItemMessageW(dlg,IDC_CHANNEL_MODE,CB_SETCURSEL,mode,0);
    wchar_t text[32]{};swprintf_s(text,L"%d",balance);SetDlgItemTextW(dlg,IDC_BALANCE,text);
    swprintf_s(text,L"%u",width);SetDlgItemTextW(dlg,IDC_WIDTH,text);
}
inline INT_PTR CALLBACK stereo_proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        auto* s=reinterpret_cast<ljeq_settings_v1*>(lp);SetWindowLongPtrW(dlg,DWLP_USER,lp);
        for(auto name:channel_names)SendDlgItemMessageW(dlg,IDC_CHANNEL_MODE,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
        stereo_fields(dlg,s->mode,s->balance,s->width);return TRUE;
    }
    auto* s=reinterpret_cast<ljeq_settings_v1*>(GetWindowLongPtrW(dlg,DWLP_USER));
    if(msg==WM_COMMAND&&s){
        switch(LOWORD(wp)){
        case IDCANCEL:EndDialog(dlg,IDCANCEL);return TRUE;
        case IDC_STEREO_RESET:stereo_fields(dlg,LJEQ_STEREO,0,100);return TRUE;
        case IDOK:{
            const auto mode=SendDlgItemMessageW(dlg,IDC_CHANNEL_MODE,CB_GETCURSEL,0,0);long b=0,w=0;
            if(mode<0||mode>LJEQ_SWAP||!stereo_integer(dlg,IDC_BALANCE,-100,100,b)||!stereo_integer(dlg,IDC_WIDTH,0,150,w)){
                MessageBoxW(dlg,L"Balance entre -100 y 100; amplitud entre 0 y 150.",L"Control estéreo",MB_OK|MB_ICONWARNING);return TRUE;
            }
            s->mode=static_cast<uint32_t>(mode);s->balance=static_cast<int32_t>(b);s->width=static_cast<uint32_t>(w);EndDialog(dlg,IDOK);return TRUE;
        }
        }
    }
    return FALSE;
}
inline bool edit_stereo(HWND owner,ljeq_settings_v1& s){
    return DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_STEREO),owner,stereo_proc,reinterpret_cast<LPARAM>(&s))==IDOK;
}
}
