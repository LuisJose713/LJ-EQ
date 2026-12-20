#pragma once
#include "stereo_dialog.hpp"
#include "live_route.hpp"

namespace studio_ui::room_dialog {
inline constexpr ljeq::RoomMix presets[]={{38,16,12},{55,75,48},{}};
struct State {
    live_detail::LiveRoute& live;
    unsigned route;
    ljeq::RoomMix mix;
    HBRUSH background=CreateSolidBrush(palette::canvas);
    ~State(){if(background)DeleteObject(background);}
};
inline void display(HWND dlg,State& s,bool move){
    const unsigned values[]={s.mix.front,s.mix.rear,s.mix.room};
    for(int i=0;i<3;++i){
        if(move)SendDlgItemMessageW(dlg,IDC_ROOM_FRONT+i,TBM_SETPOS,TRUE,values[i]);
        wchar_t label[16]{};
        swprintf_s(label,L"%u %%",values[i]);
        SetDlgItemTextW(dlg,IDC_ROOM_VALUE+i,label);
        InvalidateRect(GetDlgItem(dlg,IDC_ROOM_MUSIC+i),nullptr,FALSE);
    }
    if(!s.live.set_room(s.route,s.mix))EndDialog(dlg,IDCANCEL);
}
inline INT_PTR CALLBACK proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        SetWindowLongPtrW(dlg,DWLP_USER,lp);
        install_studio_chrome(dlg);studio_heading(dlg,IDC_STUDIO_HEADING);
        for(int id=IDC_ROOM_FRONT;id<=IDC_ROOM_WALLS;++id){
            install_trackbar_paint(GetDlgItem(dlg,id));
            SendDlgItemMessageW(dlg,id,TBM_SETRANGE,TRUE,MAKELONG(0,100));
            SendDlgItemMessageW(dlg,id,TBM_SETPAGESIZE,0,10);
        }
        auto& state=*reinterpret_cast<State*>(lp);
        if(state.live.discrete()){
            SetDlgItemTextW(dlg,IDC_ROOM_SOURCE,L"Entrada 5.1    /    Salida estéreo    /    Vista previa en vivo");
            if(state.live.side_pair()){
                SetDlgItemTextW(dlg,IDC_ROOM_PAIR,L"Laterales");
                SetDlgItemTextW(dlg,IDC_ROOM_REAR,L"Laterales");
            }
            SetDlgItemTextW(dlg,IDC_ROOM_DESCRIPTION,
                L"Frente y envolventes usan canales independientes. Sin efecto conserva la mezcla estéreo con el diálogo y los graves en el centro.");
        }
        display(dlg,state,true);return TRUE;
    }
    auto* s=reinterpret_cast<State*>(GetWindowLongPtrW(dlg,DWLP_USER));
    if(!s)return FALSE;
    switch(msg){
    case WM_ERASEBKGND:{RECT r{};GetClientRect(dlg,&r);FillRect(reinterpret_cast<HDC>(wp),&r,s->background);return TRUE;}
    case WM_CTLCOLORDLG:return reinterpret_cast<INT_PTR>(s->background);
    case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:{
        auto dc=reinterpret_cast<HDC>(wp);
        const int id=GetDlgCtrlID(reinterpret_cast<HWND>(lp));
        SetBkColor(dc,palette::canvas);
        SetTextColor(dc,id>=IDC_ROOM_VALUE&&id<IDC_ROOM_VALUE+3?palette::aqua:palette::silver);
        return reinterpret_cast<INT_PTR>(s->background);
    }
    case WM_DRAWITEM:if(lp){
        const bool selected=wp>=IDC_ROOM_MUSIC&&wp<=IDC_ROOM_DRY&&presets[wp-IDC_ROOM_MUSIC]==s->mix;
        return dialog_action(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),wp==IDOK,selected);
    }break;
    case WM_NOTIFY:if(lp&&reinterpret_cast<NMHDR*>(lp)->code==NM_CUSTOMDRAW&&
        stereo_detail::draw_slider(dlg,*reinterpret_cast<NMCUSTOMDRAW*>(lp)))return TRUE;break;
    case WM_HSCROLL:{
        const auto value=[dlg](int id){return static_cast<unsigned>(SendDlgItemMessageW(dlg,id,TBM_GETPOS,0,0));};
        s->mix={value(IDC_ROOM_FRONT),value(IDC_ROOM_REAR),value(IDC_ROOM_WALLS)};
        display(dlg,*s,false);return TRUE;
    }
    case WM_COMMAND:{
        const int id=LOWORD(wp);
        if(id==IDCANCEL||id==IDOK){EndDialog(dlg,id);return TRUE;}
        if(id>=IDC_ROOM_MUSIC&&id<=IDC_ROOM_DRY){
            s->mix=presets[id-IDC_ROOM_MUSIC];display(dlg,*s,true);return TRUE;
        }
        break;
    }
    case WM_CLOSE:EndDialog(dlg,IDCANCEL);return TRUE;
    }
    return FALSE;
}
inline void edit(HWND owner,live_detail::LiveRoute& live){
    const auto before=live.room_mix();
    State s{live,live.room_route(),before};
    const auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_ROOM),owner,proc,reinterpret_cast<LPARAM>(&s));
    if(result!=IDOK)live.set_room(s.route,before);
    if(result==-1)MessageBoxW(owner,L"No se pudo abrir el panel de espacio.",L"LJ-EQ Studio",MB_OK|MB_ICONWARNING);
}
}
