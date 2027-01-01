#pragma once
#include "studio_chrome.hpp"
#include "child_layout.hpp"
#include "gain_fader_paint.hpp"
#include <ljeq/gain_slider.hpp>
#include <windows.h>
#include <dwmapi.h>
#include <array>
#include <string>
#include <filesystem>
#include <ljeq/hifi_workspace.hpp>
#include <ljeq/response_precision.hpp>
namespace studio_ui {
// Dedicated owned window. Never connects to APO or the stereo model.
class HiFiWorkspaceWindow {
    ljeq::hifi::Workspace model;
    HWND window=nullptr,gain_slider=nullptr,gain_caption=nullptr;
    HFONT caption_font=nullptr;
    BackBuffer background_buffer;
    std::uint64_t gain_epoch=0;
    bool uniform_bands=true;
    std::filesystem::path directory;
    std::wstring status=L"Selecciona una banda para editar la curva de esta salida.";
    static inline const COLORREF &bg=palette::canvas,&panel=palette::panel,&fg=palette::ink,&muted=palette::muted,&accent=palette::primary;
    static constexpr std::array<COLORREF,16> colors={RGB(242,151,112),RGB(235,184,104),RGB(190,209,112),RGB(111,209,155),RGB(68,222,194),RGB(83,196,230),RGB(110,162,247),RGB(157,145,248),RGB(204,145,240),RGB(241,144,191),RGB(239,139,143),RGB(219,192,131),RGB(255,127,181),RGB(139,218,243),RGB(160,225,113),RGB(184,163,255)};
    static constexpr const wchar_t* modes[]={L"2.0",L"2.1",L"2.2",L"4.0",L"4.1",L"4.2"};
    static constexpr const wchar_t* roles[]={L"Frontal L",L"Frontal R",L"Trasero L",L"Trasero R",L"Sub 1",L"Sub 2",L"Master"};
    static constexpr unsigned mode_base=100,role_base=120,band_base=140,minus_id=160,plus_id=161,reset_id=162,save_id=163,load_id=164,param_base=170,type_id=174,enabled_id=175,bypass_id=176;
    unsigned parameter=0;
    // The last column ends at 860. Match the 18-unit inset of the left rail.
    static constexpr int design_w=878,design_h=560;
    static constexpr DWORD window_style=WS_CAPTION|WS_SYSMENU|WS_CLIPCHILDREN;
    int scale=96;
    int px(int n)const noexcept{return MulDiv(n,scale,96);}
    // Include the native frame only once. During a DPI transition the suggested
    // bounds identify the destination monitor, even while the owner stays put.
    RECT fit(HWND owner,int dpi,const RECT* suggested=nullptr)noexcept{
        RECT base{};
        const double design=GetClientRect(owner,&base)?std::min(base.right/1440.,base.bottom/900.):0.;
        const int wanted=std::max(dpi,std::min(static_cast<int>(design*96+.5),dpi*5/2));
        const auto monitor=suggested?MonitorFromRect(suggested,MONITOR_DEFAULTTONEAREST):
            MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};mi.cbSize=sizeof(mi);
        if(!GetMonitorInfoW(monitor,&mi))SystemParametersInfoW(SPI_GETWORKAREA,0,&mi.rcWork,0);
        const auto work=mi.rcWork;
        RECT frame{};
        AdjustWindowRectExForDpi(&frame,window_style,FALSE,WS_EX_CONTROLPARENT,dpi);
        const int fw=frame.right-frame.left,fh=frame.bottom-frame.top;
        const int room_w=work.right-work.left-fw,room_h=work.bottom-work.top-fh;
        scale=std::max(48,std::min({wanted,room_w*96/design_w,room_h*96/design_h}));
        const int w=px(design_w)+fw,h=px(design_h)+fh;
        RECT centre{};
        if(!owner||IsIconic(owner)||!GetWindowRect(owner,&centre))centre=work;
        const int x=std::clamp<int>(suggested?suggested->left:centre.left+(centre.right-centre.left-w)/2,
                                    work.left,std::max(work.left,work.right-w));
        const int y=std::clamp<int>(suggested?suggested->top:centre.top+(centre.bottom-centre.top-h)/2,
                                    work.top,std::max(work.top,work.bottom-h));
        return {x,y,x+w,y+h};
    }
    void sync_zoom(int dpi)const noexcept{
        SetPropW(window,chrome::zoom_property,reinterpret_cast<HANDLE>(static_cast<INT_PTR>(MulDiv(scale,100,dpi))));
    }
    void button(unsigned id,const wchar_t* label,int x,int y,int w,int h){
        if(auto existing=GetDlgItem(window,id)){
            place_child_pixels(existing,px(x),px(y),px(x+w)-px(x),px(y+h)-px(y));return;
        }
        CreateWindowExW(0,L"BUTTON",label,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
            px(x),px(y),px(x+w)-px(x),px(y+h)-px(y),window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
    }
    void refresh_gain(const ljeq::Settings& s){
        wchar_t label[64]{};
        swprintf_s(label,L"Preamp %+.1f",s.preamp);
        SetWindowTextW(GetDlgItem(window,param_base+3),label);
        if(!gain_slider||!gain_caption)return;
        const int pos=ljeq::gain_slider_position(s.preamp);
        if(SendMessageW(gain_slider,TBM_GETPOS,0,0)!=pos)SendMessageW(gain_slider,TBM_SETPOS,TRUE,pos);
        const bool enabled=!s.bypass;
        if((IsWindowEnabled(gain_slider)!=FALSE)!=enabled)EnableWindow(gain_slider,enabled);
        swprintf_s(label,L"%ls %+.1f dB",roles[model.target()],s.preamp);
        SetWindowTextW(gain_caption,label);
    }
    void refresh(){
        const auto s=model.inspect();
        for(unsigned i=0;i<6;++i)EnableWindow(GetDlgItem(window,role_base+i),(model.roles()&(1u<<i))!=0);
        for(unsigned i=0;i<16;++i){
            wchar_t t[64]{};const auto& b=s.bands[i];
            if(b.hz>=1000)swprintf_s(t,L"%.2f kHz  |  %+.1f dB",b.hz/1000,b.gain);
            else swprintf_s(t,L"%.0f Hz  |  %+.1f dB",b.hz,b.gain);
            SetWindowTextW(GetDlgItem(window,band_base+i),t);
        }
        const auto& b=s.bands[model.band()];
        wchar_t label[64]{};
        swprintf_s(label,L"Ganancia %+.1f",b.gain);SetWindowTextW(GetDlgItem(window,param_base),label);
        swprintf_s(label,L"Frec. %.0f Hz",b.hz);SetWindowTextW(GetDlgItem(window,param_base+1),label);
        swprintf_s(label,L"Q %.2f",b.q);SetWindowTextW(GetDlgItem(window,param_base+2),label);
        refresh_gain(s);
        SetWindowTextW(GetDlgItem(window,type_id),b.kind==ljeq::Kind::low?L"Graves":b.kind==ljeq::Kind::high?L"Agudos":L"Campana");
        SetWindowTextW(GetDlgItem(window,enabled_id),b.enabled?L"Banda activa":L"Banda inactiva");
        SetWindowTextW(GetDlgItem(window,bypass_id),s.bypass?L"Bypass activo":L"Bypass inactivo");
        for(HWND h=GetWindow(window,GW_CHILD);h;h=GetWindow(h,GW_HWNDNEXT))InvalidateRect(h,nullptr,FALSE);
        InvalidateRect(window,nullptr,FALSE);
    }
    void arrange(){
        for(unsigned i=0;i<6;++i)button(mode_base+i,modes[i],18+int(i%3)*72,108+int(i/3)*38,66,32);
        // Keep both front speakers, the subwoofers and the rear pair in
        // stable positions when moving between configurations.
        constexpr int rows[]={238,238,380,380,309,309};
        for(unsigned i=0;i<6;++i)button(role_base+i,roles[i],18+int(i%2)*124,rows[i],86,38);
        button(role_base+6,roles[6],18,443,210,37);
        for(unsigned i=0;i<16;++i)button(band_base+i,L"",264+int(i%8)*75,247+int(i/8)*57,71,53);
        for(unsigned i=0;i<4;++i)button(param_base+i,L"",264+int(i)*150,393,146,32);
        button(minus_id,L"−",264,431,45,32);button(plus_id,L"+",315,431,45,32);
        button(type_id,L"Campana",366,431,154,32);button(enabled_id,L"Banda activa",526,431,162,32);
        button(bypass_id,L"Bypass inactivo",694,431,166,32);
        button(reset_id,L"Restablecer canal",18,489,210,32);
        button(load_id,L"Recuperar",589,17,124,34);button(save_id,L"Guardar perfil",721,17,139,34);
        if(gain_slider)place_child_pixels(gain_slider,px(264),px(489),px(680)-px(264),px(521)-px(489));
        if(gain_caption){
            place_child_pixels(gain_caption,px(686),px(489),px(860)-px(686),px(521)-px(489));
            const auto font=fonts::ui_font(px(14),FW_SEMIBOLD);
            if(font){
                SendMessageW(gain_caption,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
                if(caption_font)DeleteObject(caption_font);
                caption_font=font;
            }
        }
    }
    void controls(){
        INITCOMMONCONTROLSEX cc{sizeof(INITCOMMONCONTROLSEX),ICC_BAR_CLASSES};
        if(InitCommonControlsEx(&cc)){
            gain_slider=CreateWindowExW(0,TRACKBAR_CLASSW,L"Ganancia de la salida seleccionada",WS_CHILD|WS_VISIBLE|WS_TABSTOP|TBS_HORZ|TBS_NOTICKS,
                px(24),px(445),px(420),px(30),window,reinterpret_cast<HMENU>(177),GetModuleHandleW(nullptr),nullptr);
            if(gain_slider){
                install_trackbar_paint(gain_slider);
                gain_caption=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|SS_CENTER|SS_CENTERIMAGE,
                    px(454),px(445),px(174),px(30),window,nullptr,GetModuleHandleW(nullptr),nullptr);
                if(!gain_caption){DestroyWindow(gain_slider);gain_slider=nullptr;}
                else{
                    SendMessageW(gain_caption,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);
                    SendMessageW(gain_slider,TBM_SETRANGE,TRUE,MAKELPARAM(0,ljeq::gain_slider_max));
                    SendMessageW(gain_slider,TBM_SETLINESIZE,0,1);
                    SendMessageW(gain_slider,TBM_SETPAGESIZE,0,10);
                }
            }
        }
        arrange();
        refresh();
    }
    void command(unsigned id){
        gain_epoch=0;
        if(id>=mode_base&&id<mode_base+6)model.select_mode(id-mode_base);
        else if(id>=role_base&&id<role_base+7)model.select_role(id-role_base);
        else if(id>=band_base&&id<band_base+16)model.select_band(id-band_base);
        else if(id>=param_base&&id<param_base+4)parameter=id-param_base;
        else if(id==minus_id||id==plus_id||id==type_id||id==enabled_id||id==bypass_id){
            using Field=ljeq::hifi::Workspace::Field;
            const auto s=model.inspect();const auto& b=s.bands[model.band()];
            const double step=id==plus_id?1.:-1.;
            const auto token=model.selection_epoch();
            if(id==type_id)model.edit(token,Field::kind,(static_cast<unsigned>(b.kind)+1)%3);
            else if(id==enabled_id)model.edit(token,Field::enabled,b.enabled?0:1);
            else if(id==bypass_id)model.edit(token,Field::bypass,s.bypass?0:1);
            else if(parameter==0)model.edit(token,Field::gain,std::clamp(b.gain+.5*step,-double(LJEQ_MAX_BAND_GAIN_DB),double(LJEQ_MAX_BAND_GAIN_DB)));
            else if(parameter==1)model.edit(token,Field::hz,std::clamp(b.hz*std::pow(2.,step/12.),20.,20000.));
            else if(parameter==2)model.edit(token,Field::q,std::clamp(b.q+.1*step,.25,10.));
            else model.edit(token,Field::preamp,std::clamp(s.preamp+.5*step,-24.,0.));
        }else if(id==reset_id)model.reset_curve(model.mode(),model.target());
        else if(id==save_id||id==load_id){
            try{
                if(directory.empty()){status=L"Almacenamiento no disponible";refresh();return;}
                if(id==save_id)status=model.save(directory)?L"Perfil guardado · audio sin cambios":L"No se pudo guardar · original conservado";
                else{
                    if(model.current_unsaved()){status=L"Hay cambios sin guardar · Guarda antes de recuperar";refresh();return;}
                    auto r=model.load(directory);
                    status=r==ljeq::hifi::RecoveryState::primary?L"Perfil recuperado · audio sin cambios":
                        r==ljeq::hifi::RecoveryState::backup?L"Copia de seguridad recuperada":L"No hay perfil válido · ajustes conservados";
                }
            }catch(...){status=L"Almacenamiento no disponible · ajustes conservados";}
        }
        refresh();
    }
    static void fill(HDC dc,RECT r,COLORREF color){auto b=CreateSolidBrush(color);if(b){FillRect(dc,&r,b);DeleteObject(b);}}
    // Offline preview of the selected EQ only. Use the same 48 kHz
    // reference as Workspace::edit, never a fabricated device reading.
    void draw_response(HDC dc){
        const auto s=model.inspect();
        ljeq::Prepared p{};
        if(!ljeq::prepare(s,48000,p))return;
        constexpr int left=294,right=843,top=108,bottom=215;
        const auto x=[&](double hz){return px(left+int(std::lround((right-left)*std::log10(std::clamp(hz,20.,20000.)/20.)/3.)));};
        const auto y=[&](double db){return px(top+int(std::lround((bottom-top)*(24.-std::clamp(db,-24.,24.))/48.)));};
        auto text=[&](const wchar_t* v,int xx,int yy,int w){
            RECT area{xx-px(w),yy-px(9),xx+px(w),yy+px(9)};
            SetTextColor(dc,scope::muted);DrawTextW(dc,v,-1,&area,DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
        };
        fill(dc,{px(left),px(top),px(right),px(bottom)},scope::inset);
        for(int db:{-24,-12,0,12,24}){
            fill(dc,{px(left),y(db),px(right),y(db)+1},db?scope::rule:scope::steel);
            if(db%24==0)text(db==0?L"0":db>0?L"+24":L"−24",px(275),y(db),16);
        }
        for(int hz:{20,50,100,200,500,1000,2000,5000,10000,20000}){
            fill(dc,{x(hz),px(top),x(hz)+1,px(bottom)},scope::rule);
            wchar_t t[12]{};swprintf_s(t,hz<1000?L"%d":L"%dk",hz<1000?hz:hz/1000);
            text(t,x(hz),px(228),18);
        }
        std::array<POINT,321> points{};
        std::array<D2D1_POINT_2F,323> path{};
        for(unsigned i=0;i<points.size();++i){
            const double hz=20*std::pow(1000.,double(i)/(points.size()-1));
            const auto point=ljeq::ResponsePoint::at(2*std::numbers::pi*hz/48000.);
            double db=20*std::log10(p.gain);
            for(unsigned k=0;k<p.count;++k){
                ljeq::ResponseValue response{};
                if(!ljeq::evaluate_biquad(p.stages[k],point,false,response))return;
                db+=response.db;
            }
            points[i]={x(hz),y(db)};
            path[i]=D2D1::Point2F(float(right-left)*i/(points.size()-1),
                float((bottom-top)*(24.-std::clamp(db,-24.,24.))/48.));
        }
        const int marker=x(s.bands[model.band()].hz);
        static thread_local Canvas chart;
        const RECT bounds{px(left),px(top),px(right),px(bottom)};
        if(chart.begin(dc,bounds,scale)){
            const float w=right-left,h=bottom-top;
            chart.clear(scope::inset);
            for(int i=0;i<=4;++i)chart.line(0,i*h/4,w,i*h/4,i==2?scope::steel:scope::rule);
            for(int hz:{20,50,100,200,500,1000,2000,5000,10000,20000}){
                const auto xx=float(std::log10(hz/20.)/3.)*w;
                chart.line(xx,0,xx,h,scope::rule);
            }
            const auto color=s.bypass?scope::muted:scope::signal;
            path[321]={w,h*.5f};path[322]={0,h*.5f};
            chart.path(path,color,true,1.f,.14f);
            chart.path(std::span<const D2D1_POINT_2F>(path.data(),321),color,false,2.f);
            const float xx=float(marker-bounds.left)*96.f/scale;
            chart.line(xx,0,xx,h,scope::selection,1.2f);
            if(chart.end())return;
        }
        fill(dc,{marker,px(top),marker+1,px(bottom)},scope::selection);
        if(auto pen=CreatePen(PS_SOLID,std::max(1,px(2)),s.bypass?scope::muted:scope::signal)){
            auto prev=SelectObject(dc,pen);Polyline(dc,points.data(),int(points.size()));
            SelectObject(dc,prev);DeleteObject(pen);
        }
    }
    void paint(){
        PAINTSTRUCT ps{};auto screen=BeginPaint(window,&ps);RECT r{};GetClientRect(window,&r);
        if(IsRectEmpty(&ps.rcPaint)){EndPaint(window,&ps);return;}
        const auto buffer=background_buffer.acquire(screen,r.right,r.bottom);
        const auto dc=buffer?buffer:screen;
        fill(dc,r,bg);
        SetBkMode(dc,TRANSPARENT);
        auto f=fonts::ui_font(px(23),FW_SEMIBOLD);
        auto old=SelectObject(dc,f);
        const auto label=[&](const wchar_t* text,int x,int y,int w,int h,COLORREF ink,UINT align=DT_LEFT){
            RECT area{px(x),px(y),px(x+w),px(y+h)};SetTextColor(dc,ink);
            DrawTextW(dc,text,-1,&area,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX|align);
        };
        fill(dc,{0,0,r.right,px(66)},panel);
        fill(dc,{0,0,px(246),px(532)},palette::rail);
        fill(dc,{px(246),px(66),r.right,px(240)},scope::canvas);
        fill(dc,{px(18),px(65),px(228),px(66)},scope::outline);
        label(L"Hi-Fi multicanal",18,15,216,36,scope::ink);
        SelectObject(dc,old);DeleteObject(f);
        f=fonts::ui_font(px(13));
        old=SelectObject(dc,f);
        label(L"Editor de perfiles · sin salida física",264,17,309,34,palette::warning,DT_RIGHT);
        label(L"DISTRIBUCIÓN",18,77,211,22,scope::muted);
        label(L"CANAL DE SALIDA",18,200,210,22,scope::muted);
        fill(dc,{px(18),px(190),px(228),px(191)},scope::outline);
        // Keep the channel map readable when a pair is unavailable.
        fill(dc,{px(122),px(257),px(124),px(400)},scope::outline);
        for(int y:{257,328,399})fill(dc,{px(104),px(y),px(142),px(y+1)},scope::outline);
        fill(dc,{px(118),px(323),px(128),px(333)},scope::signal);
        wchar_t context[96]{};
        swprintf_s(context,L"%ls   /   %ls   /   Banda %02u",modes[model.mode()],roles[model.target()],model.band()+1);
        label(context,264,72,286,22,scope::signal);
        label(L"EQ + preamp   ·   48 kHz de referencia",556,72,304,22,scope::muted,DT_RIGHT);
        draw_response(dc);
        const auto selected=model.inspect().bands[model.band()];
        wchar_t readout[96]{};
        swprintf_s(readout,L"Banda %02u    ·    %.1f Hz    ·    %+.1f dB",model.band()+1,selected.hz,selected.gain);
        label(readout,264,363,302,22,palette::selection);
        label(L"Selecciona un parámetro y usa − o +",568,363,292,22,muted,DT_RIGHT);
        label(L"Preamp de la salida",264,468,400,20,muted);
        fill(dc,{0,px(532),r.right,r.bottom},scope::canvas);
        label(status.c_str(),18,534,design_w-36,24,scope::ink);
        SelectObject(dc,old);DeleteObject(f);
        const auto& dirty=ps.rcPaint;
        if(buffer)BitBlt(screen,dirty.left,dirty.top,dirty.right-dirty.left,dirty.bottom-dirty.top,
                         buffer,dirty.left,dirty.top,SRCCOPY);
        EndPaint(window,&ps);
    }
    bool draw(const DRAWITEMSTRUCT& d){
        const unsigned id=d.CtlID;const bool disabled=(d.itemState&ODS_DISABLED)!=0;
        bool active=id==mode_base+model.mode()||id==role_base+model.target()||id==band_base+model.band()||id==param_base+parameter;
        const bool primary=id==save_id;
        const bool band=id>=band_base&&id<band_base+16;
        const bool hot=hovered(d.hwndItem)||(d.itemState&ODS_SELECTED);
        const bool channel=(id>=mode_base&&id<mode_base+6)||(id>=role_base&&id<role_base+7)||id==reset_id;
        const auto face=channel?(disabled?palette::rail:active?accent:hot?scope::active:scope::hover):
            disabled?panel:primary?(hot?palette::strong:accent):hot?palette::hover:
            active?(band?palette::selected:palette::active):palette::inset;
        RECT spot{};GetWindowRect(d.hwndItem,&spot);
        MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&spot),2);
        const COLORREF backdrop=spot.left<px(246)&&spot.top<px(532)?palette::rail:spot.top<px(66)?panel:bg;
        const bool ring=(d.itemState&ODS_FOCUS)&&!(d.itemState&ODS_NOFOCUSRECT);
        const COLORREF edge=ring?palette::strong:active?(band?palette::selection:accent):channel?face:palette::rule;
        rounded_face(d,backdrop,face,edge,8.f,ring?1.8f:1.f);
        SetBkMode(d.hDC,TRANSPARENT);
        SetTextColor(d.hDC,disabled?(channel?scope::disabled:palette::disabled):
            primary||(channel&&active)?palette::on_primary:channel?scope::ink:active?palette::strong:fg);
        auto f=fonts::ui_font(px(13),active?FW_SEMIBOLD:FW_NORMAL);
        auto old=SelectObject(d.hDC,f);RECT r=d.rcItem;
        if(id>=band_base&&id<band_base+16){
            const unsigned i=id-band_base;const auto s=model.inspect();const auto& b=s.bands[i];
            const COLORREF color=b.enabled&&!s.bypass?(active?palette::selection:muted):palette::disabled;
            if(!uniform_bands&&b.enabled&&!s.bypass)
                fill(d.hDC,{r.left,r.top,r.right,r.top+px(3)},colors[i]);
            const int mid=(r.top+r.bottom)/2;
            wchar_t hz[24]{},gain[24]{};
            if(b.hz>=1000.)swprintf_s(hz,L"%.3gk",b.hz/1000.);
            else swprintf_s(hz,L"%.0f Hz",b.hz);
            if(b.enabled)swprintf_s(gain,L"%+.1f dB",b.gain);
            else wcscpy_s(gain,L"Inactiva");
            const int center=(r.left+r.right)/2;
            const int delta=int(std::lround((r.right-r.left-px(12))*b.gain/48.));
            const int y=r.bottom-px(6);
            fill(d.hDC,{r.left+px(6),y,r.right-px(6),y+px(2)},palette::outline);
            if(b.enabled&&delta)fill(d.hDC,{center+std::min(delta,0),y,center+std::max(delta,0),y+px(2)},color);
            RECT frequency{r.left,r.top+px(5),r.right,mid},value{r.left,mid,r.right,r.bottom-px(5)};
            SetTextColor(d.hDC,active||!uniform_bands?color:fg);
            DrawTextW(d.hDC,hz,-1,&frequency,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
            SetTextColor(d.hDC,color);
            DrawTextW(d.hDC,gain,-1,&value,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
        }else{
            wchar_t label[96]{};GetWindowTextW(d.hwndItem,label,96);
            DrawTextW(d.hDC,label,-1,&r,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
        }
        SelectObject(d.hDC,old);DeleteObject(f);return true;
    }
    static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
        if(msg==WM_NCCREATE){auto* self=static_cast<HiFiWorkspaceWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);self->window=h;SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
        auto* self=reinterpret_cast<HiFiWorkspaceWindow*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if(!self)return DefWindowProcW(h,msg,wp,lp);
        switch(msg){
        case WM_CREATE:{
            BOOL dark=TRUE;DwmSetWindowAttribute(h,20,&dark,sizeof(dark));
            // Windows 11 DWM caption uses the exact workspace canvas color.
            // Keep native dragging, system menu, close and accessibility.
            const COLORREF caption=bg,caption_text=fg,border=0xFFFFFFFEu;
            DwmSetWindowAttribute(h,35,&caption,sizeof(caption));
            DwmSetWindowAttribute(h,36,&caption_text,sizeof(caption_text));
            DwmSetWindowAttribute(h,34,&border,sizeof(border));
            self->controls();return 0;
        }
        case WM_DPICHANGED:{
            const int dpi=LOWORD(wp)?LOWORD(wp):96;
            const auto r=self->fit(GetWindow(h,GW_OWNER),dpi,reinterpret_cast<const RECT*>(lp));
            self->sync_zoom(dpi);
            SetWindowPos(h,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE|SWP_NOZORDER);
            self->arrange();RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);return 0;
        }
        case WM_SHOWWINDOW:if(!wp)self->background_buffer.release();break;
        case WM_ERASEBKGND:return 1;
        case WM_CTLCOLORBTN:SetDCBrushColor(reinterpret_cast<HDC>(wp),bg);return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
        case WM_CTLCOLORSTATIC:if(reinterpret_cast<HWND>(lp)==self->gain_caption){auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,accent);SetBkColor(dc,bg);SetDCBrushColor(dc,bg);return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));}break;
        case WM_PAINT:self->paint();return 0;
        case WM_LBUTTONDOWN:{
            const int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp);
            if(x<self->px(294)||x>self->px(843)||y<self->px(108)||y>self->px(215))break;
            const auto s=self->model.inspect();unsigned nearest=0;double distance=1e9;
            const double position=3.*(x-self->px(294))/(self->px(843)-self->px(294));
            for(unsigned i=0;i<16;++i){
                const double delta=std::abs(std::log10(s.bands[i].hz/20.)-position);
                if(delta<distance){distance=delta;nearest=i;}
            }
            self->command(band_base+nearest);return 0;
        }
        case WM_DRAWITEM:if(lp)return self->draw(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));break;
        case WM_NOTIFY:{
            const auto* n=reinterpret_cast<const NMHDR*>(lp);
            if(n&&n->hwndFrom==self->gain_slider&&n->code==NM_CUSTOMDRAW)return draw_gain_fader(*reinterpret_cast<const NMCUSTOMDRAW*>(lp),bg);
            break;
        }
        case WM_HSCROLL:{
            if(!self->gain_slider||reinterpret_cast<HWND>(lp)!=self->gain_slider)break;
            const auto code=LOWORD(wp);
            if(code==TB_ENDTRACK){self->gain_epoch=0;return 0;}
            if(code>TB_ENDTRACK||self->model.inspect().bypass){self->gain_epoch=0;self->refresh();return 0;}
            const auto epoch=self->model.selection_epoch();
            if(self->gain_epoch&&self->gain_epoch!=epoch){self->gain_epoch=0;self->refresh();return 0;}
            const auto gain=ljeq::gain_slider_db(static_cast<int>(SendMessageW(self->gain_slider,TBM_GETPOS,0,0)));
            self->gain_epoch=code==TB_THUMBTRACK?epoch:0;
            if(gain==self->model.inspect().preamp)return 0;
            self->model.edit(epoch,ljeq::hifi::Workspace::Field::preamp,gain);
            // Gain shifts the preview, but none of the 16 band captions.
            self->refresh_gain(self->model.inspect());
            RECT chart{self->px(294),self->px(108),self->px(843)+1,self->px(215)+1};
            InvalidateRect(h,&chart,FALSE);
            return 0;
        }
        case WM_COMMAND:if(HIWORD(wp)==BN_CLICKED){self->command(LOWORD(wp));return 0;}break;
        case WM_CLOSE:
            if(self->flush())ShowWindow(h,SW_HIDE);
            else{self->status=L"No se pudieron guardar los cambios · borrador conservado";self->refresh();}
            return 0;
        case WM_NCDESTROY:self->window=nullptr;self->gain_slider=nullptr;self->gain_caption=nullptr;self->gain_epoch=0;SetWindowLongPtrW(h,GWLP_USERDATA,0);break;
        }
        return DefWindowProcW(h,msg,wp,lp);
    }
public:
    void theme_changed() noexcept {
        if(!window)return;
        BOOL dark=TRUE;DwmSetWindowAttribute(window,20,&dark,sizeof(dark));
        const COLORREF caption=bg,caption_text=fg;
        DwmSetWindowAttribute(window,35,&caption,sizeof(caption));
        DwmSetWindowAttribute(window,36,&caption_text,sizeof(caption_text));
        background_buffer.release();
        RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    void set_uniform_bands(bool uniform) noexcept {
        if(uniform_bands==uniform)return;
        uniform_bands=uniform;
        if(window){
            InvalidateRect(window,nullptr,FALSE);
            for(HWND h=GetWindow(window,GW_CHILD);h;h=GetWindow(h,GW_HWNDNEXT))InvalidateRect(h,nullptr,FALSE);
        }
    }
    bool flush()noexcept{try{return model.save_dirty(directory);}catch(...){return false;}}
    bool dialog_message(MSG& msg)const noexcept{
        return window&&(msg.hwnd==window||IsChild(window,msg.hwnd))&&IsDialogMessageW(window,&msg);
    }
    ~HiFiWorkspaceWindow(){if(window)DestroyWindow(window);if(caption_font)DeleteObject(caption_font);}
    bool show(HWND owner,const std::filesystem::path& path){
        if(window){ShowWindow(window,SW_SHOW);SetForegroundWindow(window);return true;}
        directory=path;
        try{if(!model.restore_initial(directory))status=L"Revisa el almacenamiento · perfiles válidos recuperados";}catch(...){status=L"No se pudo recuperar el almacenamiento";}
        WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"LJEQHiFiWorkspace";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
        const auto dpi=GetDpiForWindow(owner);
        const auto r=fit(owner,dpi?dpi:96);
        auto h=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"LJ-EQ Studio · Hi-Fi multicanal",window_style,r.left,r.top,r.right-r.left,r.bottom-r.top,owner,nullptr,wc.hInstance,this);
        if(!h)return false;
        sync_zoom(dpi?dpi:96);
        install_studio_chrome(h);ShowWindow(h,SW_SHOW);return true;
    }
};
}
