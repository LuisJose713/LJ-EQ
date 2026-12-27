#include "app_mixer.hpp"
#include "stereo_dialog.hpp"
#include <ljeq/session_mixer.hpp>
#include <mmdeviceapi.h>
#include <shellapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propsys.h>
#include <wrl/client.h>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <new>
#include <thread>
#include <utility>

namespace studio_ui {
namespace {
using Microsoft::WRL::ComPtr;
using namespace ljeq::mixer;
using namespace std::chrono_literals;
struct Apartment {
    HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ~Apartment(){if(SUCCEEDED(result))CoUninitialize();}
};
struct Name {
    LPWSTR value=nullptr;
    ~Name(){CoTaskMemFree(value);}
};
struct Binding {
    Session data;
    ComPtr<IAudioSessionControl2> control;
    ComPtr<ISimpleAudioVolume> volume;
    std::size_t row=0;
#if defined(_MSC_VER) || defined(__IAudioMeterInformation_INTERFACE_DEFINED__)
    ComPtr<IAudioMeterInformation> meter;
#endif
};
using Bindings=std::vector<Binding>;
std::wstring output_name(IMMDevice* device){
    ComPtr<IPropertyStore> props;
    std::wstring result=L"Salida de Windows";
    if(SUCCEEDED(device->OpenPropertyStore(STGM_READ,props.GetAddressOf()))){
        PROPVARIANT prop{};
        if(SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName,&prop))&&prop.vt==VT_LPWSTR&&prop.pwszVal)
            result=prop.pwszVal;
        PropVariantClear(&prop);
    }
    return result;
}
void identify(Session& s,IAudioSessionControl2* control,DWORD pid){
    if(control->IsSystemSoundsSession()==S_OK){
        s.app=L"@system";s.name=L"Sonidos del sistema";return;
    }
    if(pid){
        if(auto process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid)){
            wchar_t path[2048]{};
            DWORD size=static_cast<DWORD>(std::size(path));
            const bool ok=QueryFullProcessImageNameW(process,0,path,&size)!=FALSE;
            CloseHandle(process);
            if(ok){
                s.app.assign(path,size);
                s.name=s.app.substr(s.app.find_last_of(L"\\/")+1);
                if(s.name.size()>4&&!_wcsicmp(s.name.c_str()+s.name.size()-4,L".exe"))s.name.resize(s.name.size()-4);
            }
        }
    }
    Name label;
    if(SUCCEEDED(control->GetDisplayName(&label.value))&&label.value&&*label.value&&*label.value!=L'@')
        s.name=label.value;
    if(s.app.empty())s.app=L"@instance:"+s.instance;
    if(s.name.empty())s.name=L"Aplicación "+std::to_wstring(pid);
}
bool active(IAudioSessionControl* control){
    AudioSessionState state{};
    return SUCCEEDED(control->GetState(&state))&&state==AudioSessionStateActive;
}
bool read_level(Binding& b){
    float volume=0;
    BOOL muted=FALSE;
    if(FAILED(b.volume->GetMasterVolume(&volume))||FAILED(b.volume->GetMute(&muted))||
       !std::isfinite(volume)||volume<0||volume>1)return false;
    b.data.percent=static_cast<int>(std::lround(volume*100));
    b.data.muted=muted!=FALSE;
    return true;
}
bool collect(IMMDevice* device,Bindings& out){
    Name id;
    ComPtr<IAudioSessionManager2> manager;
    ComPtr<IAudioSessionEnumerator> list;
    int count=0;
    if(FAILED(device->GetId(&id.value))||!id.value||
       FAILED(device->Activate(__uuidof(IAudioSessionManager2),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(manager.GetAddressOf())))||
       FAILED(manager->GetSessionEnumerator(list.GetAddressOf()))||FAILED(list->GetCount(&count)))return false;
    const auto name=output_name(device);
    for(int i=0;i<count;++i){
        ComPtr<IAudioSessionControl> base;
        Binding b;
        if(FAILED(list->GetSession(i,base.GetAddressOf()))||!active(base.Get())||
           FAILED(base.As(&b.control))||FAILED(base.As(&b.volume)))continue;
        Name instance;
        DWORD pid=0;
        if(FAILED(b.control->GetProcessId(&pid))||pid==GetCurrentProcessId()||
           FAILED(b.control->GetSessionInstanceIdentifier(&instance.value))||!instance.value||!read_level(b))continue;
        b.data.device=id.value;b.data.output=name;b.data.instance=instance.value;
        identify(b.data,b.control.Get(),pid);
#if defined(_MSC_VER) || defined(__IAudioMeterInformation_INTERFACE_DEFINED__)
        // Metering is optional. Never drop a usable volume control if the
        // session or the build SDK does not expose IAudioMeterInformation.
        base.As(&b.meter);
#endif
        out.push_back(std::move(b));
    }
    return true;
}
bool scan(Bindings& out){
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDeviceCollection> devices;
    UINT n=0;
    if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(enumerator.GetAddressOf())))||
       FAILED(enumerator->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,devices.GetAddressOf()))||
       FAILED(devices->GetCount(&n)))return false;
    bool ok=true;
    for(UINT i=0;i<n;++i){
        ComPtr<IMMDevice> d;
        if(FAILED(devices->Item(i,d.GetAddressOf()))||!collect(d.Get(),out))ok=false;
    }
    return ok;
}
struct Change { Row row;bool mute;int value; };
struct Snapshot {
    std::vector<Row> rows;
    bool partial=false,failed=false;
    unsigned revision=0;
};
// A single modeless mixer per editor thread. The window owns the session
// worker, so closing it releases all Core Audio references.
thread_local HWND mixer_window=nullptr;
struct Mixer {
    HBRUSH background=CreateSolidBrush(palette::canvas);
    std::mutex lock;
    std::condition_variable signal;
    std::vector<Change> pending;
    Snapshot latest,visible;
    bool ready=false,closing=false;
    unsigned page=0,peak_revision=0;
    std::vector<int> peaks;
    std::array<int,MIX_ROWS> displayed{};
    bool suspended=false;
    std::jthread worker;
    ~Mixer(){
        {std::lock_guard guard(lock);closing=true;}
        signal.notify_one();
        if(worker.joinable())worker.join();
        if(background)DeleteObject(background);
    }
    void send(const Row& r,bool mute,int value){
        std::lock_guard guard(lock);
        ready=false;
        for(auto& c:pending)if(c.mute==mute&&c.row.device==r.device&&c.row.app==r.app){
            c.value=value;return;
        }
        pending.push_back({r,mute,value});
        signal.notify_one();
    }
    // All Core Audio objects are created, queried and released on this MTA.
    // Neither WASAPI render nor the UI timer performs session discovery.
    void run(){
        Apartment apartment;
        Bindings bindings;
        bool partial=false;
        using Clock=std::chrono::steady_clock;
        auto next=Clock::now(),sample=next;
        std::vector<int> levels;
        unsigned revision=0;
        for(;;){
            std::vector<Change> edits;
            {
                std::unique_lock guard(lock);
                if(suspended)signal.wait(guard,[&]{return closing||!pending.empty()||!suspended;});
                else signal.wait_until(guard,std::min(next,sample),[&]{return closing||!pending.empty()||suspended;});
                if(closing&&pending.empty())return;
                if(suspended&&pending.empty())continue;
                edits.swap(pending);
            }
            bool failed=false;
            for(const auto& c:edits){
                unsigned applied=0;
                for(auto& b:bindings)if(c.row.contains(b.data)&&active(b.control.Get())){
                    const auto hr=c.mute?b.volume->SetMute(c.value!=0,nullptr):
                        b.volume->SetMasterVolume(c.value/100.f,nullptr);
                    if(SUCCEEDED(hr))++applied;
                }
                if(applied!=c.row.instances.size())failed=true;
            }
            const bool rescan=Clock::now()>=next;
            if(rescan){
                Bindings found;
                partial=FAILED(apartment.result)||!scan(found);
                bindings.swap(found);
                next=Clock::now()+1500ms;
            }
            if(rescan||!edits.empty()){
                std::vector<Session> sessions;
                for(auto& b:bindings)if(active(b.control.Get())&&read_level(b))sessions.push_back(b.data);
                Snapshot result{group(sessions),partial,failed,++revision};
                for(auto& b:bindings)b.row=meter_row(result.rows,b.data);
                levels.assign(result.rows.size(),-1);
                std::lock_guard guard(lock);
                if(pending.empty()){latest=std::move(result);ready=true;}
                sample=Clock::now();
            }
            // Sample existing bindings, without re-enumerating Windows devices,
            // copying names, or rebuilding the session groups on each frame.
            if(Clock::now()>=sample){
                std::fill(levels.begin(),levels.end(),-1);
                bool metered=false;
#if defined(_MSC_VER) || defined(__IAudioMeterInformation_INTERFACE_DEFINED__)
                for(auto& b:bindings)if(b.meter&&b.row<levels.size()){
                    metered=true;
                    float peak=0;
                    if(SUCCEEDED(b.meter->GetPeakValue(&peak)))
                        levels[b.row]=merge_peak(levels[b.row],peak);
                }
#endif
                sample=metered?Clock::now()+80ms:next;
                std::lock_guard guard(lock);
                peaks=levels;peak_revision=revision;
            }
        }
    }
};
void label(HWND dlg,int id,const std::wstring& value){
    wchar_t old[512]{};
    GetDlgItemTextW(dlg,id,old,512);
    if(old!=value)SetDlgItemTextW(dlg,id,value.c_str());
}
void display(HWND dlg,Mixer& s){
    const auto& rows=s.visible.rows;
    const unsigned pages=std::max(1u,static_cast<unsigned>((rows.size()+MIX_ROWS-1)/MIX_ROWS));
    s.page=std::min(s.page,pages-1);
    label(dlg,IDC_MIX_INFO,s.visible.failed?L"Una sesión cambió. Comprueba su nivel antes de volver a ajustarla.":
          s.visible.partial?L"Alguna salida no respondió. Se muestran las sesiones disponibles.":
          rows.empty()?L"Reproduce audio en una aplicación para que aparezca aquí.":
          std::to_wstring(rows.size())+L" en uso   ·   Volumen por salida y pico de señal por aplicación");
    label(dlg,IDC_MIX_PAGE,std::to_wstring(s.page+1)+L" / "+std::to_wstring(pages));
    EnableWindow(GetDlgItem(dlg,IDC_MIX_PREV),s.page>0);
    EnableWindow(GetDlgItem(dlg,IDC_MIX_NEXT),s.page+1<pages);
    for(int i=0;i<MIX_ROWS;++i){
        const auto index=s.page*MIX_ROWS+i;
        const bool show=index<rows.size();
        s.displayed[i]=-1;
        InvalidateRect(GetDlgItem(dlg,IDC_MIX_METER+i),nullptr,FALSE);
        if(show){
            const auto& r=rows[index];
            label(dlg,IDC_MIX_NAME+i,r.name);
            label(dlg,IDC_MIX_DEVICE+i,r.output);
            label(dlg,IDC_MIX_MUTE+i,r.muted?L"Activar":L"Silenciar");
            label(dlg,IDC_MIX_PERCENT+i,r.mixed?L"Varios":std::to_wstring(r.percent)+L" %");
            label(dlg,IDC_MIX_VOLUME+i,L"Volumen de "+r.name+L" · "+r.output);
            if(SendDlgItemMessageW(dlg,IDC_MIX_VOLUME+i,TBM_GETPOS,0,0)!=r.percent)
                SendDlgItemMessageW(dlg,IDC_MIX_VOLUME+i,TBM_SETPOS,TRUE,r.percent);
        }
        for(int id:{IDC_MIX_NAME,IDC_MIX_DEVICE,IDC_MIX_VOLUME,IDC_MIX_PERCENT,IDC_MIX_MUTE,IDC_MIX_METER}){
            const auto h=GetDlgItem(dlg,id+i);
            if(((GetWindowLongPtrW(h,GWL_STYLE)&WS_VISIBLE)!=0)!=show)ShowWindow(h,show?SW_SHOWNA:SW_HIDE);
        }
    }
}
INT_PTR CALLBACK mixer_proc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_INITDIALOG){
        auto* state=new(std::nothrow) Mixer;
        if(!state){DestroyWindow(dlg);return TRUE;}
        auto& s=*state;
        SetWindowLongPtrW(dlg,DWLP_USER,reinterpret_cast<LONG_PTR>(state));
        mixer_window=dlg;
        if(!s.background){DestroyWindow(dlg);return TRUE;}
        install_studio_chrome(dlg);studio_heading(dlg,IDC_STUDIO_HEADING);
        for(int i=0;i<MIX_ROWS;++i){
            auto h=GetDlgItem(dlg,IDC_MIX_VOLUME+i);
            install_trackbar_paint(h);
            SendMessageW(h,TBM_SETRANGE,TRUE,MAKELONG(0,100));
            SendMessageW(h,TBM_SETPAGESIZE,0,5);
        }
        display(dlg,s);
        if(!lp)return TRUE; // Offline editor tests never access system sessions.
        label(dlg,IDC_MIX_INFO,L"Buscando sesiones de audio…");
        if(!SetTimer(dlg,1,80,nullptr)){DestroyWindow(dlg);return TRUE;}
        try{
            s.worker=std::jthread([&s]{
                try{s.run();}catch(...){
                    std::lock_guard guard(s.lock);s.latest={{},true,true};s.ready=true;
                }
            });
        }catch(...){DestroyWindow(dlg);}
        return TRUE;
    }
    auto* s=reinterpret_cast<Mixer*>(GetWindowLongPtrW(dlg,DWLP_USER));
    if(!s)return FALSE;
    switch(msg){
    case WM_SHOWWINDOW:{
        {std::lock_guard guard(s->lock);s->suspended=!wp;}
        s->signal.notify_one();
        break;
    }
    case WM_TIMER:{
        if(wp!=1||!IsWindowVisible(dlg))break;
        const bool captured=GetCapture()!=nullptr;
        bool changed=false;
        std::array<int,MIX_ROWS> levels;
        levels.fill(-1);
        {
            std::lock_guard guard(s->lock);
            if(s->ready&&!captured){
                s->visible=std::move(s->latest);s->ready=false;changed=true;
                if(s->page*MIX_ROWS>=s->visible.rows.size())
                    s->page=s->visible.rows.empty()?0:unsigned((s->visible.rows.size()-1)/MIX_ROWS);
            }
            // An incoming session can move all the rows. Do not draw a new
            // application's signal beside a slider currently being dragged.
            if(s->peak_revision==s->visible.revision){
                for(unsigned i=0;i<MIX_ROWS;++i){
                    const auto index=s->page*MIX_ROWS+i;
                    if(index<s->peaks.size())levels[i]=s->peaks[index];
                }
            }
        }
        if(changed)display(dlg,*s);
        for(unsigned i=0;i<MIX_ROWS;++i)if(levels[i]!=s->displayed[i]){
            s->displayed[i]=levels[i];
            InvalidateRect(GetDlgItem(dlg,IDC_MIX_METER+i),nullptr,FALSE);
        }
        return TRUE;
    }
    case WM_HSCROLL:{
        if(!lp)break;
        const int i=GetDlgCtrlID(reinterpret_cast<HWND>(lp))-IDC_MIX_VOLUME;
        if(i<0||i>=MIX_ROWS)break;
        const auto index=s->page*MIX_ROWS+i;
        if(index>=s->visible.rows.size())return TRUE;
        auto& r=s->visible.rows[index];
        const int value=static_cast<int>(SendDlgItemMessageW(dlg,IDC_MIX_VOLUME+i,TBM_GETPOS,0,0));
        if(r.percent!=value||r.mixed){
            r.percent=value;r.mixed=false;
            label(dlg,IDC_MIX_PERCENT+i,std::to_wstring(value)+L" %");
            s->send(r,false,value);
        }
        return TRUE;
    }
    case WM_COMMAND:{
        const auto id=LOWORD(wp);
        if(id==IDCANCEL){DestroyWindow(dlg);return TRUE;}
        if(id==IDC_MIX_ROUTE){
            if(reinterpret_cast<INT_PTR>(ShellExecuteW(dlg,L"open",L"ms-settings:apps-volume",nullptr,nullptr,SW_SHOWNORMAL))<=32)
                MessageBoxW(dlg,L"Abre Configuración > Sistema > Sonido > Mezclador de volumen para elegir la salida de cada aplicación.",L"Salidas de Windows",MB_OK|MB_ICONINFORMATION);
            return TRUE;
        }
        if(id==IDC_MIX_PREV||id==IDC_MIX_NEXT){
            if(id==IDC_MIX_PREV){if(s->page)--s->page;}else ++s->page;
            display(dlg,*s);return TRUE;
        }
        if(id>=IDC_MIX_MUTE&&id<IDC_MIX_MUTE+MIX_ROWS){
            const auto index=s->page*MIX_ROWS+(id-IDC_MIX_MUTE);
            if(index>=s->visible.rows.size())return TRUE;
            auto& r=s->visible.rows[index];
            r.muted=!r.muted;
            s->send(r,true,r.muted);
            label(dlg,id,r.muted?L"Activar":L"Silenciar");
            InvalidateRect(GetDlgItem(dlg,id),nullptr,FALSE);return TRUE;
        }
        break;
    }
    case WM_NOTIFY:if(lp&&reinterpret_cast<NMHDR*>(lp)->code==NM_CUSTOMDRAW&&
        stereo_detail::draw_slider(dlg,*reinterpret_cast<NMCUSTOMDRAW*>(lp)))return TRUE;break;
    case WM_DRAWITEM:if(lp){
        const auto id=static_cast<int>(wp);
        if(id>=IDC_MIX_METER&&id<IDC_MIX_METER+MIX_ROWS){
            const auto& d=*reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
            const int lit=s->displayed[id-IDC_MIX_METER];
            const RECT r=d.rcItem;
            const auto brush=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
            const auto previous=SetDCBrushColor(d.hDC,scope::canvas);
            FillRect(d.hDC,&r,brush);
            const auto width=r.right-r.left;
            if(lit<0){
                // A single dash denotes an unavailable reading. Silence has
                // the full, unlit segmented scale instead.
                const LONG x=r.left+width/2,y=(r.top+r.bottom)/2;
                const RECT dash{x-width/20,y,x+width/20,y+1};
                SetDCBrushColor(d.hDC,scope::muted);
                FillRect(d.hDC,&dash,brush);
            }else for(int k=0;k<40;++k){
                const RECT segment{r.left+width*k/40,r.top+1,r.left+width*(k+1)/40-1,r.bottom-1};
                const auto color=k>=38?scope::overload:k>=34?scope::warning:scope::level;
                SetDCBrushColor(d.hDC,k<lit?color:scope::rule);
                FillRect(d.hDC,&segment,brush);
            }
            SetDCBrushColor(d.hDC,previous);
            return TRUE;
        }
        bool chosen=false;
        if(id>=IDC_MIX_MUTE&&id<IDC_MIX_MUTE+MIX_ROWS){
            const auto index=s->page*MIX_ROWS+(id-IDC_MIX_MUTE);
            chosen=index<s->visible.rows.size()&&s->visible.rows[index].muted;
        }
        return dialog_action(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),wp==IDCANCEL,chosen,
                             chosen?palette::warning:palette::primary);
    }break;
    case WM_ERASEBKGND:{RECT r{};GetClientRect(dlg,&r);FillRect(reinterpret_cast<HDC>(wp),&r,s->background);return TRUE;}
    case WM_CTLCOLORDLG:return reinterpret_cast<INT_PTR>(s->background);
    case WM_CTLCOLORBTN:case WM_CTLCOLORSTATIC:{
        const auto id=GetDlgCtrlID(reinterpret_cast<HWND>(lp));const auto dc=reinterpret_cast<HDC>(wp);
        SetBkColor(dc,palette::canvas);
        SetTextColor(dc,id>=IDC_MIX_PERCENT&&id<IDC_MIX_PERCENT+MIX_ROWS?palette::primary:
            id>=IDC_MIX_NAME&&id<IDC_MIX_NAME+MIX_ROWS?palette::ink:palette::muted);
        return reinterpret_cast<INT_PTR>(s->background);
    }
    case WM_CLOSE:DestroyWindow(dlg);return TRUE;
    case WM_DESTROY:KillTimer(dlg,1);return TRUE;
    case WM_NCDESTROY:
        SetWindowLongPtrW(dlg,DWLP_USER,0);
        if(mixer_window==dlg)mixer_window=nullptr;
        delete s;
        return FALSE;
    }
    return FALSE;
}
}
void mixer_theme_changed(){
    if(!mixer_window)return;
    if(auto* s=reinterpret_cast<Mixer*>(GetWindowLongPtrW(mixer_window,DWLP_USER))){
        if(const auto next=CreateSolidBrush(palette::canvas)){if(s->background)DeleteObject(s->background);s->background=next;}
    }
    BOOL dark=TRUE;DwmSetWindowAttribute(mixer_window,20,&dark,sizeof(dark));
    RedrawWindow(mixer_window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}
bool mixer_message(MSG& msg){
    return mixer_window&&(msg.hwnd==mixer_window||IsChild(mixer_window,msg.hwnd))&&
        IsDialogMessageW(mixer_window,&msg);
}
void show_app_mixer(HWND owner,bool monitor_sessions){
    if(mixer_window){
        ShowWindow(mixer_window,SW_RESTORE);
        SetForegroundWindow(mixer_window);
        return;
    }
    const auto dlg=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_APP_MIXER),
        owner,mixer_proc,static_cast<LPARAM>(monitor_sessions));
    if(dlg&&dlg==mixer_window)ShowWindow(dlg,SW_SHOW);
    else MessageBoxW(owner,L"No se pudo abrir el mezclador.",L"LJ-EQ Studio",MB_OK|MB_ICONWARNING);
}
}
