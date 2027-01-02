void edit_app_modes(HWND hwnd,App& a,UINT command){
    if(a.session_path.empty()||a.dragging||a.audio_probe||a.solo||a.session.running())return;
    const auto reject=[&](const wchar_t* why){notify_editor(hwnd,a,why,true);};
    try{
        auto next=std::make_shared<ljeq::AppModes>();
        if(a.app_modes)*next=*a.app_modes;
        const auto mode=a.listening_mode;
        if(command==app_assign_cmd){
            wchar_t path[4096]{};
            OPENFILENAMEW dlg{};dlg.lStructSize=sizeof(dlg);dlg.hwndOwner=hwnd;
            dlg.lpstrFile=path;dlg.nMaxFile=DWORD(std::size(path));
            dlg.lpstrFilter=L"Aplicaciones de Windows (*.exe)\0*.exe\0\0";
            dlg.lpstrTitle=L"Elegir aplicación para este modo de escucha";
            dlg.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_DONTADDTORECENT;
            if(!GetOpenFileNameW(&dlg)||mode!=a.listening_mode)return;
            const auto name=std::filesystem::path(path).filename().wstring();
            if(!next->assign(studio_ui::render_outputs::executable_key(name),mode)){
                reject(L"Revisa el nombre del archivo y el límite de 16 aplicaciones");return;
            }
            const auto info=name+L" → "+ljeq::listening_modes[mode].name+
                L"\n\nCambia el modo de toda la salida mientras esta aplicación tenga una sesión de audio activa. "
                L"Solo se guarda el nombre del ejecutable. No se abre la aplicación.";
            if(studio_ui::message(hwnd,L"Modo de escucha automático",info.c_str(),L"Asignar",L"Cancelar",true)!=IDYES)return;
        }else{
            const auto index=command-app_remove_base;
            if(index>=next->rules.size())return;
            next->rules.erase(next->rules.begin()+index);
        }
        if(!studio_ui::save_profile(app_modes_path(a),next->encode())){
            reject(L"No se pudieron guardar las asignaciones");return;
        }
        a.app_modes=next->rules.empty()?nullptr:std::move(next);
        a.monitor.watch_apps(a.app_modes);
        a.app_mode_gate.manual(ljeq::AppModes::uncertain);
        if(!a.app_modes&&a.listening_mode!=a.manual_mode)choose_listening_mode(hwnd,a,a.manual_mode,false,true);
        notify_editor(hwnd,a,command==app_assign_cmd?L"Modo asignado a la aplicación":L"Asignación eliminada");
    }catch(...){reject(L"No se pudo actualizar la asignación");}
}
void automatic_app_tick(HWND hwnd,App& a,const studio_ui::DefaultReading& m,ULONGLONG now){
    if(!a.app_modes)return;
    const auto signal=a.monitor.playing();
    if(!signal||signal->rules!=a.app_modes||signal->endpoint!=m.id||now>signal->at+1750||
       !m.endpoint_ready||m.alternate||m.cable||m.id.empty()||(a.system_dirty&&(a.route_applies||a.native_lab))||!a.session_ready||
       a.delta||a.solo||a.audio_probe||a.session.running()||a.dragging||a.gain_tracking||a.band_tracking>=0||
       a.dial_tracking>=0||a.typing_group||a.menu_loop_active||a.menu_open>=0||GetCapture()||!IsWindowEnabled(hwnd)){
        a.app_mode_gate.suspend();return;
    }
    if(const auto mode=a.app_mode_gate.observe(signal->mode,signal->at,a.manual_mode)){
        if(*mode!=a.listening_mode)choose_listening_mode(hwnd,a,*mode,false,true);
        a.app_mode_gate.complete(signal->mode,*mode==a.listening_mode);
    }
}
