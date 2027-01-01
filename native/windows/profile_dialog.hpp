#pragma once
#include <windows.h>
#include "studio_message.hpp"
#include "stereo_dialog.hpp"
#include <vector>
#include <cwctype>
#include <algorithm>
#include <shlobj.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <atomic>
#include <span>
#include <ljeq/advanced_profile.hpp>
namespace studio_ui {
inline std::filesystem::path profiles_directory(){
    PWSTR path=nullptr;if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&path)))return {};
    std::filesystem::path dir(path);CoTaskMemFree(path);dir/=L"LJ-EQ";dir/=L"Profiles";
    std::error_code ec;std::filesystem::create_directories(dir,ec);if(ec)return {};return dir;
}
namespace profile_picker {
namespace fs=std::filesystem;
struct Entry {fs::path path;bool folder;};
struct State {
    bool save;
    fs::path directory,result;
    std::vector<Entry> entries;
    std::size_t page=0,page_size=8;
    bool limited=false;
    HBRUSH background=CreateSolidBrush(palette::canvas),field=CreateSolidBrush(chrome::line);
    ~State(){if(background)DeleteObject(background);if(field)DeleteObject(field);}
};
inline std::wstring field_text(HWND dlg,int id){
    auto h=GetDlgItem(dlg,id);const int n=GetWindowTextLengthW(h);
    if(n<=0||n>32767)return {};
    std::wstring value(static_cast<std::size_t>(n)+1,L'\0');
    value.resize(GetWindowTextW(h,value.data(),n+1));return value;
}
inline bool profile_ext(const fs::path& p){
    auto e=p.extension().wstring();for(auto& c:e)c=static_cast<wchar_t>(std::towlower(c));return e==L".ljeq";
}
inline void note(HWND dlg,const wchar_t* text){SetDlgItemTextW(dlg,IDC_PROFILE_STATUS,text);}
inline void render_page(HWND dlg,State& s){
    auto list=GetDlgItem(dlg,IDC_PROFILE_LIST);
    SendMessageW(list,LB_RESETCONTENT,0,0);
    const auto first=s.page*s.page_size;
    for(std::size_t i=first;i<s.entries.size()&&i<first+s.page_size;++i){
        auto label=s.entries[i].folder?L"[Carpeta] "+s.entries[i].path.filename().wstring():s.entries[i].path.filename().wstring();
        const auto row=SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
        if(row>=0)SendMessageW(list,LB_SETITEMDATA,row,static_cast<LPARAM>(i));
    }
    EnableWindow(GetDlgItem(dlg,IDC_PROFILE_PREV),s.page>0);
    EnableWindow(GetDlgItem(dlg,IDC_PROFILE_NEXT),first+s.page_size<s.entries.size());
    std::wstring text=s.entries.empty()?L"Sin perfiles ni carpetas":L"Página "+std::to_wstring(s.page+1)+L" / "+std::to_wstring((s.entries.size()+s.page_size-1)/s.page_size);
    if(s.limited)text+=L" · lista parcial; usa la ruta";
    note(dlg,text.c_str());
}
inline bool navigate(HWND dlg,State& s,fs::path path){
    std::error_code ec;
    if(path.empty())return false;
    if(path.is_relative())path=s.directory/path;
    path=fs::absolute(path,ec);if(ec||!fs::is_directory(path,ec)||ec){note(dlg,L"Carpeta no disponible");return false;}
    std::vector<Entry> entries;bool limited=false;
    fs::directory_iterator it(path,fs::directory_options::skip_permission_denied,ec),end;
    if(ec){note(dlg,L"No se pudo abrir la carpeta");return false;}
    std::size_t inspected=0;
    while(it!=end){
        if(++inspected>10000||entries.size()>=4096){limited=true;break;}
        std::error_code item_ec;const auto attr=GetFileAttributesW(it->path().c_str());
        if(attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_REPARSE_POINT)){
            const bool folder=it->is_directory(item_ec);
            if(!item_ec&&(folder||profile_ext(it->path())))entries.push_back({it->path(),folder});
        }
        it.increment(ec);if(ec){limited=true;break;}
    }
    std::sort(entries.begin(),entries.end(),[](const Entry& a,const Entry& b){
        if(a.folder!=b.folder)return a.folder>b.folder;
        return a.path.filename().native()<b.path.filename().native();
    });
    s.directory=std::move(path);s.entries=std::move(entries);s.page=0;s.limited=limited;
    SetDlgItemTextW(dlg,IDC_PROFILE_FOLDER,s.directory.c_str());render_page(dlg,s);return true;
}
inline const Entry* selected(HWND dlg,const State& s){
    const auto row=SendDlgItemMessageW(dlg,IDC_PROFILE_LIST,LB_GETCURSEL,0,0);if(row==LB_ERR)return nullptr;
    const auto i=SendDlgItemMessageW(dlg,IDC_PROFILE_LIST,LB_GETITEMDATA,row,0);
    return i>=0&&static_cast<std::size_t>(i)<s.entries.size()?&s.entries[i]:nullptr;
}
inline void accept(HWND dlg,State& s){
    if(GetFocus()==GetDlgItem(dlg,IDC_PROFILE_LIST)){
        if(const auto* item=selected(dlg,s);item&&item->folder){auto dir=item->path;navigate(dlg,s,dir);return;}
    }
    const auto value=field_text(dlg,IDC_PROFILE_NAME);if(value.empty()){note(dlg,L"Selecciona o escribe un perfil");return;}
    fs::path path(value);if(path.is_relative())path=s.directory/path;
    std::error_code ec;path=fs::absolute(path,ec);if(ec){note(dlg,L"Ruta no válida");return;}
    if(fs::is_directory(path,ec)&&!ec){navigate(dlg,s,path);return;}
    if(s.save&&path.extension().empty())path+=L".ljeq";
    if(!profile_ext(path)){note(dlg,L"Usa la extensión .ljeq");return;}
    ec.clear();if(!fs::is_directory(path.parent_path(),ec)||ec){note(dlg,L"Carpeta de destino no disponible");return;}
    const auto attr=GetFileAttributesW(path.c_str());
    if(attr!=INVALID_FILE_ATTRIBUTES&&(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))){note(dlg,L"Archivo no compatible");return;}
    if(!s.save&&attr==INVALID_FILE_ATTRIBUTES){note(dlg,L"Perfil no encontrado");return;}
    if(s.save&&attr!=INVALID_FILE_ATTRIBUTES&&message(dlg,L"Reemplazar perfil",L"El archivo ya existe. ¿Deseas reemplazarlo?",L"Reemplazar",L"Cancelar",true)!=IDYES)return;
    s.result=path;EndDialog(dlg,IDOK);
}
inline INT_PTR CALLBACK proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG)SetWindowLongPtrW(dlg,DWLP_USER,lp);
    auto* s=reinterpret_cast<State*>(GetWindowLongPtrW(dlg,DWLP_USER));if(!s)return FALSE;
    try{
        if(msg==WM_INITDIALOG){
            install_studio_chrome(dlg);
            studio_heading(dlg,IDC_STUDIO_HEADING);
            SetDlgItemTextW(dlg,IDC_STUDIO_HEADING,s->save?L"Guardar perfil de escucha":L"Abrir perfil de escucha");
            SetWindowTextW(dlg,s->save?L"LJ-EQ Studio · Guardar perfil":L"LJ-EQ Studio · Abrir perfil");
            for(int id:{IDC_PROFILE_FOLDER,IDC_PROFILE_NAME}){
                const int pad=chrome::px(dlg,7);
                SendDlgItemMessageW(dlg,id,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(pad,pad));
            }
            auto list=GetDlgItem(dlg,IDC_PROFILE_LIST);RECT r{};GetClientRect(list,&r);
            const int height=std::max(1,chrome::px(dlg,32));
            SendMessageW(list,LB_SETITEMHEIGHT,0,height);
            s->page_size=std::max(1,static_cast<int>(r.bottom)/height);
            SendDlgItemMessageW(dlg,IDC_PROFILE_FOLDER,EM_SETLIMITTEXT,32767,0);
            SendDlgItemMessageW(dlg,IDC_PROFILE_NAME,EM_SETLIMITTEXT,32767,0);
            SetDlgItemTextW(dlg,IDOK,s->save?L"Guardar":L"Abrir");
            if(s->save)SetDlgItemTextW(dlg,IDC_PROFILE_NAME,L"Mi sonido.ljeq");
            navigate(dlg,*s,s->directory);return TRUE;
        }
        if(msg==WM_CTLCOLORDLG)return reinterpret_cast<INT_PTR>(s->background);
        if(msg==WM_ERASEBKGND){RECT r{};GetClientRect(dlg,&r);FillRect(reinterpret_cast<HDC>(wp),&r,s->background);return TRUE;}
        if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX||msg==WM_CTLCOLORBTN){
            const bool edit=msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORLISTBOX;auto dc=reinterpret_cast<HDC>(wp);
            SetTextColor(dc,edit?chrome::ink:palette::muted);SetBkColor(dc,edit?chrome::line:palette::canvas);
            return reinterpret_cast<INT_PTR>(edit?s->field:s->background);
        }
        if(msg==WM_DRAWITEM&&lp){
            const auto& d=*reinterpret_cast<DRAWITEMSTRUCT*>(lp);RECT r=d.rcItem;
            if(d.CtlType==ODT_BUTTON)return dialog_action(d,d.CtlID==IDOK,false,palette::primary,palette::canvas)?TRUE:FALSE;
            if(d.CtlType!=ODT_LISTBOX)return FALSE;
            const bool selected=(d.itemState&ODS_SELECTED)!=0;
            chrome::fill(d.hDC,r,selected?palette::active:(d.itemID%2?chrome::line:chrome::canvas));
            if(d.itemID==UINT(-1)||d.itemData>=s->entries.size())return TRUE;
            const auto& entry=s->entries[d.itemData];
            if(selected)chrome::fill(d.hDC,{r.left,r.top,r.left+chrome::px(dlg,3),r.bottom},palette::primary);
            const auto px=[&](int n){return chrome::px(dlg,n);};
            const int x=r.left+px(12),cy=(r.top+r.bottom)/2;
            const auto ink=selected?palette::strong:palette::primary;
            if(entry.folder){
                chrome::fill(d.hDC,{x,cy-px(6),x+px(6),cy-px(3)},ink);
                chrome::fill(d.hDC,{x,cy-px(4),x+px(14),cy+px(5)},ink);
            }else{
                for(int i=0;i<3;++i){
                    const int left=x+px(i*5),half=px(i==1?7:i==0?4:3);
                    chrome::fill(d.hDC,{left,cy-half,left+px(3),cy+half},ink);
                }
            }
            r.left=x+px(24);r.right-=px(12);
            SetBkMode(d.hDC,TRANSPARENT);
            const auto flags=DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS;
            if(r.right-r.left>=px(210)){
                RECT type=r;type.left=type.right-px(72);
                type.top+=px(5);type.bottom-=px(5);
                chrome::fill(d.hDC,type,entry.folder?palette::raised:palette::active);
                SetTextColor(d.hDC,entry.folder?chrome::ink:palette::strong);
                DrawTextW(d.hDC,entry.folder?L"Carpeta":L"Perfil",-1,&type,flags|DT_CENTER);
                r.right=type.left-px(8);
            }
            SetTextColor(d.hDC,chrome::ink);
            DrawTextW(d.hDC,entry.path.filename().c_str(),-1,&r,flags);
            if(d.itemState&ODS_FOCUS)DrawFocusRect(d.hDC,&r);
            return TRUE;
        }
        if(msg==WM_CLOSE){EndDialog(dlg,IDCANCEL);return TRUE;}
        if(msg==WM_COMMAND){
            switch(LOWORD(wp)){
            case IDCANCEL:EndDialog(dlg,IDCANCEL);return TRUE;
            case IDOK:accept(dlg,*s);return TRUE;
            case IDC_PROFILE_GO:navigate(dlg,*s,field_text(dlg,IDC_PROFILE_FOLDER));return TRUE;
            case IDC_PROFILE_UP:navigate(dlg,*s,s->directory.parent_path());return TRUE;
            case IDC_PROFILE_PREV:if(s->page){--s->page;render_page(dlg,*s);}return TRUE;
            case IDC_PROFILE_NEXT:if((s->page+1)*s->page_size<s->entries.size()){++s->page;render_page(dlg,*s);}return TRUE;
            case IDC_PROFILE_LIST:{
                if(HIWORD(wp)!=LBN_SELCHANGE&&HIWORD(wp)!=LBN_DBLCLK)return FALSE;
                const auto* e=selected(dlg,*s);if(!e)return TRUE;
                if(e->folder){if(HIWORD(wp)==LBN_DBLCLK){auto path=e->path;navigate(dlg,*s,path);}}
                else{SetDlgItemTextW(dlg,IDC_PROFILE_NAME,e->path.filename().c_str());if(HIWORD(wp)==LBN_DBLCLK)accept(dlg,*s);}
                return TRUE;
            }}
        }
    }catch(...){note(dlg,L"No se pudo completar la operación");return TRUE;}
    return FALSE;
}
}
inline std::filesystem::path choose_profile(HWND owner,bool save){
    try{
        auto dir=profiles_directory();if(dir.empty())return {};
        profile_picker::State state{save,dir};
        if(!state.background||!state.field)return {};
        const auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_PROFILE_PICKER),owner,profile_picker::proc,reinterpret_cast<LPARAM>(&state));
        return result==IDOK?state.result:std::filesystem::path{};
    }catch(...){return {};}
}
template<std::size_t limit,class BeforeCommit>
inline bool save_bounded_bytes(const std::filesystem::path& path,std::string_view raw,bool replace,
                               BeforeCommit before_commit,std::span<char> readback={}){
    if(path.empty()||raw.empty()||raw.size()>limit||(!readback.empty()&&readback.size()!=raw.size()))return false;
    // Create a unique same-directory file atomically, with no reopen window.
    // Never follow a destination reparse point or replace a directory.
    const auto attr=GetFileAttributesW(path.c_str());
    if(attr!=INVALID_FILE_ATTRIBUTES&&(attr&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return false;
    const auto dir=path.parent_path();
    if(dir.empty())return false;
    static std::atomic<unsigned long long> serial{0};
    std::filesystem::path temp;
    HANDLE f=INVALID_HANDLE_VALUE;
    for(unsigned attempt=0;attempt<8;++attempt){
        temp=dir/(L".LJQ-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(++serial)+L".tmp");
        f=CreateFileW(temp.c_str(),GENERIC_WRITE|(readback.empty()?0:GENERIC_READ),0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f!=INVALID_HANDLE_VALUE)break;
        const auto e=GetLastError();if(e!=ERROR_FILE_EXISTS&&e!=ERROR_ALREADY_EXISTS)return false;
    }
    if(f==INVALID_HANDLE_VALUE)return false;
    DWORD bytes=0;
    bool ok=WriteFile(f,raw.data(),static_cast<DWORD>(raw.size()),&bytes,nullptr)&&bytes==raw.size()&&FlushFileBuffers(f);
    if(ok&&!readback.empty()){
        LARGE_INTEGER zero{};
        ok=SetFilePointerEx(f,zero,nullptr,FILE_BEGIN)&&
            ReadFile(f,readback.data(),static_cast<DWORD>(readback.size()),&bytes,nullptr)&&bytes==readback.size()&&
            std::string_view(readback.data(),bytes)==raw;
    }
    if(!CloseHandle(f))ok=false;
    if(ok)ok=before_commit();
    if(ok)ok=MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|(replace?MOVEFILE_REPLACE_EXISTING:0))!=0;
    if(!ok)DeleteFileW(temp.c_str());return ok;
}
inline bool save_profile(const std::filesystem::path& path,std::string_view raw,bool replace=true){
    return save_bounded_bytes<ljeq::AdvancedProfileCodec::max_bytes>(path,raw,replace,[]() noexcept {return true;});
}
template<std::size_t limit>
inline bool read_bounded_bytes(const std::filesystem::path& path,std::string& raw,bool allow_empty=false){
    // Read a bounded regular file through one handle. Do not follow links,
    // named pipes or a writer replacing the file while we read.
    HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    struct Close{HANDLE h;~Close(){CloseHandle(h);}} close{f};
    BY_HANDLE_FILE_INFORMATION info{};LARGE_INTEGER size{};
    if(GetFileType(f)!=FILE_TYPE_DISK||!GetFileInformationByHandle(f,&info)||
       (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
       !GetFileSizeEx(f,&size)||size.QuadPart<0||(!allow_empty&&!size.QuadPart)||size.QuadPart>limit)return false;
    std::array<char,limit> bytes{};DWORD n=0;
    if(!ReadFile(f,bytes.data(),static_cast<DWORD>(size.QuadPart),&n,nullptr)||n!=size.QuadPart)return false;
    raw.assign(bytes.data(),n);return true;
}
inline bool read_profile_bytes(const std::filesystem::path& path,std::string& raw,bool allow_empty=false){
    return read_bounded_bytes<ljeq::AdvancedProfileCodec::max_bytes>(path,raw,allow_empty);
}
inline bool load_advanced_profile(const std::filesystem::path& path,unsigned rate,ljeq::AdvancedProfile& profile){
    std::string raw;return read_profile_bytes(path,raw)&&ljeq::AdvancedProfileCodec::decode(raw,rate,profile);
}
// Legacy callers must never silently reduce a valid split file to one domain.
inline bool load_profile(const std::filesystem::path& path,unsigned rate,ljeq_settings_v1& settings,unsigned& selected){
    std::string raw;return read_profile_bytes(path,raw)&&ljeq::ProfileCodec::decode(raw,rate,settings,selected);
}
inline std::filesystem::path profile_backup(std::filesystem::path p){p+=L".bak";return p;}
enum class Recovery { primary, backup, missing, unavailable, incompatible };
inline Recovery recover_advanced_profile(const std::filesystem::path& path,unsigned rate,ljeq::AdvancedProfile& profile){
    if(load_advanced_profile(path,rate,profile))return Recovery::primary;
    const auto backup=profile_backup(path);
    if(load_advanced_profile(backup,rate,profile))return Recovery::backup;
    auto missing=[](const std::filesystem::path& p){
        if(GetFileAttributesW(p.c_str())!=INVALID_FILE_ATTRIBUTES)return false;
        const auto e=GetLastError();return e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND;
    };
    return missing(path)&&missing(backup)?Recovery::missing:Recovery::unavailable;
}
// A checkpoint belongs to one exact primary. A later save or a manually
// replaced primary invalidates it, even if the old checkpoint was left behind.
inline std::filesystem::path checkpoint_path(std::filesystem::path path){path+=L".pending";return path;}
inline constexpr std::string_view checkpoint_magic="LJEQ-DRAFT/1|";
inline std::string checkpoint_base(const std::filesystem::path& path){
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    if(!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&attr)){
        const auto error=GetLastError();
        return (error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND)?"missing":"";
    }
    std::string previous;
    if(!read_profile_bytes(path,previous,true))return {};
    return std::to_string(attr.ftLastWriteTime.dwHighDateTime)+"."+
        std::to_string(attr.ftLastWriteTime.dwLowDateTime)+"."+
        std::to_string(ljeq::AdvancedProfileCodec::checksum(previous));
}
inline bool owned_checkpoint(const std::filesystem::path& path,std::string& bytes){
    if(!read_profile_bytes(path,bytes)||!bytes.starts_with(checkpoint_magic))return false;
    const auto end=bytes.rfind('|');
    uint32_t checksum=0;
    return end>=checkpoint_magic.size()&&ljeq::ProfileCodec::number(std::string_view(bytes).substr(end+1),checksum)&&
        checksum==ljeq::AdvancedProfileCodec::checksum(std::string_view(bytes).substr(0,end+1));
}
inline bool checkpoint_session(const std::filesystem::path& path,const ljeq::AdvancedProfile& profile,unsigned rate){
    if(path.empty())return false;
    const auto raw=ljeq::AdvancedProfileCodec::encode_for_storage(profile,rate);
    const auto base=checkpoint_base(path);
    if(raw.empty()||base.empty())return false;
    auto bytes=std::string(checkpoint_magic)+base+"|"+raw+"|";
    bytes+=std::to_string(ljeq::AdvancedProfileCodec::checksum(bytes));
    const auto pending=checkpoint_path(path);
    std::string previous;
    const bool replace=owned_checkpoint(pending,previous);
    return (replace&&bytes==previous)||save_profile(pending,bytes,replace);
}
inline void discard_checkpoint(const std::filesystem::path& path){
    const auto pending=checkpoint_path(path);
    std::string bytes;
    if(owned_checkpoint(pending,bytes))DeleteFileW(pending.c_str());
}
inline Recovery recover_session(const std::filesystem::path& path,unsigned rate,ljeq::AdvancedProfile& profile){
    std::string bytes;
    if(!path.empty()&&owned_checkpoint(checkpoint_path(path),bytes)){
        const auto base=checkpoint_base(path);
        const auto prefix=std::string(checkpoint_magic)+base+"|";
        if(!base.empty()&&bytes.starts_with(prefix)&&bytes.rfind('|')>prefix.size()&&
           ljeq::AdvancedProfileCodec::decode(std::string_view(bytes).substr(prefix.size(),bytes.rfind('|')-prefix.size()),rate,profile))
            return Recovery::backup;
    }
    return recover_advanced_profile(path,rate,profile);
}
inline Recovery recover_profile(const std::filesystem::path& path,unsigned rate,ljeq_settings_v1& settings,unsigned& selected){
    ljeq::AdvancedProfile p{};
    const auto result=recover_advanced_profile(path,rate,p);
    if(result==Recovery::primary||result==Recovery::backup){
        if(p.domain||p.has_dynamic()||p.has_locks())return Recovery::incompatible;
        settings=p.first;selected=p.first_selected;
    }
    return result;
}
// Called only for an invalid primary or backup. Never overwrite an archive.
// Repeated retries with the same damaged bytes reuse one exact copy.
inline bool preserve_invalid_profile(const std::filesystem::path& path){
    const auto attributes=GetFileAttributesW(path.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES){
        const auto e=GetLastError();return e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND;
    }
    if(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))return false;
    std::string bytes;
    if(!read_profile_bytes(path,bytes,true))return false;
    if(bytes.empty())return true; // A zero-length file has no bytes to archive.
    auto archive=path;archive+=L".damaged-recovery";
    std::string existing;
    if(read_profile_bytes(archive,existing)&&existing==bytes)return true;
    if(GetFileAttributesW(archive.c_str())!=INVALID_FILE_ATTRIBUTES){
        archive+=L"-"+std::to_wstring(ljeq::AdvancedProfileCodec::checksum(bytes));
        if(read_profile_bytes(archive,existing)&&existing==bytes)return true;
    }
    // Even a checksum collision must leave the original and archive intact.
    return save_profile(archive,bytes,false);
}
// All Studio writes go through this validated, single-writer save. The previous
// good version is atomically copied before replacing the primary. Never promote
// corrupt data into the recovery copy or silently destroy an unknown format.
inline bool save_profile_protected(const std::filesystem::path& path,std::string_view raw,unsigned rate,bool allow_session_mode_change=false){
    ljeq::AdvancedProfile incoming{},previous_profile{};
    if(path.empty()||!ljeq::AdvancedProfileCodec::decode(raw,rate,incoming))return false;
    const auto backup=profile_backup(path);
    const auto downgrade=[&](const ljeq::AdvancedProfile& previous){
        return !allow_session_mode_change&&((previous.domain&&!incoming.domain)||
               (previous.has_dynamic()&&!incoming.has_dynamic()));
    };
    const bool backup_valid=load_advanced_profile(backup,rate,previous_profile);
    if(backup_valid&&downgrade(previous_profile))return false;
    std::string previous;
    if(read_profile_bytes(path,previous)&&ljeq::AdvancedProfileCodec::decode(previous,rate,previous_profile)){
        if(downgrade(previous_profile))return false;
        // Repeated autosaves must keep the previous distinct recovery point.
        if(previous==raw&&backup_valid)return true;
        if(!backup_valid&&!preserve_invalid_profile(backup))return false;
        if(!save_profile(backup,previous))return false;
    }else{
        // If neither copy is valid, never replace an existing unknown backup.
        if(!backup_valid){
            if(GetFileAttributesW(backup.c_str())!=INVALID_FILE_ATTRIBUTES)return false;
            const auto e=GetLastError();if(e!=ERROR_FILE_NOT_FOUND&&e!=ERROR_PATH_NOT_FOUND)return false;
        }
        if(!preserve_invalid_profile(path))return false;
        // A valid backup stays in place throughout recovery.
        if(!backup_valid&&!save_profile(backup,raw,false))return false;
    }
    return save_profile(path,raw);
}
}
