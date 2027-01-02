// Main window painted from the two approved designs. Included by
// editor_preview.cpp inside its anonymous namespace. Everything is drawn in
// design units (1440 x 900 reference) with one scale factor, so it stays
// sharp at any resolution.
namespace dsn=ljeq::design;
namespace gfx=studio_ui::gfx;
using DRect=dsn::Rect;
using studio_ui::Rgba;
using studio_ui::hex;

constexpr gfx::Font sans(float size,float tracking=0.f){return {gfx::Face::sans,size,tracking};}
constexpr gfx::Font thin(float size){return {gfx::Face::sans_thin,size,0.f};}
constexpr gfx::Font semi(float size,float tracking=0.f){return {gfx::Face::sans_semi,size,tracking};}
constexpr gfx::Font bold(float size,float tracking=0.f){return {gfx::Face::sans_bold,size,tracking};}
constexpr gfx::Font mono(float size){return {gfx::Face::mono,size,0.f};}

// ---- Text formats of the design ------------------------------------------
std::wstring signed_text(double v,int digits=1){
    wchar_t out[32]{};
    swprintf_s(out,L"%.*f",digits,std::abs(v));
    if(std::wcstod(out,nullptr)==0.)return out;
    return std::wstring(v>0?L"+":L"\u2212")+out;
}
std::wstring short_hz(double f){
    wchar_t out[32]{};
    if(f<100.){ljeq::band_frequency_text(out,f,48);return out;}
    if(f>=10000.)swprintf_s(out,L"%.1fk",f/1000.);
    else if(f>=1000.){
        swprintf_s(out,L"%.2f",f/1000.);
        std::wstring s=out;
        if(!s.empty()&&s.back()==L'0')s.pop_back();
        return s+L"k";
    }else swprintf_s(out,L"%.0f",f);
    return out;
}
std::wstring long_hz(double f){
    wchar_t out[32]{};
    if(f>=1000.)swprintf_s(out,L"%.2f kHz",f/1000.);
    else swprintf_s(out,L"%.1f Hz",f);
    return out;
}
std::wstring note_text(double hz){
    static constexpr const wchar_t* names[]={L"C",L"C\u266F",L"D",L"D\u266F",L"E",L"F",L"F\u266F",L"G",L"G\u266F",L"A",L"A\u266F",L"B"};
    const double midi=69.+12.*std::log2(std::max(hz,1.)/440.);
    const int m=static_cast<int>(std::lround(midi));
    return names[((m%12)+12)%12]+std::to_wstring(m/12-1)+L" "+signed_text(std::round((midi-m)*100.),0)+L" ct";
}

// ---- Waterfall history ----------------------------------------------------
constexpr unsigned fall_columns=240,fall_rows=86;
void push_waterfall(App& a,const ljeq_spectrum_v1& spectrum){
    if(a.fall.size()!=size_t(fall_columns)*fall_rows||a.fall_revision!=studio_ui::theme_revision){
        a.fall.assign(size_t(fall_columns)*fall_rows,0);
        a.fall_revision=studio_ui::theme_revision;a.fall_filled=0;
    }
    const auto& heat=studio_ui::design.heat;
    const auto pixel=[&](double db){
        const double t=std::clamp((db+76.)/30.,0.,1.)*(heat.size()-1);
        const auto low=std::min<size_t>(static_cast<size_t>(t),heat.size()-2);
        const auto c=studio_ui::lerp(heat[low],heat[low+1],float(t-double(low)));
        const auto byte=[](float f){return static_cast<std::uint32_t>(std::lround(std::clamp(f,0.f,1.f)*255.f));};
        return 0xff000000u|byte(c.r)<<16|byte(c.g)<<8|byte(c.b);
    };
    std::array<double,fall_columns> level;level.fill(-120.);
    ljeq::analysis::project(spectrum,fall_columns,[&](size_t k,double hz,double magnitude){
        if(k<fall_columns)level[k]=std::max(level[k],20.*std::log10(std::max(magnitude,1e-9))+3.*std::log2(std::max(hz,1.)/1000.));
    });
    // Newest row on top.
    std::copy_backward(a.fall.begin(),a.fall.end()-fall_columns,a.fall.end());
    for(unsigned i=0;i<fall_columns;++i)a.fall[i]=pixel(level[i]);
    a.fall_filled=std::min(a.fall_filled+1,fall_rows);
}

// ---- State of a native control --------------------------------------------
float hover_of(HWND h){
    DWORD_PTR data=0;
    if(!h||!IsWindowEnabled(h)||!GetWindowSubclass(h,studio_ui::studio_hover,42,&data)||!data)return 0.f;
    return studio_ui::hover_amount(*reinterpret_cast<const studio_ui::HoverState*>(data),GetTickCount64())/100.f;
}
bool pressed_of(HWND h){return h&&(SendMessageW(h,BM_GETSTATE,0,0)&BST_PUSHED)!=0;}
bool focus_ring_of(HWND h){return h&&GetFocus()==h&&!(SendMessageW(h,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS);}
bool enabled_of(HWND h){return h&&IsWindowEnabled(h);}

// ---- Observations about the current response ------------------------------
struct Finding {unsigned kind;bool severe;std::wstring title,detail,action;};
constexpr unsigned find_clip=0,find_air=1,find_low=2;
double curve_average(const App& a,double from,double to){
    double sum=0;unsigned n=0;
    const unsigned count=a.curve_count;
    for(unsigned i=0;i<count;++i){
        const double hz=20.*std::pow(1000.,double(i)/(count-1));
        // A notch or a cut must not drag the average down without limit.
        if(hz>=from&&hz<=to){sum+=std::max(a.cached_curve[i],-40.);++n;}
    }
    return n?sum/n:0.;
}
double auto_preamp_for(const App& a){
    const auto& s=a.model.draft();
    double peak=0;
    if(a.curve_valid)for(unsigned i=0;i<a.curve_count;++i)peak=std::max(peak,a.cached_curve[i]-s.preamp_db);
    return std::max(-24.,-std::ceil((peak+.3)*10.)/10.);
}
std::vector<Finding> observations(const App& a){
    std::vector<Finding> found;
    const auto& s=a.model.draft();
    if(!a.curve_valid||s.bypass)return found;
    double top=-200;
    for(unsigned i=0;i<a.curve_count;++i)top=std::max(top,a.cached_curve[i]);
    const bool flat=std::all_of(s.bands,s.bands+s.count,[](const auto& b){
        return !b.enabled||(ljeq::fixed_gain(b.kind)?b.kind==LJEQ_NOTCH:b.gain_db==0);});
    if(top>0.05&&!flat){
        wchar_t text[96]{};swprintf_s(text,L"Faltan %.1f dB de margen",top);
        found.push_back({find_clip,true,L"Riesgo de clipping",text,L"Preamp"});
    }
    const double middle=curve_average(a,200,2000);
    const double air=curve_average(a,8000,20000)-middle;
    // A low pass removes the treble on purpose.
    const bool low_passed=std::any_of(s.bands,s.bands+s.count,[](const auto& b){return b.enabled&&ljeq::low_pass(b.kind);});
    if(air<-9&&!low_passed)found.push_back({find_air,false,L"Agudos anulados",signed_text(air,0)+L" dB sobre 8 kHz",L"Shelf \u22123"});
    const double low=curve_average(a,35,100)-middle;
    if(low>5)found.push_back({find_low,false,L"Graves acumulados",L"Los graves suman "+signed_text(low)+L" dB",L"Mitad"});
    return found;
}

// ---- Curve helpers ----------------------------------------------------------
// Vertical range of the graph: fixed steps or fitted to the response.
void display_range(App& a){
    // Keep the scale still while a node is being dragged.
    if(a.dragging)return;
    const auto& s=a.model.draft();
    if(a.graph_range==1){a.view_hi=6;a.view_lo=-6;return;}
    if(a.graph_range==2){a.view_hi=12;a.view_lo=-12;return;}
    if(a.graph_range==3){a.view_hi=36;a.view_lo=-36;return;}
    double high=0,low=0;
    if(a.curve_valid)for(unsigned i=0;i<a.curve_count;++i){high=std::max(high,a.cached_curve[i]);low=std::min(low,a.cached_curve[i]);}
    // Cuts and notches fall without limit: keep the scale useful for the rest.
    for(unsigned i=0;i<s.count;++i)if(s.bands[i].enabled&&ljeq::fixed_gain(s.bands[i].kind))low=std::max(low,-18.);
    for(unsigned i=0;i<s.count;++i)if(s.bands[i].enabled&&!ljeq::fixed_gain(s.bands[i].kind)){
        low=std::min(low,s.bands[i].gain_db);high=std::max(high,s.bands[i].gain_db);
    }
    a.view_hi=std::min(48.,std::max(12.,std::ceil((high+3.)/6.)*6.));
    a.view_lo=std::max(-72.,std::min(-12.,std::floor((low-3.)/6.)*6.));
}
double target_db(unsigned kind,double f){
    if(kind==1)return 3./(1.+std::pow(f/180.,2.))-2.5/(1.+std::pow(5000./f,2.));
    return -6./(1.+std::pow(f/90.,4.))+3.*std::exp(-std::pow(std::log(f/3000.)/.9,2.));
}
constexpr unsigned analyzer_points=241;
// The analyzer of the design: 3 dB/oct tilt and fractional-octave smoothing.
bool project_analyzer(const App& a,const ljeq::StudioSession::Reading& r,std::array<double,analyzer_points>& out){
    if(!r.running||r.analysis.spectrum_status!=LJEQ_OK||!ljeq::analysis::valid(r.analysis.spectrum))return false;
    std::array<double,analyzer_points> raw{};
    ljeq::analysis::project(r.analysis.spectrum,analyzer_points,[&](unsigned k,double hz,double magnitude){
        const double db=magnitude>0?20.*std::log10(magnitude):-140.;
        if(k<analyzer_points)raw[k]=std::max(-140.,db+3.*std::log2(hz/1000.));
    });
    constexpr int radius[]={0,1,2,4};
    const int rad=radius[std::min(a.smoothing,3u)];
    for(int i=0;i<int(analyzer_points);++i){
        double sum=0;int n=0;
        for(int k=std::max(0,i-rad);k<=std::min(int(analyzer_points)-1,i+rad);++k,++n)sum+=raw[k];
        out[i]=sum/n;
    }
    return true;
}
bool analyzer_target(const App& a,std::array<double,analyzer_points>& out){
    if(!a.workspace_view.spectrum||(!a.frozen_spectrum&&!a.spectrum_display))return false;
    return project_analyzer(a,a.frozen_spectrum?*a.frozen_spectrum:*a.spectrum_display,out);
}
// What the graph draws: the moving copy while it is animated.
bool analyzer_levels(const App& a,std::array<double,analyzer_points>& out){
    if(a.frozen_spectrum||!a.spectrum_shown_valid||!a.frames.active()||!a.workspace_view.spectrum)return analyzer_target(a,out);
    out=a.spectrum_shown;return true;
}
// Retained maximum of the measured spectrum, falling `drop` dB per call.
void update_envelope(App& a,double drop){
    std::array<double,analyzer_points> now{};
    if(!analyzer_levels(a,now)){a.envelope_valid=false;return;}
    if(!a.envelope_valid){a.envelope=now;a.envelope_valid=true;return;}
    const double fall=a.frozen_spectrum?0.:drop;
    for(unsigned i=0;i<analyzer_points;++i)a.envelope[i]=std::max(now[i],a.envelope[i]-fall);
}

// ---- Shared pieces ------------------------------------------------------------
struct Scene {
    const App& a;
    gfx::Gfx& g;
    const dsn::Layout& L;
    DRect clip;
    // The live graph is drawn in two parts: what moves with the sound, and
    // everything over it, which is kept in a layer between changes.
    enum class Part { whole, moving, still };
    Part part=Part::whole;
    const HWND focus=GetFocus(),capture=GetCapture();
    // Only the control that holds the mouse or the keyboard can be pressed.
    bool pushed(HWND h)const{return h&&(h==capture||h==focus)&&pressed_of(h);}
    bool ringed(HWND h)const{return h&&focus==h&&focus_ring_of(h);}
    const studio_ui::DesignTheme& t=studio_ui::design;
    bool need(const DRect& r)const{return !r.empty()&&r.intersects(clip);}
    Rgba ink(float a_)const{return t.ink.alpha(a_);}
    Rgba accent_soft()const{return t.acc.alpha(.16f);}
    Rgba band_color(unsigned i)const{
        if(a.uniform_bands)return studio_ui::design_frequency_color(a.model.draft().bands[i].hz);
        const auto c=colors[i];
        return {GetRValue(c)/255.f,GetGValue(c)/255.f,GetBValue(c)/255.f};
    }

    // Hover, press and keyboard focus feedback over a control face.
    void states(const DRect& r,double radius,HWND h,bool filled=false)const{
        if(!h)return;
        const float hot=hover_of(h);
        if(hot>0)g.fill_round(r,radius,(filled&&!t.light?hex(0xffffff):t.ink).alpha((filled?.14f:.06f)*hot));
        if(pushed(h))g.fill_round(r,radius,t.ink.alpha(.07f));
        if(ringed(h))g.border(r.inset(-3),radius+3,t.acc,2.);
    }
    // Outlined or filled pill with a centred caption.
    void pill(const DRect& r,double radius,const Rgba& fill,const Rgba& edge,const wchar_t* text,
              const gfx::Font& font,Rgba color,HWND h)const{
        if(!need(r.inset(-4)))return;
        const float k=!h||IsWindowEnabled(h)?1.f:.3f;
        if(fill.a>0)g.fill_round(r,radius,fill.fade(k));
        if(edge.a>0)g.border(r,radius,edge.fade(k));
        states(r,radius,h,fill.a>.9f);
        g.text(text,r,font,color.fade(k),gfx::Align::center);
    }
    void soft_shadow(const DRect& r,double radius,double dy,double blur,const Rgba& color)const{
        constexpr int rings=14;
        for(int i=rings;i>0;--i){
            const double grow=blur*.5*i/rings;
            g.fill_round({r.x-grow*.7,r.y+dy*.6-grow*.5,r.w+grow*1.4,r.h+grow},radius+grow,color.fade(1.f/rings*.9f));
        }
    }

    // ---- Header --------------------------------------------------------------
    void header(bool compact_notice)const{
        if(L.curve_only||!need(L.header()))return;
        if(L.compact){
            history();
            const auto& s=a.model.draft();
            // A short notice fits between the tabs and Undo. Keep the
            // selected value readable while adjusting a fader.
            if(compact_notice&&a.band_tracking<0&&!a.dragging){
                g.text(a.notice,L.compact_status(),sans(11),t.text,gfx::Align::center);
            }else if(L.split_bank(s.count)&&a.selected<s.count){
                const auto& b=s.bands[a.selected];
                const auto text=std::to_wstring(a.selected+1)+L" \u00B7 "+long_hz(b.hz)+L" \u00B7 "+
                    (!b.enabled?std::wstring(L"OFF"):ljeq::fixed_gain(b.kind)?std::wstring(cut_caption(b.kind)):signed_text(b.gain_db)+L" dB");
                g.text(text.c_str(),L.compact_status(),mono(11),t.text,gfx::Align::center);
            }
            return;
        }
        const auto brand=L.brand();
        g.text(L"LJ-EQ",{brand.x,brand.y-1,brand.w,18},bold(16,1.6f),t.text);
        g.text(L"STUDIO",{brand.x,brand.y+17,brand.w,13},semi(10,3.7f),t.mut);
        g.vline(brand.right()+6,brand.y+2,brand.bottom()-2,ink(.12f));
        static constexpr const wchar_t* names[]={L"Archivo",L"Edici\u00F3n",L"Ver",L"Audio",L"Herramientas",L"Ayuda"};
        for(unsigned i=0;i<dsn::Layout::menu_count;++i){
            const auto r=L.menu(i);
            if(a.menu_open==int(i))g.fill_round(r,7,ink(.1f));
            states(r,7,a.menu_buttons[i]);
            g.text(names[i],r,sans(12),a.menu_open==int(i)?t.text:t.menu_mut,gfx::Align::center);
        }
        const auto mode=L.listening_picker();
        g.fill_round(mode,10,t.acc.alpha(.09f));
        g.border(mode,10,t.acc.alpha(.40f));
        states(mode,10,a.listening_picker);
        g.text(ljeq::listening_modes[a.listening_mode].name,{mode.x+4,mode.y,mode.w-21,mode.h},
               semi(13),t.acc,gfx::Align::center);
        chevron_down(mode.right()-15,mode.cy()+.5,t.acc);
        preset();
        compare();
        pill(L.matched(),10,Rgba{0,0,0,0},a.level_matched?t.good.alpha(.55f):ink(.12f),a.level_text.c_str(),semi(12),t.text,a.level_button);
        pill(L.delta(),10,a.delta?accent_soft():Rgba{0,0,0,0},a.delta?t.acc:ink(.12f),L"\u0394 Delta",semi(12),t.text,a.delta_button);
        test_button();
        power();
    }
    void arrow_icon(double cx,double cy,bool undo,const Rgba& c)const{
        const double x=cx-7,y=cy-7;
        const char* path=undo?"M3.2 6.3C4.2 4.4 5.9 3.5 7.6 3.5C10.2 3.5 11.6 5.6 11.6 8.2V10M3.2 6.3V3M3.2 6.3H6.5":
                              "M10.8 6.3C9.8 4.4 8.1 3.5 6.4 3.5C3.8 3.5 2.4 5.6 2.4 8.2V10M10.8 6.3V3M10.8 6.3H7.5";
        g.icon(path,x,y,1,c,1.2);
    }
    void chevron_down(double cx,double cy,const Rgba& c)const{
        g.icon("M0 0H7L3.5 4.6Z",cx-3.5,cy-2.3,1,c,0,true);
    }
    void history()const{
        for(unsigned i=0;i<2;++i){
            const auto r=i?L.redo():L.undo();
            if(!need(r))continue;
            const HWND h=a.history_buttons[i];
            const bool on=enabled_of(h);
            states(r,9,h);
            arrow_icon(r.cx(),r.cy(),i==0,t.text.fade(on?.85f:.3f));
        }
    }
    void preset()const{
        if(!need(L.preset_pill()))return;
        history();
        const auto r=L.preset_name();
        states(r,9,a.preset);
        const std::wstring name=preset_caption(a);
        const double w=std::min(g.measure(name.c_str(),semi(13)),r.w-30);
        const double x=r.cx()-(w+8+9)/2;
        g.text(name.c_str(),{x,r.y,w+1,r.h},semi(13),t.text);
        chevron_down(x+w+13,r.cy()+.5,t.mut);
    }
    static std::wstring preset_caption(const App& a){
        if(!a.saved_name.empty())return a.saved_name;
        if(!a.preset)return a.custom_label;
        const auto index=SendMessageW(a.preset,CB_GETCURSEL,0,0);
        wchar_t label[192]{};
        const auto n=index<0?-1:SendMessageW(a.preset,CB_GETLBTEXTLEN,index,0);
        if(index<=0||n<0||n>=192)return a.custom_label;
        SendMessageW(a.preset,CB_GETLBTEXT,index,reinterpret_cast<LPARAM>(label));
        return label;
    }
    void compare()const{
        if(!need(L.ab_group()))return;
        const bool on_a=a.editing_a||!a.compare_slot;
        for(unsigned i=0;i<2;++i){
            const auto r=L.ab(i);
            const bool current=(i==0)==on_a;
            if(current)g.fill_round(r,7,t.acc);
            states(r,7,a.ab_buttons[i],current);
            g.text(i?L"B":L"A",r,bold(14),current?t.on_acc:t.text,gfx::Align::center);
        }
        const auto r=L.ab(2);
        states(r,7,a.ab_buttons[2]);
        g.text(on_a?L"A \u2192 B":L"B \u2192 A",r,sans(12),t.mut,gfx::Align::center);
    }
    void test_button()const{
        const auto r=L.test();
        if(!need(r.inset(-4)))return;
        const bool playing=a.session.running();
        const float k=enabled_of(a.test)?1.f:.3f;
        if(playing)g.fill_round(r,10,t.good.alpha(.16f));
        g.border(r,10,playing?t.good:ink(.12f));
        states(r,10,a.test);
        const wchar_t* label=playing?L"Detener":L"Se\u00F1al de prueba";
        const double w=g.measure(label,sans(12)),x=r.cx()-(w+17)/2;
        g.icon(playing?"M1 1h7v7H1z":"M1 0l9 5-9 5z",x,r.cy()-(playing?4.5:5),1,t.text.fade(k),0,true);
        g.text(label,{x+17,r.y,w+2,r.h},sans(12),t.text.fade(k));
    }
    void power()const{
        const auto r=L.power();
        if(!need(r.inset(-4)))return;
        const bool off=a.edit_bypass;
        // Filled only while the curve really reaches Windows.
        const bool measuring=!off&&!curve_reaches_audio(a);
        const float k=enabled_of(a.bypass)?1.f:.3f;
        if(!off&&!measuring)g.fill_round(r,10,t.acc.fade(k));
        else g.border(r,10,(off?t.warm:t.warn).fade(k));
        states(r,10,a.bypass,!off&&!measuring);
        const auto c=(off||measuring?t.text:t.on_acc).fade(k);
        const wchar_t* label=off?L"Bypass":measuring?L"Solo mide":L"EQ activo";
        const double w=g.measure(label,bold(12)),x=r.cx()-(w+21)/2;
        g.icon("M7 1.5v5M3.8 3.5a5 5 0 1 0 6.4 0",x,r.cy()-7,1,c,1.8);
        g.text(label,{x+21,r.y,w+2,r.h},bold(12),c);
    }

    // ---- Dock ------------------------------------------------------------------
    void dock()const{
        if(!L.dock_visible()||!need(L.dock().inset(-4)))return;
        static constexpr const char* icons[]={
            "M2 14c3 0 3-9 6-9s3 9 6 9 2-4 4-4","M3 17l7-7h7M3 3v14h14","M2 10h3l2-6 4 12 3-9 1 3h3",
            "M5 2v16M10 2v16M15 2v16M3 7h4M8 13h4M13 6h4","M4 17v-6M8 17V4M12 17v-9M16 17v-4"};
        constexpr unsigned slot[]={0,2,8,9,7};
        for(unsigned i=0;i<L.visible_nav_count();++i){
            const auto r=L.nav(i);
            const HWND h=a.console_nav[slot[i]];
            const bool current=i==0;
            const bool open=console_commands[slot[i]]==mixer_cmd&&studio_ui::app_mixer_window();
            if(current)g.fill_round(r,12,t.acc);
            else if(open)g.fill_round(r,12,accent_soft());
            states(r,12,h,current);
            const float k=enabled_of(h)||current?1.f:.3f;
            g.icon(icons[i],r.x+11,r.y+11,1,(current?t.on_acc:open?t.acc:t.mut).fade(k),1.7);
        }
    }

    // ---- Toolbar -------------------------------------------------------------
    void toolbar()const{
        if(L.curve_only||!need(L.compact?L.view_group():DRect{L.left(),66,L.right()-L.left(),40}))return;
        for(unsigned i=0;i<2;++i){
            const auto r=L.view(i);
            const bool current=(i==1)==L.graphic;
            if(current)g.fill_round(r,7,t.text);
            states(r,7,a.view_buttons[i]);
            g.text(i?L"Faders":L"Curva",r,semi(12),current?t.on_text:t.mut,gfx::Align::center);
        }
        if(L.compact)return;
        const bool on[]={a.workspace_view.spectrum,a.band_curves,a.show_phase,a.show_fall};
        static constexpr const wchar_t* names[]={L"Analizador",L"Curvas por banda",L"Fase",L"Cascada"};
        const HWND toggles[]={a.tool_buttons[0],a.band_curves_button,a.phase,a.tool_buttons[3]};
        for(unsigned i=0;i<4;++i){
            const auto r=L.toggle(i);
            if(r.empty())continue;
            states(r,14,toggles[i]);
            const DRect dot{r.x+8,r.y+9.5,9,9};
            if(on[i])g.fill_round(dot,4.5,t.acc);
            else g.border(dot,4.5,t.off);
            g.text(names[i],{r.x+23,r.y,r.w-21,r.h},sans(12),on[i]?t.text:t.mut);
        }
        const wchar_t* texts[]={a.target_label.c_str(),a.smooth_label.c_str(),a.capture_valid?L"Borrar captura":L"Capturar espectro"};
        const HWND buttons[]={a.target_button,a.smooth_button,a.capture_button};
        for(unsigned i=0;i<3;++i){
            const auto r=L.tool_text(i);
            if(r.empty())continue;
            states(r,14,buttons[i]);
            const bool lit=(i==0&&a.target)||(i==2&&a.capture_valid);
            g.text(texts[i],r,sans(12),lit?t.text:t.mut,gfx::Align::center);
        }
        for(unsigned i=0;i<4;++i){
            static constexpr const wchar_t* labels[]={L"Auto",L"\u00B16",L"\u00B112",L"\u00B136"};
            const auto r=L.range(i);
            const bool current=a.graph_range==i;
            if(current)g.fill_round(r,7,ink(.14f));
            states(r,7,a.range_buttons[i]);
            g.text(labels[i],r,sans(11),current?t.text:t.mut,gfx::Align::center);
        }
        const auto pill_rect=L.observations();
        if(a.advisor_visible&&!pill_rect.empty()){
            const auto found=observations(a);
            g.fill_round(pill_rect,14,a.show_observations?accent_soft():ink(.04f));
            g.border(pill_rect,14,a.show_observations?t.acc:ink(.1f));
            states(pill_rect,14,a.advice_button);
            const auto dot=found.empty()?t.good:found.front().severe?t.bad:t.warn;
            g.circle(pill_rect.x+16.5,pill_rect.cy(),3.5,dot);
            g.text(a.observations_label.c_str(),{pill_rect.x+27,pill_rect.y,pill_rect.w-30,pill_rect.h},sans(12),t.text);
        }
    }

    // ---- Graph ---------------------------------------------------------------
    void graph()const{
        const auto r=L.graph();
        if(!need(r))return;
        const auto& s=a.model.draft();
        const double hi=a.view_hi,lo=a.view_lo;
        const ljeq::GraphGeometry plot{r.x,r.y,r.right(),r.bottom(),hi,lo};
        const auto X=[&](double hz){return plot.x(hz);};
        const auto Y=[&](double db){return plot.response_y(db);};
        const auto SY=[&](double db){return r.y+r.h*(1.-(db+100.)/80.);};
        const bool bare=L.curve_only;
        g.clip(r);
        std::array<double,analyzer_points> levels{};
        const bool analyzer=!bare&&analyzer_levels(a,levels);
        const auto trace=[&](const double* values,unsigned n,auto map){
            std::vector<D2D1_POINT_2F> p(n);
            for(unsigned i=0;i<n;++i)p[i]=D2D1::Point2F(float(r.x+r.w*i/(n-1)),float(std::clamp(map(values[i]),r.y-40,r.bottom()+40)));
            return p;
        };
        if(analyzer&&part!=Part::still){
            auto p=trace(levels.data(),analyzer_points,SY);
            p.push_back(D2D1::Point2F(float(r.right()),float(r.bottom())));
            p.push_back(D2D1::Point2F(float(r.x),float(r.bottom())));
            const auto shape=g.polyline(p,true);
            const auto fill=g.linear(0,r.y,0,r.bottom(),{{0.f,t.spec.alpha(.34f)},{.3f,t.spec.alpha(.34f)},{1.f,t.spec.alpha(.02f)}});
            g.area(shape.Get(),fill.Get());
            if(a.input_trace&&a.input_trace_valid){
                const auto input=g.polyline(trace(a.input_levels.data(),analyzer_points,SY),false);
                g.stroke(input.Get(),t.acc.alpha(.88f),1.25);
            }
            if(a.envelope_valid){
                const auto line=g.polyline(trace(a.envelope.data(),analyzer_points,SY),false);
                g.stroke(line.Get(),t.spec_line.alpha(.6f),1.);
            }
            if(a.peak_hold&&a.peaks.ready()){
                std::vector<double> held(spectrum_points);
                for(unsigned k=0;k<spectrum_points;++k)held[k]=a.peaks.level(k)*100.-100.;
                const auto line=g.polyline(trace(held.data(),spectrum_points,SY),false);
                g.stroke(line.Get(),t.warn.alpha(.8f),1.);
            }
        }
        if(part==Part::moving){g.unclip();return;}
        // Grid: minor and major decades, then the gain lines.
        for(double f:{30.,40.,60.,70.,80.,90.,300.,400.,600.,700.,800.,900.,3000.,4000.,6000.,7000.,8000.,9000.})
            g.vline(X(f),r.y,r.bottom(),t.text.alpha(.025f));
        for(double f:{50.,100.,200.,500.,1000.,2000.,5000.,10000.})g.vline(X(f),r.y,r.bottom(),t.text.alpha(.065f));
        const double range=hi-lo,step=range>30?6.:range>14?3.:2.;
        for(double d=std::ceil(lo/step)*step;d<=hi+1e-9;d+=step){
            const double y=std::clamp(Y(d),r.y+.5,r.bottom()-.5);
            g.hline(r.x,r.right(),y,t.text.alpha(std::abs(d)<1e-9?.24f:.065f));
        }
        if(!bare&&a.capture_valid){
            const auto line=g.polyline(trace(a.captured.data(),analyzer_points,SY),false);
            g.stroke(line.Get(),t.warm.alpha(.8f),1.);
        }
        if(!a.curve_valid){g.unclip();return;}
        const unsigned n=a.curve_count;
        if(a.band_curves&&!bare&&a.band_cache_valid){
            for(const auto& curve:a.band_cache){
                const auto line=g.polyline(trace(curve.data(),unsigned(curve.size()),Y),false);
                g.stroke(line.Get(),t.mut.alpha(.3f),1.);
            }
        }
        const float zero=float(std::clamp(Y(0),r.y,r.bottom()));
        auto response=trace(a.cached_curve.data(),n,Y);
        auto closed=response;
        closed.push_back(D2D1::Point2F(float(r.right()),zero));
        closed.push_back(D2D1::Point2F(float(r.x),zero));
        const auto curve_area=g.polyline(closed,true);
        const auto curve_line=g.polyline(response,false);
        const auto c1=t.solid_curve?t.line:t.c1,c2=t.solid_curve?t.line:t.c2,c3=t.solid_curve?t.line:t.c3;
        const auto sweep=g.linear(r.x,0,r.right(),0,{{0.f,c1},{.5f,c2},{1.f,c3}});
        if(!bare)g.area(curve_area.Get(),sweep.Get(),.075f);
        if(!bare&&a.focus_valid&&!s.bypass&&a.selected<s.count&&(std::abs(s.bands[a.selected].gain_db)>0.005||ljeq::fixed_gain(s.bands[a.selected].kind))){
            auto p=trace(a.focus_curve.data(),unsigned(a.focus_curve.size()),Y);
            const auto line=g.polyline(p,false);
            p.push_back(D2D1::Point2F(float(r.right()),zero));
            p.push_back(D2D1::Point2F(float(r.x),zero));
            const auto area=g.polyline(p,true);
            g.area(area.Get(),t.acc.alpha(.17f));
            g.stroke(line.Get(),t.acc.alpha(.65f),1.);
        }
        if(!bare&&a.workspace_view.reference_overlay&&a.compare_slot&&a.reference_valid){
            const auto line=g.polyline(trace(a.reference_curve.data(),unsigned(a.reference_curve.size()),Y),false);
            g.stroke(line.Get(),t.warm.alpha(.55f),1.25);
        }
        if(!bare&&a.target){
            std::vector<double> goal(analyzer_points);
            for(unsigned i=0;i<analyzer_points;++i)goal[i]=target_db(a.target,20.*std::pow(1000.,double(i)/(analyzer_points-1)));
            const auto line=g.polyline(trace(goal.data(),analyzer_points,Y),false);
            g.stroke(line.Get(),t.text.alpha(.55f),1.,true);
        }
        const auto PY=[&](double v){return r.y+r.h*(500.-v/180.*460.)/1000.;};
        if(!bare&&a.show_phase&&a.linear_active){
            // Phase after removing the FIR's constant transport delay.
            g.line(r.x,PY(0),r.right(),PY(0),t.phase,1.25);
        }else if(!bare&&a.show_phase&&a.curve_has_phase){
            const auto p=trace(a.cached_phase.data(),n,PY);
            unsigned first=0;
            for(unsigned i=1;i<=n;++i){
                if(i==n||std::abs(a.cached_phase[i]-a.cached_phase[i-1])>180){
                    if(i-first>1){
                        const auto part=g.polyline({p.begin()+first,p.begin()+i},false);
                        g.stroke(part.Get(),t.phase,1.25);
                    }
                    first=i;
                }
            }
        }
        const float strength=s.bypass?.45f:1.f;
        g.stroke(curve_line.Get(),sweep.Get(),7.,.13f*strength);
        g.stroke(curve_line.Get(),sweep.Get(),2.25,strength);
        if(!bare&&a.cursor_in_graph&&!a.dragging){
            const auto cross=g.polyline({D2D1::Point2F(float(a.cursor_x),float(r.y)),D2D1::Point2F(float(a.cursor_x),float(r.bottom()))},false);
            const auto across=g.polyline({D2D1::Point2F(float(r.x),float(a.cursor_y)),D2D1::Point2F(float(r.right()),float(a.cursor_y))},false);
            g.stroke(cross.Get(),t.text.alpha(.22f),1.,true);
            g.stroke(across.Get(),t.text.alpha(.22f),1.,true);
        }
        g.unclip();
        std::array<DRect,LJEQ_MAX_BANDS> handles{};
        const auto occupied=std::span(handles).first(s.count);
        const auto readout=nodes(r,plot,occupied);
        if(bare)return;
        // Avoid fragments of scale labels peeking out from under a band or
        // its readout. Only the cached, static layer needs this check.
        const auto clear=[&](DRect label){
            if(label.intersects(readout))return false;
            return std::none_of(occupied.begin(),occupied.end(),[&](DRect node){return label.intersects(node);});
        };
        const auto axis=[&](const wchar_t* label,double x,double y,Rgba color,bool right=false){
            const double width=7.*std::wcslen(label)+2;
            const DRect box{right?x-width:x,y,width,16};
            if(clear(box))g.text(label,box,mono(11),color,right?gfx::Align::right:gfx::Align::left);
        };
        for(double d=std::ceil(lo/step)*step;d<=hi+1e-9;d+=step){
            const double y=Y(d),percent=(y-r.y)/r.h*100.;
            if(percent<=3||percent>=95||!a.workspace_view.gain_labels)continue;
            if(a.workspace_view.frequencies&&r.bottom()-y<27)continue;
            const std::wstring label=d>0?L"+"+std::to_wstring(int(d)):d<0?L"\u2212"+std::to_wstring(int(-d)):L"0";
            // Prefer the top of the grid line. When the actual response
            // crosses that label (e.g. after preamp), use the other side.
            const auto crosses=[&](double top){
                const double end=r.x+6+7.*label.size();
                for(size_t i=1;i<response.size()&&response[i-1].x<end;++i){
                    const auto aY=response[i-1].y,bY=response[i].y;
                    if(std::min(aY,bY)<top+16&&std::max(aY,bY)>top)return true;
                }
                return false;
            };
            double top=std::max(r.y,y-18.);
            const double spacing=r.h*step/range;
            if(spacing>=36&&y+18<r.bottom()-(a.workspace_view.frequencies?19:0)&&crosses(top)&&!crosses(y+2))
                top=y+2;
            axis(label.c_str(),r.x+4,top,d==0?t.text:t.mut);
        }
        if(a.show_phase){
            for(int v:{180,90,0,-90,-180}){
                const double y=PY(v);
                const std::wstring label=(v>0?L"+":v<0?L"\u2212":L"")+std::to_wstring(std::abs(v))+L"\u00B0";
                axis(label.c_str(),r.right()-4,y-15,t.phase,true);
            }
        }else if(a.workspace_view.spectrum&&analyzer){
            for(int v:{-30,-50,-70,-90})
                axis((L"\u2212"+std::to_wstring(-v)).c_str(),r.right()-4,SY(v)-15,t.spec_line,true);
        }
        if(a.workspace_view.frequencies){
            static constexpr std::pair<double,const wchar_t*> marks[]={{20,L"20"},{50,L"50"},{100,L"100"},{200,L"200"},
                {500,L"500"},{1000,L"1k"},{2000,L"2k"},{5000,L"5k"},{10000,L"10k"}};
            for(const auto& [hz,label]:marks)axis(label,X(hz)+5,r.bottom()-19,t.mut);
        }
        axis(a.status_text.c_str(),r.right()-44,r.y+6,t.mut,true);
        if(a.cursor_in_graph){
            const double f=20.*std::pow(1000.,std::clamp((a.cursor_x-r.x)/r.w,0.,1.));
            const auto index=static_cast<unsigned>(std::lround(std::clamp((a.cursor_x-r.x)/r.w,0.,1.)*(n-1)));
            const std::wstring hz=f>=1000?long_hz(f):std::to_wstring(int(std::lround(f)))+L" Hz";
            const std::wstring line=hz+L" \u00B7 "+note_text(f)+L" \u00B7 EQ "+signed_text(a.cached_curve[index])+L" dB";
            axis(line.c_str(),r.right()-44,r.y+21,t.mut,true);
        }
    }
    DRect nodes(const DRect& r,const ljeq::GraphGeometry& plot,std::span<DRect> handles)const{
        const auto& s=a.model.draft();
        const double room=dsn::marker_radius(r.w,s.count);
        std::array<ljeq::BandPoint,LJEQ_MAX_BANDS> points{};
        for(unsigned i=0;i<s.count;++i){
            const auto& band=s.bands[i];
            points[i]={plot.node_x(band.hz),plot.node_y(ljeq::node_db(band))};
        }
        const auto draw=[&](unsigned i){
            const auto& b=s.bands[i];
            const bool selected=i==a.selected;
            const auto [x,y]=points[i];
            const double radius=selected?std::min(15.,room+4):room;
            handles[i]=DRect{x-radius,y-radius,radius*2,radius*2}.inset(-2);
            const Rgba color=band_color(i);
            const Rgba edge=!b.enabled?t.off:selected?(t.solid_curve?t.acc_hi:t.text):t.solid_curve&&a.uniform_bands?t.acc.alpha(.75f):color;
            if(selected){
                g.glow(x,y,radius,15,color.alpha(.4f));
                g.circle(x,y,radius+4,color.alpha(.20f));
                g.circle(x,y,radius,b.enabled?color:t.off);
            }else{
                g.glow(x,y+3,radius,8,t.shadow.alpha(t.shadow_alpha));
                g.circle(x,y,radius,t.pop);
                if(i==a.hovered_band&&!a.dragging)g.circle(x,y,radius+4,color.alpha(.2f));
            }
            g.ring(x,y,radius-.75,edge,1.5);
            if(radius>=8)g.text(std::to_wstring(i+1).c_str(),{x-14,y-8,28,16},mono(radius<10?9.f:11.f),
                   selected?(t.solid_curve?t.on_acc:t.on_text):b.enabled?t.text:t.mut,gfx::Align::center);
        };
        for(unsigned i=0;i<s.count;++i)if(i!=a.selected)draw(i);
        if(a.selected>=s.count)return {};
        draw(a.selected);
        // Readout bubble of the selected band.
        const auto& b=s.bands[a.selected];
        wchar_t text[128]{};
        swprintf_s(text,L"%ls Hz \u00B7 %ls dB \u00B7 Q %.2f",short_hz(b.hz).c_str(),signed_text(b.gain_db).c_str(),b.q);
        if(!ljeq::uses_q(b.kind))swprintf_s(text,L"%ls Hz \u00B7 %ls dB \u00B7 S %.2f",short_hz(b.hz).c_str(),signed_text(b.gain_db).c_str(),b.slope);
        if(ljeq::fixed_gain(b.kind))swprintf_s(text,L"%ls Hz \u00B7 %ls \u00B7 Q %.2f",short_hz(b.hz).c_str(),filter_caption(b.kind).c_str(),b.q);
        if(locked_band(a,a.selected))wcscat_s(text,L" · Bloqueada");
        const double w=g.measure(text,mono(12))+26,h=27;
        const auto [x,y]=points[a.selected];
        const double nx=(x-r.x)/r.w;
        double left=nx<.09?x-12:nx>.90?x+12-w:x-w/2;
        left=std::clamp(left,r.x+4,std::max(r.x+4,r.right()-w-4));
        const double top=ljeq::readout_top(plot,std::span(points).first(s.count),y,left,w,h,room,
            std::span(a.cached_curve).first(a.curve_count));
        const DRect box{left,top,w,h};
        g.glow(box.cx(),box.cy()+8,8,26,t.shadow.alpha(t.shadow_alpha*.5f));
        g.fill_round(box,14,t.pop);
        g.border(box,14,t.acc.alpha(.45f));
        g.text(text,box,mono(12),t.text,gfx::Align::center);
        return box;
    }

    // ---- Faders view -----------------------------------------------------------
    void faders()const{
        const auto& s=a.model.draft();
        if(!need(L.fader_area(s.count)))return;
        const bool split=L.split_bank(s.count);
        for(unsigned i=0;i<s.count;++i){
            const auto col=L.fader_column(i,s.count);
            if(!need(col))continue;
            const bool selected=i==a.selected;
            g.fill_round(col,12,selected?t.acc.alpha(.10f):ink(.025f));
            if(selected)g.border(col,12,t.acc.alpha(.28f));
            const auto& b=s.bands[i];
            const auto f=L.fader(i,s.count);
            const float k=b.enabled&&!s.bypass&&!ljeq::fixed_gain(b.kind)?1.f:.45f;
            const auto accent=band_color(i).fade(k);
            if(f.y-col.y>=24)
                g.text(ljeq::fixed_gain(b.kind)?cut_caption(b.kind):signed_text(b.gain_db).c_str(),{col.x,col.y+(split?5:10),col.w,15},mono(col.w<36?9.f:11.f),selected?t.acc_hi:t.text,gfx::Align::center);
            if(!split)
                g.text(short_hz(b.hz).c_str(),{col.x,col.bottom()-25,col.w,15},mono(col.w<36?9.f:11.f),t.mut,gfx::Align::center);
            const double travel=std::max(0.,f.h-14);
            const double y=f.cy()-travel*std::clamp(ljeq::node_db(b)/48.,-.5,.5);
            // The scale shares the thumb's actual travel, including both end stops.
            // Narrow split banks only need the zero line.
            const double span=std::min(19.,col.w*.36);
            if(travel>=20)g.hline(f.cx()-span,f.cx()+span,f.cy(),ink(selected?.40f:.24f));
            if(col.w>=35&&travel>=128){
                for(int tick=-4;tick<=4;++tick){
                    if(tick==0)continue;
                    const double row=f.cy()+travel*tick/8.;
                    const double length=tick%2?3.:6.;
                    g.hline(f.cx()-7-length,f.cx()-7,row,ink(.15f));
                    g.hline(f.cx()+7,f.cx()+7+length,row,ink(.15f));
                }
            }
            g.fill_round({f.cx()-2,f.y,4,f.h},2,ink(.12f));
            if(std::abs(y-f.cy())>1)
                g.fill_round({f.cx()-2,std::min(y,f.cy()),4,std::abs(y-f.cy())},2,accent.fade(.85f));
            const double width=std::min(26.,std::max(10.,col.w-6));
            const DRect thumb{f.cx()-width/2,y-7,width,14};
            g.glow(thumb.cx(),thumb.cy()+4,6,10,hex(0x000000,.4f));
            g.vertical(thumb,4,{{0.f,hex(0x929baa).fade(k)},{.43f,hex(0x485263).fade(k)},
                {.53f,hex(0x252c37).fade(k)},{1.f,hex(0x343c49).fade(k)}});
            g.fill_round({thumb.x+2,thumb.cy()-1,thumb.w-4,2},1,t.light?t.on_acc.fade(k):accent);
            g.border(thumb,4,selected?t.acc:hex(0x05070a));
            if(ringed(a.band_faders[i]))g.border(col.inset(-1),15,t.acc,2.);
        }
    }

    // ---- Waterfall ------------------------------------------------------------
    void waterfall()const{
        const auto r=L.fall();
        if(!need(r))return;
        g.fill_round(r,10,t.well2);
        if(a.fall_filled&&a.fall.size()==size_t(fall_columns)*fall_rows&&a.fall_revision==studio_ui::theme_revision){
            if(g.clip_round(r,10)){
                g.image(a.fall.data(),fall_columns,fall_rows,r,true);
                g.unclip_round();
            }
        }
        g.border(r,10,ink(.08f));
        const DRect chip{r.x+9,r.y+6,137.3,15};
        g.fill_round(chip,6,t.pop.alpha(.92f));
        g.text(L"Cascada \u00B7 lo nuevo arriba",{chip.x+6,chip.y-1,chip.w,chip.h+1},sans(11),t.mut);
    }

    // ---- Band strip -------------------------------------------------------------
    void strip()const{
        const auto& s=a.model.draft();
        const bool split=L.split_bank(s.count);
        if(!split&&!need(L.strip()))return;
        for(unsigned i=0;i<s.count;++i){
            const auto r=L.chip(i,s.count);
            if(!need(r.inset(-4)))continue;
            const auto& b=s.bands[i];
            const bool selected=i==a.selected;
            const float k=b.enabled&&!s.bypass?1.f:.45f;
            g.fill_round(r,10,selected?accent_soft():ink(.03f));
            g.border(r,10,selected?t.acc:ink(.06f));
            states(r,10,a.band_values[i]);
            const float size=r.w<34?9.f:r.w<46?10.f:12.f;
            if(!t.solid_curve||!a.uniform_bands){
                const auto color=band_color(i).fade(k);
                g.clip({r.x+r.w*.22,r.y,r.w*.56,3});
                g.fill_round({r.x+r.w*.22,r.y-3,r.w*.56,6},3,color);
                g.unclip();
            }
            const std::wstring name=a.workspace_view.frequencies&&r.w>=30?short_hz(b.hz):std::to_wstring(i+1);
            if(split){
                g.text(name.c_str(),r,mono(size),(selected?t.acc_hi:t.text).fade(k),gfx::Align::center);
                continue;
            }
            g.text(name.c_str(),{r.x,r.y+11,r.w,17},mono(size),(selected?t.acc_hi:t.text).fade(k),gfx::Align::center);
            const std::wstring db=!b.enabled?L"OFF":!a.workspace_view.gain_labels?L"":
                ljeq::fixed_gain(b.kind)?std::wstring(cut_caption(b.kind)):signed_text(b.gain_db);
            g.text(db.c_str(),{r.x,r.y+28.5,r.w,15},mono(size-1),t.mut.fade(k),gfx::Align::center);
            const DRect bar{r.x+r.w*.14,r.bottom()-6,r.w*.72,3};
            g.fill_round(bar,2,ink(.08f));
            const double part=std::min(.5,std::abs(ljeq::node_db(b))/24.*.5);
            if(part>.0005){
                const double width=std::max(1.,bar.w*part),x=bar.cx()-(b.gain_db<0?width:0);
                g.fill_round({x,bar.y,width,3},1.5,(b.gain_db>0?t.acc:t.warm).fade(k));
            }
        }
    }

    // ---- Band editor ------------------------------------------------------------
    void editor()const{
        const auto e=L.editor();
        if(!need(e))return;
        const auto& s=a.model.draft();
        if(a.selected>=s.count)return;
        const auto& b=s.bands[a.selected];
        for(unsigned i=0;i<2;++i){
            const auto r=i?L.next_band():L.prev_band();
            g.fill_round(r,14,ink(.04f));g.border(r,14,ink(.1f));
            states(r,14,a.step_buttons[i]);
            g.icon(i?"M0 0l4 4-4 4":"M4 0l-4 4 4 4",r.cx()-2,r.cy()-4,1,t.mut,1.2);
        }
        wchar_t number[8]{};swprintf_s(number,L"%02u",a.selected+1);
        g.text(number,L.band_number(),thin(44),t.acc_hi,gfx::Align::center);
        const auto zone=ljeq::frequency_zone(b.hz);
        std::wstring title=ljeq::zone_names[zone];
        if(a.solo)title+=L" \u00B7 Solo";
        g.text(title.c_str(),L.band_zone(),bold(13),t.text,gfx::Align::center);
        g.text(note_text(b.hz).c_str(),L.band_note(),mono(11),t.mut,gfx::Align::center);
        pill(L.band_enable(),9,b.enabled?t.acc.alpha(.08f):Rgba{0,0,0,0},b.enabled?t.acc:ink(.1f),b.enabled?L"Activa":L"Apagada",semi(12),t.text,a.enabled);
        pill(L.band_solo(),9,a.solo?accent_soft():Rgba{0,0,0,0},a.solo?t.acc:ink(.1f),L"Solo",semi(12),t.text,a.solo_button);
        for(unsigned i=0;i<3;++i)g.fill(L.divider(i),ink(.08f));
        g.text(L"FILTRO",L.filter_title(),sans(11,1.98f),t.mut);
        static constexpr const char* shapes[]={"M1 11C9 11 10 3 14 3s5 8 13 8","M1 4h7c5 0 5 6 10 6h9","M1 10h9c5 0 5-6 10-6h7","M2 13C6 4 9 3 14 3h13","M1 3h13c5 0 8 1 12 10","M1 4h7c3 0 4 9 6 9s3-9 6-9h7"};
        static constexpr const wchar_t* names[]={L"Bell",L"L.Sh",L"H.Sh",L"HPF",L"LPF",L"Notch"};
        for(unsigned i=0;i<6;++i){
            const auto r=L.filter(i);
            const HWND h=i<3?a.kind_buttons[i]:i==3?a.hpf_button:i==4?a.lpf_button:a.notch_button;
            const bool current=i<3?b.kind==kind_order[i]:i==3?ljeq::high_pass(b.kind):i==4?ljeq::low_pass(b.kind):b.kind==LJEQ_NOTCH;
            const float k=enabled_of(h)?1.f:.3f;
            if(current)g.fill_round(r,10,accent_soft().fade(k));
            g.border(r,10,(current?t.acc:ink(.1f)).fade(k));
            states(r,10,h);
            g.icon(shapes[i],r.x+15,r.y+7.5,1,t.text.fade(k),1.4);
            std::wstring name=names[i];
            if(current&&(i==3||i==4))name+=ljeq::steep_cut(b.kind)?L" 24":L" 12";
            g.text(name.c_str(),{r.x,r.y+23,r.w,16},sans(11),t.text.fade(k),gfx::Align::center);
        }
        wchar_t info[64]{};
        if(b.kind==LJEQ_BELL||b.kind==LJEQ_NOTCH)swprintf_s(info,L"Ancho %.2f oct",2./std::log(2.)*std::asinh(1./(2.*std::max(b.q,.05))));
        else if(ljeq::fixed_gain(b.kind))swprintf_s(info,L"%d dB por octava",ljeq::steep_cut(b.kind)?24:12);
        else swprintf_s(info,L"Pendiente %.2f",b.slope);
        g.text(info,L.filter_info(),mono(11),t.mut);
        knobs(b);
        g.text(L"CANAL",L.channel_title(),sans(11,1.98f),t.mut);
        static constexpr const wchar_t* channels[]={L"ST",L"L",L"R",L"Mid",L"Side"};
        for(unsigned i=0;i<5;++i){
            const bool current=i==0?a.domain==0:i<3?a.domain==LJEQ_EQ_LR&&a.active==i-1:a.domain==LJEQ_EQ_MS&&a.active==i-3;
            pill(L.channel(i),9,current?accent_soft():Rgba{0,0,0,0},current?t.acc:ink(.1f),channels[i],sans(11),t.text,a.channel_buttons[i]);
        }
        bool dynamic=false;
        for(const auto& d:a.dynamic)dynamic|=d.struct_size&&d.enabled;
        pill(L.dynamic_button(),9,dynamic?accent_soft():Rgba{0,0,0,0},dynamic?t.acc:ink(.1f),
             dynamic?L"EQ din\u00E1mico: activado":L"EQ din\u00E1mico: desactivado",sans(12),t.text,a.dynamic_button);
        const auto latency=a.linear_active?L"Lineal · "+std::to_wstring(ljeq::linear_phase_delay(a.live_rate))+L" smp":
            a.linear_requested?std::wstring(L"Preparando FIR…"):std::wstring(L"Fase mínima · 0 smp");
        pill(L.latency(),9,Rgba{0,0,0,0},ink(.1f),latency.c_str(),sans(12),t.text,a.latency_button);
    }
    void knobs(const ljeq_band_v1& b)const{
        const bool quality=ljeq::uses_q(b.kind),gainless=ljeq::fixed_gain(b.kind);
        const wchar_t* labels[]={L"FRECUENCIA",L"GANANCIA",quality?L"Q":L"PENDIENTE"};
        const HWND edits[]={a.hz,a.gain,quality?a.q:a.slope};
        for(unsigned i=0;i<3;++i){
            g.text(labels[i],L.knob_label(i),sans(11,1.98f),t.mut,gfx::Align::center);
            const auto kind=precision_kind(i,b);
            const double value=i==0?b.hz:i==1?ljeq::node_db(b):quality?b.q:b.slope;
            // Pointer scales of the design: gain reads -24..+12 dB with zero at
            // two thirds, Q reads 0.1..10. Boosts above +12 dB (beyond the
            // design's scale) carry on a little past its last tick.
            double position=std::clamp(double(ljeq::dial_position(kind,value))/ljeq::dial_ticks,0.,1.);
            if(i==1)position=value<=12.?std::clamp((value+24.)/36.,0.,1.):1.+std::min(value-12.,12.)/12.*(45./270.);
            else if(i==2&&quality)position=std::clamp((std::log10(std::max(value,.1))+1.)/2.,0.,1.);
            const double zero=i==1?2./3.:0.;
            const float k=enabled_of(a.precision_dials[i])?1.f:.45f;
            knob(L.knob(i),position,zero,k);
            if(ringed(a.precision_dials[i]))g.ring(L.knob(i).cx(),L.knob(i).y+55.7,46,t.acc,2.);
            const auto box=L.value_box(i);
            const bool editing=focus==edits[i];
            g.fill_round(box,8,t.well);
            g.border(box,8,editing&&a.invalid_field==edits[i]?t.warn:editing?t.acc:ink(.12f),editing?1.5:1.);
            if(!editing){
                const std::wstring shown=i==0?long_hz(value):i!=1?two_decimals(value):gainless?std::wstring(L"\u2014"):signed_text(value)+L" dB";
                g.text(shown.c_str(),box,mono(13),t.text.fade(enabled_of(edits[i])?1.f:.45f),gfx::Align::center);
            }
        }
    }
    static std::wstring filter_caption(unsigned kind){
        if(kind==LJEQ_NOTCH)return L"Notch";
        return std::wstring(cut_caption(kind))+(ljeq::steep_cut(kind)?L" 24 dB/oct":L" 12 dB/oct");
    }
    static std::wstring two_decimals(double v){wchar_t out[32]{};swprintf_s(out,L"%.2f",v);return out;}
    // The knob of the reference picture: scale ticks, a dark ring with the
    // value arc, a chromed rim, a soft cap and a bright pointer.
    void knob(const DRect& r,double position,double zero,float k)const{
        constexpr double s=104./71.;
        const double ox=r.x+(r.w-76*s)/2,oy=r.y;
        const double cx=ox+38*s,cy=oy+38*s;
        const auto at=[&](double degrees,double radius){
            const double rad=degrees*std::numbers::pi/180.;
            return D2D1::Point2F(float(cx+radius*s*std::cos(rad)),float(cy+radius*s*std::sin(rad)));
        };
        for(int i=0;i<11;++i){
            const auto p=at(135+27*i,29.5),q=at(135+27*i,33);
            g.line(p.x,p.y,q.x,q.y,ink(.2f),.7*s);
        }
        const auto arc=[&](double from,double to,double radius){
            std::vector<D2D1_POINT_2F> pts;
            const int steps=std::max(2,int(std::ceil((to-from)/3.)));
            for(int i=0;i<=steps;++i)pts.push_back(at(from+(to-from)*i/steps,radius));
            return g.polyline(pts,false);
        };
        g.stroke(arc(135,405,26).Get(),hex(0x06080b),3.2*s);
        const double a0=135+270*zero,a1=135+270*position;
        if(std::abs(a1-a0)>.6)g.stroke(arc(std::min(a0,a1),std::max(a0,a1),28).Get(),t.acc.fade(k),2.2*s);
        g.radial(cx,oy+42*s,21*s,20*s,0,0,{{0.f,hex(0x000000,.5f)},{.75f,hex(0x000000,.4f)},{1.f,hex(0x000000,0.f)}});
        const DRect rim{cx-22*s,cy-22*s,44*s,44*s};
        g.vertical(rim,22*s,{{0.f,hex(0x79818f)},{.5f,hex(0x262b35)},{1.f,hex(0x0a0c10)}});
        // Soft cap lit from the upper left.
        g.disc(cx,cy,19*s,cx-19*s+.38*38*s,cy-19*s+.28*38*s,.85*38*s,{{0.f,hex(0x5a6272)},{.55f,hex(0x2a303b)},{1.f,hex(0x151920)}});
        const auto p=at(a1,8),q=at(a1,18);
        g.line(p.x,p.y,q.x,q.y,(t.light||t.solid_curve?hex(0xfbe8c0):t.acc_hi).fade(k),2.2*s);
    }

    // ---- Output column ----------------------------------------------------------
    void output()const{
        const auto o=L.output();
        if(!need(o))return;
        g.text(L"SALIDA",L.output_title(),bold(11,1.98f),t.mut);
        const auto clip_rect=L.clip();
        if(a.clip_latched){g.fill_round(clip_rect,11,hex(0xb4282d));g.border(clip_rect,11,t.bad);}
        else g.border(clip_rect,11,ink(.1f));
        states(clip_rect,11,a.clip_button);
        g.text(L"CLIP",clip_rect,bold(11),a.clip_latched?hex(0xffffff):t.mut,gfx::Align::center);
        if(L.meters)meters();
        stats();
        g.text(L"PREAMP",L.preamp_title(),sans(11,1.98f),t.mut);
        const bool channel=a.domain!=0;
        if(channel)g.text(a.domain==LJEQ_EQ_MS?(a.active?L"Side":L"Mid"):(a.active?L"R":L"L"),
                          {o.x+70,L.preamp_title().y,36,15},sans(11),t.acc);
        const auto autob=L.auto_preamp();
        g.border(autob,12,t.acc.alpha(.5f));
        states(autob,12,a.headroom);
        g.text(L"Auto",autob,sans(12),t.acc.fade(enabled_of(a.headroom)?1.f:.3f),gfx::Align::center);
        const auto& s=a.model.draft();
        const auto box=L.preamp_box();
        const bool editing=focus==a.preamp;
        g.fill_round(box,8,t.well);
        g.border(box,8,editing&&a.invalid_field==a.preamp?t.warn:editing?t.acc:ink(.12f),editing?1.5:1.);
        if(!editing)g.text(signed_text(s.preamp_db).c_str(),box,mono(18),t.text,gfx::Align::center);
        const auto slider=L.preamp_slider();
        const double amount=std::clamp((s.preamp_db+24.)/24.,0.,1.);
        const float k=enabled_of(a.gain_slider)?1.f:.4f;
        const DRect track{slider.x,slider.cy()-4,slider.w,8};
        const double knob_x=slider.x+7+(slider.w-14)*amount;
        g.fill_round(track,4,t.light?hex(0xdde1e9):hex(0x3b3b3b));
        g.border(track,4,ink(.25f));
        g.fill_round({track.x,track.y,knob_x-track.x,8},4,t.acc.fade(k));
        g.circle(knob_x,slider.cy(),7,t.acc.fade(k));
        if(ringed(a.gain_slider))g.ring(knob_x,slider.cy(),10,t.acc,2.);
        const auto margin=L.margin_readout();
        const bool valid=a.curve_valid&&a.curve_readout.valid&&!s.bypass;
        const bool boost=valid&&a.curve_readout.boost;
        // Consola writes this warning in a lighter red than its other alerts.
        const auto alert=t.solid_curve?hex(0xff8f8f):t.bad;
        g.text(s.bypass?L"En bypass":boost?L"Sin margen":L"Margen",margin,bold(12),s.bypass?t.mut:boost?alert:t.good);
        if(valid)g.text((signed_text(-a.curve_readout.peak_db)+L" dB").c_str(),margin,
                        {gfx::Face::mono_bold,12.f,0.f},boost?alert:t.good,gfx::Align::right);
        const auto device=L.device();
        g.text(a.device_name.c_str(),{device.x,device.y,device.w,17.6},mono(11),t.mut);
        g.text(a.device_info.c_str(),{device.x,device.y+17.6,device.w,17.6},mono(11),t.mut);
    }
    void meters()const{
        const auto& m=a.reading.meter.audio.audio;
        const bool available=a.reading.running&&a.reading.meter_status==LJEQ_OK&&m.frames>0;
        const auto bar=L.meter_bar(0);
        const auto scale=L.meter_scale();
        for(int db:{0,-6,-12,-18,-24,-36,-48}){
            const double y=scale.y+double(-db)/60.*(bar.h-2);
            const std::wstring label=db?L"\u2212"+std::to_wstring(-db):L"0";
            g.text(label.c_str(),{scale.x,y-8,scale.w,16},mono(11),t.mut,gfx::Align::right);
        }
        static constexpr const wchar_t* names[]={L"IN",L"L",L"R"};
        for(unsigned i=0;i<3;++i){
            const auto r=L.meter_bar(i);
            // IN is the sound of the applications before the system effects.
            const auto& source=i?m:a.input_reading.meter.audio.audio;
            const bool has=i?available:a.input_reading.running&&a.input_reading.meter_status==LJEQ_OK&&source.frames>0;
            const float high=i==0?std::max(source.peak_l,source.peak_r):i==2?source.peak_r:source.peak_l;
            const float mean=i==0?std::max(source.rms_l,source.rms_r):i==2?source.rms_r:source.rms_l;
            const double peak=has?ljeq::console_meter_linear(high,true).db:-200;
            const double rms=has?ljeq::console_meter_linear(mean,true).db:-200;
            const double held=has?a.hold_db[i]:-200;
            g.text(has&&held>-100?signed_text(held).c_str():L"\u2014",L.meter_hold(i),mono(11),t.text,gfx::Align::center);
            g.fill_round(r,7,t.well2);
            g.vertical({r.x,r.y,r.w,8},6,{{0.f,hex(0x000000,t.light?.18f:.55f)},{1.f,hex(0x000000,0.f)}});
            const auto level=[&](double db){return r.y+std::clamp(-db/60.,0.,1.)*r.h;};
            if(peak>-60&&g.clip_round(r,7)){
                const double top=level(peak);
                const Rgba dim=peak>=0?t.bad.alpha(.3f):peak>-6?hex(0xf0c36a,.22f):t.good.alpha(.18f);
                g.fill({r.x,top,r.w,r.bottom()-top},dim);
                g.unclip_round();
            }
            if(rms>-60){
                const DRect fill{r.x+2,level(rms),r.w-4,r.bottom()-level(rms)-2};
                if(fill.h>1){
                    const Rgba low=hex(0x2f9c78);
                    if(rms>=0)g.vertical(fill,5,{{0.f,t.bad},{1.f,t.warn}});
                    else if(rms>-20)g.vertical(fill,5,{{0.f,t.warn},{.45f,t.good},{1.f,low}});
                    else g.vertical(fill,5,{{0.f,t.good},{1.f,low}});
                }
            }
            if(has&&held>-60)g.fill({r.x,level(held)-2,r.w,2},t.text);
            g.text(names[i],L.meter_name(i),sans(11),t.mut,gfx::Align::center);
        }
    }
    void stats()const{
        const auto area=L.stats();
        const auto& m=a.reading.meter.audio.audio;
        const bool available=a.reading.running&&a.reading.meter_status==LJEQ_OK&&m.frames>0;
        const auto peak=ljeq::analysis::channel_maximum(m.peak_l,m.peak_r,available);
        const auto rms=ljeq::analysis::channel_maximum(m.rms_l,m.rms_r,available);
        const auto value=[](bool ok,double v){return !ok?std::wstring(L"\u2014"):!std::isfinite(v)?std::wstring(L"\u2212\u221E"):signed_text(v);};
        g.fill({area.x,area.y,area.w,1},ink(.08f));
        const std::wstring crest=peak.valid&&rms.valid&&std::isfinite(peak.db-rms.db)?[&]{wchar_t out[32]{};swprintf_s(out,L"%.1f dB",peak.db-rms.db);return std::wstring(out);}():L"\u2014";
        std::wstring corr=L"\u2014";
        if(available&&std::isfinite(m.correlation))corr=signed_text(m.correlation,2);
        std::wstring values[]={value(peak.valid,peak.db),value(rms.valid,rms.db),crest,corr};
        const wchar_t* names[]={L"Pico",L"RMS",L"Cresta",L"Correl."};
        if(a.pro_meter){
            const auto& r=a.reading;const auto& l=r.analysis.loudness;
            names[0]=L"TP dBTP";names[1]=L"LUFS M";names[2]=L"LUFS S";names[3]=L"LUFS I";
            values[0]=value(r.valid_peak(),r.true_peak>0?20.*std::log10(r.true_peak):-INFINITY);
            values[1]=value(r.loudness_ready(LJEQ_LOUD_M_READY),l.momentary);
            values[2]=value(r.loudness_ready(LJEQ_LOUD_S_READY),l.short_term);
            values[3]=value(r.loudness_ready(LJEQ_LOUD_I_READY),l.integrated);
        }
        for(unsigned i=0;i<4;++i){
            const double y=area.y+11+19.*i;
            g.text(names[i],{area.x,y,80,16},mono(12),t.mut);
            const bool over=a.pro_meter&&!i&&a.reading.valid_peak()&&a.reading.true_peak>=1;
            g.text(values[i].c_str(),{area.x+72,y,area.w-72,16},mono(12),over?t.bad:t.text,gfx::Align::right);
        }
        g.fill({area.x,area.y+93.2,area.w,1},ink(.08f));
    }

    // ---- Notices and the observations panel ---------------------------------
    void toast()const{
        const bool correcting=a.invalid_field&&a.invalid_field==focus&&a.allowed_range;
        const wchar_t* message=correcting?a.allowed_range:a.notice[0]?a.notice:nullptr;
        if(!message)return;
        const auto area=L.graphic?L.fader_area(a.model.draft().count):L.graph();
        const double w=std::min(area.w-20,g.measure(message,sans(12))+32);
        const DRect box{area.cx()-w/2,area.bottom()-58,w,30};
        if(!need(box.inset(-20)))return;
        g.glow(box.cx(),box.cy()+6,10,28,t.shadow.alpha(t.shadow_alpha*.6f));
        g.fill_round(box,15,t.pop);
        g.border(box,15,correcting||a.notice_warning?t.warn.alpha(.7f):t.acc.alpha(.45f));
        g.text(message,{box.x+12,box.y,box.w-24,box.h},sans(12),t.text,gfx::Align::center);
    }
    void panel()const{
        if(!a.show_observations||L.bare()||!a.advisor_visible)return;
        const auto found=observations(a);
        const auto box=observation_panel(L,found.size());
        if(!need(box.inset(-60)))return;
        soft_shadow(box,18,28,70,t.shadow.alpha(t.shadow_alpha));
        g.fill_round(box,18,t.pop);
        g.border(box,18,ink(.1f));
        g.text(L"Observaciones",{box.x+14,box.y+14,160,28},bold(14),t.text);
        if(!found.empty()){
            const auto fix=observation_fix_all(box);
            g.fill_round(fix,14,t.acc);
            g.text(L"Corregir todo",fix,bold(12),t.on_acc,gfx::Align::center);
        }
        const auto close=observation_close(box);
        g.border(close,14,ink(.12f));
        g.icon("M0 0l8 8M8 0l-8 8",close.cx()-4,close.cy()-4,1,t.text,1.3);
        if(found.empty()){g.text(L"Sin observaciones.",{box.x+14,box.y+50,box.w-28,24},sans(12),t.good);return;}
        for(unsigned i=0;i<found.size();++i){
            const auto row=observation_row(box,i);
            g.fill_round(row,12,ink(.04f));
            g.circle(row.x+14,row.cy(),4,found[i].severe?t.bad:t.warn);
            g.text(found[i].title.c_str(),{row.x+28,row.y+8,row.w-120,17},semi(12),t.text);
            g.text(found[i].detail.c_str(),{row.x+28,row.y+25,row.w-120,15},sans(11),t.mut);
            const auto act=observation_action(row);
            g.border(act,14,ink(.14f));
            g.text(found[i].action.c_str(),act,sans(12),t.text,gfx::Align::center);
        }
    }
    static DRect observation_panel(const dsn::Layout& L,size_t rows){
        const double h=rows?14+28+8+rows*56.+6:96;
        return {L.W-208-348,108,348,h};
    }
    static DRect observation_fix_all(const DRect& box){return {box.right()-14-28-8-104,box.y+14,104,28};}
    static DRect observation_close(const DRect& box){return {box.right()-14-28,box.y+14,28,28};}
    static DRect observation_row(const DRect& box,unsigned i){return {box.x+14,box.y+50+56.*i,box.w-28,48};}
    static DRect observation_action(const DRect& row){return {row.right()-10-74,row.cy()-14,74,28};}

    void all()const{
        const bool compact_notice=L.compact&&!L.curve_only&&a.notice[0]&&!a.notice_warning&&
            !a.invalid_field&&g.measure(a.notice,sans(11))<=L.compact_status().w;
        header(compact_notice);
        dock();
        toolbar();
        if(L.graphic)faders();else graph();
        waterfall();
        strip();
        editor();
        output();
        if(!compact_notice)toast();
        panel();
    }
};

// ---- Static backdrop: background light, panels and their shadows ----------
void paint_backdrop_rows(gfx::Dib& target,const dsn::Layout& L,double scale,int first,int last){
    const auto& t=studio_ui::design;
    gfx::Raster r{target.bits(),target.width(),target.height(),scale,first,last};
    r.radial_background(t);
    const auto ink=[&](float a){return t.ink.alpha(a);};
    const auto group=[&](const DRect& box,double radius,float fill,float edge){
        r.round_rect(box,radius,ink(fill));
        if(edge>0)r.border(box,radius,ink(edge));
    };
    const auto panel=[&](const DRect& box,const Rgba& top,const Rgba& bottom){
        if(box.empty())return;
        r.shadow(box,22,22,50,t.shadow.alpha(t.shadow_alpha));
        r.round_rect(box,22,top,bottom);
        r.border(box,22,ink(.08f));
        // inset 0 1px 0: a highlight under the top edge.
        r.round_rect({box.x+14,box.y+1,box.w-28,1},0,ink(.07f));
    };
    if(!L.curve_only){
        if(!L.compact){
            r.round_rect(L.header(),0,t.bg1);
            r.round_rect({0,60,L.W,1},0,ink(.09f));
        }
        group(L.preset_pill(),10,.045f,.10f);
        group(L.ab_group(),10,.045f,.10f);
        group(L.dock(),18,.035f,.08f);
        group(L.view_group(),9,.06f,0);
        group(L.range_group(),9,.06f,0);
    }
    panel(L.editor(),t.panel_top,t.panel_bottom);
    panel(L.output(),t.aside_top,t.aside_bottom);
}
// The backdrop is computed again for every size: share it between the cores.
void paint_backdrop(gfx::Dib& target,const dsn::Layout& L,double scale){
    const int height=target.height();
    const int parts=std::clamp(std::min(int(std::thread::hardware_concurrency()),height/120),1,8);
    std::vector<std::thread> helpers;
    int done=0; // rows given to helpers; whatever cannot start is painted here
    try{
        helpers.reserve(size_t(parts));
        for(int i=0;i+1<parts;++i){
            const int until=height*(i+1)/parts;
            helpers.emplace_back([&target,&L,scale,from=done,until]{paint_backdrop_rows(target,L,scale,from,until);});
            done=until;
        }
    }catch(const std::exception&){}
    paint_backdrop_rows(target,L,scale,done,height);
    for(auto& h:helpers)h.join();
    // The dial never changes during playback. Composite it once on the
    // finished backdrop before Direct2D reads the DIB's pixels.
    const auto logo=L.logo();
    if(!logo.empty()){
        studio_ui::brand::app_icon(target.dc(),std::lround(logo.x*scale),
            std::lround(logo.y*scale),std::lround(logo.w*scale));
        GdiFlush();
    }
}
