#pragma once
#include "studio_chrome.hpp"
#include "apo_advanced_property.hpp"
#include "dynamic_dialog.hpp"
#include "profile_dialog.hpp"
#include "studio_message.hpp"
#include <functional>
namespace studio_ui {
namespace native_advanced_detail {
using ljeq::windows::AdvancedProfile;
struct State {
    AdvancedProfile value;
    unsigned rate;
    HBRUSH background=CreateSolidBrush(stereo_detail::bg),field=CreateSolidBrush(stereo_detail::panel);
    ~State(){if(background)DeleteObject(background);if(field)DeleteObject(field);}
};
inline INT_PTR CALLBACK proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    using namespace stereo_detail;
    if(msg==WM_INITDIALOG){
        auto* s=reinterpret_cast<State*>(lp);if(!s)return FALSE;
        SetWindowLongPtrW(dlg,DWLP_USER,lp);
        BOOL dark=TRUE;DwmSetWindowAttribute(dlg,20,&dark,sizeof(dark));
        studio_ui::install_studio_chrome(dlg);
        studio_heading(dlg,IDC_STUDIO_HEADING);
        for(int id:{IDC_NATIVE_CEILING,IDC_NATIVE_RELEASE}){
            const int pad=px(dlg,7);
            SendDlgItemMessageW(dlg,id,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(pad,pad));
        }
        install_studio_field(GetDlgItem(dlg,IDC_NATIVE_GUARD),false);
        CheckDlgButton(dlg,IDC_NATIVE_GUARD,s->value.peak_guard?BST_CHECKED:BST_UNCHECKED);
        wchar_t value[64]{};
        swprintf_s(value,L"%.12g",s->value.ceiling);SetDlgItemTextW(dlg,IDC_NATIVE_CEILING,value);
        swprintf_s(value,L"%.12g",s->value.release);SetDlgItemTextW(dlg,IDC_NATIVE_RELEASE,value);
        unsigned enabled=0;for(const auto& b:s->value.bands)if(b.struct_size&&b.enabled&&b.range_db<0)++enabled;
        swprintf_s(value,L"%u filtros dinámicos del perfil actual · %u Hz",enabled,s->rate);
        SetDlgItemTextW(dlg,IDC_NATIVE_SUMMARY,value);
        return TRUE;
    }
    auto* s=reinterpret_cast<State*>(GetWindowLongPtrW(dlg,DWLP_USER));if(!s)return FALSE;
    if(msg==WM_CTLCOLORDLG)return reinterpret_cast<INT_PTR>(s->background);
    if(msg==WM_ERASEBKGND){RECT r{};GetClientRect(dlg,&r);FillRect(reinterpret_cast<HDC>(wp),&r,s->background);return TRUE;}
    if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORBTN){
        const auto dc=reinterpret_cast<HDC>(wp);const bool edit=msg==WM_CTLCOLOREDIT;
        SetBkColor(dc,edit?panel:bg);SetTextColor(dc,GetDlgCtrlID(reinterpret_cast<HWND>(lp))==IDC_SECTION_HEADING?accent:GetDlgCtrlID(reinterpret_cast<HWND>(lp))==IDC_NATIVE_ERROR?palette::warning:fg);
        return reinterpret_cast<INT_PTR>(edit?s->field:s->background);
    }
    if(msg==WM_DRAWITEM&&lp){
        const auto& d=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if(d.CtlType!=ODT_BUTTON||(d.CtlID!=IDOK&&d.CtlID!=IDCANCEL))return FALSE;
        return dialog_action(d,d.CtlID==IDOK)?TRUE:FALSE;
    }
    if(msg==WM_COMMAND){
        if(HIWORD(wp)==EN_CHANGE&&IsWindowVisible(GetDlgItem(dlg,IDC_NATIVE_ERROR))){
            ShowWindow(GetDlgItem(dlg,IDC_NATIVE_ERROR),SW_HIDE);
            ShowWindow(GetDlgItem(dlg,IDC_NATIVE_SUMMARY),SW_SHOWNA);
        }
        if(LOWORD(wp)==IDCANCEL){EndDialog(dlg,IDCANCEL);return TRUE;}
        if(LOWORD(wp)==IDOK){
            auto candidate=s->value;
            candidate.peak_guard=IsDlgButtonChecked(dlg,IDC_NATIVE_GUARD)==BST_CHECKED;
            if(!dynamic_detail::number(dlg,IDC_NATIVE_CEILING,candidate.ceiling)||
               !dynamic_detail::number(dlg,IDC_NATIVE_RELEASE,candidate.release)||
               !ljeq::windows::valid_advanced(candidate,s->rate)){
                ShowWindow(GetDlgItem(dlg,IDC_NATIVE_SUMMARY),SW_HIDE);
                SetDlgItemTextW(dlg,IDC_NATIVE_ERROR,L"Revisa los límites y los filtros dinámicos.");
                ShowWindow(GetDlgItem(dlg,IDC_NATIVE_ERROR),SW_SHOWNA);return TRUE;
            }
            s->value=candidate;EndDialog(dlg,IDOK);return TRUE;
        }
    }
    if(msg==WM_CLOSE){EndDialog(dlg,IDCANCEL);return TRUE;}
    return FALSE;
}
// Store a bounded local draft, never a CAPX write. Include the full endpoint
// in the encoded record; a hash collision cannot replace a foreign draft.
inline std::filesystem::path draft_path(std::filesystem::path session,std::u16string_view id){
    if(session.empty()||!ljeq::wire::valid_endpoint(id))return {};
    const auto hash=ljeq::wire::crc({reinterpret_cast<const uint8_t*>(id.data()),id.size()*sizeof(char16_t)});
    session+=L".apo-advanced-"+std::to_wstring(hash);
    return session;
}
inline bool load_draft(const std::filesystem::path& path,std::u16string_view id,unsigned rate,AdvancedProfile& out,std::string* snapshot=nullptr){
    if(snapshot)snapshot->clear();
    if(path.empty())return false;
    const auto attr=GetFileAttributesW(path.c_str());
    if(attr==INVALID_FILE_ATTRIBUTES){const auto error=GetLastError();return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND;}
    if(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))return false;
    std::string raw;if(!read_profile_bytes(path,raw))return false;
    if(!ljeq::windows::decode_advanced({reinterpret_cast<const uint8_t*>(raw.data()),raw.size()},id,rate,out))return false;
    if(snapshot)*snapshot=std::move(raw);
    return true;
}
}
enum class NativeDraftResult { cancelled, saved, failed, changed };
// Non-UI transaction, used by the dialog and regression tests. The caller
// supplies the initial file snapshot and current endpoint check.
inline NativeDraftResult commit_native_draft(const std::filesystem::path& path,std::u16string_view id,unsigned rate,
    const ljeq::windows::AdvancedProfile& value,const std::string& original,const std::function<bool()>& still_current){
    using namespace native_advanced_detail;
    if(!still_current||!ljeq::windows::valid_advanced(value,rate))return NativeDraftResult::failed;
    try{
        ljeq::windows::AdvancedBytes packet{};
        const auto n=ljeq::windows::encode_advanced(id,value,packet);
        if(!n)return NativeDraftResult::failed;
        // Detect changed/created/deleted drafts, including the missing-file
        // case, and refuse stale output or format. This is an optimistic
        // check, not interprocess CAS. Studio remains the single UI writer.
        ljeq::windows::AdvancedProfile candidate{};
        std::string current;
        if(!load_draft(path,id,rate,candidate,&current))return NativeDraftResult::failed;
        if(current!=original||!still_current())return NativeDraftResult::changed;
        if(!save_profile(path,{reinterpret_cast<const char*>(packet.data()),n}))return NativeDraftResult::failed;
        AdvancedProfile readback{};
        if(!load_draft(path,id,rate,readback))return NativeDraftResult::failed;
        ljeq::windows::AdvancedBytes actual{};
        return ljeq::windows::encode_advanced(id,readback,actual)==n&&std::equal(packet.begin(),packet.begin()+n,actual.begin())?NativeDraftResult::saved:NativeDraftResult::failed;
    }catch(...){return NativeDraftResult::failed;}
}
inline NativeDraftResult prepare_native_advanced(HWND owner,const std::filesystem::path& session,std::wstring_view endpoint,unsigned rate,const ljeq::DynamicBands& bands,const std::function<bool()>& still_current){
    using namespace native_advanced_detail;
    if(endpoint.empty()||endpoint.size()>ljeq::wire::endpoint_limit||rate<44100||rate>192000||!still_current)return NativeDraftResult::failed;
    try{
        const std::u16string id(endpoint.begin(),endpoint.end());
        const auto path=draft_path(session,id);
        AdvancedProfile candidate{};
        std::string original;
        if(!load_draft(path,id,rate,candidate,&original))return NativeDraftResult::failed;
        // Existing editor is authoritative for dynamic bands; preserve the
        // separate guard parameters from the last draft for this endpoint.
        candidate.bands=bands;
        State state{candidate,rate};
        if(!state.background||!state.field)return NativeDraftResult::failed;
        const auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_NATIVE_ADVANCED),owner,proc,reinterpret_cast<LPARAM>(&state));
        if(result!=IDOK)return result==-1?NativeDraftResult::failed:NativeDraftResult::cancelled;
        return commit_native_draft(path,id,rate,state.value,original,still_current);
    }catch(...){return NativeDraftResult::failed;}
}
}
