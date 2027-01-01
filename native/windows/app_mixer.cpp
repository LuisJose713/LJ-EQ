#include "app_mixer.hpp"
#include "design_gfx.hpp"
#include <mmdeviceapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windowsx.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <propsys.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cwctype>
#include <map>
#include <memory>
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
// Owns every Core Audio object. Closing the panel releases all of them.
struct Worker {
    std::mutex lock;
    std::condition_variable signal;
    std::vector<Change> pending;
    Snapshot latest;
    bool ready=false,closing=false;
    unsigned peak_revision=0;
    std::vector<int> peaks;
    std::jthread thread;
    ~Worker(){
        {std::lock_guard guard(lock);closing=true;}
        signal.notify_one();
        if(thread.joinable())thread.join();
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
                signal.wait_until(guard,std::min(next,sample),[&]{return closing||!pending.empty();});
                if(closing&&pending.empty())return;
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

// ---- The panel, in design units ----------------------------------------------
using ljeq::design::Rect;
inline constexpr double panel_width=344,shadow_margin=44,inset=16,header_height=44,
    row_height=64,footer_height=42,empty_height=72;
inline constexpr unsigned most_rows=6;
inline constexpr wchar_t panel_class[]=L"LJEQMixerPanel";
inline constexpr UINT_PTR refresh_timer=1;
enum class Part { outside,body,slider,mute,windows_link };
struct Hit { Part part=Part::outside;int row=-1; };

// One panel per editor thread.
thread_local HWND mixer_window=nullptr;

struct Panel {
    HWND window=nullptr,owner=nullptr,button=nullptr;
    POINT anchor{};
    double scale=1;
    bool live=false,scanned=false,failed=false,partial=false;
    Snapshot visible;
    std::vector<int> peaks;
    unsigned first=0,fit=most_rows;
    int hot=-1,focus=-1,drag=-1;
    Part hot_part=Part::outside;
    int width=0,height=0;       // window pixels, shadow margin included
    gfx::Gfx& g=gfx::shared();
    gfx::Dib surface;
    std::map<std::wstring,HICON> icons;
    Worker worker;
    ~Panel(){for(auto& [path,icon]:icons)if(icon)DestroyIcon(icon);}

    unsigned count()const{return static_cast<unsigned>(visible.rows.size());}
    unsigned shown()const{return std::min(count(),fit);}
    double list_height()const{return count()?shown()*row_height:empty_height;}
    double box_height()const{return header_height+list_height()+footer_height;}
    Rect box()const{return {shadow_margin,shadow_margin,panel_width,box_height()};}
    Rect row_rect(unsigned row)const{
        const auto b=box();
        return {b.x+8,b.y+header_height+(double(row)-first)*row_height,b.w-16,row_height};
    }
    bool in_view(unsigned row)const{return row>=first&&row<first+shown()&&row<count();}
    Rect track(unsigned row)const{
        const auto r=row_rect(row);
        return {r.x+48,r.y+40,r.w-48-8-38,4};
    }
    Rect mute_box(unsigned row)const{
        const auto r=row_rect(row);
        return {r.right()-8-28,r.y+28,28,28};
    }
    Rect link_box()const{const auto b=box();return {b.x+inset-6,b.bottom()-footer_height+7,170,28};}
    RECT pixels(const Rect& r)const{
        return {LONG(std::floor(r.x*scale)),LONG(std::floor(r.y*scale)),
                LONG(std::ceil(r.right()*scale)),LONG(std::ceil(r.bottom()*scale))};
    }
    Hit hit(POINT client)const{
        const double x=client.x/scale,y=client.y/scale;
        const auto b=box();
        const auto inside=[&](const Rect& r){return x>=r.x&&x<r.right()&&y>=r.y&&y<r.bottom();};
        if(!inside(b))return {};
        if(inside(link_box()))return {Part::windows_link,-1};
        for(unsigned i=first;i<first+shown()&&i<count();++i){
            if(!inside(row_rect(i)))continue;
            if(inside(mute_box(i)))return {Part::mute,int(i)};
            const auto t=track(i);
            if(inside({t.x-9,t.y-11,t.w+18,26}))return {Part::slider,int(i)};
            return {Part::body,int(i)};
        }
        return {Part::body,-1};
    }
    void keep_in_view(){
        const unsigned total=count();
        if(first+shown()>total)first=total-shown();
        if(focus>=int(total))focus=int(total)-1;
        if(hot>=int(total))hot=-1;
    }
    void reveal(int row){
        if(row<0||!shown())return;
        if(unsigned(row)<first)first=unsigned(row);
        if(unsigned(row)>=first+shown())first=unsigned(row)+1-shown();
    }
    void set_volume(unsigned row,int value){
        if(row>=count())return;
        auto& r=visible.rows[row];
        value=std::clamp(value,0,100);
        if(r.percent==value&&!r.mixed)return;
        r.percent=value;r.mixed=false;
        if(live)worker.send(r,false,value);
        render();
    }
    void toggle_mute(unsigned row){
        if(row>=count())return;
        auto& r=visible.rows[row];
        r.muted=!r.muted;
        if(live)worker.send(r,true,r.muted);
        render();
    }
    void drag_to(LONG x){
        if(drag<0||unsigned(drag)>=count())return;
        const auto t=track(unsigned(drag));
        set_volume(unsigned(drag),int(std::lround((x/scale-t.x)/t.w*100.)));
    }
    // New sessions and levels from the worker.
    void refresh(){
        if(!live)return;
        bool changed=false;
        std::vector<int> levels;
        {
            std::lock_guard guard(worker.lock);
            // Rows must not move under a slider that is being dragged.
            if(worker.ready&&drag<0){
                visible=std::move(worker.latest);worker.ready=false;changed=true;scanned=true;
                failed=visible.failed;partial=visible.partial;
            }
            if(worker.peak_revision==visible.revision)levels=worker.peaks;
        }
        if(changed)keep_in_view();
        if(levels!=peaks){peaks=std::move(levels);changed=true;}
        if(changed)render();
    }
    HICON icon_of(const std::wstring& app,int size){
        if(app.empty()||app[0]==L'@')return nullptr;
        const auto found=icons.find(app);
        if(found!=icons.end())return found->second;
        HICON large=nullptr;
        if(SHDefExtractIconW(app.c_str(),0,0,&large,nullptr,MAKELONG(size,16))!=S_OK)large=nullptr;
        icons.emplace(app,large);
        return large;
    }
    static std::wstring shown_name(const Row& r){
        auto name=r.name;
        if(!name.empty()&&r.app!=L"@system")name[0]=wchar_t(std::towupper(name[0]));
        return name;
    }
    bool several_outputs()const{
        for(const auto& r:visible.rows)if(r.device!=visible.rows.front().device)return true;
        return false;
    }
    void place(){
        MONITORINFO mi{sizeof(mi)};
        GetMonitorInfoW(MonitorFromPoint(anchor,MONITOR_DEFAULTTONEAREST),&mi);
        const double room=(mi.rcWork.bottom-mi.rcWork.top)/scale-header_height-footer_height-8;
        fit=std::clamp(unsigned(std::max(0.,room)/row_height),2u,most_rows);
        keep_in_view();
    }
    void render(){
        place();
        width=int(std::ceil((panel_width+shadow_margin*2)*scale));
        height=int(std::ceil((box_height()+shadow_margin*2)*scale));
        if(!surface.ensure(width,height))return;
        std::fill_n(surface.bits(),size_t(width)*size_t(height),0u);
        const RECT all{0,0,width,height};
        if(!g.begin(surface.dc(),all,scale))return;
        const auto& t=studio_ui::design;
        const auto b=box();
        for(int i=16;i>0;--i){
            const double grow=30.*i/16;
            g.fill_round({b.x-grow*.7,b.y+14-grow*.5,b.w+grow*1.4,b.h+grow},16+grow,t.shadow.alpha(t.shadow_alpha/14.f));
        }
        g.fill_round(b,16,t.pop);
        g.border(b,16,t.ink.alpha(.1f));
        const Rect title{b.x+inset,b.y+13,98,18};
        const Rect summary{title.right()+8,title.y,b.right()-inset-title.right()-8,title.h};
        g.text(L"MEZCLADOR",title,{gfx::Face::sans_bold,11.f,1.98f},t.mut);
        const bool trouble=failed||partial;
        const std::wstring status=failed?L"Revisa el nivel: una app cambi\u00F3":
            partial?L"Una salida no respondi\u00F3":count()?std::to_wstring(count())+L" en uso":L"";
        g.text(status.c_str(),summary,{gfx::Face::mono,11.f,0.f},
               trouble?t.warn:t.mut,gfx::Align::right);

        std::vector<std::pair<Rect,HICON>> images;
        const Rect list{b.x+2,b.y+header_height,b.w-4,list_height()};
        if(!count()){
            const bool searching=live&&!scanned;
            const double top=list.cy()-(searching?10:21);
            g.text(searching?L"Buscando aplicaciones\u2026":L"Ninguna aplicaci\u00F3n est\u00E1 sonando.",
                   {b.x+inset,top,b.w-inset*2,20},{gfx::Face::sans,12.5f,0.f},t.text,gfx::Align::center);
            if(!searching)g.text(L"Reproduce audio y aparecer\u00E1 aqu\u00ED.",
                   {b.x+inset,top+24,b.w-inset*2,18},{gfx::Face::sans,11.5f,0.f},t.mut,gfx::Align::center);
        }
        g.clip(list);
        const bool outputs=count()&&several_outputs();
        for(unsigned i=first;i<first+shown()&&i<count();++i){
            const auto& row=visible.rows[i];
            const auto r=row_rect(i);
            if(int(i)==hot||int(i)==drag)g.fill_round(r,12,t.ink.alpha(.045f));
            if(int(i)==focus)g.border(r,12,t.acc.alpha(.5f));
            const Rect face{r.x+8,r.cy()-15,30,30};
            const auto name=shown_name(row);
            if(const auto image=icon_of(row.app,int(std::lround(face.w*scale))))images.emplace_back(face,image);
            else{
                g.circle(face.cx(),face.cy(),15,t.acc.alpha(.16f));
                if(row.app==L"@system")g.icon("M4 8v4h3l4 3V5L7 8H4z M13.5 7.5c1.5 1.5 1.5 3.5 0 5",
                                              face.x+5,face.y+5,1,t.acc,1.6);
                else g.text(name.substr(0,1).c_str(),face,{gfx::Face::sans_bold,13.f,0.f},t.acc,gfx::Align::center);
            }
            const Rect volume{r.right()-8-56,r.y+8,56,18};
            const Rect line{r.x+48,volume.y,volume.x-(r.x+48)-8,volume.h};
            const gfx::Font bold{gfx::Face::sans_bold,12.5f,0.f},caption{gfx::Face::sans,11.f,0.f};
            g.text(name.c_str(),line,bold,t.text);
            if(outputs){
                const double used=g.measure(name.c_str(),bold)+8;
                if(line.w-used>40)g.text(row.output.c_str(),{line.x+used,line.y,line.w-used,line.h},caption,t.mut);
            }
            const std::wstring level=row.mixed?L"Varios":std::to_wstring(row.percent)+L" %";
            g.text(level.c_str(),volume,{gfx::Face::mono,12.f,0.f},
                   row.muted?t.off:t.text,gfx::Align::right);
            const auto bar=track(i);
            const double at=bar.w*row.percent/100.;
            const auto colour=row.muted?t.off:t.acc;
            g.fill_round(bar,2,t.ink.alpha(.1f));
            if(at>0)g.fill_round({bar.x,bar.y,at,bar.h},2,colour);
            g.circle(bar.x+at,bar.cy(),7,colour);
            if(int(i)==drag||(int(i)==hot&&hot_part==Part::slider))g.ring(bar.x+at,bar.cy(),10,colour.alpha(.35f),2.);
            // Signal of this application right now.
            const int lit=i<peaks.size()?peaks[i]:-1;
            if(lit>0&&!row.muted)g.fill_round({bar.x,bar.y+11,bar.w*std::min(lit,40)/40.,2},1,
                                             (lit>=38?t.bad:lit>=34?t.warn:t.good).alpha(.85f));
            const auto m=mute_box(i);
            const bool over=int(i)==hot&&hot_part==Part::mute;
            if(row.muted)g.fill_round(m,9,t.warn.alpha(.14f));
            else if(over)g.fill_round(m,9,t.ink.alpha(.08f));
            g.border(m,9,row.muted?t.warn.alpha(.7f):t.ink.alpha(.1f));
            g.icon(row.muted?"M3 8v4h3l4 3V5L6 8H3z M13 8l4 4 M17 8l-4 4":
                             "M3 8v4h3l4 3V5L6 8H3z M13 7.5c1.5 1.5 1.5 3.5 0 5 M15.5 5.5c2.5 2.5 2.5 6.5 0 9",
                   m.x+4,m.y+4,1,row.muted?t.warn:t.text,1.5);
        }
        g.unclip();
        if(count()>shown()){
            const double span=list.h-8,size=std::max(24.,span*shown()/count());
            const double top=list.y+4+(span-size)*first/double(count()-shown());
            g.fill_round({b.right()-6,top,3,size},1.5,t.ink.alpha(.2f));
        }
        g.hline(b.x+inset,b.right()-inset,b.bottom()-footer_height,t.ink.alpha(.1f));
        const auto link=link_box();
        if(hot_part==Part::windows_link)g.fill_round(link,8,t.ink.alpha(.06f));
        g.text(L"Salidas de Windows\u2026",{link.x+6,link.y,link.w-12,link.h},{gfx::Face::sans,11.5f,0.f},t.acc);
        g.end();
        // Application icons are drawn over the finished, opaque panel.
        const int saved=SaveDC(surface.dc());
        const RECT view=pixels(list);
        IntersectClipRect(surface.dc(),view.left,view.top,view.right,view.bottom);
        for(const auto& [r,image]:images){
            const RECT at=pixels(r);
            DrawIconEx(surface.dc(),at.left,at.top,image,at.right-at.left,at.bottom-at.top,0,nullptr,DI_NORMAL);
        }
        RestoreDC(surface.dc(),saved);
        GdiFlush();
        for(const auto& [r,image]:images){
            const RECT at=pixels(r);
            for(LONG y=std::max({at.top,view.top,0L});y<std::min({at.bottom,view.bottom,LONG(height)});++y)
                for(LONG x=std::max(at.left,0L);x<std::min(at.right,LONG(width));++x)
                    surface.bits()[size_t(y)*size_t(width)+size_t(x)]|=0xFF000000u;
        }
        // Keep the whole panel on the monitor of its button.
        MONITORINFO mi{sizeof(mi)};
        GetMonitorInfoW(MonitorFromPoint(anchor,MONITOR_DEFAULTTONEAREST),&mi);
        const int edge=int(std::ceil(shadow_margin*scale)),box_w=int(std::ceil(panel_width*scale)),
            box_h=int(std::ceil(box_height()*scale));
        const int x=std::clamp<int>(anchor.x,mi.rcWork.left,std::max<int>(mi.rcWork.left,mi.rcWork.right-box_w));
        const int y=std::clamp<int>(anchor.y,mi.rcWork.top,std::max<int>(mi.rcWork.top,mi.rcWork.bottom-box_h));
        POINT position{x-edge,y-edge},origin{0,0};SIZE size{width,height};
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        UpdateLayeredWindow(window,nullptr,&position,&size,surface.dc(),&origin,0,&blend,ULW_ALPHA);
    }
    void open_windows_mixer(){
        if(reinterpret_cast<INT_PTR>(ShellExecuteW(window,L"open",L"ms-settings:apps-volume",nullptr,nullptr,SW_SHOWNORMAL))<=32)
            MessageBoxW(owner,L"Abre Configuraci\u00F3n > Sistema > Sonido > Mezclador de volumen para elegir la salida de cada aplicaci\u00F3n.",
                        L"Salidas de Windows",MB_OK|MB_ICONINFORMATION);
    }
    void key(WPARAM code){
        const int total=int(count());
        const int step=(GetKeyState(VK_SHIFT)&0x8000)?10:2;
        if(code==VK_ESCAPE){DestroyWindow(window);return;}
        if(!total)return;
        if(code==VK_DOWN||code==VK_UP||code==VK_TAB){
            const bool back=code==VK_UP||(code==VK_TAB&&(GetKeyState(VK_SHIFT)&0x8000));
            focus=focus<0?0:(focus+(back?total-1:1))%total;
            reveal(focus);render();return;
        }
        if(focus<0||focus>=total)return;
        const int now=visible.rows[focus].percent;
        if(code==VK_LEFT)set_volume(focus,now-step);
        else if(code==VK_RIGHT)set_volume(focus,now+step);
        else if(code==VK_NEXT)set_volume(focus,now-10);
        else if(code==VK_PRIOR)set_volume(focus,now+10);
        else if(code==VK_HOME)set_volume(focus,0);
        else if(code==VK_END)set_volume(focus,100);
        else if(code=='M'||code==VK_SPACE)toggle_mute(focus);
    }
};

LRESULT CALLBACK panel_proc(HWND window,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_NCCREATE){
        SetWindowLongPtrW(window,GWLP_USERDATA,
            reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
        return DefWindowProcW(window,msg,wp,lp);
    }
    auto* p=reinterpret_cast<Panel*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(!p)return DefWindowProcW(window,msg,wp,lp);
    const POINT at{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    switch(msg){
    case WM_TIMER:if(wp==refresh_timer)p->refresh();return 0;
    case WM_ACTIVATE:
        if(LOWORD(wp)==WA_INACTIVE){
            // Its own button toggles it: do not close it first and reopen.
            POINT cursor{};RECT r{};
            if(p->button&&GetCursorPos(&cursor)&&GetWindowRect(p->button,&r)&&PtInRect(&r,cursor))return 0;
            PostMessageW(window,WM_CLOSE,0,0);
        }
        return 0;
    case WM_MOUSEMOVE:{
        if(p->drag>=0){p->drag_to(at.x);return 0;}
        const auto h=p->hit(at);
        if(h.row!=p->hot||h.part!=p->hot_part){p->hot=h.row;p->hot_part=h.part;p->render();}
        TRACKMOUSEEVENT leave{sizeof(leave),TME_LEAVE,window,0};TrackMouseEvent(&leave);
        return 0;
    }
    case WM_MOUSELEAVE:
        if(p->drag<0&&(p->hot>=0||p->hot_part!=Part::outside)){p->hot=-1;p->hot_part=Part::outside;p->render();}
        return 0;
    case WM_LBUTTONDOWN:case WM_LBUTTONDBLCLK:{
        const auto h=p->hit(at);
        if(h.part==Part::outside){DestroyWindow(window);return 0;}
        if(h.part==Part::slider){p->focus=-1;p->drag=h.row;SetCapture(window);p->drag_to(at.x);p->render();}
        else if(h.part==Part::mute){p->focus=-1;p->toggle_mute(unsigned(h.row));}
        else if(h.part==Part::windows_link)p->open_windows_mixer();
        return 0;
    }
    case WM_LBUTTONUP:
        if(p->drag>=0){p->drag_to(at.x);p->drag=-1;if(GetCapture()==window)ReleaseCapture();p->render();}
        return 0;
    case WM_CAPTURECHANGED:if(p->drag>=0){p->drag=-1;p->render();}return 0;
    case WM_MOUSEWHEEL:{
        POINT client=at;ScreenToClient(window,&client);
        const auto h=p->hit(client);
        const int notches=GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA;
        // Over a slider the wheel changes its volume; elsewhere it scrolls.
        if(h.row>=0&&(h.part==Part::slider||p->count()<=p->shown()))
            p->set_volume(unsigned(h.row),p->visible.rows[h.row].percent+notches*2);
        else if(p->count()>p->shown()){
            const int next=std::clamp(int(p->first)-notches,0,int(p->count()-p->shown()));
            if(next!=int(p->first)){p->first=unsigned(next);p->render();}
        }
        return 0;
    }
    case WM_KEYDOWN:p->key(wp);return 0;
    case WM_CLOSE:DestroyWindow(window);return 0;
    case WM_NCDESTROY:{
        KillTimer(window,refresh_timer);
        SetWindowLongPtrW(window,GWLP_USERDATA,0);
        if(mixer_window==window)mixer_window=nullptr;
        const HWND owner=p->owner;
        delete p;
        if(IsWindow(owner))InvalidateRect(owner,nullptr,FALSE);
        return 0;
    }
    }
    return DefWindowProcW(window,msg,wp,lp);
}
bool register_panel(){
    static const bool done=[]{
        WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.style=CS_DBLCLKS;wc.lpfnWndProc=panel_proc;
        wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        wc.lpszClassName=panel_class;
        return RegisterClassExW(&wc)!=0;
    }();
    return done;
}
Panel* current(){
    return mixer_window?reinterpret_cast<Panel*>(GetWindowLongPtrW(mixer_window,GWLP_USERDATA)):nullptr;
}
}
HWND app_mixer_window(){return mixer_window;}
void close_app_mixer(){if(mixer_window)DestroyWindow(mixer_window);}
void mixer_theme_changed(){if(auto* p=current())p->render();}
void mixer_show_rows(std::vector<ljeq::mixer::Row> rows){
    if(auto* p=current();p&&!p->live){
        p->visible.rows=std::move(rows);p->scanned=true;p->keep_in_view();p->render();
    }
}
std::vector<ljeq::mixer::Row> mixer_rows(){
    if(const auto* p=current())return p->visible.rows;
    return {};
}
RECT mixer_control_rect(unsigned row,bool mute){
    const auto* p=current();
    if(!p||!p->in_view(row))return {};
    return p->pixels(mute?p->mute_box(row):p->track(row));
}
void toggle_app_mixer(HWND owner,bool monitor_sessions,POINT anchor,double scale,HWND button){
    if(mixer_window){close_app_mixer();return;}
    std::unique_ptr<Panel> panel(new(std::nothrow) Panel());
    if(!panel||!register_panel()||!panel->g.initialize())return;
    panel->owner=owner;panel->button=button;panel->anchor=anchor;
    panel->scale=scale>0?scale:1;panel->live=monitor_sessions;
    const auto raw=panel.get();
    const auto window=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW,panel_class,L"Mezclador",WS_POPUP,
        anchor.x,anchor.y,1,1,owner,nullptr,GetModuleHandleW(nullptr),raw);
    if(!window)return;
    panel.release(); // WM_NCDESTROY owns it from here.
    raw->window=window;mixer_window=window;
    raw->render();
    ShowWindow(window,SW_SHOW);
    SetForegroundWindow(window);
    SetFocus(window);
    if(monitor_sessions){
        SetTimer(window,refresh_timer,60,nullptr);
        try{
            raw->worker.thread=std::jthread([raw]{
                try{raw->worker.run();}catch(...){
                    std::lock_guard guard(raw->worker.lock);raw->worker.latest={{},true,true};raw->worker.ready=true;
                }
            });
        }catch(...){close_app_mixer();return;}
    }
    InvalidateRect(owner,nullptr,FALSE);
}
}
