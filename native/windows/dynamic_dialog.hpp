#pragma once
#include "studio_chrome.hpp"
#include "stereo_dialog.hpp"
#include <ljeq/advanced_profile.hpp>
#include <cerrno>
#include <cwctype>
namespace studio_ui {
namespace dynamic_detail {
struct State {
    ljeq::DynamicBands draft;
    const ljeq_settings_v1& reference;
    unsigned rate,slot;
    HBRUSH background=CreateSolidBrush(stereo_detail::bg),field=CreateSolidBrush(stereo_detail::panel);
    bool invalid=false;
    ~State(){if(background)DeleteObject(background);if(field)DeleteObject(field);}
};
inline constexpr int fields[]={IDC_DYN_HZ,IDC_DYN_Q,IDC_DYN_THRESHOLD,IDC_DYN_RANGE,IDC_DYN_ATTACK,IDC_DYN_RELEASE};
inline void status(HWND dlg,State& s,const wchar_t* error=nullptr){
    s.invalid=error!=nullptr;
    SetDlgItemTextW(dlg,IDC_DYN_ERROR,error?error:L"La dinámica se procesa en el APO propio o en la prueba PCM interna.");
}
inline void show(HWND dlg,State& s){
    auto b=s.draft[s.slot];
    if(!b.struct_size){
        const auto& source=s.reference.bands[std::min(s.slot,s.reference.count-1)];
        b=ljeq::default_dynamic_band(source.hz,source.q);
    }
    const double values[]={b.hz,b.q,b.threshold_db,b.range_db,b.attack_ms,b.release_ms};
    for(unsigned i=0;i<6;++i){wchar_t text[64]{};swprintf_s(text,L"%.12g",values[i]);SetDlgItemTextW(dlg,fields[i],text);}
    SetDlgItemTextW(dlg,IDC_DYN_ENABLE,b.enabled?L"Activada":L"Desactivada");
    SendDlgItemMessageW(dlg,IDC_DYN_ENABLE,BM_SETCHECK,b.enabled?BST_CHECKED:BST_UNCHECKED,0);
    status(dlg,s);
}
inline bool number(HWND dlg,int id,double& v){
    wchar_t text[64]{};const auto n=GetWindowTextLengthW(GetDlgItem(dlg,id));
    if(n<=0||n>=64||!GetDlgItemTextW(dlg,id,text,64))return false;
    std::replace(text,text+n,L',',L'.');wchar_t* end=nullptr;errno=0;
    const double x=std::wcstod(text,&end);if(end==text||errno==ERANGE||!std::isfinite(x))return false;
    while(*end&&std::iswspace(*end))++end;
    if(*end)return false;v=x;return true;
}
inline bool store(HWND dlg,State& s){
    auto b=ljeq::default_dynamic_band();
    b.enabled=SendDlgItemMessageW(dlg,IDC_DYN_ENABLE,BM_GETCHECK,0,0)==BST_CHECKED;
    double* values[]={&b.hz,&b.q,&b.threshold_db,&b.range_db,&b.attack_ms,&b.release_ms};
    for(unsigned i=0;i<6;++i)if(!number(dlg,fields[i],*values[i])){status(dlg,s,L"Introduce un número válido.");SetFocus(GetDlgItem(dlg,fields[i]));return false;}
    ljeq::DynamicEq::PreparedBand prepared{};
    if(!ljeq::DynamicEq::prepare(s.rate,s.slot,b,prepared)){status(dlg,s,L"Valores fuera de rango. Revisa los límites indicados.");return false;}
    // Do not create disabled entries merely by visiting an unused slot.
    if(!s.draft[s.slot].struct_size&&!b.enabled){
        const auto& source=s.reference.bands[std::min(s.slot,s.reference.count-1)];
        if(ljeq::same_dynamic_band(b,ljeq::default_dynamic_band(source.hz,source.q)))return true;
    }
    s.draft[s.slot]=b;status(dlg,s);return true;
}
inline INT_PTR CALLBACK proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    using namespace stereo_detail;
    if(msg==WM_INITDIALOG){
        auto* s=reinterpret_cast<State*>(lp);SetWindowLongPtrW(dlg,DWLP_USER,lp);
        BOOL dark=TRUE;DwmSetWindowAttribute(dlg,20,&dark,sizeof(dark));
        studio_ui::install_studio_chrome(dlg);
        studio_heading(dlg,IDC_STUDIO_HEADING);
        for(int id:fields){
            const int pad=px(dlg,7);
            SendDlgItemMessageW(dlg,id,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(pad,pad));
        }
        install_studio_field(GetDlgItem(dlg,IDC_DYN_SLOT),true);
        install_studio_field(GetDlgItem(dlg,IDC_DYN_ENABLE),false);
        SendDlgItemMessageW(dlg,IDC_DYN_SLOT,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),px(dlg,24));
        SendDlgItemMessageW(dlg,IDC_DYN_SLOT,CB_SETITEMHEIGHT,0,px(dlg,25));
        for(unsigned i=0;i<LJEQ_DYNAMIC_SLOTS;++i){
            wchar_t label[32]{};swprintf_s(label,L"Banda dinámica %u",i+1);
            SendDlgItemMessageW(dlg,IDC_DYN_SLOT,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
        }
        // Match the checkbox to the actual closed combo, including its native border.
        RECT combo{},toggle{};
        const auto check=GetDlgItem(dlg,IDC_DYN_ENABLE);
        if(GetWindowRect(GetDlgItem(dlg,IDC_DYN_SLOT),&combo)&&GetWindowRect(check,&toggle))
            SetWindowPos(check,nullptr,0,0,toggle.right-toggle.left,combo.bottom-combo.top,
                         SWP_NOMOVE|SWP_NOACTIVATE|SWP_NOZORDER);
        SendDlgItemMessageW(dlg,IDC_DYN_SLOT,CB_SETCURSEL,s->slot,0);show(dlg,*s);return TRUE;
    }
    auto* s=reinterpret_cast<State*>(GetWindowLongPtrW(dlg,DWLP_USER));if(!s)return FALSE;
    if(msg==WM_CTLCOLORDLG)return reinterpret_cast<INT_PTR>(s->background);
    if(msg==WM_ERASEBKGND){RECT r{};GetClientRect(dlg,&r);FillRect(reinterpret_cast<HDC>(wp),&r,s->background);return TRUE;}
    if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX||msg==WM_CTLCOLORBTN){
        auto dc=reinterpret_cast<HDC>(wp);const bool edit=msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX;
        const auto id=GetDlgCtrlID(reinterpret_cast<HWND>(lp));
        const bool heading=id==IDC_SECTION_HEADING||id==IDC_SECTION_SECOND||id==IDC_SECTION_THIRD;
        SetBkColor(dc,edit?panel:bg);SetTextColor(dc,heading?accent:id==IDC_DYN_ERROR?(s->invalid?palette::warning:muted):fg);
        return reinterpret_cast<INT_PTR>(edit?s->field:s->background);
    }
    if(msg==WM_DRAWITEM&&lp){
        const auto& d=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if(d.CtlType==ODT_COMBOBOX&&d.CtlID==IDC_DYN_SLOT){
            const bool selected=(d.itemState&ODS_SELECTED)!=0;
            fill(d.hDC,d.rcItem,selected?chrome::hover:chrome::line);
            wchar_t label[64]{};
            if(d.itemID!=UINT(-1)&&d.itemID<LJEQ_DYNAMIC_SLOTS)swprintf_s(label,L"Banda dinámica %u",d.itemID+1);
            RECT r=d.rcItem;r.left+=px(dlg,9);
            text(d.hDC,r,label,fg,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);return TRUE;
        }
        if(d.CtlID!=IDOK&&d.CtlID!=IDCANCEL&&d.CtlID!=IDC_DYN_CLEAR)return FALSE;
        return dialog_action(d,d.CtlID==IDOK)?TRUE:FALSE;
    }
    if(msg==WM_COMMAND){
        const auto id=LOWORD(wp);
        if(s->invalid&&HIWORD(wp)==EN_CHANGE)status(dlg,*s);
        if(id==IDC_DYN_SLOT&&HIWORD(wp)==CBN_SELCHANGE){
            const auto next=SendDlgItemMessageW(dlg,id,CB_GETCURSEL,0,0);
            if(next>=0&&next<LJEQ_DYNAMIC_SLOTS&&store(dlg,*s)){s->slot=static_cast<unsigned>(next);show(dlg,*s);}
            else SendDlgItemMessageW(dlg,id,CB_SETCURSEL,s->slot,0);
            return TRUE;
        }
        if(id==IDC_DYN_ENABLE&&HIWORD(wp)==BN_CLICKED){SetDlgItemTextW(dlg,id,SendDlgItemMessageW(dlg,id,BM_GETCHECK,0,0)==BST_CHECKED?L"Activada":L"Desactivada");return TRUE;}
        if(id==IDC_DYN_CLEAR){s->draft[s->slot]={};show(dlg,*s);return TRUE;}
        if(id==IDOK){if(store(dlg,*s))EndDialog(dlg,IDOK);return TRUE;}
        if(id==IDCANCEL){EndDialog(dlg,IDCANCEL);return TRUE;}
    }
    if(msg==WM_CLOSE){EndDialog(dlg,IDCANCEL);return TRUE;}return FALSE;
}
}
inline bool edit_dynamic(HWND owner,ljeq::DynamicBands& bands,const ljeq_settings_v1& reference,unsigned rate,unsigned selected){
    dynamic_detail::State state{bands,reference,rate,std::min(selected,unsigned(LJEQ_DYNAMIC_SLOTS-1))};
    if(!state.background||!state.field)return false;
    if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_DYNAMIC),owner,dynamic_detail::proc,reinterpret_cast<LPARAM>(&state))!=IDOK)return false;
    bands=state.draft;return true;
}
}
