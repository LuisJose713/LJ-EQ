#pragma once
#include "stereo_dialog.hpp"
#include <ljeq/tone_controls.hpp>
#include <functional>
#include <future>
#include <chrono>
namespace studio_ui::tone_dialog {
inline constexpr ljeq::ToneControls scenes[]={{30,10},{55,22},{8,48}};
struct Calculation {
    ljeq::ToneControls knobs{};
    ljeq_settings_v1 curve{};
    ljeq::ToneResult result=ljeq::ToneResult::invalid;
};
struct State {
    ljeq::ToneLayer draft;
    unsigned rate;
    HBRUSH background=CreateSolidBrush(palette::canvas);
    std::function<bool(const ljeq_settings_v1&)> preview{};
    std::future<Calculation> pending{};
    bool original=false,dirty=false;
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
    for(int id=IDC_TONE_WARM;id<=IDC_TONE_CLEAR;++id)
        if(auto h=GetDlgItem(dlg,id))InvalidateRect(h,nullptr,FALSE);
}
inline void warning(HWND dlg,ljeq::ToneResult rc){
    SetDlgItemTextW(dlg,IDC_TONE_STATUS,rc==ljeq::ToneResult::capacity?
        L"Faltan bandas libres. Pon a cero una banda o activa un solo efecto.":L"Margen insuficiente. Reduce la intensidad o los realces del EQ.");
}
inline void schedule(HWND dlg,State& s){
    if(!s.preview||s.dirty)return;
    s.dirty=true;
    if(!SetTimer(dlg,1,24,nullptr)){s.dirty=false;SetDlgItemTextW(dlg,IDC_TONE_STATUS,L"Pulsa Aplicar para escuchar los cambios.");}
}
inline void preview_tick(HWND dlg,State& s){
    // One calculation at a time. The worker only sees a private, immutable
    // snapshot. Publishing and route validation stay on the control thread.
    using namespace std::chrono_literals;
    try{
        if(s.pending.valid()){
            if(s.pending.wait_for(0ms)!=std::future_status::ready)return;
            const auto ready=s.pending.get();
            const auto current=s.original?ljeq::ToneControls{}:s.draft.knobs;
            if(ready.knobs==current){
                s.dirty=false;
                if(ready.result!=ljeq::ToneResult::ok)warning(dlg,ready.result);
                else if(!s.preview(ready.curve))SetDlgItemTextW(dlg,IDC_TONE_STATUS,L"Vista previa interrumpida. Comprueba la salida de audio.");
                else SetDlgItemTextW(dlg,IDC_TONE_STATUS,s.original?
                    L"Curva original sin efectos. Aplicar guarda los ajustes elegidos.":
                    L"Escucha en vivo. Cancelar recupera el ajuste anterior.");
            }
        }
        if(!s.dirty){KillTimer(dlg,1);return;}
        s.dirty=false;
        s.pending=std::async(std::launch::async,[base=s.draft.base,rate=s.rate,knobs=s.original?ljeq::ToneControls{}:s.draft.knobs]{
            Calculation result{};
            result.knobs=knobs;
            result.result=ljeq::render_tone(base,rate,knobs,result.curve);
            return result;
        });
    }catch(...){
        KillTimer(dlg,1);
        SetDlgItemTextW(dlg,IDC_TONE_STATUS,L"Vista previa no disponible. Pulsa Aplicar para guardar.");
    }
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
        EnableWindow(GetDlgItem(dlg,IDC_TONE_COMPARE),bool(s.preview));
        SetDlgItemTextW(dlg,IDC_TONE_STATUS,s.preview?
            L"Mueve los controles para escuchar. Original permite comparar.":
            L"Pulsa Aplicar para guardar los cambios en la curva.");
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
    case WM_DRAWITEM:if(lp){
        const bool preset=wp>=IDC_TONE_WARM&&wp<=IDC_TONE_CLEAR&&scenes[wp-IDC_TONE_WARM]==s->draft.knobs;
        if(dialog_action(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),wp==IDOK,preset||(wp==IDC_TONE_COMPARE&&s->original)))return TRUE;
    }break;
    case WM_NOTIFY:if(lp&&reinterpret_cast<NMHDR*>(lp)->code==NM_CUSTOMDRAW&&
        stereo_detail::draw_slider(dlg,*reinterpret_cast<NMCUSTOMDRAW*>(lp)))return TRUE;break;
    case WM_TIMER:if(wp==1&&s->preview){preview_tick(dlg,*s);return TRUE;}break;
    case WM_DESTROY:KillTimer(dlg,1);return TRUE;
    case WM_HSCROLL:
        read_controls(dlg,*s);
        if(s->original){s->original=false;SetDlgItemTextW(dlg,IDC_TONE_COMPARE,L"Original");}
        schedule(dlg,*s);return TRUE;
    case WM_CLOSE:EndDialog(dlg,IDCANCEL);return TRUE;
    case WM_COMMAND:
        if(LOWORD(wp)==IDCANCEL){EndDialog(dlg,IDCANCEL);return TRUE;}
        if(LOWORD(wp)==IDC_TONE_COMPARE&&s->preview){
            s->original=!s->original;
            SetDlgItemTextW(dlg,IDC_TONE_COMPARE,s->original?L"Escuchar EQ":L"Original");
            schedule(dlg,*s);return TRUE;
        }
        const auto command=LOWORD(wp);
        if(command==IDC_TONE_RESET||(command>=IDC_TONE_WARM&&command<=IDC_TONE_CLEAR)){
            s->original=false;SetDlgItemTextW(dlg,IDC_TONE_COMPARE,L"Original");
            set_controls(dlg,*s,command==IDC_TONE_RESET?ljeq::ToneControls{}:scenes[command-IDC_TONE_WARM]);schedule(dlg,*s);return TRUE;
        }
        if(LOWORD(wp)==IDOK){
            read_controls(dlg,*s);
            const auto rc=ljeq::render_tone(s->draft.base,s->rate,s->draft.knobs,s->draft.rendered);
            if(rc==ljeq::ToneResult::ok)EndDialog(dlg,IDOK);
            else warning(dlg,rc);
            return TRUE;
        }
    }
    return FALSE;
}
}
