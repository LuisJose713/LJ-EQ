// Called from the editor UI thread. Modal operations can pump monitor ticks,
// so validate the binding and the curve again before committing anything.
void propose_correction(HWND hwnd,App& a,bool room){
    const auto reject=[&](const wchar_t* reason){notify_editor(hwnd,a,reason,true);};
    try{
        const auto available=[&]{
            const auto profile=advanced(a);
            return !profile.domain&&!profile.has_locks()&&!profile.dynamic_enabled()&&
                !a.solo&&!a.delta&&!a.audio_probe&&!a.session.running()&&!a.dragging&&
                !a.typing_group&&!a.gain_tracking&&a.band_tracking<0&&a.dial_tracking<0;
        };
        if(!available()){
            reject(L"Finaliza la edición, Solo, Delta y la señal de prueba. Usa EQ enlazada sin bloqueos ni dinámica.");return;
        }
        const auto m=a.monitor.read();
        const auto rate=a.live_rate,mode=a.listening_mode;
        const auto output_id=a.output_id;
        const auto output_guid=a.output_guid;
        const auto output_channels=a.output_channels;
        const auto valid_device=[&](const studio_ui::DefaultReading& d){
            return d.status==S_OK&&d.endpoint_ready&&!d.alternate&&!d.cable&&!d.id.empty()&&
                d.id==m.id&&d.id==a.output_id&&d.guid==m.guid&&d.rate==rate&&d.channels==m.channels;
        };
        if(room&&(!valid_device(m)||a.model.draft().bypass)){
            reject(L"Activa el EQ y selecciona la salida física predeterminada antes de medir");return;
        }
        const auto before=ljeq::AdvancedProfileCodec::encode(advanced(a),rate);
        if(before.empty()){reject(L"Revisa la curva actual antes de continuar");return;}
        ljeq_settings_v1 proposed{};
        const auto original=a.model.draft();
        if(room?!studio_ui::measure_room(hwnd,rate,original,proposed,m.id):
                !studio_ui::import_autoeq(hwnd,rate,proposed))return;
        if(!IsWindow(hwnd))return;
        // The editor and the monitor can rebind on different ticks. Offline
        // AutoEQ edits are valid if both identities stayed unchanged.
        const auto current=a.monitor.read();
        if(!available()||a.listening_mode!=mode||a.live_rate!=rate||
           a.output_id!=output_id||a.output_guid!=output_guid||a.output_channels!=output_channels||
           current.id!=m.id||current.guid!=m.guid||current.rate!=m.rate||current.channels!=m.channels||
           (room&&!valid_device(current))||
           ljeq::AdvancedProfileCodec::encode(advanced(a),rate)!=before){
            reject(L"Cambió la salida, el modo o la curva. Se descartó la propuesta.");return;
        }
        // AutoEQ supplies a static bank, not output routing or spatial settings.
        proposed.mode=original.mode;proposed.balance=original.balance;
        proposed.width=original.width;proposed.bypass=original.bypass;
        if(!edit_recorded(a,proposed)){reject(L"Curva incompatible con la salida");return;}
        a.selected=0;a.other=proposed;a.other_selected=0;a.tone.reset();
        a.active_preset=a.last_preset=0;a.saved_name.clear();
        refresh(hwnd,a);
        notify_editor(hwnd,a,room?L"Recortes de sala aplicados · Ctrl+Z para deshacer":L"AutoEQ importado · Ctrl+Z para deshacer");
    }catch(...){reject(L"No se pudo completar la corrección");}
}

#ifdef LJEQ_NATIVE_PREFLIGHT
void offer_native_guard(HWND hwnd,App& a,const studio_ui::DefaultReading& m){
    const auto pending=[&]{
        notify_editor(hwnd,a,L"Borrador guardado. Para aplicarlo, verifica el APO propio en Audio → Ruta de audio.");
    };
    try{
        const auto revision=stored_native_revision(a,m);
        auto* const route=a.native_route.get();
        if(!revision||!route||a.solo||a.delta||a.audio_probe){pending();return;}
        const std::u16string id(m.id.begin(),m.id.end());
        using namespace studio_ui::native_advanced_detail;
        const auto path=draft_path(a.session_path,id);
        ljeq::windows::AdvancedProfile value{};
        std::string raw;
        if(!load_draft(path,id,m.rate,value,&raw)||raw.empty()||
           !std::equal(value.bands.begin(),value.bands.end(),a.dynamic.begin(),ljeq::same_dynamic_band)){
            pending();return;
        }
        wchar_t text[512]{};
        swprintf_s(text,L"Limitador True Peak 4× %ls · Techo %.2f dB · Liberación %.1f ms\n\n"
            L"El APO propio leerá la configuración al iniciar el próximo flujo. El limitador activo añade 31 muestras de retardo. "
            L"El flujo actual seguirá sin cambios.",value.peak_guard?L"activado":L"desactivado",value.ceiling,value.release);
        if(studio_ui::message(hwnd,L"Protección de picos",text,L"Aplicar",L"Cancelar",true)!=IDYES){pending();return;}
        const auto current=a.monitor.read();
        ljeq::windows::AdvancedProfile readback{};
        std::string check;
        if(a.native_route.get()!=route||a.solo||a.delta||a.audio_probe||
           !studio_ui::NativeScanBinding(m).matches(current)||stored_native_revision(a,current)!=revision||
           !load_draft(path,id,m.rate,readback,&check)||check!=raw||
           !route->submit_advanced(m.id,m.rate,m.channels,value)){pending();return;}
        a.eq_check.reset();
        notify_editor(hwnd,a,L"Enviando la protección al APO propio");
    }catch(...){pending();}
}
#endif
