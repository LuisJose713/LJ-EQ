#pragma once
#include "stereo_dialog.hpp"
#include "studio_render.hpp"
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
// Both curves include the actual automatic preamp, including at 31 bands.
// Cache samples only on edits. Painting never invokes the DSP or a level scan.
using Trace=std::array<double,241>;
inline bool trace(const ljeq_settings_v1& curve,unsigned rate,Trace& out){
    ljeq::EditorModel plot;
    return plot.bind(rate,curve)&&plot.curve(out);
}
struct State {
    ljeq::ToneLayer draft;
    unsigned rate;
    HBRUSH background=CreateSolidBrush(palette::canvas);
    std::function<bool(const ljeq_settings_v1&)> preview{};
    std::future<Calculation> pending{};
    bool original=false,dirty=false;
    Trace reference{},edited{};
    bool have_reference=false,have_edit=false;
    ~State(){if(background)DeleteObject(background);}
};
inline void show_curve(HWND dlg,State& s,const ljeq_settings_v1* curve){
    s.have_edit=curve&&trace(*curve,s.rate,s.edited);
    wchar_t text[64]{};
    if(s.have_edit)swprintf_s(text,L"Preamp   %+.1f dB",curve->preamp_db);
    else wcscpy_s(text,L"Preamp   —");
    SetDlgItemTextW(dlg,IDC_TONE_PREAMP,text);
    InvalidateRect(GetDlgItem(dlg,IDC_TONE_PLOT),nullptr,FALSE);
}
inline void paint_plot(const DRAWITEMSTRUCT& d,const State& s){
    const unsigned dpi=chrome::view_dpi(d.hwndItem);
    const float scale=96.f/dpi;
    const float w=(d.rcItem.right-d.rcItem.left)*scale,h=(d.rcItem.bottom-d.rcItem.top)*scale;
    static thread_local Canvas c;
    if(!c.begin(d.hDC,d.rcItem,dpi)){
        stereo_detail::fill(d.hDC,d.rcItem,palette::inset);
        stereo_detail::text(d.hDC,d.rcItem,L"Gráfica no disponible",palette::muted,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
        return;
    }
    c.clear(scope::inset);
    const float x0=38,x1=w-19,y0=12,y1=h-25;
    const auto grid=current_theme==Theme::porcelana?scope::outline:scope::rule;
    double limit=12;
    for(auto v:s.reference)limit=std::max(limit,std::abs(v));
    if(s.have_edit)for(auto v:s.edited)limit=std::max(limit,std::abs(v));
    limit=6.*std::ceil(limit/6.);
    const auto y=[&](double db){return y0+(y1-y0)*float(.5-.5*db/limit);};
    for(int i=-1;i<=1;++i){
        const auto yy=y(i*limit);
        wchar_t label[24]{};swprintf_s(label,L"%.0f",i*limit);
        c.line(x0,yy,x1,yy,i?grid:scope::steel);
        c.label(label,2,yy-9,32,18,scope::muted,Canvas::caption,true);
    }
    for(int hz:{20,100,500,1000,5000,20000}){
        const float x=x0+(x1-x0)*float(std::log10(hz/20.)/3.);
        c.line(x,y0,x,y1,grid);
        wchar_t label[20]{};swprintf_s(label,hz<1000?L"%d":L"%dk",hz<1000?hz:hz/1000);
        c.label(label,x-18,y1+3,36,18,scope::muted,Canvas::caption,true);
    }
    const auto draw=[&](const Trace& data,COLORREF color,float weight){
        std::array<D2D1_POINT_2F,241> path{};
        for(unsigned i=0;i<path.size();++i)
            path[i]={x0+(x1-x0)*i/(path.size()-1),y(data[i])};
        c.menu_path(path,color,weight);
    };
    if(s.have_reference)draw(s.reference,scope::muted,1.5f);
    if(s.have_edit)draw(s.edited,scope::signal,2.5f);
    c.end();
}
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
    if(s.dirty)return;
    s.dirty=true;
    if(!SetTimer(dlg,1,24,nullptr)){s.dirty=false;SetDlgItemTextW(dlg,IDC_TONE_STATUS,L"Pulsa Aplicar para guardar los cambios.");}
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
                show_curve(dlg,s,ready.result==ljeq::ToneResult::ok?&ready.curve:nullptr);
                if(ready.result!=ljeq::ToneResult::ok)warning(dlg,ready.result);
                else if(!s.preview)SetDlgItemTextW(dlg,IDC_TONE_STATUS,L"Pulsa Aplicar para guardar los cambios en la curva.");
                else if(!s.preview(ready.curve))SetDlgItemTextW(dlg,IDC_TONE_STATUS,L"Vista previa interrumpida. Comprueba la salida de audio.");
                else SetDlgItemTextW(dlg,IDC_TONE_STATUS,s.original?
                    L"Original solicitado por 5 s. Aplicar conserva los ajustes elegidos.":
                    L"Vista previa solicitada por 5 s. Aplicar guarda los cambios.");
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
        s.have_reference=trace(s.draft.base,s.rate,s.reference);
        show_curve(dlg,s,&s.draft.rendered);
        EnableWindow(GetDlgItem(dlg,IDC_TONE_COMPARE),bool(s.preview));
        SetDlgItemTextW(dlg,IDC_TONE_STATUS,s.preview?
            L"Mueve los controles para probar 5 s. Original permite comparar.":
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
        SetTextColor(dc,id==IDC_BASS_AMOUNT?palette::selection:id==IDC_DETAIL_AMOUNT||id==IDC_TONE_PREAMP?palette::primary:
            id==IDC_SECTION_HEADING||id==IDC_SECTION_SECOND?palette::ink:palette::muted);
        return reinterpret_cast<INT_PTR>(s->background);
    }
    case WM_DRAWITEM:if(lp){
        if(wp==IDC_TONE_PLOT){paint_plot(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),*s);return TRUE;}
        const bool preset=wp>=IDC_TONE_WARM&&wp<=IDC_TONE_CLEAR&&scenes[wp-IDC_TONE_WARM]==s->draft.knobs;
        if(dialog_action(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),wp==IDOK,preset||(wp==IDC_TONE_COMPARE&&s->original)))return TRUE;
    }break;
    case WM_NOTIFY:if(lp&&reinterpret_cast<NMHDR*>(lp)->code==NM_CUSTOMDRAW&&
        stereo_detail::draw_slider(dlg,*reinterpret_cast<NMCUSTOMDRAW*>(lp)))return TRUE;break;
    case WM_TIMER:if(wp==1){preview_tick(dlg,*s);return TRUE;}break;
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
