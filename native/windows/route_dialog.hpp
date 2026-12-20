#pragma once
#include "studio_chrome.hpp"
#include "live_route.hpp"
#include "studio_resources.h"
#include <dwmapi.h>
#include <shellapi.h>
#include <cwchar>
#include <filesystem>
#include <string>

namespace studio_ui {
struct RouteDialog {
    live_detail::EndpointList inputs, outputs;
    ljeq::Endpoint input, output;
    std::wstring default_name,apo_selector;
    bool apo_installed=false,apo_linked=false,apo_upgrade=false;
    HBRUSH background=CreateSolidBrush(palette::canvas);
    HBRUSH field=CreateSolidBrush(palette::panel);
    ~RouteDialog(){if(background)DeleteObject(background);if(field)DeleteObject(field);}
    RouteDialog()=default;
    RouteDialog(const RouteDialog&)=delete;
    RouteDialog& operator=(const RouteDialog&)=delete;
};

inline const ljeq::Endpoint* selected_endpoint(HWND dlg,int control,const live_detail::EndpointList& list){
    const auto row=SendDlgItemMessageW(dlg,control,CB_GETCURSEL,0,0);
    if(row==CB_ERR)return nullptr;
    const auto index=SendDlgItemMessageW(dlg,control,CB_GETITEMDATA,static_cast<WPARAM>(row),0);
    return index>=0&&static_cast<std::size_t>(index)<list.devices.size()?&list.devices[index]:nullptr;
}

inline void set_endpoints(HWND dlg,int control,live_detail::EndpointList& list,live_detail::EndpointList discovered){
    const auto* selected=selected_endpoint(dlg,control,list);
    const std::wstring previous=selected?selected->id:L"";
    list=std::move(discovered);
    auto combo=GetDlgItem(dlg,control);
    SendMessageW(combo,CB_RESETCONTENT,0,0);
    for(std::size_t i=0;i<list.devices.size();++i){
        const auto& device=list.devices[i];
        auto label=device.name;
        if(device.mix){
            label+=L" | "+std::to_wstring(device.mix->rate)+L" Hz";
            label+=ljeq::surround51(*device.mix)?L" | 5.1":device.mix->channels==2?L" | Estéreo":L" | Mono";
        }else label+=L" | Formato no disponible";
        const auto row=SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        if(row<0)continue;
        SendMessageW(combo,CB_SETITEMDATA,static_cast<WPARAM>(row),static_cast<LPARAM>(i));
        if(device.id==previous||list.devices.size()==1)SendMessageW(combo,CB_SETCURSEL,static_cast<WPARAM>(row),0);
    }
}

inline bool update_route_status(HWND dlg,const RouteDialog& route){
    const auto* input=selected_endpoint(dlg,IDC_ROUTE_INPUT,route.inputs);
    const auto* output=selected_endpoint(dlg,IDC_ROUTE_OUTPUT,route.outputs);
    const auto hr=FAILED(route.inputs.status)?route.inputs.status:route.outputs.status;
    const wchar_t* message;
    wchar_t error[128]{};
    bool ready=false;
    if(FAILED(hr)){
        swprintf_s(error,L"Windows no pudo consultar los dispositivos (0x%08lX). Pulsa Actualizar lista para reintentar.",static_cast<unsigned long>(hr));
        message=error;
    }else if(route.inputs.devices.empty()){
        message=L"Windows no muestra una entrada VB-CABLE activa. Revisa CABLE Output en Sonido > Entrada y pulsa Actualizar lista.";
    }else if(route.outputs.devices.empty()){
        message=L"Windows no muestra una salida física activa. Conecta tus audífonos o altavoces y pulsa Actualizar lista.";
    }else if(!input||!output){
        message=L"Elige CABLE Output como entrada y el dispositivo por el que escuchas como salida.";
    }else{
        switch(ljeq::validate_route(*input,*output,true,true)){
        case ljeq::RouteError::ok:
            ready=true;
            if(ljeq::surround51(*input->mix)){
                message=L"5.1 a estéreo. Baja el volumen y desactiva «Escuchar este dispositivo». Ajusta los canales en Audio > Espacio para audífonos.";
                break;
            }
            message=L"Baja el volumen de tus audífonos y desactiva «Escuchar este dispositivo» en CABLE Output antes de iniciar.";
            break;
        case ljeq::RouteError::unsupported_format:
            message=L"Windows no ofrece un formato compatible en esta selección. Prueba PCM estéreo a 48 000 Hz en ambos dispositivos y actualiza la lista.";
            break;
        case ljeq::RouteError::rate_mismatch:
            if(ljeq::surround51(*input->mix)){
                message=L"Para 5.1 elige una salida estéreo con la misma frecuencia que CABLE Output.";
                break;
            }
            if(ljeq::cable_compatible(*input,*output)){
                ready=true;
                message=L"Windows adaptará la frecuencia de salida. Desactiva «Escuchar este dispositivo» en CABLE Output.";
                break;
            }
            [[fallthrough]];
        case ljeq::RouteError::channel_mismatch:
            if(ljeq::surround51(*input->mix)){
                message=L"Para la entrada 5.1 selecciona una salida estéreo.";
                break;
            }
            message=L"La entrada y la salida necesitan la misma frecuencia y el mismo número de canales. Prueba estéreo a 48 000 Hz en ambos y actualiza la lista.";
            break;
        default:
            message=L"Esta combinación de dispositivos no está disponible. Actualiza la lista y vuelve a elegir.";
        }
    }
    SetDlgItemTextW(dlg,IDC_ROUTE_STATUS,message);
    EnableWindow(GetDlgItem(dlg,IDOK),ready);
    return ready;
}

inline bool draw_route_control(const DRAWITEMSTRUCT& d,const RouteDialog& route){
    if(d.CtlType==ODT_BUTTON)return dialog_action(d,d.CtlID==IDC_SYSTEM_USE);
    if(d.CtlType!=ODT_COMBOBOX)return false;
    RECT r=d.rcItem;
    const bool disabled=(d.itemState&ODS_DISABLED)!=0;
    const bool selected=(d.itemState&ODS_SELECTED)!=0;
    const auto dc=d.hDC;
    wchar_t label[512]{};
    // Use the stored endpoint list rather than an unbounded CB_GETLBTEXT buffer.
    const auto& list=d.CtlID==IDC_ROUTE_INPUT?route.inputs:route.outputs;
    if(d.itemID!=static_cast<UINT>(-1)){
        const auto idx=SendMessageW(d.hwndItem,CB_GETITEMDATA,d.itemID,0);
        if(idx>=0&&static_cast<std::size_t>(idx)<list.devices.size()){
            const auto& device=list.devices[idx];
            auto value=device.name;
            if(device.mix)value+=L" | "+std::to_wstring(device.mix->rate)+L" Hz";
            if(device.mix&&ljeq::surround51(*device.mix))value+=L" | 5.1";
            lstrcpynW(label,value.c_str(),512);
        }
    }
    chrome::fill(dc,r,selected?palette::hover:palette::panel);
    if(selected)chrome::fill(dc,{r.left,r.top,r.left+chrome::px(d.hwndItem,3),r.bottom},palette::aqua);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,disabled?palette::disabled:palette::silver);
    auto f=reinterpret_cast<HFONT>(SendMessageW(d.hwndItem,WM_GETFONT,0,0));auto prev=f?SelectObject(dc,f):nullptr;
    InflateRect(&r,-chrome::px(d.hwndItem,6),0);
    DrawTextW(dc,label,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX|DT_LEFT);
    if(prev)SelectObject(dc,prev);
    if(d.itemState&ODS_FOCUS){InflateRect(&r,-3,-3);DrawFocusRect(dc,&r);}
    return true;
}
inline INT_PTR CALLBACK route_proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG)SetWindowLongPtrW(dlg,DWLP_USER,lp);
    auto* route=reinterpret_cast<RouteDialog*>(GetWindowLongPtrW(dlg,DWLP_USER));
    if(!route)return FALSE;
    try{
        if(msg==WM_ERASEBKGND){RECT r{};GetClientRect(dlg,&r);FillRect(reinterpret_cast<HDC>(wp),&r,route->background);return TRUE;}
        if(msg==WM_CTLCOLORDLG)return reinterpret_cast<INT_PTR>(route->background);
        if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLORBTN||msg==WM_CTLCOLORLISTBOX||msg==WM_CTLCOLOREDIT){
            auto dc=reinterpret_cast<HDC>(wp);const bool field=msg==WM_CTLCOLORLISTBOX||msg==WM_CTLCOLOREDIT;
            const auto id=GetDlgCtrlID(reinterpret_cast<HWND>(lp));
            SetBkColor(dc,field?palette::panel:palette::canvas);
            SetTextColor(dc,id==IDC_SECTION_HEADING||id==IDC_ROUTE_ALTERNATIVE?palette::aqua:
                            id==IDC_ROUTE_STATUS?palette::muted:palette::silver);
            return reinterpret_cast<INT_PTR>(field?route->field:route->background);
        }
        if(msg==WM_DRAWITEM&&lp&&draw_route_control(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),*route))return TRUE;
        if(msg==WM_INITDIALOG||(msg==WM_COMMAND&&LOWORD(wp)==IDC_ROUTE_REFRESH)){
            if(msg==WM_INITDIALOG){
                BOOL dark=TRUE;DwmSetWindowAttribute(dlg,20,&dark,sizeof(dark));
                studio_ui::install_studio_chrome(dlg);
                studio_heading(dlg,IDC_STUDIO_HEADING);
#ifndef LJEQ_NATIVE_PREFLIGHT
                ShowWindow(GetDlgItem(dlg,IDC_NATIVE_STATUS),SW_HIDE);
#endif
                for(int id:{IDC_ROUTE_INPUT,IDC_ROUTE_OUTPUT}){
                    auto h=GetDlgItem(dlg,id);install_studio_field(h,true);const int height=MulDiv(24,GetDpiForWindow(dlg),96);
                    SendMessageW(h,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),height);
                    SendMessageW(h,CB_SETITEMHEIGHT,0,height);
                }
                const auto name=route->default_name.empty()?std::wstring(L"Windows está detectando la salida."):route->default_name;
                const auto hint=live_detail::known_virtual(name)?
                    L"Usar salida automática reanuda la detección de audífonos y altavoces con VB-CABLE.":
                    route->apo_linked?L"Equalizer APO externo vinculado. Requiere mejoras activas en esta salida.":
                    L"Solo medición. Vincula Equalizer APO externo para escuchar los filtros.";
                SetDlgItemTextW(dlg,IDC_SYSTEM_STATUS,(name+L"\r\n"+hint).c_str());
                SetDlgItemTextW(dlg,IDC_SYSTEM_LINK,!route->apo_installed?L"Instalar APO externo":
                    !route->apo_linked?L"Vincular APO externo":route->apo_upgrade?L"Actualizar vínculo":L"Configurar APO externo");
            }
            set_endpoints(dlg,IDC_ROUTE_INPUT,route->inputs,live_detail::endpoints(eCapture));
            set_endpoints(dlg,IDC_ROUTE_OUTPUT,route->outputs,live_detail::endpoints(eRender));
            ShowWindow(GetDlgItem(dlg,IDC_ROUTE_DRIVER),SUCCEEDED(route->inputs.status)&&route->inputs.devices.empty()?SW_SHOW:SW_HIDE);
            update_route_status(dlg,*route);
            return TRUE;
        }
        if(msg==WM_CLOSE){EndDialog(dlg,IDCANCEL);return TRUE;}
        if(msg!=WM_COMMAND)return FALSE;
        switch(LOWORD(wp)){
        case IDCANCEL:EndDialog(dlg,IDCANCEL);return TRUE;
        case IDC_ROUTE_INPUT:
        case IDC_ROUTE_OUTPUT:
            if(HIWORD(wp)==CBN_SELCHANGE)update_route_status(dlg,*route);
            return TRUE;
        case IDC_SYSTEM_USE:EndDialog(dlg,IDC_SYSTEM_USE);return TRUE;
        case IDC_SYSTEM_DIAG:EndDialog(dlg,IDC_SYSTEM_DIAG);return TRUE;
#ifdef LJEQ_NATIVE_PREFLIGHT
        case IDC_NATIVE_STATUS:EndDialog(dlg,IDC_NATIVE_STATUS);return TRUE;
#endif
        case IDC_SYSTEM_LINK:{
            if(!route->apo_installed||!route->apo_linked||route->apo_upgrade){EndDialog(dlg,IDC_SYSTEM_LINK);return TRUE;}
            if(route->apo_installed&&!route->apo_selector.empty()){
                const auto work=std::filesystem::path(route->apo_selector).parent_path();
                if(reinterpret_cast<INT_PTR>(ShellExecuteW(dlg,L"open",route->apo_selector.c_str(),nullptr,work.c_str(),SW_SHOWNORMAL))>32){
                    SetDlgItemTextW(dlg,IDC_SYSTEM_STATUS,L"Selector abierto. Habilita esta salida (post-mix preferido), activa las mejoras de Windows y acepta el reinicio si se solicita.");
                    return TRUE;
                }
            }
            const auto url=route->apo_installed?L"https://sourceforge.net/p/equalizerapo/wiki/Documentation/":L"https://sourceforge.net/projects/equalizerapo/";
            ShellExecuteW(dlg,L"open",url,nullptr,nullptr,SW_SHOWNORMAL);
            SetDlgItemTextW(dlg,IDC_SYSTEM_STATUS,L"Selecciona tu salida en Equalizer APO y activa las mejoras de audio de Windows.");
            return TRUE;
        }
        case IDC_ROUTE_SETTINGS:
            if(reinterpret_cast<INT_PTR>(ShellExecuteW(dlg,L"open",L"ms-settings:sound",nullptr,nullptr,SW_SHOWNORMAL))<=32)
                SetDlgItemTextW(dlg,IDC_ROUTE_STATUS,L"Abre Configuración > Sistema > Sonido en Windows.");
            return TRUE;
        case IDC_ROUTE_DRIVER:
            if(reinterpret_cast<INT_PTR>(ShellExecuteW(dlg,L"open",L"https://vb-audio.com/Cable/",nullptr,nullptr,SW_SHOWNORMAL))<=32)
                SetDlgItemTextW(dlg,IDC_ROUTE_STATUS,L"Consulta VB-CABLE en https://vb-audio.com/Cable/.");
            return TRUE;
        case IDOK:
            if(update_route_status(dlg,*route)){
                route->input=*selected_endpoint(dlg,IDC_ROUTE_INPUT,route->inputs);
                route->output=*selected_endpoint(dlg,IDC_ROUTE_OUTPUT,route->outputs);
                EndDialog(dlg,IDOK);
            }
            return TRUE;
        }
    }catch(...){
        EndDialog(dlg,IDABORT);
        return TRUE;
    }
    return FALSE;
}
}
