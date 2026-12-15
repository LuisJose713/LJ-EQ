#pragma once
#include "studio_chrome.hpp"
#include "gain_fader_paint.hpp"
#include <ljeq/gain_slider.hpp>
#include <windows.h>
#include <dwmapi.h>
#include <array>
#include <string>
#include <filesystem>
#include <ljeq/hifi_workspace.hpp>
namespace studio_ui {
// Dedicated dark owned window. Never connects to APO or the stereo model.
class HiFiWorkspaceWindow {
    ljeq::hifi::Workspace model;
    HWND window=nullptr,gain_slider=nullptr,gain_caption=nullptr;
    HFONT caption_font=nullptr;
    std::uint64_t gain_epoch=0;
    bool uniform_bands=true;
    std::filesystem::path directory;
    std::wstring status=L"Selecciona una banda para editar la curva de esta salida.";
    static constexpr COLORREF bg=carbon::canvas,panel=carbon::panel,fg=carbon::silver,muted=carbon::muted,accent=carbon::bronze;
    static constexpr std::array<COLORREF,16> colors={RGB(242,151,112),RGB(235,184,104),RGB(190,209,112),RGB(111,209,155),RGB(68,222,194),RGB(83,196,230),RGB(110,162,247),RGB(157,145,248),RGB(204,145,240),RGB(241,144,191),RGB(239,139,143),RGB(219,192,131),RGB(255,127,181),RGB(139,218,243),RGB(160,225,113),RGB(184,163,255)};
    static constexpr const wchar_t* modes[]={L"2.0",L"2.1",L"2.2",L"4.0",L"4.1",L"4.2"};
    static constexpr const wchar_t* roles[]={L"Frontal L",L"Frontal R",L"Trasero L",L"Trasero R",L"Sub 1",L"Sub 2",L"Master"};
    static constexpr unsigned mode_base=100,role_base=120,band_base=140,minus_id=160,plus_id=161,reset_id=162,save_id=163,load_id=164,param_base=170,type_id=174,enabled_id=175,bypass_id=176;
    unsigned parameter=0;
    int px(int n)const noexcept{auto dpi=GetDpiForWindow(window);return MulDiv(n,dpi?dpi:96,96);}
    void button(unsigned id,const wchar_t* label,int x,int y,int w,int h){
        if(auto existing=GetDlgItem(window,id)){
            MoveWindow(existing,px(x),px(y),px(x+w)-px(x),px(y+h)-px(y),TRUE);return;
        }
        CreateWindowExW(0,L"BUTTON",label,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,
            px(x),px(y),px(w),px(h),window,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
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
        swprintf_s(label,L"Preamp %+.1f",s.preamp);SetWindowTextW(GetDlgItem(window,param_base+3),label);
        SetWindowTextW(GetDlgItem(window,type_id),b.kind==ljeq::Kind::low?L"Graves":b.kind==ljeq::Kind::high?L"Agudos":L"Campana");
        SetWindowTextW(GetDlgItem(window,enabled_id),b.enabled?L"Banda activa":L"Banda inactiva");
        SetWindowTextW(GetDlgItem(window,bypass_id),s.bypass?L"Bypass activo":L"Bypass inactivo");
        if(gain_slider&&gain_caption){
            const int pos=ljeq::gain_slider_position(s.preamp);
            if(SendMessageW(gain_slider,TBM_GETPOS,0,0)!=pos)SendMessageW(gain_slider,TBM_SETPOS,TRUE,pos);
            EnableWindow(gain_slider,!s.bypass);
            swprintf_s(label,L"%ls %+.1f dB",roles[model.target()],s.preamp);
            SetWindowTextW(gain_caption,label);
        }
        for(HWND h=GetWindow(window,GW_CHILD);h;h=GetWindow(h,GW_HWNDNEXT))InvalidateRect(h,nullptr,FALSE);
        InvalidateRect(window,nullptr,FALSE);
    }
    void arrange(){
        for(unsigned i=0;i<6;++i)button(mode_base+i,modes[i],24+int(i)*102,81,96,30);
        for(unsigned i=0;i<7;++i)button(role_base+i,roles[i],24+int(i)*87,138,81,30);
        for(unsigned i=0;i<16;++i)button(band_base+i,L"",24+int(i%8)*76,200+int(i/8)*66,72,62);
        for(unsigned i=0;i<4;++i)button(param_base+i,L"",24+int(i)*153,359,147,32);
        button(minus_id,L"−",24,397,49,32);button(plus_id,L"+",79,397,49,32);
        button(type_id,L"Campana",134,397,146,32);button(enabled_id,L"Banda activa",286,397,154,32);
        button(bypass_id,L"Bypass inactivo",446,397,184,32);
        button(reset_id,L"Restablecer canal",24,492,152,34);
        button(load_id,L"Recuperar",320,492,145,34);button(save_id,L"Guardar perfil",473,492,157,34);
        if(gain_slider)MoveWindow(gain_slider,px(24),px(452),px(420),px(30),TRUE);
        if(gain_caption){
            MoveWindow(gain_caption,px(454),px(452),px(176),px(30),TRUE);
            const auto font=CreateFontW(-px(14),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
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
    void paint(){
        PAINTSTRUCT ps{};auto dc=BeginPaint(window,&ps);RECT r{};GetClientRect(window,&r);fill(dc,r,bg);
        SetBkMode(dc,TRANSPARENT);
        auto f=CreateFontW(-px(23),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        auto old=SelectObject(dc,f);
        const auto label=[&](const wchar_t* text,int x,int y,int w,int h,COLORREF ink,UINT align=DT_LEFT){
            RECT area{px(x),px(y),px(x+w),px(y+h)};SetTextColor(dc,ink);
            DrawTextW(dc,text,-1,&area,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX|align);
        };
        label(L"Hi-Fi multicanal",24,10,400,32,fg);
        SelectObject(dc,old);DeleteObject(f);
        f=CreateFontW(-px(13),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        old=SelectObject(dc,f);
        label(L"Editor de perfiles · sin salida física",319,14,311,24,carbon::warning,DT_RIGHT);
        fill(dc,{px(24),px(51),px(630),px(52)},carbon::rule);
        label(L"CONFIGURACIÓN",24,57,606,20,muted);
        label(L"SALIDA",24,115,606,20,muted);
        label(L"ECUALIZADOR",24,175,280,20,muted);
        wchar_t context[96]{};
        swprintf_s(context,L"%ls   ·   %ls   ·   Banda %02u",modes[model.mode()],roles[model.target()],model.band()+1);
        label(context,287,175,343,20,accent,DT_RIGHT);
        label(L"AJUSTE DE BANDA",24,334,255,20,muted);
        label(L"Selecciona un parámetro y usa − o +",281,334,349,20,muted,DT_RIGHT);
        label(L"PREAMP DE LA SALIDA",24,433,606,18,muted);
        fill(dc,{0,px(538),r.right,r.bottom},panel);
        label(status.c_str(),24,541,606,30,fg);
        SelectObject(dc,old);DeleteObject(f);EndPaint(window,&ps);
    }
    bool draw(const DRAWITEMSTRUCT& d){
        const unsigned id=d.CtlID;const bool disabled=(d.itemState&ODS_DISABLED)!=0;
        bool active=id==mode_base+model.mode()||id==role_base+model.target()||id==band_base+model.band()||id==param_base+parameter;
        const bool primary=id==save_id;
        const bool hot=hovered(d.hwndItem)||(d.itemState&ODS_SELECTED);
        const auto face=disabled?panel:primary?(hot?carbon::light:accent):hot?carbon::hover:active?carbon::active:carbon::raised;
        fill(d.hDC,d.rcItem,face);SetBkMode(d.hDC,TRANSPARENT);
        SetTextColor(d.hDC,disabled?carbon::disabled:primary?bg:active?carbon::light:fg);
        auto f=CreateFontW(-px(13),0,0,0,active?FW_SEMIBOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        auto old=SelectObject(d.hDC,f);RECT r=d.rcItem;
        if(id>=band_base&&id<band_base+16){
            const unsigned i=id-band_base;const auto s=model.inspect();const auto& b=s.bands[i];
            const COLORREF color=b.enabled&&!s.bypass?(uniform_bands?accent:colors[i]):carbon::disabled;
            const int mid=(r.top+r.bottom)/2;
            wchar_t hz[24]{},gain[24]{};
            if(b.hz>=1000.)swprintf_s(hz,L"%.3gk",b.hz/1000.);
            else swprintf_s(hz,L"%.0f Hz",b.hz);
            if(b.enabled)swprintf_s(gain,L"%+.1f dB",b.gain);
            else wcscpy_s(gain,L"Inactiva");
            RECT frequency{r.left,r.top+px(5),r.right,mid},value{r.left,mid,r.right,r.bottom-px(5)};
            SetTextColor(d.hDC,active||!uniform_bands?color:fg);
            DrawTextW(d.hDC,hz,-1,&frequency,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
            SetTextColor(d.hDC,color);
            DrawTextW(d.hDC,gain,-1,&value,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
        }else{
            wchar_t label[96]{};GetWindowTextW(d.hwndItem,label,96);
            DrawTextW(d.hDC,label,-1,&r,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
        }
        if(active)fill(d.hDC,{r.left,r.bottom-px(2),r.right,r.bottom},accent);
        if(d.itemState&ODS_FOCUS){InflateRect(&r,-px(3),-px(3));DrawFocusRect(d.hDC,&r);}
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
            const auto r=*reinterpret_cast<const RECT*>(lp);
            SetWindowPos(h,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE|SWP_NOZORDER);
            self->arrange();InvalidateRect(h,nullptr,FALSE);return 0;
        }
        case WM_ERASEBKGND:return 1;
        case WM_CTLCOLORSTATIC:if(reinterpret_cast<HWND>(lp)==self->gain_caption){auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,accent);SetBkColor(dc,bg);SetDCBrushColor(dc,bg);return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));}break;
        case WM_PAINT:self->paint();return 0;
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
            if(gain!=self->model.inspect().preamp)self->model.edit(epoch,ljeq::hifi::Workspace::Field::preamp,gain);
            self->gain_epoch=code==TB_THUMBTRACK?epoch:0;
            self->refresh();return 0;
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
        const auto dpi=GetDpiForWindow(owner);RECT r{0,0,MulDiv(652,dpi?dpi:96,96),MulDiv(577,dpi?dpi:96,96)};
        constexpr DWORD style=WS_CAPTION|WS_SYSMENU;
        AdjustWindowRectExForDpi(&r,style,FALSE,WS_EX_CONTROLPARENT,dpi?dpi:96);
        auto h=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"LJ-EQ Studio · Hi-Fi multicanal",style,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,owner,nullptr,wc.hInstance,this);
        if(!h)return false;install_studio_chrome(h);ShowWindow(h,SW_SHOW);return true;
    }
};
}
