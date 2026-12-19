#pragma once
#include "stereo_dialog.hpp"
#include <ljeq/tone_controls.hpp>
namespace studio_ui::tone_dialog {
struct State {
    ljeq::ToneLayer draft;
    unsigned rate;
    HBRUSH background=CreateSolidBrush(palette::canvas);
    ~State(){if(background)DeleteObject(background);}
};
inline void read_controls(HWND dlg,State& s){
    auto read=[&](int id,int label,double gain){
        const auto v=static_cast<unsigned>(SendDlgItemMessageW(dlg,id,TBM_GETPOS,0,0));
        wchar_t text[48]{};
        if(v)swprintf_s(text,L"%u %%    ·    +%.1f dB",v,v*gain);
        else wcscpy_s(text,L"Apagado");
        SetDlgItemTextW(dlg,label,text);
        return v;
    };
    s.draft.knobs={read(IDC_TONE_BASS,IDC_BASS_AMOUNT,.06),read(IDC_TONE_DETAIL,IDC_DETAIL_AMOUNT,.028)};
    SetDlgItemTextW(dlg,IDC_TONE_STATUS,s.draft.knobs.active()?
        L"Al aplicar se calcula el margen de la curva completa.":L"Al aplicar se recuperará la curva original.");
}
inline void set_controls(HWND dlg,State& s,ljeq::ToneControls controls){
    SendDlgItemMessageW(dlg,IDC_TONE_BASS,TBM_SETPOS,TRUE,controls.bass);
    SendDlgItemMessageW(dlg,IDC_TONE_DETAIL,TBM_SETPOS,TRUE,controls.fidelity);
    read_controls(dlg,s);
}
inline INT_PTR CALLBACK proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        auto& s=*reinterpret_cast<State*>(lp);SetWindowLongPtrW(dlg,DWLP_USER,lp);
        install_studio_chrome(dlg);studio_heading(dlg,IDC_STUDIO_HEADING);
        for(int id:{IDC_TONE_BASS,IDC_TONE_DETAIL}){
            install_trackbar_paint(GetDlgItem(dlg,id));
            SendDlgItemMessageW(dlg,id,TBM_SETRANGE,TRUE,MAKELONG(0,100));
            SendDlgItemMessageW(dlg,id,TBM_SETPAGESIZE,0,10);
        }
        set_controls(dlg,s,s.draft.knobs);
        return TRUE;
    }
    auto* s=reinterpret_cast<State*>(GetWindowLongPtrW(dlg,DWLP_USER));if(!s)return FALSE;
    switch(msg){
    case WM_ERASEBKGND:{RECT r{};GetClientRect(dlg,&r);FillRect(reinterpret_cast<HDC>(wp),&r,s->background);return TRUE;}
    case WM_CTLCOLORDLG:return reinterpret_cast<INT_PTR>(s->background);
    case WM_CTLCOLORBTN:case WM_CTLCOLORSTATIC:{
        const int id=GetDlgCtrlID(reinterpret_cast<HWND>(lp));const auto dc=reinterpret_cast<HDC>(wp);
        SetBkColor(dc,palette::canvas);
        SetTextColor(dc,id==IDC_BASS_AMOUNT||id==IDC_DETAIL_AMOUNT?palette::aqua:
            id==IDC_SECTION_HEADING||id==IDC_SECTION_SECOND?palette::silver:palette::muted);
        return reinterpret_cast<INT_PTR>(s->background);
    }
    case WM_DRAWITEM:if(lp&&dialog_action(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),wp==IDOK,false))return TRUE;break;
    case WM_NOTIFY:if(lp&&reinterpret_cast<NMHDR*>(lp)->code==NM_CUSTOMDRAW&&
        stereo_detail::draw_slider(dlg,*reinterpret_cast<NMCUSTOMDRAW*>(lp)))return TRUE;break;
    case WM_HSCROLL:read_controls(dlg,*s);return TRUE;
    case WM_CLOSE:EndDialog(dlg,IDCANCEL);return TRUE;
    case WM_COMMAND:
        if(LOWORD(wp)==IDCANCEL){EndDialog(dlg,IDCANCEL);return TRUE;}
        if(LOWORD(wp)==IDC_TONE_RESET){set_controls(dlg,*s,{});return TRUE;}
        if(LOWORD(wp)==IDOK){
            read_controls(dlg,*s);
            const auto rc=ljeq::render_tone(s->draft.base,s->rate,s->draft.knobs,s->draft.rendered);
            if(rc==ljeq::ToneResult::ok)EndDialog(dlg,IDOK);
            else SetDlgItemTextW(dlg,IDC_TONE_STATUS,rc==ljeq::ToneResult::capacity?
                L"Faltan bandas libres. Pon a cero una banda o activa un solo efecto.":L"Margen insuficiente. Reduce la intensidad o los realces del EQ.");
            return TRUE;
        }
    }
    return FALSE;
}
}
