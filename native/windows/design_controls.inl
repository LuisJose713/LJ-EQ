// Placement, painting and input of the native controls over the designed
// window. Included by editor_preview.cpp after design_paint.inl. Every control
// keeps its own behaviour; its face is cut from the same rendered scene, so
// controls and background line up to the pixel at any size.

struct SceneFrame {double scale=1;dsn::Layout layout;};

// Compact windows keep the DPI scale; the full interface is fitted to the
// client area so it looks the same from small laptops to 5K displays.
SceneFrame scene_frame(HWND hwnd,const App& a){
    RECT r{};GetClientRect(hwnd,&r);
    const auto kept=studio(hwnd);
    SceneFrame f;
    const bool compact=kept.compact();
    const double device=dpi(hwnd).dpi?dpi(hwnd).dpi/96.:1.;
    f.scale=compact?device:dsn::scale_for(r.right,r.bottom);
    auto& L=f.layout;
    L.W=r.right/f.scale;L.H=r.bottom/f.scale;
    L.compact=compact;L.curve_only=kept.minimal();L.graphic=compact?kept.graphic:a.graphic;
    L.sidebar=a.workspace_view.sidebar;L.band_panel=a.workspace_view.band_panel;
    L.meters=a.workspace_view.meters;
    L.waterfall=a.show_fall&&a.workspace_view.spectrum;
    L.waterfall_available=studio_ui::current_theme!=studio_ui::Theme::consola;
    L.target_w=a.target_w;L.smooth_w=a.smooth_w;L.capture_w=a.capture_w;L.observations_w=a.observations_w;
    return f;
}

// Captions that depend on the state, measured before the layout is used.
void update_captions(App& a){
    static constexpr const wchar_t* targets[]={L"ninguno",L"c\u00E1lido",L"voz clara"};
    static constexpr const wchar_t* smoothing[]={L"1/24",L"1/12",L"1/6",L"1/3"};
    a.target_label=std::wstring(L"Objetivo: ")+targets[a.target%3];
    a.smooth_label=std::wstring(L"Suavizado ")+smoothing[a.smoothing%4]+L" oct";
    const auto width=[&](const wchar_t* t){return a.painter.measure(t,sans(12))+17.;};
    a.target_w=width(a.target_label.c_str());
    a.smooth_w=width(a.smooth_label.c_str());
    a.capture_w=width(a.capture_valid?L"Borrar captura":L"Capturar espectro");
    const auto found=observations(a);
    a.observations_label=found.empty()?std::wstring(L"Todo en orden"):
        found.size()==1?std::wstring(L"1 observaci\u00F3n"):std::to_wstring(found.size())+L" observaciones";
    a.observations_w=a.painter.measure(a.observations_label.c_str(),sans(12))+39.;

    // Level of the reference against the current curve.
    if(a.level_dirty){
    a.level_dirty=false;
    a.level_matched=true;a.level_text=L"Igualado 0.0 dB";
    if(a.compare_slot){
        const auto& saved=*a.compare_slot;
        ljeq::AdvancedProfile reference{};
        reference.domain=saved.domain;reference.active=saved.active;
        reference.first=saved.active?saved.other:saved.settings;
        reference.second=saved.active?saved.settings:saved.other;
        reference.dynamic=saved.dynamic;
        ljeq::ABLevel report{};
        if(ljeq::estimate_ab_profiles(reference,advanced(a),a.live_rate,report,a.editing_a)){
            const double delta=report.b_db-report.a_db;
            if(std::abs(delta)>=.05){a.level_matched=false;a.level_text=L"B \u2212 A "+signed_text(delta)+L" dB";}
        }else{a.level_matched=false;a.level_text=L"Sin igualar";}
    }
    }

    const auto& s=a.model.draft();
    a.status_text.clear();
    if(a.solo)a.status_text=L"SOLO \u00B7 banda "+std::to_wstring(a.selected+1);
    else if(s.bypass)a.status_text=L"BYPASS";
    // As in the design: the label is the peak of the filters alone; the
    // margin under the preamp slider is the figure that includes the preamp.
    else if(a.curve_valid&&a.curve_readout.valid)
        a.status_text=L"Pico de curva "+signed_text(std::max(0.,a.curve_readout.peak_db-s.preamp_db))+L" dB";

    a.device_name=a.session.running()?L"Prueba interna (PCM)":output_label(a);
    const auto rate=a.session.running()?test_rate:a.monitor.running()?a.display_rate:0u;
    wchar_t info[64]{};
    if(rate)swprintf_s(info,L"%.5g kHz \u00B7 %ls",rate/1000.,a.output_signal||a.session.running()?L"en vivo":L"sin se\u00F1al");
    else wcscpy_s(info,L"Sin se\u00F1al");
    a.device_info=info;
}

// Peak hold of the output meters (about a second and a half) and the latch.
void update_meters(App& a){
    const auto& m=a.reading.meter.audio.audio;
    const bool available=a.reading.running&&a.reading.meter_status==LJEQ_OK&&m.frames>0;
    const auto now=GetTickCount64();
    for(unsigned i=1;i<3;++i){
        if(!available){a.hold_db[i]=-200;continue;}
        const double peak=ljeq::console_meter_linear(i==2?m.peak_r:m.peak_l,true).db;
        if(peak>=a.hold_db[i]||now-a.hold_at[i]>1500){a.hold_db[i]=peak;a.hold_at[i]=now;}
    }
    if(available&&(m.peak_l>=1.f||m.peak_r>=1.f||m.clip_blocks>a.clip_blocks_seen))a.clip_latched=true;
    a.clip_blocks_seen=available?m.clip_blocks:0;
}

// Curve of every band alone, for the optional overlay.
void update_band_curves(App& a){
    if(!a.band_curves){a.band_cache.clear();a.band_cache_valid=false;return;}
    if(a.band_cache_valid)return;
    a.band_cache_valid=ljeq::active_band_previews(a.model,a.band_cache);
}

std::uint64_t backdrop_signature(const App& a,const dsn::Layout& L,int w,int h){
    std::uint64_t key=1469598103934665603ull;
    const auto mix=[&](std::uint64_t v){key=(key^v)*1099511628211ull;};
    mix(std::uint64_t(w));mix(std::uint64_t(h));mix(studio_ui::theme_revision);
    mix((L.compact?1u:0u)|(L.curve_only?2u:0u)|(L.graphic?4u:0u)|(L.sidebar?8u:0u)|
        (L.band_panel?16u:0u)|(L.meters?32u:0u));
    (void)a;
    return key;
}

// Draws `region` (client pixels, the whole client area when null) into the
// scene bitmap.
bool render_scene(HWND hwnd,App& a,const RECT* region){
    RECT client{};GetClientRect(hwnd,&client);
    const int w=client.right,h=client.bottom;
    if(w<=0||h<=0||!a.painter.initialize())return false;
    ensure_curve(hwnd,a,studio(hwnd));
    update_band_curves(a);
    update_captions(a);
    const auto f=scene_frame(hwnd,a);
    const bool resized=a.scene.width()!=w||a.scene.height()!=h;
    if(!a.scene.ensure(w,h)||!a.backdrop.ensure(w,h))return false;
    const auto key=backdrop_signature(a,f.layout,w,h);
    if(key!=a.backdrop_key){paint_backdrop(a.backdrop,f.layout,f.scale);a.backdrop_key=key;}
    RECT area=client;
    if(region&&!resized&&!IntersectRect(&area,&client,region))return false;
    display_range(a);
    a.vector_rendered=false;
    for(int attempt=0;attempt<2;++attempt){
        if(!a.painter.begin(a.scene.dc(),area,f.scale))return false;
        a.painter.backdrop(a.backdrop.bits(),unsigned(w),unsigned(h),key);
        const DRect clip{area.left/f.scale,area.top/f.scale,(area.right-area.left)/f.scale,(area.bottom-area.top)/f.scale};
        Scene{a,a.painter,f.layout,clip}.all();
        if(a.painter.end()){a.vector_rendered=true;break;}
        a.painter.release_device();
    }
    GdiFlush();
    return a.vector_rendered;
}

// A new audio block only changes the analyzer, the waterfall and the meters.
std::array<RECT,3> live_rects(HWND hwnd,const App& a){
    const auto f=scene_frame(hwnd,a);
    const auto& L=f.layout;
    std::array<RECT,3> out{};
    unsigned n=0;
    for(const auto& r:{L.graph(),L.fall(),L.output()}){
        if(!r.empty())out[n]={LONG(std::floor(r.x*f.scale)),LONG(std::floor(r.y*f.scale)),
                              LONG(std::ceil(r.right()*f.scale)),LONG(std::ceil(r.bottom()*f.scale))};
        ++n;
    }
    return out;
}
void invalidate_live(HWND hwnd,App& a,bool everything){
    if(everything){InvalidateRect(hwnd,nullptr,FALSE);return;}
    for(const auto& r:live_rects(hwnd,a))if(!IsRectEmpty(&r))InvalidateRect(hwnd,&r,FALSE);
}
// The live rectangles that need painting, when nothing else does.
unsigned live_update(HWND hwnd,const App& a,std::array<RECT,3>& parts){
    RECT client{};GetClientRect(hwnd,&client);
    if(a.scene.width()!=client.right||a.scene.height()!=client.bottom||!a.vector_rendered)return 0;
    const HRGN dirty=CreateRectRgn(0,0,0,0),cover=CreateRectRgn(0,0,0,0),rest=CreateRectRgn(0,0,0,0);
    unsigned count=0;
    if(dirty&&cover&&rest&&GetUpdateRgn(hwnd,dirty,FALSE)>NULLREGION){
        const auto live=live_rects(hwnd,a);
        for(const auto& r:live)if(!IsRectEmpty(&r)){
            if(const HRGN one=CreateRectRgnIndirect(&r)){CombineRgn(cover,cover,one,RGN_OR);DeleteObject(one);}
        }
        if(CombineRgn(rest,dirty,cover,RGN_DIFF)==NULLREGION)
            for(const auto& r:live)if(!IsRectEmpty(&r)&&RectInRegion(dirty,&r))parts[count++]=r;
    }
    for(const HRGN region:{dirty,cover,rest})if(region)DeleteObject(region);
    return count;
}

RECT child_area(HWND parent,HWND child){
    RECT r{};GetWindowRect(child,&r);
    MapWindowPoints(nullptr,parent,reinterpret_cast<POINT*>(&r),2);
    return r;
}
// Paint one control from the scene into its own DC.
bool paint_from_scene(HWND child,App& a,HDC dc){
    const HWND parent=GetParent(child);
    if(!parent||!dc)return false;
    const RECT r=child_area(parent,child);
    if(r.right<=r.left||r.bottom<=r.top)return false;
    // The window paint leaves a current scene behind. Render only this
    // control's area again so hover and focus states are up to date.
    if(!render_scene(parent,a,&r))return false;
    return BitBlt(dc,0,0,r.right-r.left,r.bottom-r.top,a.scene.dc(),r.left,r.top,SRCCOPY)!=FALSE;
}
bool is_edit_field(const App& a,HWND h){return h==a.hz||h==a.gain||h==a.q||h==a.slope||h==a.preamp;}
// After painting the window, hand every visible control its part of it.
void push_children(HWND hwnd,App& a,const RECT* area=nullptr){
    for(HWND child=GetWindow(hwnd,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        if(!(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE))continue;
        const RECT r=child_area(hwnd,child);
        RECT touched{};
        if(area&&!IntersectRect(&touched,area,&r))continue;
        if(is_edit_field(a,child)&&GetFocus()==child){InvalidateRect(child,nullptr,FALSE);continue;}
        if(HDC dc=GetDC(child)){
            BitBlt(dc,0,0,r.right-r.left,r.bottom-r.top,a.scene.dc(),r.left,r.top,SRCCOPY);
            ReleaseDC(child,dc);
            ValidateRect(child,nullptr);
        }
    }
}

// Controls painted by their own window procedure (combo box, sliders, knobs).
LRESULT CALLBACK scene_face(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,scene_face,id);return DefSubclassProc(h,msg,wp,lp);}
    auto& a=*reinterpret_cast<App*>(data);
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT||msg==WM_PRINTCLIENT){
        ControlPaint paint(h,msg,wp,lp);
        if(paint.dc&&!paint_from_scene(h,a,paint.dc)){
            RECT r{};GetClientRect(h,&r);FillRect(paint.dc,&r,a.background);
        }
        return 0;
    }
    const auto result=DefSubclassProc(h,msg,wp,lp);
    if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_ENABLE||msg==CB_SETCURSEL||msg==TBM_SETPOS||msg==WM_UPDATEUISTATE)
        InvalidateRect(h,nullptr,FALSE);
    return result;
}

// Vertical band faders and the preamp slider follow the painted thumb.
LRESULT CALLBACK scene_slider(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,scene_slider,id);return DefSubclassProc(h,msg,wp,lp);}
    auto& a=*reinterpret_cast<App*>(data);
    const HWND parent=GetParent(h);
    const bool horizontal=h==a.gain_slider;
    // The panel is painted over the faders. Leave its buttons and background
    // to the parent window so a click cannot move a hidden thumb.
    if(msg==WM_NCHITTEST&&!horizontal&&a.show_observations&&a.advisor_visible){
        const auto f=scene_frame(parent,a);
        POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        if(!f.layout.bare()&&ScreenToClient(parent,&p)&&
           Scene::observation_panel(f.layout,observations(a).size()).contains(p.x/f.scale,p.y/f.scale))
            return HTTRANSPARENT;
    }
    const auto follow=[&](){
        RECT r{};GetClientRect(h,&r);
        const double scale=scene_frame(parent,a).scale,half=7.*scale;
        int tick;
        if(horizontal){
            const double at=std::clamp((double(GET_X_LPARAM(lp))-half)/std::max(1.,r.right-2*half),0.,1.);
            tick=ljeq::gain_slider_position(-24.+24.*at);
        }else{
            const double at=std::clamp((double(GET_Y_LPARAM(lp))-half)/std::max(1.,r.bottom-2*half),0.,1.);
            tick=static_cast<int>(std::lround(at*480.));
        }
        if(tick==SendMessageW(h,TBM_GETPOS,0,0))return;
        SendMessageW(h,TBM_SETPOS,TRUE,tick);
        SendMessageW(parent,horizontal?WM_HSCROLL:WM_VSCROLL,MAKEWPARAM(TB_THUMBTRACK,tick),reinterpret_cast<LPARAM>(h));
    };
    const auto finish=[&](){
        if(a.slider_drag!=h)return;
        a.slider_drag=nullptr;
        if(GetCapture()==h)ReleaseCapture();
        SendMessageW(parent,horizontal?WM_HSCROLL:WM_VSCROLL,MAKEWPARAM(TB_ENDTRACK,0),reinterpret_cast<LPARAM>(h));
    };
    if(msg==WM_LBUTTONDOWN&&IsWindowEnabled(h)){
        SetFocus(h);SetCapture(h);a.slider_drag=h;follow();return 0;
    }
    if(msg==WM_LBUTTONDBLCLK)return 0;
    if(msg==WM_MOUSEMOVE&&a.slider_drag==h&&GetCapture()==h){follow();return 0;}
    if(msg==WM_LBUTTONUP&&a.slider_drag==h){follow();finish();return 0;}
    if(msg==WM_CAPTURECHANGED||msg==WM_CANCELMODE||(msg==WM_ENABLE&&!wp))finish();
    return DefSubclassProc(h,msg,wp,lp);
}

// ---- Value fields: native editing on top of the painted boxes --------------
void sync_value_fonts(HWND hwnd,App& a){
    const double scale=scene_frame(hwnd,a).scale;
    const int px=std::max(8,int(std::lround(13.*scale)));
    if(px==a.value_font_px&&a.value_font&&a.preamp_font)return;
    studio_ui::fonts::register_gdi();
    const auto make=[](int size){
        return CreateFontW(-size,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,studio_ui::fonts::mono);
    };
    const auto value=make(px),preamp=make(std::max(10,int(std::lround(18.*scale))));
    if(!value||!preamp){if(value)DeleteObject(value);if(preamp)DeleteObject(preamp);return;}
    for(auto h:{a.hz,a.gain,a.q,a.slope})if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(value),TRUE);
    if(a.preamp)SendMessageW(a.preamp,WM_SETFONT,reinterpret_cast<WPARAM>(preamp),TRUE);
    if(a.value_font)DeleteObject(a.value_font);
    if(a.preamp_font)DeleteObject(a.preamp_font);
    a.value_font=value;a.preamp_font=preamp;a.value_font_px=px;
}

// ---- Placement ---------------------------------------------------------------
void place_design(HWND hwnd,App& a,studio_ui::ChildLayoutBatch& moves){
    update_captions(a);
    const auto f=scene_frame(hwnd,a);
    const auto& L=f.layout;const double s=f.scale;
    const auto pixels=[&](const DRect& r){
        return RECT{std::lround(r.x*s),std::lround(r.y*s),std::lround(r.right()*s),std::lround(r.bottom()*s)};
    };
    const auto put=[&](HWND h,const DRect& r,bool active=true){
        if(!h)return;
        const bool show=active&&!r.empty();
        if(!show&&GetFocus()==h)SetFocus(hwnd);
        moves.visible(h,show);
        if(r.empty())return;
        const auto q=pixels(r);
        moves.add(h,q.left,q.top,q.right-q.left,q.bottom-q.top);
        if(show)InvalidateRect(h,nullptr,FALSE);
    };
    const auto hide=[&](HWND h){
        if(!h)return;
        if(GetFocus()==h)SetFocus(hwnd);
        moves.visible(h,false);
    };
    const auto& draft=a.model.draft();

    for(unsigned i=0;i<a.menu_buttons.size();++i)put(a.menu_buttons[i],L.menu(i));
    put(a.listening_picker,L.listening_picker());
    put(a.history_buttons[0],L.undo());put(a.history_buttons[1],L.redo());
    hide(a.history_buttons[2]);hide(a.history_buttons[3]);
    // The preset list keeps the standard combo box for keyboard and narrators.
    if(a.preset){
        const auto r=L.preset_name();
        if(r.empty())hide(a.preset);
        else{
            const auto q=pixels(r);
            SendMessageW(a.preset,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),std::max<LONG>(8,q.bottom-q.top-6));
            moves.visible(a.preset,true);
            moves.add(a.preset,q.left,q.top,q.right-q.left,int(440*s),true);
            InvalidateRect(a.preset,nullptr,FALSE);
        }
    }
    for(unsigned i=0;i<a.ab_buttons.size();++i)put(a.ab_buttons[i],L.ab(i));
    put(a.level_button,L.matched());put(a.delta_button,L.delta());put(a.test,L.test());put(a.bypass,L.power());
    constexpr unsigned slot[]={0,2,8,9,7};
    for(unsigned i=0;i<a.console_nav.size();++i){
        const auto found=std::find(std::begin(slot),std::end(slot),i);
        if(found==std::end(slot)||(console_commands[i]==advisor_cmd&&!a.advisor_visible))hide(a.console_nav[i]);
        else put(a.console_nav[i],L.nav(unsigned(found-std::begin(slot))));
    }
    for(unsigned i=0;i<a.theme_buttons.size();++i)put(a.theme_buttons[i],L.swatch(i));
    for(unsigned i=0;i<2;++i)put(a.view_buttons[i],L.view(i));
    put(a.tool_buttons[0],L.toggle(0));put(a.band_curves_button,L.toggle(1));
    put(a.phase,L.toggle(2));put(a.tool_buttons[3],L.toggle(3));
    hide(a.tool_buttons[2]);
    put(a.target_button,L.tool_text(0));put(a.smooth_button,L.tool_text(1));put(a.capture_button,L.tool_text(2));
    put(a.advice_button,a.advisor_visible?L.observations():DRect{});
    for(unsigned i=0;i<a.range_buttons.size();++i)put(a.range_buttons[i],L.range(i));

    for(unsigned i=0;i<a.band_faders.size();++i){
        const auto h=a.band_faders[i],label=a.band_values[i];
        put(h,L.graphic&&i<draft.count?L.fader(i,draft.count):DRect{});
        put(label,i<draft.count?L.chip(i,draft.count):DRect{});
    }

    for(unsigned i=0;i<2;++i)put(a.step_buttons[i],i?L.next_band():L.prev_band());
    put(a.enabled,L.band_enable());put(a.solo_button,L.band_solo());
    for(unsigned i=0;i<a.kind_buttons.size();++i)put(a.kind_buttons[i],L.filter(i));
    put(a.hpf_button,L.filter(3));put(a.lpf_button,L.filter(4));
    for(unsigned i=0;i<a.precision_dials.size();++i)put(a.precision_dials[i],L.knob(i));
    const bool bell=draft.bands[a.selected].kind==LJEQ_BELL;
    const auto field=[&](HWND h,const DRect& box,double font,bool show=true){
        if(box.empty()){hide(h);return;}
        const double height=font+6.;
        put(h,{box.x+3,box.cy()-height/2,box.w-6,height},show);
    };
    field(a.hz,L.value_box(0),13);field(a.gain,L.value_box(1),13);
    // Changing bands or filter types swaps visibility without a layout pass.
    // Keep both native edit controls aligned under the third knob.
    field(a.q,L.value_box(2),13,bell);
    field(a.slope,L.value_box(2),13,!bell);
    for(unsigned i=0;i<a.channel_buttons.size();++i)put(a.channel_buttons[i],L.channel(i));
    put(a.dynamic_button,L.dynamic_button());put(a.latency_button,L.latency());

    put(a.clip_button,L.clip());put(a.headroom,L.auto_preamp());
    field(a.preamp,L.preamp_box(),18);
    put(a.gain_slider,L.preamp_slider());

    // Everything the design reaches through its menus stays available there.
    for(auto h:{a.load,a.update,a.status,a.edit_hint,a.kind,a.count,a.domain_button,a.channel_button,a.save,a.route,a.stereo,a.flat,
                a.sidebar_toggle,a.inspector_toggle})hide(h);
    for(auto h:a.labels)hide(h);
}

void place_bank(HWND hwnd,App& a){
    studio_ui::ChildLayoutBatch moves;
    place_design(hwnd,a,moves);
    moves.apply();
}

// ---- Commands of the new controls ----------------------------------------------
std::vector<studio_ui::popup::Item> menu_items(HWND hwnd,const App& a,HMENU menu){
    std::vector<studio_ui::popup::Item> out;
    if(!menu)return out;
    // Let the editor refresh the check marks exactly as before.
    SendMessageW(hwnd,WM_INITMENUPOPUP,reinterpret_cast<WPARAM>(menu),0);
    const int count=GetMenuItemCount(menu);
    for(int i=0;i<count;++i){
        MENUITEMINFOW info{};info.cbSize=sizeof(info);
        info.fMask=MIIM_FTYPE|MIIM_STATE|MIIM_ID|MIIM_SUBMENU|MIIM_DATA;
        if(!GetMenuItemInfoW(menu,i,TRUE,&info))continue;
        studio_ui::popup::Item item;
        std::wstring raw;
        bool separator=(info.fType&MFT_SEPARATOR)!=0;
        if(info.fType&MFT_OWNERDRAW){
            const auto* data=owned_menu_item(info.dwItemData,a.menu_paint_items,a.pending_menu_paint_items);
            if(data){raw=data->label;separator=data->separator;}
        }else if(!separator){
            wchar_t text[256]{};
            GetMenuStringW(menu,i,text,256,MF_BYPOSITION);raw=text;
        }
        item.separator=separator;
        if(!separator){
            item.label=studio_ui::popup::plain_label(raw,item.shortcut);
            item.command=info.wID;
            item.checked=(info.fState&MFS_CHECKED)!=0;
            item.enabled=!(info.fState&MFS_DISABLED);
            if(info.hSubMenu)item.children=menu_items(hwnd,a,info.hSubMenu);
        }
        out.push_back(std::move(item));
    }
    return out;
}
studio_ui::popup::Item entry(const wchar_t* label,UINT command,bool checked=false,bool enabled=true,const wchar_t* shortcut=L""){
    studio_ui::popup::Item item;item.label=label;item.command=command;item.checked=checked;
    item.enabled=enabled;item.shortcut=shortcut;return item;
}
studio_ui::popup::Item divider_entry(){studio_ui::popup::Item item;item.separator=true;return item;}
std::vector<studio_ui::popup::Item> listening_items(const App& a){
    std::vector<studio_ui::popup::Item> items;
    for(unsigned i=0;i<ljeq::listening_modes.size();++i){
        const auto& mode=ljeq::listening_modes[i];
        items.push_back(entry(mode.name,listening_base+i,i==a.listening_mode,true,mode.hint));
    }
    if(a.listening_mode){
        items.push_back(divider_entry());
        items.push_back(entry(L"Restaurar curva del modo",reset_listening_cmd));
    }
    return items;
}
std::wstring shortcut_text(const App& a,UINT command){
    for(unsigned i=0;i<a.shortcuts.size();++i)
        if(shortcut_actions[i].command==command&&a.shortcuts[i]!='-')return std::wstring(L"Ctrl+")+static_cast<wchar_t>(a.shortcuts[i]);
    return {};
}
std::vector<studio_ui::popup::Item> header_menu(HWND hwnd,const App& a,unsigned index){
    std::vector<studio_ui::popup::Item> items;
    const auto root=a.main_menu(hwnd);
    const auto native=[&](int position){return root?menu_items(hwnd,a,GetSubMenu(root,position)):std::vector<studio_ui::popup::Item>{};};
    const auto append=[&](std::vector<studio_ui::popup::Item> more,std::initializer_list<UINT> skip){
        for(auto& item:more){
            if(!item.separator&&item.children.empty()&&std::find(skip.begin(),skip.end(),item.command)!=skip.end())continue;
            if(item.separator&&(items.empty()||items.back().separator))continue;
            items.push_back(std::move(item));
        }
        while(!items.empty()&&items.back().separator)items.pop_back();
    };
    const auto with=[&](studio_ui::popup::Item item,const std::wstring& keys){item.shortcut=keys;items.push_back(std::move(item));};
    const bool on_a=a.editing_a||!a.compare_slot;
    const auto& s=a.model.draft();
    switch(index){
    case 0:
        with(entry(L"Guardar preset",save_id),shortcut_text(a,save_id));
        with(entry(L"Cargar preset\u2026",load_id),shortcut_text(a,load_id));
        with(entry(L"Exportar coeficientes C++\u2026",export_cmd),L"Ctrl+E");
        items.push_back(entry(L"Volver al preset original",revert_cmd,false,a.active_preset!=0||!a.saved_name.empty()||a.history.can_undo()));
        items.push_back(divider_entry());
        append(native(0),{save_id,load_id});
        break;
    case 1:{
        with(entry(L"Deshacer",undo_cmd,false,a.history.can_undo()),shortcut_text(a,undo_cmd));
        with(entry(L"Rehacer",redo_cmd,false,a.history.can_redo()),shortcut_text(a,redo_cmd));
        items.push_back(divider_entry());
        items.push_back(entry(on_a?L"Copiar A en B":L"Copiar B en A",ab_copy_cmd));
        with(entry(L"Comparar A/B",compare_cmd,false,a.compare_slot.has_value()),shortcut_text(a,compare_cmd));
        with(entry(L"Guardar referencia A",store_a_cmd),shortcut_text(a,store_a_cmd));
        items.push_back(entry(L"A/B \u00B7 Estimar compensaci\u00F3n de nivel",ab_level_cmd,false,a.compare_slot.has_value()));
        items.push_back(divider_entry());
        items.push_back(entry(L"Banda a 0 dB",zero_band_cmd));
        items.push_back(entry(L"Aplanar todas las bandas",flat_id));
        auto bands=entry(L"N\u00FAmero de bandas",0);
        for(unsigned n:band_choices)bands.children.push_back(entry((std::to_wstring(n)+L" bandas").c_str(),band_count_base+n,s.count==n));
        items.push_back(std::move(bands));
        break;
    }
    case 2:{
        items.push_back(entry(L"Curva",view_curve,!a.graphic));
        items.push_back(entry(L"Faders",view_graphic,a.graphic));
        items.push_back(divider_entry());
        items.push_back(entry(L"Analizador",view_spectrum_cmd,a.workspace_view.spectrum));
        items.push_back(entry(L"Curvas por banda",band_curves_cmd,a.band_curves));
        with(entry(L"Fase",phase_id,a.show_phase),shortcut_text(a,phase_id));
        if(studio_ui::current_theme!=studio_ui::Theme::consola)
            items.push_back(entry(L"Cascada",tool_fall_cmd,a.show_fall));
        items.push_back(divider_entry());
        auto themes=entry(L"Paleta",0);
        static constexpr std::pair<const wchar_t*,UINT> list[]={{L"Aurora",theme_aurora_cmd},{L"Porcelana",theme_porcelana_cmd},
            {L"Ultravioleta",theme_ultra_cmd},{L"Consola de precisi\u00F3n",theme_consola_cmd}};
        for(unsigned i=0;i<4;++i)themes.children.push_back(entry(list[i].first,list[i].second,unsigned(studio_ui::current_theme)==Scene::swatch_theme(i)));
        items.push_back(std::move(themes));
        // Workspace options that already existed.
        for(auto& item:native(3))if(!item.children.empty()&&(item.label.find(L"espacio")!=std::wstring::npos||item.label.find(L"bandas")!=std::wstring::npos))
            items.push_back(std::move(item));
        break;
    }
    case 3:
        items.push_back(entry(L"Modo de escucha",0));
        items.back().children=listening_items(a);
        items.push_back(divider_entry());
        with(entry(L"Se\u00F1al de prueba",test_id,a.session.running()),L"Espacio");
        with(entry(L"Bypass",bypass_id,s.bypass!=0),shortcut_text(a,bypass_id).empty()?std::wstring(L"B"):shortcut_text(a,bypass_id));
        with(entry(L"Delta (pr\u00F3ximamente)",delta_cmd,false,false),L"D");
        with(entry(L"Solo de banda",solo_id,a.solo),L"S");
        items.push_back(divider_entry());
        append(native(1),{test_id});
        break;
    case 4:{
        items.push_back(entry(L"Corregir observaciones",fix_all_cmd,false,!observations(a).empty()));
        items.push_back(entry(L"Auto preamp",headroom_id));
        items.push_back(entry(a.capture_valid?L"Borrar captura de espectro":L"Capturar espectro",capture_cmd));
        items.push_back(divider_entry());
        append(native(2),{undo_cmd,redo_cmd,bypass_id,compare_cmd,ab_level_cmd,store_a_cmd,phase_id});
        items.push_back(divider_entry());
        auto settings=entry(L"Configuraci\u00F3n",0);
        settings.children=native(3);
        items.push_back(std::move(settings));
        break;
    }
    default:
        items.push_back(entry(L"Atajos de teclado",shortcut_help_cmd));
        items.push_back(divider_entry());
        append(native(4),{});
        break;
    }
    return items;
}
