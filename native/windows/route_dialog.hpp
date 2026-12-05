#pragma once
#include "live_route.hpp"
#include "studio_resources.h"
#include <shellapi.h>
#include <cwchar>

namespace studio_ui {
struct RouteDialog {
    live_detail::EndpointList inputs, outputs;
    ljeq::Endpoint input, output;
    std::wstring default_name;
    bool apo_installed=false,apo_linked=false;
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
            label+=device.mix->channels==2?L" | Estéreo":L" | Mono";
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
            message=L"Baja el volumen de tus audífonos y desactiva «Escuchar este dispositivo» en CABLE Output antes de iniciar.";
            break;
        case ljeq::RouteError::unsupported_format:
            message=L"Windows no ofrece un formato compatible en esta selección. Prueba PCM estéreo a 48 000 Hz en ambos dispositivos y actualiza la lista.";
            break;
        case ljeq::RouteError::rate_mismatch:
        case ljeq::RouteError::channel_mismatch:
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

inline INT_PTR CALLBACK route_proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG)SetWindowLongPtrW(dlg,DWLP_USER,lp);
    auto* route=reinterpret_cast<RouteDialog*>(GetWindowLongPtrW(dlg,DWLP_USER));
    if(!route)return FALSE;
    try{
        if(msg==WM_INITDIALOG||(msg==WM_COMMAND&&LOWORD(wp)==IDC_ROUTE_REFRESH)){
            if(msg==WM_INITDIALOG){
                const auto name=route->default_name.empty()?std::wstring(L"Windows está detectando la salida."):route->default_name;
                const auto hint=route->apo_linked?L"Perfil vinculado. Activa Equalizer APO en cada salida que uses con el Selector de dispositivos.":
                    L"Los medidores siguen esta salida. Para oír las bandas en ella, activa Equalizer APO en su Selector de dispositivos y vincúlalo aquí.";
                SetDlgItemTextW(dlg,IDC_SYSTEM_STATUS,(name+L"\r\n"+hint).c_str());
                SetDlgItemTextW(dlg,IDC_SYSTEM_LINK,route->apo_linked?L"Guía de Equalizer APO":route->apo_installed?L"Vincular Equalizer APO":L"Obtener Equalizer APO");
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
        case IDC_SYSTEM_LINK:
            if(route->apo_installed&&!route->apo_linked){EndDialog(dlg,IDC_SYSTEM_LINK);return TRUE;}
            ShellExecuteW(dlg,L"open",route->apo_linked?L"https://sourceforge.net/p/equalizerapo/wiki/Documentation/":L"https://sourceforge.net/projects/equalizerapo/",nullptr,nullptr,SW_SHOWNORMAL);
            SetDlgItemTextW(dlg,IDC_SYSTEM_STATUS,L"En Equalizer APO, selecciona tus audífonos, activa las mejoras de Windows y sigue las indicaciones de reinicio. Vuelve a abrir este panel para vincular el EQ.");
            return TRUE;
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
