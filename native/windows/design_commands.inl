// Menus, preset list, node menu and the actions of the designed interface.
// Included by editor_preview.cpp once the editing functions are declared.

double popup_scale(HWND hwnd,const App& a){
    const double device=(dpi(hwnd).dpi?dpi(hwnd).dpi:96)/96.;
    return std::max(scene_frame(hwnd,a).scale,device*.9);
}
// `count` bands over the whole spectrum with the same curve, as one undo step.
bool arrange_bands(HWND hwnd,App& a,unsigned count){
    const auto before=snapshot(a);
    const auto& s=before.settings;
    if(a.selected>=s.count)return false;
    const double centre=s.bands[a.selected].hz;
    const bool flat=!a.locks[a.active]&&std::all_of(s.bands,s.bands+s.count,[](const auto& b){
        return b.enabled&&b.gain_db==0&&!ljeq::fixed_gain(b.kind);});
    ljeq::BandSpread report{0,0,true};
    if(flat?!a.model.new_flat_layout(count):!ljeq::spread_bands(a.model,count,&report,a.locks[a.active])){
        notify_editor(hwnd,a,report.insufficient_slots?
            L"No caben todos los filtros y bandas protegidas. Elige m\u00E1s bandas. Se conserv\u00F3 la curva":
            L"No se pudieron repartir las bandas. La curva no cambi\u00F3",true);
        return false;
    }
    a.history.record(before);
    a.locks[a.active]=report.locked;
    // Stay on the band closest to the one that was being edited.
    const auto& now=a.model.draft();
    a.selected=0;
    for(unsigned i=1;i<now.count;++i)
        if(std::abs(std::log(now.bands[i].hz/centre))<std::abs(std::log(now.bands[a.selected].hz/centre)))a.selected=i;
    if(before.locks[before.active]&(1u<<before.selected))for(unsigned i=0;i<now.count;++i){
        if(locked_band(a,i)&&ljeq::identical_band(now.bands[i],s.bands[before.selected])){a.selected=i;break;}
    }
    a.active_preset=0;a.saved_name.clear();refresh(hwnd,a);
    std::wstring text=std::to_wstring(count)+L" bandas";
    if(!report.spread)text+=L". La curva no cambi\u00F3; las nuevas ocupan los huecos";
    else{
        text+=L" repartidas por todo el espectro";
        if(!flat){
            wchar_t difference[64]{};
            swprintf_s(difference,L" \u00B7 la curva var\u00EDa hasta %.1f dB",report.error_db);
            text+=report.error_db<.35?L" \u00B7 misma curva":difference;
        }
    }
    notify_editor(hwnd,a,text.c_str(),report.error_db>2.);
    return true;
}
// Volume per application, as a panel beside its sidebar button.
void open_mixer(HWND hwnd,App& a){
    constexpr auto slot=std::size(console_commands)-1;
    static_assert(console_commands[slot]==mixer_cmd);
    const double scale=popup_scale(hwnd,a);
    const HWND button=a.console_nav[slot];
    RECT r{};POINT anchor{LONG(12*scale),LONG(56*scale)};
    if(button&&IsWindowVisible(button)&&GetWindowRect(button,&r))anchor={r.right+LONG(18*scale),r.top-LONG(10*scale)};
    else ClientToScreen(hwnd,&anchor);
    studio_ui::toggle_app_mixer(hwnd,a.background_services,anchor,scale,button);
    if(button)InvalidateRect(button,nullptr,FALSE);
}
// Header captions open the same commands the menu bar held.
void open_header_menu(HWND hwnd,App& a,unsigned index){
    if(index>=a.menu_buttons.size()||!a.menu_buttons[index])return;
    const auto items=header_menu(hwnd,a,index);
    RECT r{};GetWindowRect(a.menu_buttons[index],&r);
    a.menu_open=int(index);refresh_view(hwnd);update_view(hwnd,a);
    studio_ui::popup::Style style;style.scale=popup_scale(hwnd,a);style.width=276;
    SetForegroundWindow(hwnd);
    const UINT command=studio_ui::popup::track(hwnd,items,style,{r.left,r.bottom+LONG(6*style.scale)});
    a.menu_open=-1;refresh_view(hwnd);
    if(command)SendMessageW(hwnd,WM_COMMAND,command,0);
}
void open_preset_list(HWND combo,App& a){
    const HWND hwnd=GetParent(combo);
    if(!IsWindowEnabled(combo))return;
    const auto count=static_cast<unsigned>(std::max<LRESULT>(0,SendMessageW(combo,CB_GETCOUNT,0,0)));
    const auto current=SendMessageW(combo,CB_GETCURSEL,0,0);
    const auto text=[&](unsigned i){
        wchar_t label[192]{};
        const auto n=SendMessageW(combo,CB_GETLBTEXTLEN,i,0);
        if(n>=0&&n<192)SendMessageW(combo,CB_GETLBTEXT,i,reinterpret_cast<LPARAM>(label));
        return std::wstring(label);
    };
    const auto row=[&](unsigned i){
        auto item=entry(text(i).c_str(),i+1,int(i)==current);
        if(item.label.rfind(L"Equipo: ",0)==0)item.label.erase(0,8);
        return item;
    };
    std::vector<studio_ui::popup::Item> items;
    if(count)items.push_back(row(0));
    items.push_back(divider_entry());
    for(unsigned i=1;i<=music_count&&i<count;++i)items.push_back(row(i));
    items.push_back(divider_entry());
    const auto group=[&](const wchar_t* name,unsigned from,unsigned to){
        auto parent=entry(name,0);
        for(unsigned i=from;i<to&&i<count;++i){parent.children.push_back(row(i));parent.checked|=int(i)==current;}
        if(!parent.children.empty())items.push_back(std::move(parent));
    };
    group(L"Equipo",music_count+1,normal_presets+1);
    group(L"Voz",normal_presets+1,total_presets+1);
    group(L"Escenas de escucha",first_scene,count);
    studio_ui::popup::Style style;style.scale=popup_scale(hwnd,a);style.width=214;
    RECT r{};GetWindowRect(combo,&r);
    const LONG width=LONG(style.width*style.scale);
    a.preset_open=true;refresh_view(hwnd);update_view(hwnd,a);
    const UINT chosen=studio_ui::popup::track(hwnd,items,style,{(r.left+r.right-width)/2,r.bottom+LONG(8*style.scale)});
    a.preset_open=false;refresh_view(hwnd);
    if(chosen){
        a.saved_name.clear();
        SendMessageW(combo,CB_SETCURSEL,chosen-1,0);
        SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(preset_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(combo));
        if(a.active_preset)a.last_preset=a.active_preset;
    }
}
// The combo box keeps its items and accessibility; only its list is drawn.
LRESULT CALLBACK preset_picker(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,preset_picker,id);return DefSubclassProc(h,msg,wp,lp);}
    const bool click=msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK;
    const bool key=(msg==WM_KEYDOWN&&(wp==VK_F4||wp==VK_SPACE||wp==VK_RETURN))||(msg==WM_SYSKEYDOWN&&wp==VK_DOWN);
    if(click||key){
        SetFocus(h);
        open_preset_list(h,*reinterpret_cast<App*>(data));
        return 0;
    }
    return DefSubclassProc(h,msg,wp,lp);
}
// Right click on a node.
void open_node_menu(HWND hwnd,App& a,unsigned band,POINT screen){
    if(band>=a.model.draft().count||a.solo&&a.selected!=band||a.audio_probe)return;
    a.selected=band;fields(a);refresh_view(hwnd);update_view(hwnd,a);
    const auto& b=a.model.draft().bands[band];
    std::vector<studio_ui::popup::Item> items;
    items.push_back(entry(L"Bloquear banda",lock_band_cmd,locked_band(a,band)));
    items.push_back(entry(b.enabled?L"Desactivar":L"Activar",enable_id));
    items.push_back(entry(L"Solo",solo_id,a.solo,IsWindowEnabled(a.solo_button)!=FALSE||a.solo));
    items.push_back(divider_entry());
    items.push_back(entry(L"Bell",kind_base,b.kind==LJEQ_BELL));
    items.push_back(entry(L"Shelf de graves",kind_base+1,b.kind==LJEQ_LOW));
    items.push_back(entry(L"Shelf de agudos",kind_base+2,b.kind==LJEQ_HIGH));
    items.push_back(entry(L"Pasa altos 12 dB/oct",pass_base,b.kind==LJEQ_HPF));
    items.push_back(entry(L"Pasa altos 24 dB/oct",pass_base+1,b.kind==LJEQ_HPF24));
    items.push_back(entry(L"Pasa bajos 12 dB/oct",pass_base+2,b.kind==LJEQ_LPF));
    items.push_back(entry(L"Pasa bajos 24 dB/oct",pass_base+3,b.kind==LJEQ_LPF24));
    items.push_back(entry(L"Notch",notch_cmd,b.kind==LJEQ_NOTCH));
    items.push_back(divider_entry());
    items.push_back(entry(L"Ganancia a 0 dB",zero_band_cmd,false,!ljeq::fixed_gain(b.kind)));
    items.push_back(entry(ljeq::fixed_gain(b.kind)?(b.kind==LJEQ_NOTCH?L"Q a 4.00":L"Q a 0.71"):
        b.kind==LJEQ_BELL?L"Q a 1.00":L"Pendiente a 1.00",unit_q_cmd));
    if(locked_band(a,band))for(auto& item:items)if(item.command!=lock_band_cmd&&item.command!=solo_id)item.enabled=false;
    studio_ui::popup::Style style;style.scale=popup_scale(hwnd,a);style.width=224;style.row=26;
    style.title=L"Banda "+std::to_wstring(band+1)+L" \u00B7 "+short_hz(b.hz)+L" Hz";
    const UINT command=studio_ui::popup::track(hwnd,items,style,{screen.x+LONG(14*style.scale),screen.y});
    if(command)SendMessageW(hwnd,WM_COMMAND,command,0);
}

bool apply_finding(HWND hwnd,App& a,unsigned kind){
    auto s=a.model.draft();
    if(kind==find_clip)s.preamp_db=auto_preamp_for(a);
    else if(kind==find_air){
        unsigned top=0;
        for(unsigned i=1;i<s.count;++i)if(s.bands[i].hz>s.bands[top].hz)top=i;
        for(unsigned i=0;i<s.count;++i)if(i!=top&&s.bands[i].hz>8000&&s.bands[i].gain_db!=0)s.bands[i].gain_db=0;
        auto& b=s.bands[top];b.kind=LJEQ_HIGH;b.hz=10000;b.gain_db=-3;b.enabled=1;
    }else{
        for(unsigned i=0;i<s.count;++i)if(s.bands[i].hz<200&&s.bands[i].gain_db>0)s.bands[i].gain_db/=2;
    }
    return commit_band_edit(hwnd,a,s,true);
}

// C++ source with the biquad coefficients of the current static curve.
void export_coefficients(HWND hwnd,App& a){
    ljeq::Prepared prepared{};
    if(!ljeq::EditorModel::coefficients(a.model.draft(),a.live_rate,prepared)){
        notify_editor(hwnd,a,L"No se pudieron calcular los coeficientes",true);return;
    }
    wchar_t path[MAX_PATH]=L"ljeq_coeficientes.h";
    OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=hwnd;
    dialog.lpstrFilter=L"Cabecera C++ (*.h)\0*.h\0Todos los archivos\0*.*\0";
    dialog.lpstrFile=path;dialog.nMaxFile=MAX_PATH;dialog.lpstrDefExt=L"h";
    dialog.lpstrTitle=L"Exportar coeficientes C++";
    dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_HIDEREADONLY;
    if(!GetSaveFileNameW(&dialog))return;
    std::string out="// LJ-EQ: biquads (direct form II transposed) del EQ est\xC3\xA1tico.\n"
                    "// y = b0*x + z1; z1 = b1*x - a1*y + z2; z2 = b2*x - a2*y\n#pragma once\n\n";
    char line[256]{};
    std::snprintf(line,sizeof(line),"constexpr double ljeq_sample_rate = %u;\nconstexpr double ljeq_preamp_gain = %.17g;\n",
                  a.live_rate,prepared.gain);
    out+=line;
    std::snprintf(line,sizeof(line),"struct LjeqBiquad { double b0, b1, b2, a1, a2; };\nconstexpr LjeqBiquad ljeq_stages[%u] = {\n",
                  unsigned(std::max<size_t>(1,prepared.count)));
    out+=line;
    for(size_t i=0;i<prepared.count;++i){
        const auto& c=prepared.stages[i];
        std::snprintf(line,sizeof(line),"    {%.17g, %.17g, %.17g, %.17g, %.17g},\n",c.b0,c.b1,c.b2,c.a1,c.a2);
        out+=line;
    }
    if(!prepared.count)out+="    {1, 0, 0, 0, 0},\n";
    out+="};\n";
    const bool saved=studio_ui::save_profile(path,out);
    notify_editor(hwnd,a,saved?L"Coeficientes exportados":L"No se pudo guardar el archivo",!saved);
}

void show_shortcut_help(HWND hwnd,const App& a){
    std::wstring text=L"Espacio: se\u00F1al de prueba\nB: bypass\nS: solo de la banda\nRePag / AvPag: banda anterior o siguiente\n"
        L"Flechas: ganancia y frecuencia de la banda (May\u00FAs: ajuste fino)\nRueda sobre un nodo: Q\nDoble clic: ganancia a 0 dB\n"
        L"F8 panel de banda \u00B7 F9 barra lateral \u00B7 F11 solo curva\nCtrl+E: exportar coeficientes C++\n\n";
    for(unsigned i=0;i<a.shortcuts.size();++i){
        if(a.shortcuts[i]=='-')continue;
        text+=std::wstring(L"Ctrl+")+static_cast<wchar_t>(a.shortcuts[i])+L": "+shortcut_actions[i].name+L"\n";
    }
    studio_ui::message(hwnd,L"Atajos de teclado",text.c_str(),L"Entendido");
}

// Actions of the controls and menu entries that are new in the design.
// Returns false for every other command.
bool design_command(HWND hwnd,App& a,UINT id,UINT event,LPARAM lp){
    if(lp&&event!=BN_CLICKED)return false;
    const auto redraw=[&]{refresh_view(hwnd);};
    const auto relayout=[&]{layout(hwnd,a);refresh_view(hwnd);};
    const auto say=[&](const wchar_t* text){notify_editor(hwnd,a,text);};
    const bool on_a=a.editing_a||!a.compare_slot;
    if(id==lock_band_cmd){
        if(a.dragging||a.audio_probe||a.solo||a.selected>=a.model.draft().count)return true;
        a.history.record(snapshot(a));
        a.locks[a.active]^=1u<<a.selected;
        fields(a);update_history_buttons(a);queue_session(hwnd,a);redraw();
        say(locked_band(a,a.selected)?L"Banda bloqueada":L"Banda desbloqueada");
        return true;
    }
    if(id==listening_picker_cmd){
        RECT r{};GetWindowRect(a.listening_picker,&r);
        studio_ui::popup::Style style;style.scale=popup_scale(hwnd,a);style.width=264;style.title=L"MODO DE ESCUCHA";
        const auto choice=studio_ui::popup::track(hwnd,listening_items(a),style,{r.left,r.bottom+LONG(6*style.scale)});
        if(choice)SendMessageW(hwnd,WM_COMMAND,choice,0);
        return true;
    }
    if(!lp&&(id==app_assign_cmd||(id>=app_remove_base&&id<app_remove_base+ljeq::AppModes::limit))){
        edit_app_modes(hwnd,a,id);return true;
    }
    if(!lp&&((id>=listening_base&&id<listening_base+ljeq::listening_modes.size())||id==reset_listening_cmd)){
        const bool reset=id==reset_listening_cmd;
        choose_listening_mode(hwnd,a,reset?a.listening_mode:id-listening_base,reset);
        return true;
    }
    if(id==ab_a_cmd||id==ab_b_cmd){
        if(a.dragging)return true;
        const bool wants_a=id==ab_a_cmd;
        if(wants_a==on_a)return true;
        if(a.compare_slot)SendMessageW(hwnd,WM_COMMAND,compare_cmd,0);
        else{
            a.compare_slot=snapshot(a);a.editing_a=false;a.reference_rate=0;
            a.system_dirty=true;submit_system_profile(a);
            update_history_buttons(a);say(L"Curva B: copia de A. Edita y compara");
        }
        a.level_dirty=true;redraw();return true;
    }
    if(id==ab_copy_cmd){
        if(a.dragging)return true;
        const bool first=!a.compare_slot;
        a.compare_slot=snapshot(a);
        if(first)a.editing_a=true;
        a.reference_rate=0;a.level_dirty=true;a.system_dirty=true;submit_system_profile(a);
        update_history_buttons(a);
        say(on_a?L"Curva A copiada en B":L"Curva B copiada en A");redraw();return true;
    }
    if(id==level_cmd){
        a.auto_gain=!a.auto_gain;clear_comparison(a);request_listening(a);
        if(!a.auto_gain)say(L"Auto Gain desactivado: A y B suenan a su nivel real");
        else if(curve_reaches_audio(a)&&!a.session.running())
            say(L"Auto Gain activado: al comparar se baja el lado m\u00E1s fuerte");
        else say(L"Auto Gain requiere una salida vinculada o el APO propio compatible");
        redraw();return true;
    }
    if(id==delta_cmd){
        if(!a.delta){if(const auto* why=delta_blocker(a)){say(why);return true;}}
        a.delta=!a.delta;request_listening(a);
        say(a.delta?L"\u0394 Delta: solo se oye lo que cambia el ecualizador":L"\u0394 Delta desactivado: sonido completo");
        redraw();return true;
    }
    if(id==hpf_cmd||id==lpf_cmd||id==notch_cmd||(id>=pass_base&&id<pass_base+4)){
        if(a.selected>=a.model.draft().count||a.solo||a.audio_probe||a.dragging)return true;
        auto s=a.model.draft();auto& b=s.bands[a.selected];
        // A second press on the HPF or LPF button changes the slope.
        unsigned kind=LJEQ_NOTCH;
        if(id==hpf_cmd)kind=!b.enabled&&ljeq::high_pass(b.kind)?b.kind:b.kind==LJEQ_HPF?LJEQ_HPF24:LJEQ_HPF;
        else if(id==lpf_cmd)kind=!b.enabled&&ljeq::low_pass(b.kind)?b.kind:b.kind==LJEQ_LPF?LJEQ_LPF24:LJEQ_LPF;
        else if(id>=pass_base&&id<pass_base+4){
            constexpr unsigned kinds[]={LJEQ_HPF,LJEQ_HPF24,LJEQ_LPF,LJEQ_LPF24};
            kind=kinds[id-pass_base];
        }
        if(b.kind==kind&&b.enabled)return true;
        const bool cut=kind!=LJEQ_NOTCH;
        const bool was_cut=ljeq::high_pass(b.kind)||ljeq::low_pass(b.kind);
        if(cut&&!was_cut)b.q=ljeq::default_cut_q;
        else if(!cut&&b.kind!=kind)b.q=4;
        b.kind=kind;b.enabled=1;
        commit_band_edit(hwnd,a,s,true);redraw();return true;
    }
    if(id==latency_cmd){
        if(a.dragging||a.solo||a.audio_probe||a.session.running())return true;
        if(!a.linear_requested){
            const auto m=a.monitor.read();
            if(!can_use_linear(a,m)){
                say(L"La fase lineal necesita estéreo enlazado, EQ estática y Equalizer APO en mezcla final");return true;
            }
            const auto delay=ljeq::linear_phase_delay(m.rate);
            const auto info=L"El filtro FIR añade "+std::to_wstring(delay)+L" muestras de retardo (unos "+
                std::to_wstring((1000*delay+m.rate/2)/m.rate)+L" ms). La fase se muestra sin ese retardo. "
                L"Al salir de Studio se restaura la fase mínima.";
            if(studio_ui::message(hwnd,L"Fase lineal",info.c_str(),L"Activar",L"Cancelar",true)!=IDYES)return true;
            const auto current=a.monitor.read();
            if(current.id!=m.id||current.rate!=m.rate||!can_use_linear(a,current))return true;
        }
        a.linear_requested=!a.linear_requested;a.system_dirty=true;
        submit_system_profile(a);redraw();return true;
    }
    if(id==band_curves_cmd){a.band_curves=!a.band_curves;a.band_cache_valid=false;redraw();return true;}
    if(id==target_cmd){a.target=(a.target+1)%3;relayout();return true;}
    if(id==smooth_cmd){a.smoothing=(a.smoothing+1)%4;a.envelope_valid=false;relayout();return true;}
    if(id==capture_cmd){
        if(a.capture_valid)a.capture_valid=false;
        else if(analyzer_target(a,a.captured))a.capture_valid=true;
        else say(L"No hay espectro para capturar. Reproduce audio o usa la se\u00F1al de prueba");
        relayout();return true;
    }
    if(id>=range_base&&id<range_base+4){a.graph_range=id-range_base;a.curve_valid=false;redraw();return true;}
    if(id==pro_meter_cmd){a.pro_meter=!a.pro_meter;redraw();return true;}
    if(id==input_trace_cmd){
        a.input_trace=!a.input_trace;a.input_trace_valid=false;a.next_spectrum_sample=0;
        if(a.input_trace&&!a.workspace_view.spectrum)SendMessageW(hwnd,WM_COMMAND,view_spectrum_cmd,0);
        if(a.input_trace)say(L"IN en color de acento y OUT relleno. IN requiere una sola salida con señal");
        redraw();return true;
    }
    if(id==clip_reset_cmd){
        a.monitor.reset_peak();a.session.reset_peak();a.reading.true_peak=0;
        a.clip_reset_frame=a.reading.meter.audio.audio.frames;
        a.clip_blocks_seen=a.reading.meter.audio.audio.clip_blocks;
        a.clip_latched=false;redraw();return true;
    }
    if(id==export_cmd){export_coefficients(hwnd,a);return true;}
    if(id==revert_cmd){
        if(a.last_preset&&a.preset){
            SendMessageW(a.preset,CB_SETCURSEL,a.last_preset,0);
            SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(preset_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(a.preset));
        }else if(a.history.can_undo()){
            for(unsigned i=0;i<128&&a.history.can_undo();++i)SendMessageW(hwnd,WM_COMMAND,undo_cmd,0);
        }
        return true;
    }
    if(id==zero_band_cmd||id==unit_q_cmd){
        auto s=a.model.draft();if(a.selected>=s.count||a.solo&&id==unit_q_cmd)return true;
        auto& b=s.bands[a.selected];
        if(id==zero_band_cmd){if(b.gain_db==0||ljeq::fixed_gain(b.kind))return true;b.gain_db=0;}
        else if(ljeq::uses_q(b.kind)){
            const double q=b.kind==LJEQ_NOTCH?4.:ljeq::fixed_gain(b.kind)?ljeq::default_cut_q:1.;
            if(b.q==q)return true;b.q=q;
        }
        else{if(b.slope==1)return true;b.slope=1;}
        commit_band_edit(hwnd,a,s,true);redraw();return true;
    }
    if(id==fix_all_cmd){
        for(unsigned kind:{find_air,find_low,find_clip}){
            const auto found=observations(a);
            if(std::any_of(found.begin(),found.end(),[&](const Finding& f){return f.kind==kind;})){
                apply_finding(hwnd,a,kind);
                ensure_curve(hwnd,a,studio(hwnd));
            }
        }
        redraw();return true;
    }
    if(id>=fix_one_base&&id<fix_one_base+3){apply_finding(hwnd,a,id-fix_one_base);redraw();return true;}
    if(id==panel_close_cmd){a.show_observations=false;redraw();return true;}
    if(id==spread_cmd){if(!a.dragging)arrange_bands(hwnd,a,a.model.draft().count);return true;}
    if(id==shortcut_help_cmd){show_shortcut_help(hwnd,a);return true;}
    if(id>band_count_base&&id<=band_count_base+LJEQ_MAX_BANDS){
        const unsigned wanted=id-band_count_base;
        for(unsigned i=0;i<band_choices.size();++i)if(band_choices[i]==wanted){
            SendMessageW(a.count,CB_SETCURSEL,i,0);
            SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(count_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(a.count));
        }
        return true;
    }
    return false;
}

// Single-key shortcuts of the design. Never while typing a value.
bool design_key(HWND hwnd,App& a,const MSG& msg){
    wchar_t cls[32]{};GetClassNameW(msg.hwnd,cls,32);
    if(!_wcsicmp(cls,L"Edit")||!_wcsicmp(cls,L"ComboBox")||(GetKeyState(VK_SHIFT)&0x8000))return false;
    UINT command=0;
    if(msg.wParam==VK_SPACE&&msg.hwnd==hwnd)command=test_id; // buttons keep their own Space
    else if(msg.wParam=='B')command=bypass_id;
    else if(msg.wParam=='S')command=solo_id;
    else if(msg.wParam=='D')command=delta_cmd;
    if(!command)return false;
    if(!(msg.lParam&(1LL<<30))&&!a.dragging)SendMessageW(hwnd,WM_COMMAND,command,0);
    return true;
}

// ---- Pointer on the painted surface ----------------------------------------
POINT screen_point(HWND hwnd,double x,double y){
    const double scale=scene_frame(hwnd,*reinterpret_cast<const App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA))).scale;
    POINT p{LONG(x*scale),LONG(y*scale)};ClientToScreen(hwnd,&p);return p;
}
// Clicks on the observations panel, which floats over the graph.
bool panel_click(HWND hwnd,App& a,double x,double y){
    if(!a.show_observations||!a.advisor_visible)return false;
    const auto L=scene_frame(hwnd,a).layout;
    if(L.curve_only||L.compact)return false;
    const auto found=observations(a);
    const auto box=Scene::observation_panel(L,found.size());
    if(!box.contains(x,y))return false;
    UINT command=0;
    if(Scene::observation_close(box).contains(x,y))command=panel_close_cmd;
    else if(!found.empty()&&Scene::observation_fix_all(box).contains(x,y))command=fix_all_cmd;
    else for(unsigned i=0;i<found.size();++i)
        if(Scene::observation_action(Scene::observation_row(box,i)).contains(x,y))command=fix_one_base+found[i].kind;
    if(command)SendMessageW(hwnd,WM_COMMAND,command,0);
    return true;
}
// Crosshair and readout follow the pointer over the graph.
void track_cursor(HWND hwnd,App& a,double x,double y,bool inside){
    const auto L=scene_frame(hwnd,a).layout;
    const auto graph=L.graph();
    const bool next=inside&&!L.graphic&&!L.bare()&&graph.contains(x,y);
    if(!next&&!a.cursor_in_graph)return;
    if(next&&!a.cursor_in_graph){
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
        TrackMouseEvent(&track);
    }
    a.cursor_in_graph=next;a.cursor_x=x;a.cursor_y=y;
    refresh_view(hwnd);
}
// The wheel over a node changes its Q or slope.
bool wheel_band(HWND hwnd,App& a,double x,double y,int delta){
    if(a.dragging||a.solo||a.audio_probe)return false;
    const unsigned hit=hit_band(hwnd,a,x,y);
    auto s=a.model.draft();
    if(hit>=s.count)return false;
    if(locked_band(a,hit))return true;
    a.selected=hit;
    auto& b=s.bands[hit];
    const double factor=std::exp(double(delta)*.0015); // wheel up raises Q
    if(ljeq::uses_q(b.kind))b.q=std::clamp(b.q*factor,.25,10.);
    else b.slope=std::clamp(b.slope*factor,.1,1.);
    const auto& old=a.model.draft().bands[hit];
    if(b.q!=old.q||b.slope!=old.slope){b.enabled=1;commit_band_edit(hwnd,a,s,true);}
    else fields(a);
    refresh_view(hwnd);
    return true;
}
