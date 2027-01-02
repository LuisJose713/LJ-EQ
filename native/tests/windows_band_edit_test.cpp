#include "../windows/editor_window.hpp"
#include "../windows/tone_dialog.hpp"
#include "../windows/studio_tray.hpp"
#include "../windows/child_layout.hpp"
#include "../windows/studio_theme.hpp"
#include "../windows/profile_dialog.hpp"
#include "../windows/dynamic_dialog.hpp"
#include "../windows/hifi_workspace_window.hpp"
#include "../windows/app_mixer.hpp"
#include "../windows/frame_clock.hpp"
#include <initializer_list>
#ifdef LJEQ_NATIVE_PREFLIGHT
#include "../windows/native_advanced_dialog.hpp"
#endif
#include <ljeq/design_layout.hpp>
#include <ljeq/dpi_geometry.hpp>
#include <ljeq/graph_geometry.hpp>
#include <ljeq/menu_layout.hpp>
#include <ljeq/music_presets.hpp>
#include <ljeq/precision_dial.hpp>
#include <commctrl.h>
#include <shellapi.h>
#include <ljeq/studio_layout.hpp>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace {
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
HMENU app_menu(HWND window){return static_cast<HMENU>(GetPropW(window,L"LJEQ.Menu"));}
#ifdef LJEQ_NATIVE_PREFLIGHT
void check_native_draft(const std::filesystem::path& session){
    using namespace studio_ui;
    using namespace studio_ui::native_advanced_detail;
    constexpr std::u16string_view id=u"test render endpoint";
    constexpr std::u16string_view foreign=u"other render endpoint";
    const auto path=draft_path(session,id);
    struct Cleanup{std::filesystem::path p;~Cleanup(){DeleteFileW(p.c_str());}} cleanup{path};
    ljeq::windows::AdvancedProfile p{},loaded{};
    std::string original;
    const auto current=[](){return true;};
    check(!path.empty()&&load_draft(path,id,48000,loaded,&original)&&original.empty(),"missing advanced draft");
    p.peak_guard=true;p.ceiling=-2;
    check(commit_native_draft(path,id,48000,p,original,[](){return false;})==NativeDraftResult::changed,"changed endpoint refuses new draft");
    check(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES,"stale endpoint creates no draft");
    check(commit_native_draft(path,id,48000,p,original,current)==NativeDraftResult::saved,"save verified advanced draft");
    std::string stored;
    check(load_draft(path,id,48000,loaded,&stored)&&loaded.peak_guard&&loaded.ceiling==-2&&!stored.empty(),"read advanced draft");
    check(!load_draft(path,foreign,48000,loaded),"reject foreign advanced draft");
    p.ceiling=-4;
    check(commit_native_draft(path,id,48000,p,original,current)==NativeDraftResult::changed,"reject stale missing-file snapshot");
    check(commit_native_draft(path,id,48000,p,stored,current)==NativeDraftResult::saved,"commit current advanced draft");
    std::string latest;
    check(load_draft(path,id,48000,loaded,&latest)&&loaded.ceiling==-4&&latest!=stored,"new advanced settings verified");
    check(commit_native_draft(path,id,48000,p,stored,current)==NativeDraftResult::changed,"reject stale existing-file snapshot");
    check(save_profile(path,"damaged")&&commit_native_draft(path,id,48000,p,latest,current)==NativeDraftResult::failed,"reject damaged draft");
    std::string raw;
    check(read_profile_bytes(path,raw)&&raw=="damaged","preserve damaged draft for recovery");
}
#endif
// The response area the editor draws and hit-tests, in client pixels.
struct View {
    bool compact=false;
    double scale=1;
    ljeq::design::Rect area{};
    ljeq::design::Layout layout{};
    ljeq::GraphGeometry graph{};
    LPARAM point(double frequency,double db)const{
        return MAKELPARAM(std::lround(graph.x(frequency)*scale),std::lround(graph.y(db)*scale));
    }
};
View view_of(HWND window){
    const ljeq::DpiGeometry d{GetDpiForWindow(window)};
    RECT client{};GetClientRect(window,&client);
    const ljeq::StudioLayout kept{d.extent(client.right),d.extent(client.bottom)};
    View v;
    v.compact=kept.compact();
    v.scale=v.compact?d.dpi/96.:ljeq::design::scale_for(client.right,client.bottom);
    ljeq::design::Layout l;
    l.W=client.right/v.scale;l.H=client.bottom/v.scale;
    l.compact=v.compact;l.curve_only=kept.minimal();
    l.waterfall=studio_ui::current_theme!=studio_ui::Theme::consola;
    v.layout=l;
    v.area=l.graph();
    v.graph={v.area.x,v.area.y,v.area.right(),v.area.bottom()};
    return v; // ljeq::GraphGeometry starts at the full +/-36 dB range
}
bool exercised=false;
// La prueba necesita la consola completa incluso en escritorios virtuales
// pequeños. Ampliar solo el máximo de la ventana de prueba, sin simular controles.
LRESULT CALLBACK allow_console_size(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
    const auto result=DefSubclassProc(h,msg,wp,lp);
    if(msg==WM_GETMINMAXINFO){
        auto& limit=reinterpret_cast<MINMAXINFO*>(lp)->ptMaxTrackSize;
        const ljeq::DpiGeometry d{GetDpiForWindow(h)};
        limit.x=std::max<LONG>(limit.x,d.px(1500));
        limit.y=std::max<LONG>(limit.y,d.px(1000));
    }
    return result;
}
double dragged_gain=0,dragged_hz=0;
BOOL CALLBACK find_editor(HWND hwnd,LPARAM data){
    wchar_t cls[64]{};
    GetClassNameW(hwnd,cls,64);
    if(std::wstring_view(cls)!=L"LJEQEditorPreview")return TRUE;
    *reinterpret_cast<HWND*>(data)=hwnd;
    return FALSE;
}
std::wstring value(HWND field){
    wchar_t text[128]{};
    GetWindowTextW(field,text,128);
    return text;
}
void select(HWND hwnd,int id,int index){
    auto control=GetDlgItem(hwnd,id);
    check(SendMessageW(control,CB_SETCURSEL,index,0)==index,"combo selection");
    SendMessageW(hwnd,WM_COMMAND,MAKEWPARAM(id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(control));
}
LRESULT CALLBACK count_child_moves(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
    if(msg==WM_WINDOWPOSCHANGING)++*reinterpret_cast<unsigned*>(data);
    return DefSubclassProc(h,msg,wp,lp);
}
// CI desktops may have no Explorer. Exercise both Shell outcomes against
// a real window, including Explorer recreation and keyboard activation.
struct IconCalls {
    UINT adds=0,versions=0,deletes=0,callback=0,id=0;
    bool available=true,modern=true;
} icons;
BOOL WINAPI fake_notify(DWORD op,PNOTIFYICONDATAW d){
    if(op==NIM_ADD){
        ++icons.adds;icons.callback=d->uCallbackMessage;icons.id=d->uID;
        return icons.available&&d->hIcon&&d->szTip[0]&&d->hWnd;
    }
    if(op==NIM_SETVERSION){
        ++icons.versions;return icons.modern&&d->uVersion==NOTIFYICON_VERSION_4;
    }
    if(op==NIM_DELETE)++icons.deletes;
    return TRUE;
}
void check_tray(){
    // Ask the shell to resolve the same explicit icon location as a Windows shortcut.
    wchar_t module[32768]{};
    HICON large_icon{},small_icon{};
    const auto length=GetModuleFileNameW(nullptr,module,static_cast<DWORD>(std::size(module)));
    const bool extracted=length&&length<std::size(module)&&
        ExtractIconExW(module,-IDI_STUDIO_LOGO,&large_icon,&small_icon,1)>0&&large_icon&&small_icon;
    if(large_icon)DestroyIcon(large_icon);
    if(small_icon)DestroyIcon(small_icon);
    check(extracted,"Studio shortcut resolves both shell icons by resource ID");
    for(const int size:{16,20,24,28,32,40,48,64,96,128,256}){
        const auto icon=reinterpret_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),
            MAKEINTRESOURCEW(IDI_STUDIO_LOGO),IMAGE_ICON,size,size,LR_DEFAULTCOLOR));
        ICONINFO info{};BITMAP pixels{};
        const bool loaded=icon&&GetIconInfo(icon,&info)&&info.hbmColor&&
            GetObjectW(info.hbmColor,sizeof(pixels),&pixels)&&pixels.bmWidth==size&&pixels.bmHeight==size;
        if(info.hbmMask)DeleteObject(info.hbmMask);
        if(info.hbmColor)DeleteObject(info.hbmColor);
        if(icon)DestroyIcon(icon);
        check(loaded,"Studio icon loads for tray, taskbar and large Explorer views");
    }
    const auto host=CreateWindowExW(0,L"STATIC",L"Studio tray test",WS_OVERLAPPEDWINDOW,
        0,0,400,260,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    check(host!=nullptr,"tray host");
    struct Cleanup { HWND h;~Cleanup(){DestroyWindow(h);} } cleanup{host};
    ShowWindow(host,SW_SHOWNA);
    studio_ui::StudioTray tray(fake_notify);
    tray.minimize(host);tray.minimize(host);
    check(IsWindow(host)&&!IsWindowVisible(host)&&icons.adds==1&&icons.versions==1,"one notification icon");
    const auto restart=RegisterWindowMessageW(L"TaskbarCreated");
    check(tray.handle(host,restart,0,0)&&icons.adds==2&&icons.versions==2,"recreate icon after Explorer restart");
    tray.handle(host,icons.callback,0,MAKELPARAM(NIN_KEYSELECT,icons.id+1));
    check(!IsWindowVisible(host),"unrelated notification ignored");
    tray.handle(host,icons.callback,0,MAKELPARAM(NIN_KEYSELECT,icons.id));
    check(IsWindowVisible(host)&&!IsIconic(host)&&icons.deletes==1,"keyboard restores editor");
    icons.modern=false;tray.minimize(host);
    tray.handle(host,icons.callback,icons.id,WM_LBUTTONUP);
    check(IsWindowVisible(host)&&!IsIconic(host)&&icons.deletes==2,"legacy click restores editor");
    tray.minimize(host);icons.available=false;
    tray.handle(host,restart,0,0);
    check(IsWindowVisible(host)&&IsIconic(host),"shell restart fallback keeps taskbar access");
    tray.restore(host);tray.minimize(host);
    check(IsWindowVisible(host)&&IsIconic(host),"missing shell never strands a hidden window");
    tray.remove(host);
    check(icons.deletes==2,"no stale icon after shell failure");
}
void check_child_layout(HWND parent){
    const auto child=CreateWindowExW(0,L"STATIC",L"",WS_CHILD,0,0,1,1,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
    check(child!=nullptr,"create isolated child layout fixture");
    unsigned moves=0;
    struct Cleanup{HWND h;~Cleanup(){DestroyWindow(h);}} cleanup{child};
    check(SetWindowSubclass(child,count_child_moves,1,reinterpret_cast<DWORD_PTR>(&moves))!=FALSE,"observe child window moves");
    check(studio_ui::place_child_pixels(child,12,18,70,22),"initial placement");
    RECT r{};check(GetWindowRect(child,&r)!=FALSE&&r.right-r.left==70&&r.bottom-r.top==22,"initial geometry");
    POINT pos{r.left,r.top};
    check(ScreenToClient(parent,&pos)!=FALSE&&pos.x==12&&pos.y==18,"initial position");
    const auto before=moves;
    check(studio_ui::place_child_pixels(child,12,18,70,22)&&moves==before,"same geometry avoids redundant move");
    check(studio_ui::place_child_pixels(child,12,18,83,22)&&moves>before,"real resize still moves child");
    check(GetWindowRect(child,&r)!=FALSE&&r.right-r.left==83,"resized geometry");
    const auto sibling=CreateWindowExW(0,L"STATIC",L"",WS_CHILD,0,0,1,1,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
    check(sibling!=nullptr,"second layout fixture");
    Cleanup sibling_cleanup{sibling};
    const auto initial=moves;
    studio_ui::ChildLayoutBatch batch;
    batch.add(child,33,12,88,24);
    batch.add(sibling,9,16,18,20);
    check(moves==initial&&studio_ui::child_at_pixels(child,12,18,83,22,false),"no intermediate child move");
    batch.apply();
    check(moves>initial&&studio_ui::child_at_pixels(child,33,12,88,24,false)&&
          studio_ui::child_at_pixels(sibling,9,16,18,20,false),"both siblings land together");
    const auto after=moves;
    batch.add(child,33,12,88,24);batch.apply();
    check(moves==after,"batch skips unchanged geometry");
    // Reveal and placement arrive as one change, regardless of call order.
    batch.visible(child,true);batch.add(child,40,20,72,23);
    batch.add(sibling,16,12,20,15);batch.visible(sibling,true);
    check(!IsWindowVisible(child)&&!IsWindowVisible(sibling)&&moves==after,
          "no old rectangle appears before the frame is ready");
    batch.apply();
    check(IsWindowVisible(child)&&IsWindowVisible(sibling)&&
          studio_ui::child_at_pixels(child,40,20,72,23,false)&&
          studio_ui::child_at_pixels(sibling,16,12,20,15,false),"show at final geometry");
    const auto shown=moves;
    batch.visible(child,false);batch.visible(child,true);batch.apply();
    check(moves==shown&&IsWindowVisible(child),"cancelled visibility transition does not flash");
    batch.visible(child,false);batch.visible(sibling,false);batch.apply();
    check(!IsWindowVisible(child)&&!IsWindowVisible(sibling)&&
          studio_ui::child_at_pixels(child,40,20,72,23,false),"hiding preserves geometry");
    RemoveWindowSubclass(child,count_child_moves,1);
}
LRESULT CALLBACK count_child_shows(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
    if(msg==WM_SHOWWINDOW&&wp)++*reinterpret_cast<unsigned*>(data);
    return DefSubclassProc(h,msg,wp,lp);
}
void check_hidden_layout(HWND parent,HWND hidden){
    check(hidden&&!(GetWindowLongPtrW(hidden,GWL_STYLE)&WS_VISIBLE),"fixture starts hidden");
    unsigned shows=0;
    check(SetWindowSubclass(hidden,count_child_shows,1,reinterpret_cast<DWORD_PTR>(&shows))!=FALSE,"observe hidden control");
    RECT r{};GetClientRect(parent,&r);
    for(unsigned i=0;i<3;++i)SendMessageW(parent,WM_SIZE,SIZE_RESTORED,MAKELPARAM(r.right,r.bottom));
    RemoveWindowSubclass(hidden,count_child_shows,1);
    check(!shows&&!(GetWindowLongPtrW(hidden,GWL_STYLE)&WS_VISIBLE),"repeated layout never exposes hidden control");
}
// Check the actual child controls without capturing the desktop.
void check_resize_background(HWND window,std::initializer_list<int> ids={6490,6491,6492,126}){
    for(int id:ids){
        auto h=GetDlgItem(window,id);
        RECT r{};
        check(h&&IsWindowVisible(h)&&GetClientRect(h,&r)&&r.right>1&&r.bottom>1,"visible resize control");
        auto screen=GetDC(h);
        auto dc=CreateCompatibleDC(screen);
        auto bitmap=CreateCompatibleBitmap(screen,r.right,r.bottom);
        check(screen&&dc&&bitmap,"resize paint surface");
        auto old=SelectObject(dc,bitmap);
        PatBlt(dc,0,0,r.right,r.bottom,BLACKNESS);
        const auto handled=SendMessageW(h,WM_ERASEBKGND,reinterpret_cast<WPARAM>(dc),0);
        const auto pixel=GetPixel(dc,r.right/2,r.bottom/2);
        // Exercise the actual Studio prepaint handler on a white bitmap. The
        // three dial surfaces and preamp must all cover their full rectangle.
        bool covered=true;
        if(GetDlgItem(window,6490)){
            PatBlt(dc,0,0,r.right,r.bottom,WHITENESS);
            NMCUSTOMDRAW draw{};
            draw.hdr={h,static_cast<UINT_PTR>(id),NM_CUSTOMDRAW};
            draw.dwDrawStage=CDDS_PREPAINT;draw.hdc=dc;draw.rc=r;
            covered=SendMessageW(window,WM_NOTIFY,id,reinterpret_cast<LPARAM>(&draw))==CDRF_SKIPDEFAULT;
            for(LONG y:{0L,r.bottom/2,r.bottom-1})for(LONG x:{0L,r.right/2,r.right-1}){
                const auto color=GetPixel(dc,x,y);
                covered=covered&&color!=CLR_INVALID&&color!=RGB(255,255,255);
            }
        }
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(h,screen);
        check(handled&&pixel==RGB(0,0,0),"resize preserves the existing trackbar frame");
        check(covered,"trackbar repaints the white surface during live resize");
    }
}
enum class FieldUpdate { full, clean, partial };
// The print target is independent of the window's pending screen repaint.
// Compare the actual regions, including when a wide layout clips a child.
void check_resize_fields(HWND window,FieldUpdate update){
    bool saw_pending=false;
    for(int id:{100,113,103,104,105,106,108}){
        auto h=GetDlgItem(window,id);
        check(h!=nullptr,"resize field exists");
        // Q or slope, one at a time; the design paints count and profile itself.
        if((id==100||id==105||id==106||id==113)&&!IsWindowVisible(h))continue;
        if(GetFocus()==h&&id!=100&&id!=113)continue;
        RECT r{};
        check(IsWindowVisible(h)&&GetClientRect(h,&r)&&r.right>2&&r.bottom>2,"resize field bounds");
        const auto before=value(h);
        auto screen=GetDC(h);
        auto dc=CreateCompatibleDC(screen);
        auto bitmap=CreateCompatibleBitmap(screen,r.right,r.bottom);
        check(screen&&dc&&bitmap,"field paint surface");
        auto old=SelectObject(dc,bitmap);
        PatBlt(dc,0,0,r.right,r.bottom,BLACKNESS);
        const auto handled=SendMessageW(h,WM_ERASEBKGND,reinterpret_cast<WPARAM>(dc),0);
        const auto retained=GetPixel(dc,1,1)==RGB(0,0,0);
        PatBlt(dc,0,0,r.right,r.bottom,WHITENESS);
        const bool colors_set=SetTextColor(dc,RGB(1,2,3))!=CLR_INVALID&&SetBkColor(dc,RGB(4,5,6))!=CLR_INVALID;
        const auto text_color=GetTextColor(dc),background=GetBkColor(dc);
        const RECT strip{0,0,2,r.bottom};
        const bool prepared=update==FieldUpdate::clean?ValidateRect(h,nullptr):
            InvalidateRect(h,update==FieldUpdate::partial?&strip:nullptr,FALSE);
        auto pending=CreateRectRgn(0,0,0,0),remaining=CreateRectRgn(0,0,0,0);
        const int initial=pending?GetUpdateRgn(h,pending,FALSE):ERROR;
        SendMessageW(h,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);
        const int final_region=remaining?GetUpdateRgn(h,remaining,FALSE):ERROR;
        const bool same_region=initial!=ERROR&&final_region!=ERROR&&EqualRgn(pending,remaining);
        const bool same_text_color=GetTextColor(dc)==text_color;
        const bool same_background=GetBkColor(dc)==background;
        if(pending)DeleteObject(pending);
        if(remaining)DeleteObject(remaining);
        if(initial==SIMPLEREGION||initial==COMPLEXREGION)saw_pending=true;
        bool covered=true;
        for(LONG y:{0L,r.bottom/2,r.bottom-1})for(LONG x:{0L,r.right/2,r.right-1}){
            const auto pixel=GetPixel(dc,x,y);
            if(pixel==CLR_INVALID||pixel==RGB(255,255,255))covered=false;
        }
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(h,screen);
        const auto check_field=[&](bool ok,const char* reason){
            if(ok)return;
            RECT client{};GetClientRect(window,&client);
            std::cerr<<"[editor] WM_PRINTCLIENT control="<<id<<" dpi="<<GetDpiForWindow(h)
                     <<" editor="<<client.right<<"x"<<client.bottom<<" field="<<r.right<<"x"<<r.bottom
                     <<" update="<<(update==FieldUpdate::full?"full":update==FieldUpdate::partial?"partial":"clean")
                     <<" region="<<initial<<" -> "<<final_region<<'\n';
            throw std::runtime_error(reason);
        };
        check_field(colors_set&&text_color!=CLR_INVALID&&background!=CLR_INVALID,"prepare field paint colors");
        check_field(prepared&&initial!=ERROR&&final_region!=ERROR,"prepare and read field update regions");
        if(update==FieldUpdate::clean)check_field(initial==NULLREGION,"start with a clean field");
        check_field(handled&&retained&&covered,"inspector field keeps the old frame and fully paints the next one");
        check_field(same_text_color,"printing changed the caller's text color");
        check_field(same_background,"printing changed the caller's background color");
        check_field(same_region,"printing changed the pending repaint region");
        check_field(before==value(h),"printing changed the editable field text");
    }
    if(update==FieldUpdate::partial)check(saw_pending,"exercise printing with a pending repaint");
}
void check_panel_bounds(HWND panel){
    RECT client{};
    check((GetWindowLongPtrW(panel,GWL_STYLE)&WS_CLIPCHILDREN)&&GetClientRect(panel,&client),
          "panel clips background around controls");
    std::vector<RECT> bounds;
    for(HWND h=GetWindow(panel,GW_CHILD);h;h=GetWindow(h,GW_HWNDNEXT)){
        if(!(GetWindowLongPtrW(h,GWL_STYLE)&WS_VISIBLE))continue;
        RECT r{};check(GetWindowRect(h,&r)!=FALSE,"read panel child");
        MapWindowPoints(nullptr,panel,reinterpret_cast<POINT*>(&r),2);
        check(!IsRectEmpty(&r)&&r.left>=0&&r.top>=0&&r.right<=client.right&&r.bottom<=client.bottom,
              "visible control inside panel");
        for(const auto& other:bounds){
            RECT overlap{};
            if(IntersectRect(&overlap,&r,&other)){
                std::cerr<<"Overlapping control "<<GetDlgCtrlID(h)<<"\n";
                check(false,"overlapping controls");
            }
        }
        bounds.push_back(r);
    }
    check(!bounds.empty(),"panel has controls");
}
void check_dialog(HWND owner,int resource,DLGPROC proc,void* state){
    if(resource==IDD_PROFILE_PICKER){
        using studio_ui::dialog_fit::placement;
        // The resource already includes DPI scaling. The 24 x 60 frame
        // stays native, even if the client must shrink below 100 percent.
        constexpr RECT window{0,0,1144,960},client{0,0,1120,900},editor{0,0,2160,1350};
        const auto compact=placement({-1366,40,0,768},{-1183,54,-183,754},editor,144,window,client);
        check(compact.zoom==74&&compact.width==853&&compact.height==726&&
              compact.x==-1110&&compact.y==41,"fit dialog above taskbar on negative-coordinate display");
        const auto narrow=placement({20,30,720,1480},{0,0,140,200},editor,144,window,client);
        check(narrow.zoom==60&&narrow.width==696&&narrow.height==600&&
              narrow.x==20&&narrow.y==30,"width-limited dialog stays inside the work area");
        constexpr RECT desktop{0,0,3840,2100};
        const auto native=placement(desktop,desktop,editor,144,window,client);
        const auto enlarged=placement(desktop,desktop,editor,96,window,client);
        check(native.zoom==100&&native.width==1144&&native.height==960&&native.x==1348&&native.y==570&&
              enlarged.zoom==150&&enlarged.width==1704&&enlarged.height==1410,
              "dialog follows the editor without multiplying the native DPI twice");
    }
    const auto panel=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(resource),
                                        owner,proc,reinterpret_cast<LPARAM>(state));
    check(panel!=nullptr,"create Studio dialog");
    struct Cleanup{HWND h;~Cleanup(){DestroyWindow(h);}} cleanup{panel};
    ShowWindow(panel,SW_SHOWNOACTIVATE);
    RedrawWindow(panel,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
    check_panel_bounds(panel);
    const auto bounds=[&](int id){
        RECT r{};check(GetWindowRect(GetDlgItem(panel,id),&r)!=FALSE,"dialog control rectangle");
        return r;
    };
    if(resource==IDD_DYNAMIC){
        const auto slot=bounds(IDC_DYN_SLOT),toggle=bounds(IDC_DYN_ENABLE);
        check(std::abs(slot.top+slot.bottom-toggle.top-toggle.bottom)<=6,"dynamic selector and checkbox on the same row");
        const auto hz=bounds(IDC_DYN_HZ),q=bounds(IDC_DYN_Q);
        for(int id:studio_ui::dynamic_detail::fields){
            const auto field=GetDlgItem(panel,id);
            const auto r=bounds(id);
            RECT client{};GetClientRect(field,&client);
            check(r.top==hz.top||r.top==q.top,"dynamic fields aligned in two rows");
            check(client.bottom>=studio_ui::control_line_height(field),"numeric field fits the edit font");
        }
        const auto status=GetDlgItem(panel,IDC_DYN_ERROR);
        const auto hint=value(status);
        SetDlgItemTextW(panel,IDC_DYN_HZ,L"abc");
        SendMessageW(panel,WM_COMMAND,IDOK,0);
        check(IsWindow(panel)&&!value(status).empty()&&value(status)!=hint,"invalid frequency replaces the hint");
        SendMessageW(panel,WM_COMMAND,IDC_DYN_CLEAR,0);
        check(!hint.empty()&&value(status)==hint,"reset restores the processing hint");
        check_panel_bounds(panel);
    }
    if(resource==IDD_TONE||resource==IDD_STEREO){
        for(int id:resource==IDD_TONE?std::array{IDC_TONE_BASS,IDC_TONE_DETAIL}:std::array{IDC_BALANCE,IDC_WIDTH}){
            const auto slider=GetDlgItem(panel,id);
            RECT client{},thumb{};GetClientRect(slider,&client);
            SendMessageW(slider,TBM_GETTHUMBRECT,0,reinterpret_cast<LPARAM>(&thumb));
            check(thumb.top<=client.bottom/2&&thumb.bottom>=client.bottom/2,"slider hit area follows its rail");
        }
    }
    if(resource==IDD_STUDIO_MESSAGE){
        const auto body=GetDlgItem(panel,IDC_MESSAGE_BODY);
        const auto rows=SendMessageW(body,EM_GETLINECOUNT,0,0);
        RECT r{};GetClientRect(body,&r);
        if(rows==1)check(r.bottom<=4*studio_ui::control_line_height(body),"short message fits its content");
        if(rows>40)check((GetWindowLongPtrW(body,GWL_STYLE)&WS_VSCROLL)!=0,"long diagnostic remains scrollable");
    }
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(resource==IDD_NATIVE_ADVANCED){
        SetDlgItemTextW(panel,IDC_NATIVE_CEILING,L"25");
        SendMessageW(panel,WM_COMMAND,IDOK,0);
        check(IsWindowVisible(GetDlgItem(panel,IDC_NATIVE_ERROR))&&!IsWindowVisible(GetDlgItem(panel,IDC_NATIVE_SUMMARY)),
              "advanced validation occupies one status row");
        check_panel_bounds(panel);
        SetDlgItemTextW(panel,IDC_NATIVE_CEILING,L"-1");
        check(!IsWindowVisible(GetDlgItem(panel,IDC_NATIVE_ERROR))&&IsWindowVisible(GetDlgItem(panel,IDC_NATIVE_SUMMARY)),
              "editing restores the advanced summary");
    }
#endif
    if(resource==IDD_STEREO)check_resize_background(panel,{IDC_BALANCE,IDC_WIDTH});
}
BOOL CALLBACK find_hifi(HWND h,LPARAM output){
    wchar_t name[64]{};GetClassNameW(h,name,64);
    if(lstrcmpW(name,L"LJEQHiFiWorkspace"))return TRUE;
    *reinterpret_cast<HWND*>(output)=h;return FALSE;
}
LRESULT CALLBACK observe_band_label(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
    if(msg==WM_SETTEXT)++*reinterpret_cast<unsigned*>(data);
    return DefSubclassProc(h,msg,wp,lp);
}
// Exercise actual WM_COMMAND dispatch. Creating the resource directly would
// miss a collision between the effects command and "Salir de LJ-EQ".
HWND owned_panel(HWND owner,int control){
    for(auto h=GetTopWindow(nullptr);h;h=GetWindow(h,GW_HWNDNEXT))
        if(GetWindow(h,GW_OWNER)==owner&&GetDlgItem(h,control))return h;
    return nullptr;
}
bool effect_opened=false;
void CALLBACK inspect_effects(HWND owner,UINT,UINT_PTR timer,DWORD){
    const auto dialog=owned_panel(owner,IDC_TONE_BASS);
    if(!dialog)return;
    KillTimer(owner,timer);
    SendMessageW(GetDlgItem(dialog,IDC_TONE_PUNCH),BM_CLICK,0,0);
    effect_opened=SendDlgItemMessageW(dialog,IDC_TONE_BASS,TBM_GETPOS,0,0)==55&&
                  SendDlgItemMessageW(dialog,IDC_TONE_DETAIL,TBM_GETPOS,0,0)==22;
    PostMessageW(dialog,WM_COMMAND,IDCANCEL,0);
}
// The graph must keep moving with the internal test signal, and the frame
// pace must stop with it.
unsigned live_frames=0;
LRESULT CALLBACK count_frames(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    if(m==studio_ui::frame_message)++live_frames;
    return DefSubclassProc(h,m,w,l);
}
// The command that spreads the bands is one undo step.
void check_band_spread(HWND owner){
    const auto hz=GetDlgItem(owner,103),gain=GetDlgItem(owner,104);
    const auto text=[](HWND h){wchar_t out[64]{};GetWindowTextW(h,out,64);return std::wstring(out);};
    const auto first_hz=text(hz),first_gain=text(gain);
    SendMessageW(owner,WM_COMMAND,6698,0);
    SendMessageW(owner,WM_COMMAND,400,0);
    check(text(hz)==first_hz&&text(gain)==first_gain,"one undo brings the bands back");
}
void check_flatten(HWND owner){
    const auto kind=GetDlgItem(owner,102),gain=GetDlgItem(owner,104),preamp=GetDlgItem(owner,108);
    const auto original=value(gain),trim=value(preamp);
    const auto command=[&](UINT id){SendMessageW(owner,WM_COMMAND,id,0);};
    const auto initial=SendMessageW(kind,CB_GETCURSEL,0,0);
    command(6762); // Lock the selected band.
    command(6614);command(111);
    check(!IsWindowEnabled(gain)&&value(gain)==original&&value(preamp)==trim&&
          SendMessageW(kind,CB_GETCURSEL,0,0)==initial,"lock blocks filter changes and flatten");
    command(400);
    check(IsWindowEnabled(kind)&&value(gain)==original,"undo lock without changing audio");
    command(6760);command(6760); // Optional metering, same layout.
    command(6614); // Notch
    const auto q=value(GetDlgItem(owner,105));
    command(6690); // A direct zero-gain command must also leave a fixed-gain filter alone.
    check(!IsWindowEnabled(gain)&&value(gain)==original&&value(GetDlgItem(owner,105))==q,
          "fixed-gain filter has no gain operation");
    command(111); // Edit > flatten all bands
    check(value(gain)==L"0"&&value(preamp)==L"0"&&SendMessageW(kind,CB_GETCURSEL,0,0)==LJEQ_NOTCH,
          "flatten keeps the notch position and resets levels");
    command(6614); // re-enable the same notch, which must now be off
    check(value(GetDlgItem(owner,105))==q,"reactivation preserves Q");
    command(400);
    check(value(preamp)==L"0"&&value(gain)==L"0","reactivation has its own undo");
    command(400);
    check(value(preamp)==trim&&value(gain)==original&&SendMessageW(kind,CB_GETCURSEL,0,0)==LJEQ_NOTCH,
          "one undo restores the complete static EQ");
    command(400);
}
void check_live_spectrum(HWND owner){
    const auto pump=[](DWORD time){
        const auto end=GetTickCount64()+time;MSG msg{};
        while(GetTickCount64()<end){
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
            Sleep(1);
        }
    };
    check(SetWindowSubclass(owner,count_frames,77,0)!=FALSE,"count frames");
    SendMessageW(owner,WM_COMMAND,116,0);
    pump(2000);live_frames=0;pump(2000);
    check(live_frames>=4,"the analyzer is animated while it receives sound");
    SendMessageW(owner,WM_COMMAND,6471,0);
    pump(350);live_frames=0;pump(600);
    check(live_frames==0,"faders do not repaint a hidden analyzer during playback");
    SendMessageW(owner,WM_COMMAND,6470,0);
    pump(400);live_frames=0;pump(1300);
    check(live_frames>=3,"the analyzer resumes when returning to the curve");
    SendMessageW(owner,WM_COMMAND,116,0);
    pump(400);live_frames=0;pump(600);
    check(live_frames==0,"no frames without sound");
    RemoveWindowSubclass(owner,count_frames,77);
}
// The panel of per-application volumes, fed with fixed rows.
void check_mixer_panel(HWND owner){
    const auto apps=GetDlgItem(owner,6409);
    SendMessageW(apps,BM_CLICK,0,0);
    const auto panel=studio_ui::app_mixer_window();
    check(panel&&IsWindowVisible(panel)&&IsWindowEnabled(owner)&&GetWindow(panel,GW_OWNER)==owner,
          "mixer opens beside the editor");
    std::vector<ljeq::mixer::Row> rows;
    for(unsigned i=0;i<9;++i){
        const auto n=std::to_wstring(i+1);
        rows.push_back({L"out",L"Altavoces",L"@instance:"+n,L"app"+n,{n},40,false,false});
    }
    studio_ui::mixer_show_rows(rows);
    check(studio_ui::mixer_rows().size()==9,"mixer rows");
    const auto point=[](const RECT& r,double across){
        return MAKELPARAM(int(r.left+(r.right-r.left)*across),(r.top+r.bottom)/2);
    };
    const auto track=studio_ui::mixer_control_rect(1,false),mute=studio_ui::mixer_control_rect(1,true);
    check(!IsRectEmpty(&track)&&!IsRectEmpty(&mute),"mixer controls visible");
    SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,point(track,.5));
    SendMessageW(panel,WM_MOUSEMOVE,MK_LBUTTON,point(track,.8));
    SendMessageW(panel,WM_LBUTTONUP,0,point(track,.8));
    auto now=studio_ui::mixer_rows();
    check(std::abs(now[1].percent-80)<=2&&now[0].percent==40&&now[2].percent==40,"one application changes volume");
    SendMessageW(panel,WM_LBUTTONDOWN,MK_LBUTTON,point(mute,.5));
    SendMessageW(panel,WM_LBUTTONUP,0,point(mute,.5));
    check(studio_ui::mixer_rows()[1].muted&&!studio_ui::mixer_rows()[0].muted,"one application is muted");
    // Keyboard: choose the first row, raise it and mute it.
    SendMessageW(panel,WM_KEYDOWN,VK_DOWN,0);
    SendMessageW(panel,WM_KEYDOWN,VK_END,0);
    SendMessageW(panel,WM_KEYDOWN,'M',0);
    now=studio_ui::mixer_rows();
    check(now[0].percent==100&&now[0].muted,"keyboard volume");
    for(unsigned i=0;i<8;++i)SendMessageW(panel,WM_KEYDOWN,VK_DOWN,0);
    const auto last=studio_ui::mixer_control_rect(8,false);
    check(!IsRectEmpty(&last),"a long list scrolls to the chosen row");
    SendMessageW(panel,WM_KEYDOWN,VK_ESCAPE,0);
    check(!IsWindow(panel)&&!studio_ui::app_mixer_window()&&IsWindow(owner),"Escape closes only the mixer");
    SendMessageW(apps,BM_CLICK,0,0);
    check(studio_ui::app_mixer_window()!=nullptr,"mixer opens again");
    SendMessageW(apps,BM_CLICK,0,0);
    check(!studio_ui::app_mixer_window()&&IsWindow(owner),"the same button closes it");
}
void check_audio_commands(HWND owner){
    const auto audio=GetSubMenu(app_menu(owner),1);
    HMENU bass=nullptr;
    for(int i=0;i<GetMenuItemCount(audio);++i){
        const auto popup=GetSubMenu(audio,i);
        if(popup&&GetMenuItemID(popup,0)==6370)bass=popup;
    }
    check(bass&&GetMenuItemCount(bass)==4,"adaptive bass choices under Audio");
    const auto bass_selection=[&](unsigned level){
        SendMessageW(owner,WM_INITMENUPOPUP,reinterpret_cast<WPARAM>(bass),0);
        for(unsigned i=0;i<4;++i){
            const auto state=GetMenuState(bass,6370+i,MF_BYCOMMAND);
            check(state!=UINT(-1)&&bool(state&MF_CHECKED)==(level==i),"one adaptive bass intensity checked");
        }
    };
    const auto before_hz=value(GetDlgItem(owner,103)),before_db=value(GetDlgItem(owner,104));
    const auto before_preamp=value(GetDlgItem(owner,108));
    bass_selection(0);
    SendMessageW(owner,WM_COMMAND,6372,0);bass_selection(2);
    SendMessageW(owner,WM_COMMAND,6372,0); // A repeated selection is not another undo step.
    SendMessageW(owner,WM_COMMAND,400,0);bass_selection(0);
    SendMessageW(owner,WM_COMMAND,401,0);bass_selection(2);
    SendMessageW(owner,WM_COMMAND,6373,0);bass_selection(3);
    SendMessageW(owner,WM_COMMAND,6370,0);bass_selection(0);
    check(value(GetDlgItem(owner,103))==before_hz&&value(GetDlgItem(owner,104))==before_db&&
          value(GetDlgItem(owner,108))==before_preamp,"adaptive bass preserves the static EQ and preamp");
    UINT effects=0,fx_bypass=0;
    HMENU space=nullptr;
    for(int i=0;i<GetMenuItemCount(audio);++i){
        wchar_t text[128]{};
        GetMenuStringW(audio,i,text,128,MF_BYPOSITION);
        if(std::wstring_view(text).starts_with(L"Espacio para"))space=GetSubMenu(audio,i);
        if(std::wstring_view(text).starts_with(L"Bypass de efectos"))fx_bypass=GetMenuItemID(audio,i);
        if(std::wstring_view(text).starts_with(L"Bass Boost"))effects=GetMenuItemID(audio,i);
    }
    check(space&&GetMenuItemCount(space)==4,"four headphone space choices under Audio");
    check(fx_bypass==6347&&fx_bypass!=effects&&fx_bypass!=studio_ui::exit_studio,"effects bypass has a distinct command");
    SendMessageW(owner,WM_COMMAND,fx_bypass,0);
    SendMessageW(owner,WM_INITMENUPOPUP,reinterpret_cast<WPARAM>(audio),0);
    check(!(GetMenuState(audio,fx_bypass,MF_BYCOMMAND)&MF_CHECKED),"no effects bypass without native control");
    for(unsigned i=0;i<4;++i){
        const auto command=GetMenuItemID(space,i);
        check(command==6392+i&&command!=effects&&command!=studio_ui::exit_studio,"distinct headphone mix commands");
        SendMessageW(owner,WM_COMMAND,command,0);
        SendMessageW(owner,WM_INITMENUPOPUP,reinterpret_cast<WPARAM>(space),0);
        for(unsigned j=0;j<4;++j){
            const auto state=GetMenuState(space,6392+j,MF_BYCOMMAND);
            check(state!=UINT(-1)&&bool(state&MF_CHECKED)==(j==0),"offline room stays off");
        }
        check(IsWindow(owner)&&IsWindowEnabled(owner)&&value(GetDlgItem(owner,103))==before_hz&&
              value(GetDlgItem(owner,104))==before_db&&value(GetDlgItem(owner,108))==before_preamp,
              "unavailable native commands preserve the editor and curve");
    }
    check(effects&&effects!=UINT(-1)&&effects!=studio_ui::exit_studio,"effects cannot exit Studio");
    for(bool sidebar:{false,true}){
        effect_opened=false;
        const auto timer=SetTimer(owner,0x4951,30,inspect_effects);
        check(timer!=0,"effects timer");
        if(sidebar)SendMessageW(GetDlgItem(owner,6408),BM_CLICK,0,0);
        else SendMessageW(owner,WM_COMMAND,effects,0);
        KillTimer(owner,timer);
        check(effect_opened&&IsWindow(owner)&&IsWindowEnabled(owner),"effects menu and sidebar preserve editor");
    }
    // The offline editor exercises actual creation and disposal, without COM.
    check_live_spectrum(owner);
    check_band_spread(owner);
    check_flatten(owner);
    check_mixer_panel(owner);
}
void check_secondary_windows(HWND owner){
    std::cerr<<"[editor] tone dialogs\n";
    ljeq_settings_v1 settings{};
    check(ljeq_defaults(&settings,sizeof(settings))==LJEQ_OK,"dialog test defaults");
    studio_ui::tone_dialog::State tone{{settings,settings,{40,60}},48000};
    check_dialog(owner,IDD_TONE,studio_ui::tone_dialog::proc,&tone);
    {
        unsigned sent=0;
        ljeq_settings_v1 heard{};
        studio_ui::tone_dialog::State live{{settings,settings,{}},48000};
        live.preview=[&](const auto& v){++sent;heard=v;return true;};
        const auto panel=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_TONE),
            owner,studio_ui::tone_dialog::proc,reinterpret_cast<LPARAM>(&live));
        check(panel&&IsWindowEnabled(GetDlgItem(panel,IDC_TONE_COMPARE)),"live comparison enabled");
        check(GetDlgItem(panel,IDC_TONE_PLOT)&&live.have_reference&&live.have_edit&&live.reference==live.edited,
              "plot starts with the committed curve");
        struct Cleanup{HWND h;~Cleanup(){DestroyWindow(h);}} cleanup{panel};
        auto slide=[&](int value){
            const auto h=GetDlgItem(panel,IDC_TONE_BASS);
            SendMessageW(h,TBM_SETPOS,TRUE,value);
            SendMessageW(panel,WM_HSCROLL,TB_THUMBTRACK,reinterpret_cast<LPARAM>(h));
        };
        const auto tick=[&](){SendMessageW(panel,WM_TIMER,1,0);};
        slide(60);tick();
        check(live.pending.valid(),"first calculation queued");
        slide(35);live.pending.wait();tick();
        check(!sent&&live.pending.valid(),"superseded preview discarded");
        live.pending.wait();tick();
        check(sent==1&&!ljeq::same_curve(settings,heard),"latest preview only");
        studio_ui::tone_dialog::Trace expected{};
        check(studio_ui::tone_dialog::trace(heard,48000,expected)&&live.edited==expected&&live.reference!=live.edited,
              "effects plot tracks the last accepted preview including preamp");
        SendMessageW(panel,WM_COMMAND,IDC_TONE_COMPARE,0);tick();
        check(live.pending.valid(),"compare queued");
        live.pending.wait();tick();
        check(sent==2&&ljeq::same_curve(settings,heard)&&live.draft.knobs.bass==35,"compare keeps intensity");
        check(live.reference==live.edited,"original comparison restores the plotted response");
        check(ljeq::same_curve(live.draft.rendered,settings),"preview leaves committed curve intact");
    }
    check(tone.draft.knobs.bass==40&&tone.draft.knobs.fidelity==60,"tone sliders retain independent values");
    std::cerr<<"[editor] mixer and secondary dialogs\n";
    // All five rows visible, no access to real audio sessions in CI.
    check_dialog(owner,IDD_ROOM,[](HWND,UINT,WPARAM,LPARAM)->INT_PTR{return FALSE;},nullptr);
    studio_ui::stereo_detail::State stereo(settings);
    check_dialog(owner,IDD_STEREO,studio_ui::stereo_detail::proc,&stereo);
    studio_ui::dynamic_detail::State dynamics{{},settings,48000,0};
    check_dialog(owner,IDD_DYNAMIC,studio_ui::dynamic_detail::proc,&dynamics);
    studio_ui::message_detail::State message{L"Test",L"Preview",L"OK",nullptr,false};
    check_dialog(owner,IDD_STUDIO_MESSAGE,studio_ui::message_detail::proc,&message);
    std::wstring report;
    for(int i=0;i<48;++i)report+=L"Salida de audio y estado del perfil\r\n";
    studio_ui::message_detail::State diagnostic{L"Diagnóstico",report.c_str(),L"Aceptar",L"Cancelar",true};
    check_dialog(owner,IDD_STUDIO_MESSAGE,studio_ui::message_detail::proc,&diagnostic);
    studio_ui::profile_picker::State profile{false,{}};
    check_dialog(owner,IDD_PROFILE_PICKER,studio_ui::profile_picker::proc,&profile);
#ifdef LJEQ_NATIVE_PREFLIGHT
    studio_ui::native_advanced_detail::State advanced{{},48000};
    check_dialog(owner,IDD_NATIVE_ADVANCED,studio_ui::native_advanced_detail::proc,&advanced);
#endif
    std::cerr<<"[editor] Hi-Fi workspace\n";
    // Empty directory keeps this fixture independent of all saved profiles.
    // Keep all six multichannel drafts off the nested Win32 callback stack.
    auto workspace=std::make_unique<studio_ui::HiFiWorkspaceWindow>();
    check(workspace->show(owner,{}),"open offline Hi-Fi workspace");
    HWND panel=nullptr;
    EnumThreadWindows(GetCurrentThreadId(),find_hifi,reinterpret_cast<LPARAM>(&panel));
    check(panel&&GetWindow(panel,GW_OWNER)==owner,"owned Hi-Fi panel");
    check_panel_bounds(panel);
    check_resize_background(panel,{177});
    const auto slider=GetDlgItem(panel,177),band=GetDlgItem(panel,140);
    unsigned rewrites=0;
    check(SetWindowSubclass(band,observe_band_label,8,reinterpret_cast<DWORD_PTR>(&rewrites))!=FALSE,"observe Hi-Fi label");
    for(int position:{180,120,210,150}){
        SendMessageW(slider,TBM_SETPOS,TRUE,position);
        SendMessageW(panel,WM_HSCROLL,TB_THUMBTRACK,reinterpret_cast<LPARAM>(slider));
    }
    SendMessageW(panel,WM_HSCROLL,TB_ENDTRACK,reinterpret_cast<LPARAM>(slider));
    RemoveWindowSubclass(band,observe_band_label,8);
    check(!rewrites&&value(GetDlgItem(panel,173)).find(L"-9.0")!=std::wstring::npos,"Hi-Fi updates gain independently");
}
// Exercise the owner-draw callback independently of window occlusion.
// Sample only the icon box, excluding the button label and active bar.
void check_rail(HWND window,unsigned index,bool active){
    const auto child=GetDlgItem(window,6400+index);
    check(child!=nullptr,"navigation control exists");
    RECT bounds{};GetClientRect(child,&bounds);
    const int width=bounds.right,height=bounds.bottom;
    const ljeq::DpiGeometry scale{GetDpiForWindow(child)};
    const auto screen=GetDC(window);
    const auto memory=screen?CreateCompatibleDC(screen):nullptr;
    const auto bitmap=memory?CreateCompatibleBitmap(screen,width,height):nullptr;
    check(memory&&bitmap,"navigation paint surface");
    const auto previous=SelectObject(memory,bitmap);
    PatBlt(memory,0,0,width,height,BLACKNESS);
    DRAWITEMSTRUCT sample{};
    sample.CtlType=ODT_BUTTON;sample.CtlID=6400+index;sample.hwndItem=child;
    sample.itemAction=ODA_DRAWENTIRE;sample.hDC=memory;sample.rcItem={0,0,width,height};
    const auto painted=SendMessageW(window,WM_DRAWITEM,sample.CtlID,reinterpret_cast<LPARAM>(&sample));
    // Sample near the rim of the round face, clear of the 20 DIP icon.
    const int size=std::min(width,height);
    const auto face=GetPixel(memory,width/2,(height-size)/2+scale.px(4));
    unsigned visible=0;
    for(int y=height/2-scale.px(10);y<height/2+scale.px(10);++y)
        for(int x=width/2-scale.px(10);x<width/2+scale.px(10);++x)
            if(GetPixel(memory,x,y)!=face)++visible;
    SelectObject(memory,previous);DeleteObject(bitmap);DeleteDC(memory);ReleaseDC(window,screen);
    check(painted==TRUE&&visible>=10,"sidebar icon visible");
    check((face==studio_ui::palette::primary)==active,"sidebar active indicator");
}
LRESULT CALLBACK count_position_reads(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
    if(msg==TBM_GETPOS)++*reinterpret_cast<unsigned*>(data);
    return DefSubclassProc(h,msg,wp,lp);
}
void check_fader_tracking(HWND window,HWND gain,HWND hz){
    const auto slider=GetDlgItem(window,6423),neighbor=GetDlgItem(window,6420);
    const auto original_gain=value(gain),original_hz=value(hz);
    const auto move=[&](int tick,UINT code){
        SendMessageW(slider,TBM_SETPOS,FALSE,tick);
        SendMessageW(window,WM_VSCROLL,MAKEWPARAM(code,tick),reinterpret_cast<LPARAM>(slider));
    };
    move(120,TB_THUMBTRACK);
    unsigned reads=0;
    check(SetWindowSubclass(neighbor,count_position_reads,7,reinterpret_cast<DWORD_PTR>(&reads))!=FALSE,"observe neighboring fader");
    // Rapid reversals across zero. Do not pump messages between positions.
    for(int n=0;n<64;++n)move(n%2?390-n:70+n,TB_THUMBTRACK);
    RemoveWindowSubclass(neighbor,count_position_reads,7);
    check(!reads,"drag does not resync unrelated faders");
    RECT client{},dirty{};
    GetClientRect(slider,&client);
    ValidateRect(slider,nullptr);
    RECT narrow{0,0,2,client.bottom};
    InvalidateRect(slider,&narrow,FALSE);
    move(271,TB_THUMBTRACK);
    check(GetUpdateRect(slider,&dirty,FALSE)&&EqualRect(&dirty,&client),"repaint the full custom cap beyond the native thumb strip");
    check(std::abs(std::stod(value(gain))+3.1)<.0001&&value(hz)==original_hz,"gain follows the thumb before release");
    const int expected=ljeq::dial_ticks-ljeq::dial_position(ljeq::DialKind::gain,-3.1);
    check(SendMessageW(GetDlgItem(window,6491),TBM_GETPOS,0,0)==expected,"gain dial follows fast edits");
    move(210,TB_THUMBPOSITION);
    SendMessageW(window,WM_VSCROLL,TB_ENDTRACK,reinterpret_cast<LPARAM>(slider));
    check(std::abs(std::stod(value(gain))-3.)<.0001,"release keeps the final fader position");
    SendMessageW(window,WM_COMMAND,400,0);
    check(value(gain)==original_gain&&value(hz)==original_hz,"one undo restores the entire fader gesture");
}
std::filesystem::path test_session;
void check_listening_modes(HWND window){
    const auto command=[&](UINT id){SendMessageW(window,WM_COMMAND,id,0);};
    const auto picker=GetDlgItem(window,6750),hz=GetDlgItem(window,103),gain=GetDlgItem(window,104);
    const auto preset=GetDlgItem(window,113),preamp=GetDlgItem(window,108);
    const auto original_hz=value(hz),original_gain=value(gain),trim=value(preamp);
    check(IsWindowVisible(picker)&&value(picker)==L"Música","music owns the original Studio session");
    const auto damaged=test_session.wstring()+L".voice";
    check(studio_ui::save_profile(damaged,"unknown version"),"seed unreadable mode");
    command(6754);
    std::string raw;
    check(value(picker)==L"Música"&&studio_ui::read_profile_bytes(damaged,raw)&&raw=="unknown version",
          "invalid destination preserved");
    check(DeleteFileW(damaged.c_str())!=FALSE,"clear isolated fixture");
    command(6752);
    check(value(picker)==L"Juego"&&value(hz)==L"3000"&&value(gain)==L"2","editable game curve");
    check(!IsWindowEnabled(GetDlgItem(window,400)),"no undo from music into game");
    command(403); // Store A, then change the game curve.
    SetFocus(gain);SetWindowTextW(gain,L"-3");SetFocus(hz);
    command(6752);
    check(value(gain)==L"-3","reselect keeps edits");
    command(6753);
    check(value(picker)==L"Películas"&&value(gain)==L"1.8"&&!IsWindowEnabled(GetDlgItem(window,402)),
          "cinema has its own curve and no game reference");
    command(6355); // Cinema scene with independent Mid/Side curves.
    check(value(GetDlgItem(window,122))==L"EQ M/S","advanced scene inside a mode");
    command(6754);
    check(value(picker)==L"Voz"&&value(gain)==L"2.5"&&value(GetDlgItem(window,122))==L"EQ estéreo",
          "voice does not inherit the scene");
    command(6753);
    check(value(GetDlgItem(window,122))==L"EQ M/S","split channels survive switching");
    command(6752);
    check(value(gain)==L"-3"&&IsWindowEnabled(GetDlgItem(window,402)),"game edit and A/B restored");
    command(402);check(value(gain)==L"2","game reference restored");
    command(402);check(value(gain)==L"-3","game B restored");
    command(6755);check(value(gain)==L"2","reset just the current listening mode");
    command(400);check(value(gain)==L"-3","mode reset can be undone");
    command(6751);
    check(value(picker)==L"Música"&&value(hz)==original_hz&&value(gain)==original_gain&&value(preamp)==trim&&
          SendMessageW(preset,CB_GETCURSEL,0,0)==2&&!IsWindowEnabled(GetDlgItem(window,402)),
          "original music curve, preset and history restored");
    command(6755);check(value(preamp)==trim,"mode reset never overwrites music");
    check(studio_ui::save_profile(damaged,"truncated"),"damage the voice profile in the temporary session");
    command(6754);
    check(value(picker)==L"Voz"&&value(gain)==L"2.5","recover the mode backup");
    command(6751);
    check(value(picker)==L"Música"&&value(hz)==original_hz&&value(gain)==original_gain,"restore after recovery");
}
void CALLBACK exercise(HWND,UINT,UINT_PTR timer,DWORD){
    KillTimer(nullptr,timer);
    HWND window=nullptr;
    EnumThreadWindows(GetCurrentThreadId(),find_editor,reinterpret_cast<LPARAM>(&window));
    if(!window){PostQuitMessage(1);return;}
    try{
        // Hosted runners may have a work area too small for the full editor.
        // The synthetic window test needs its full client geometry, irrespective
        // of the runner display size. Physical display behavior is not claimed.
        const auto initial_dpi=GetDpiForWindow(window);
        RECT full_bounds{0,0,MulDiv(1100,initial_dpi,96),MulDiv(720,initial_dpi,96)};
        AdjustWindowRectExForDpi(&full_bounds,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,TRUE,WS_EX_CONTROLPARENT,initial_dpi);
        SetWindowPos(window,nullptr,0,0,full_bounds.right-full_bounds.left,full_bounds.bottom-full_bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        check(value(window)==L"LJ-EQ Studio"&&GetClassLongPtrW(window,GCLP_HICON)&&GetClassLongPtrW(window,GCLP_HICONSM),
              "custom header preserves title and both shell icons");
        check_child_layout(window);
        {
            studio_ui::HoverState motion{true,true,0,1000};
            check(studio_ui::hover_amount(motion,1000)==0&&studio_ui::hover_amount(motion,1112)==100,"bounded hover animation");
            const auto midway=studio_ui::hover_amount(motion,1056);
            motion={false,true,midway,1056};
            check(midway==75&&studio_ui::hover_amount(motion,1056)==midway&&studio_ui::hover_amount(motion,1168)==0,
                  "changing hover direction keeps the current colour");
        }
        auto menu=app_menu(window);
        check(!GetMenu(window)&&menu&&GetMenuItemCount(menu)==5,"five top-level menus");
        HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
        const bool high_contrast=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON);
        if(!high_contrast){
            MENUINFO info{};info.cbSize=sizeof(info);info.fMask=MIM_BACKGROUND;
            check(GetMenuInfo(menu,&info)&&info.hbrBack,"main menu has custom background");
            LOGBRUSH brush{};
            check(GetObjectW(info.hbrBack,sizeof(brush),&brush)==sizeof(brush)&&brush.lbColor==studio_ui::palette::canvas,"main menu uses unified Studio canvas");
            MENUITEMINFOW mi{};mi.cbSize=sizeof(mi);mi.fMask=MIIM_FTYPE|MIIM_DATA;
            check(GetMenuItemInfoW(menu,3,TRUE,&mi)&&(mi.fType&MFT_OWNERDRAW)&&mi.dwItemData,"configuration menu has themed item");
            MEASUREITEMSTRUCT bar_measure{};bar_measure.CtlType=ODT_MENU;bar_measure.itemData=mi.dwItemData;
            // The bar and popup rows have different design heights. The
            // portable layout test pins the bar height independently.
            check(SendMessageW(window,WM_MEASUREITEM,0,reinterpret_cast<LPARAM>(&bar_measure))==TRUE&&
                  bar_measure.itemHeight==static_cast<UINT>(MulDiv(ljeq::MenuStyle::bar_height,GetDpiForWindow(window),96)),
                  "menu height scales with monitor DPI");
            check(bar_measure.itemWidth>static_cast<UINT>(MulDiv(47,GetDpiForWindow(window),96)),"menu reserves DPI-scaled vector and label space");
            // Verify the actual paint callback into an off-screen DC, including
            // the selected-state background (not a screenshot or hardware test).
            HDC screen=GetDC(window);
            HDC memory=screen?CreateCompatibleDC(screen):nullptr;
            HBITMAP bitmap=screen?CreateCompatibleBitmap(screen,bar_measure.itemWidth,bar_measure.itemHeight):nullptr;
            check(screen&&memory&&bitmap,"menu paint test surface");
            auto previous=SelectObject(memory,bitmap);
            DRAWITEMSTRUCT sample{};sample.CtlType=ODT_MENU;sample.itemAction=ODA_DRAWENTIRE;sample.itemState=ODS_SELECTED|ODS_NOACCEL;
            sample.itemData=mi.dwItemData;sample.hDC=memory;
            sample.rcItem={0,0,static_cast<LONG>(bar_measure.itemWidth),static_cast<LONG>(bar_measure.itemHeight)};
            const auto painted=SendMessageW(window,WM_DRAWITEM,0,reinterpret_cast<LPARAM>(&sample));
            const auto fill_color=GetPixel(memory,static_cast<int>(bar_measure.itemWidth)-MulDiv(6,GetDpiForWindow(window),96),static_cast<int>(bar_measure.itemHeight)/2);
            SelectObject(memory,previous);DeleteObject(bitmap);DeleteDC(memory);ReleaseDC(window,screen);
            check(painted==TRUE&&fill_color==studio_ui::palette::hover,"selected menu item uses the Studio highlight");
            const auto mnemonic=SendMessageW(window,WM_MENUCHAR,MAKEWPARAM(L'C',0),reinterpret_cast<LPARAM>(menu));
            check(HIWORD(mnemonic)==MNC_EXECUTE&&LOWORD(mnemonic)==3,"configuration mnemonic selects correct menu");
        }
        // Foreign owner-draw data is opaque to Studio. A synthetic system
        // menu message must not dereference it, even after rebuilding menus.
        MEASUREITEMSTRUCT foreign_measure{};foreign_measure.CtlType=ODT_MENU;foreign_measure.itemData=1;
        DRAWITEMSTRUCT foreign_draw{};foreign_draw.CtlType=ODT_MENU;foreign_draw.itemData=1;
        SendMessageW(window,WM_MEASUREITEM,0,reinterpret_cast<LPARAM>(&foreign_measure));
        SendMessageW(window,WM_DRAWITEM,0,reinterpret_cast<LPARAM>(&foreign_draw));
        wchar_t shortcut_label[128]{};
        auto tools=GetSubMenu(menu,2);
        GetMenuStringW(tools,400,shortcut_label,128,MF_BYCOMMAND);
        check(std::wstring_view(shortcut_label).find(L"Ctrl+Z")!=std::wstring_view::npos,"default shortcut visible");
        // Change undo to Ctrl+Q, then attempt to assign the same key to redo.
        SendMessageW(window,WM_COMMAND,6000+('Q'-'A'),0);
        tools=GetSubMenu(app_menu(window),2);
        GetMenuStringW(tools,400,shortcut_label,128,MF_BYCOMMAND);
        check(std::wstring_view(shortcut_label).find(L"Ctrl+Q")!=std::wstring_view::npos,"custom shortcut visible");
        SendMessageW(window,WM_COMMAND,6000+27+('Q'-'A'),0);
        GetMenuStringW(GetSubMenu(app_menu(window),2),401,shortcut_label,128,MF_BYCOMMAND);
        check(std::wstring_view(shortcut_label).find(L"Ctrl+Y")!=std::wstring_view::npos,"duplicate shortcut rejected");
        // User preferences are separate from shortcuts and EQ state.
        const auto updates=[&](){return GetMenuState(GetSubMenu(app_menu(window),3),6313,MF_BYCOMMAND);};
        check(updates()!=UINT(-1)&&!(updates()&MF_CHECKED),"a new session starts with manual updates");
        SendMessageW(window,WM_COMMAND,6313,0);
        check(updates()!=UINT(-1)&&(updates()&MF_CHECKED),"explicitly enable automatic checks");
        SendMessageW(window,WM_COMMAND,6311,0); // 10 FPS display
        check(updates()!=UINT(-1)&&(updates()&MF_CHECKED),"spectrum speed preserves update preference");
        SendMessageW(window,WM_COMMAND,6313,0); // automatic update checks off
        auto config=GetSubMenu(app_menu(window),3);
        check((GetMenuState(config,6313,MF_BYCOMMAND)&MF_CHECKED)==0,"automatic updates can be disabled");
        auto speed=GetSubMenu(config,3);
        const auto speed_state=speed?GetMenuState(speed,6311,MF_BYCOMMAND):UINT(-1);
        check(speed&&speed_state!=UINT(-1)&&(speed_state&MF_CHECKED)!=0,"selected spectrum speed is checked");
        const auto peaks=[&](){return GetMenuState(GetSubMenu(app_menu(window),3),6341,MF_BYCOMMAND);};
        check(peaks()!=UINT(-1)&&!(peaks()&MF_CHECKED),"spectral peak hold starts disabled");
        SendMessageW(window,WM_COMMAND,6341,0);
        check((peaks()&MF_CHECKED)!=0,"enable live peak trace without freezing");
        check(!(GetMenuState(GetSubMenu(app_menu(window),3),6302,MF_BYCOMMAND)&MF_CHECKED),"freeze remains independent");
        SendMessageW(window,WM_COMMAND,6341,0);
        check(!(peaks()&MF_CHECKED),"remove peak trace");
        SendMessageW(window,WM_MEASUREITEM,0,reinterpret_cast<LPARAM>(&foreign_measure));
        SendMessageW(window,WM_DRAWITEM,0,reinterpret_cast<LPARAM>(&foreign_draw));
        {
            auto presets=GetDlgItem(window,113),mode=GetDlgItem(window,122);
            const auto count=SendMessageW(presets,CB_GETCOUNT,0,0);
            const auto saved=value(GetDlgItem(window,108));
            SendMessageW(window,WM_COMMAND,6352,0);
            check(value(mode)==L"EQ M/S"&&SendMessageW(presets,CB_GETCURSEL,0,0)==count-10,
                  "deep hip-hop scene from the Audio menu");
            check(value(GetDlgItem(window,103))==L"85"&&value(GetDlgItem(window,104))==L"4",
                  "hip-hop focuses the editable bass shelf");
            select(window,113,int(count-1));
            check(value(GetDlgItem(window,123))==L"Side"&&value(GetDlgItem(window,103))==L"8800",
                  "wide scene from the profile picker");
            SendMessageW(window,WM_COMMAND,400,0);
            check(value(GetDlgItem(window,103))==L"85","undo scene selection");
            SendMessageW(window,WM_COMMAND,400,0);
            check(value(mode)==L"EQ estéreo"&&value(GetDlgItem(window,108))==saved,
                  "scene undo restores linked stereo and preamp");
        }
        select(window,113,2); // Rock
        check_listening_modes(window);
        {
            const auto before=value(GetDlgItem(window,104));
            SendMessageW(window,WM_SIZE,SIZE_MINIMIZED,0);
            SendMessageW(window,WM_SIZE,SIZE_RESTORED,0);
            RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
            check_child_layout(window);
            check(value(GetDlgItem(window,104))==before,"restoring drawing surfaces preserves the active gain");
        }
        for(unsigned i=0;i<16;++i)check(!GetDlgItem(window,200+i),"no duplicate band cards");
        auto gain=GetDlgItem(window,104),hz=GetDlgItem(window,103);
        const ljeq::DpiGeometry dpi{GetDpiForWindow(window)};
        RECT client{};GetClientRect(window,&client);
        SendMessageW(window,WM_COMMAND,6683,0); // fixed +/-36 dB range for known positions
        UpdateWindow(window);
        const auto view=view_of(window);
        check(!view.compact,"full layout available for editing test");
        const auto point=[&](double frequency,double db){return view.point(frequency,db);};
        ljeq_settings_v1 initial{};
        ljeq::EditorModel reference;
        check(ljeq_defaults(&initial,sizeof(initial))==LJEQ_OK&&reference.bind(48000,initial)&&reference.new_flat_layout(12)&&ljeq::apply_music_preset(reference,1),"reference Rock curve");
        const auto& target=reference.draft().bands[3];
        const auto target_point=point(target.hz,target.gain_db);
        SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,target_point);
        SendMessageW(window,WM_LBUTTONUP,0,target_point);
        check(std::abs(std::stod(value(hz))-target.hz)<.01,"select filter directly on graph");
        {
            const auto command=[&](UINT id){SendMessageW(window,WM_COMMAND,id,0);};
            const auto wheel=[&](LPARAM node){
                POINT p{GET_X_LPARAM(node),GET_Y_LPARAM(node)};
                check(ClientToScreen(window,&p)!=FALSE,"map graph wheel position");
                SendMessageW(window,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),MAKELPARAM(p.x,p.y));
            };
            command(6762); // Lock band 4, then select band 5.
            command(6504);
            wheel(target_point);
            command(6631); // Next must go to 6 even after hovering over the lock.
            check(std::stod(value(hz))==reference.draft().bands[5].hz&&IsWindowEnabled(gain),
                  "wheel over a locked node leaves the previous selection intact");
            command(400); // Undo the lock.
            check(std::stod(value(hz))==target.hz&&IsWindowEnabled(gain),"undo restores editable band 4");

            // Put a real node under the top right observations panel. A wheel
            // message at the very same pixel must work once the panel closes.
            command(6510);
            const auto q=GetDlgItem(window,105);
            const auto old_q=value(q),old_gain=value(gain);
            SetFocus(gain);SetWindowTextW(gain,L"24");SetFocus(window);
            command(6681); // +/-6 dB clips the node near the top of the graph.
            command(6643);UpdateWindow(window);
            auto graph=view.graph;graph.hi=6;graph.lo=-6;
            const auto covered=MAKELPARAM(std::lround(graph.node_x(std::stod(value(hz)))*view.scale),
                                         std::lround(graph.node_y(24)*view.scale));
            wheel(covered);
            check(value(q)==old_q,"observations consume the wheel over a hidden node");
            command(6643);wheel(covered);
            check(std::stod(value(q))>std::stod(old_q),"closing observations restores node wheel adjustment");
            command(400);command(400);
            check(value(q)==old_q&&value(gain)==old_gain,"undo both graph fixture edits");
            command(6683);command(6503);UpdateWindow(window);
        }
        SetFocus(gain);
        SetWindowTextW(gain,L"-2");
        SetWindowTextW(gain,L"-6,5");
        check(value(gain)==L"-6,5","immediate edit preserves decimal text");
        SetWindowTextW(gain,L"-");
        check(value(gain)==L"-","partial number remains editable");
        SetWindowTextW(gain,L"99");
        SetFocus(hz);
        check(value(gain)==L"-6.5","invalid number reverts on blur");
        SendMessageW(window,WM_COMMAND,400,0); // Undo the typing gesture
        check(value(gain)!=L"-2"&&value(gain)!=L"-6.5","one undo for the entire field edit");
        SendMessageW(window,WM_COMMAND,401,0);
        check(value(gain)==L"-6.5","redo the complete field edit");

        SetFocus(gain);SetWindowTextW(gain,L"24");
        SetFocus(hz);check(value(gain)==L"24","positive extended gain committed");
        SetFocus(gain);SetWindowTextW(gain,L"-24");SetFocus(hz);
        check(value(gain)==L"-24","negative extended gain committed");
        SetFocus(gain);
        SetWindowTextW(gain,L"25");SetFocus(hz);
        check(value(gain)==L"-24","out of range gain rejected");
        SetFocus(gain);SetWindowTextW(gain,L"-6.5");SetFocus(hz);
        const auto preamp=GetDlgItem(window,108);
        const auto original_preamp=value(preamp);
        SetFocus(preamp);SetWindowTextW(preamp,L"0");SetFocus(hz);
        SendMessageW(GetDlgItem(window,120),BM_CLICK,0,0);
        check(std::stod(value(preamp))<=-1,"auto preamp applies headroom");
        SendMessageW(window,WM_COMMAND,400,0);
        check(value(preamp)==L"0","auto preamp is undoable");
        SetFocus(preamp);SetWindowTextW(preamp,original_preamp.c_str());SetFocus(hz);
        select(window,102,LJEQ_HIGH);
        RECT q_box{},slope_box{};
        check(GetWindowRect(GetDlgItem(window,105),&q_box)&&GetWindowRect(GetDlgItem(window,106),&slope_box)&&
              EqualRect(&q_box,&slope_box)&&q_box.right-q_box.left>20&&q_box.bottom-q_box.top>5,
              "Q and slope share a usable rectangle when switching filters without resizing");
        check(!IsWindowEnabled(GetDlgItem(window,105))&&IsWindowEnabled(GetDlgItem(window,106)),"shelf uses slope");
        if(!view.compact)check(!IsWindowVisible(GetDlgItem(window,105))&&IsWindowVisible(GetDlgItem(window,106)),"only shelf slope is visible");
        select(window,102,LJEQ_BELL);
        if(!view.compact)check(IsWindowVisible(GetDlgItem(window,105))&&!IsWindowVisible(GetDlgItem(window,106)),"only bell Q is visible");
        check(IsWindowEnabled(GetDlgItem(window,105))&&!IsWindowEnabled(GetDlgItem(window,106)),"bell uses Q");
        check_hidden_layout(window,GetDlgItem(window,106)); // unused slope editor
        check_hidden_layout(window,GetDlgItem(window,115)); // menu-only load
        SetWindowTextW(GetDlgItem(window,105),L"1,75");

        const auto initial_hz=value(hz),initial_gain=value(gain);
        const auto click=point(target.hz,-6.5);
        SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,click);
        SendMessageW(window,WM_LBUTTONUP,0,click);
        check(value(hz)==initial_hz&&value(gain)==initial_gain,"node selection never edits settings");
        // Crossing several bands with no vertical movement is selection only.
        SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,click);
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON|MK_CONTROL,point(18000,-6.5));
        SendMessageW(window,WM_LBUTTONUP,0,point(20,-6.5));
        check(value(hz)==initial_hz&&value(gain)==initial_gain,"horizontal motion ignored in full view");
        SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON|MK_SHIFT,click);
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,point(2000,-6.5));
        SendMessageW(window,WM_LBUTTONUP,0,point(2000,-6.5));
        check(value(hz)==initial_hz&&value(gain)==initial_gain,"movement along locked axis never starts edit");
        const auto end=point(1100,5);
        SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,click);
        check(GetCapture()==window,"band captures mouse");
        std::cerr<<"[editor] captured drag\n";
        const auto held_preset=SendMessageW(GetDlgItem(window,113),CB_GETCURSEL,0,0);
        select(window,113,5); // Synthetic menu/combobox event during capture.
        check(SendMessageW(GetDlgItem(window,113),CB_GETCURSEL,0,0)==held_preset&&value(hz)==initial_hz&&value(gain)==initial_gain,
              "profile selection cannot replace the captured curve");
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,point(900,1));
        RECT pending{};
        // No message pump runs between these synchronous messages. The first
        // drag update must render the invalidated parent without waiting for
        // WM_TIMER or mouse-up, even when normal queue dispatch is starved.
        check(!GetUpdateRect(window,&pending,FALSE),"graph repaints during captured drag");
        // The model and selected controls follow every sample. A captured
        // graph gesture must not walk the entire fader bank between frames.
        unsigned other_reads=0;
        const auto other_fader=GetDlgItem(window,6420);
        check(SetWindowSubclass(other_fader,count_position_reads,71,reinterpret_cast<DWORD_PTR>(&other_reads))!=FALSE,
              "observe unrelated fader during graph drag");
        for(int n=0;n<12;++n)SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,point(940+9*n,2+n*.2));
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,end);
        RemoveWindowSubclass(other_fader,count_position_reads,71);
        check(!other_reads,"graph drag leaves unrelated faders alone");
        dragged_hz=std::stod(value(hz));dragged_gain=std::stod(value(gain));
        check(value(hz)==initial_hz&&std::abs(dragged_gain-5)<1,"diagonal drag updates gain only before mouse-up");
        SendMessageW(window,WM_LBUTTONUP,MK_CONTROL,point(20,5));
        check(value(hz)==initial_hz,"mouse-up cannot switch the captured axis");
        SendMessageW(window,WM_COMMAND,400,0);
        check(value(hz)==initial_hz&&value(gain)==initial_gain,"drag is one undo step");
        SendMessageW(window,WM_COMMAND,401,0);
        // Modifier keys are latched for one gesture, including mouse-up
        // after the modifier is released. Each gesture remains undoable.
        std::cerr<<"[editor] modifier gestures\n";
        const auto fixed_hz=value(hz),fixed_gain=value(gain);
        const auto start=point(dragged_hz,dragged_gain);
        SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON|MK_SHIFT,start);
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,point(2000,-3));
        SendMessageW(window,WM_LBUTTONUP,0,point(2000,-3));
        check(value(hz)==fixed_hz&&std::abs(std::stod(value(gain))+3)<1,"Shift locks frequency through release");
        SendMessageW(window,WM_COMMAND,400,0);
        check(value(hz)==fixed_hz&&value(gain)==fixed_gain,"undo gain-only gesture");
        SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON|MK_CONTROL,start);
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,point(2000,-3));
        SendMessageW(window,WM_LBUTTONUP,0,point(2000,-3));
        const auto upper=dragged_hz*std::exp2(1./12.);
        check(value(gain)==fixed_gain&&std::abs(std::stod(value(hz))-upper)<.01,
              "Ctrl locks gain and limits the entire gesture to one semitone");
        SendMessageW(window,WM_COMMAND,400,0);
        check(value(hz)==fixed_hz&&value(gain)==fixed_gain,"undo frequency-only gesture");
        SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON|MK_CONTROL,start);
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,point(20000,24));
        SendMessageW(window,WM_LBUTTONUP,0,point(20,-24));
        check(value(gain)==fixed_gain&&std::abs(std::stod(value(hz))-dragged_hz/std::exp2(1./12.))<.01,
              "reverse through the original frequency and stop at the lower bound");
        SendMessageW(window,WM_COMMAND,400,0);
        check(value(hz)==fixed_hz&&value(gain)==fixed_gain,"one undo restores both limits");
        std::cerr<<"[editor] themes\n";
        check(studio_ui::current_theme==studio_ui::Theme::aurora,"Aurora is the default theme");
        const auto themed_gain=value(gain),themed_hz=value(hz);
        for(int id=6650;id<=6653;++id)check(!GetDlgItem(window,id),"palette commands have no hidden dock controls");
        SendMessageW(window,WM_COMMAND,6651,0);
        check(studio_ui::current_theme==studio_ui::Theme::consola&&app_menu(window)&&
              value(gain)==themed_gain&&value(hz)==themed_hz,"gold theme applies without touching the curve");
        SendMessageW(window,WM_COMMAND,6650,0);
        check(studio_ui::current_theme==studio_ui::Theme::aurora,"Aurora restored from the menu command");
        for(unsigned theme:{2u,3u,1u,0u}){
            SendMessageW(window,WM_COMMAND,6650+theme,0);
            check(unsigned(studio_ui::current_theme)==theme&&
                  bool(IsWindowVisible(GetDlgItem(window,6642)))==(theme!=1),"theme and waterfall selection");
            for(int id:{6490,6491,6492})
                check(IsWindowVisible(GetDlgItem(window,id))&&IsWindowEnabled(GetDlgItem(window,id)),"three active dials in each palette");
            check_resize_background(window);
            check(value(gain)==themed_gain&&value(hz)==themed_hz,"palette preserves selected band");
        }
        for(bool visible:{false,true}){
            SendMessageW(window,WM_COMMAND,6330,0);
            for(int id:{6407,6643})check(bool(IsWindowVisible(GetDlgItem(window,id)))==visible,
                "advisor preference updates the toolbar and dock immediately");
        }
        std::cerr<<"[editor] phase and navigation\n";
        const auto phase_button=GetDlgItem(window,121);check(phase_button!=nullptr,"phase control exists");
        for(unsigned i:{0u,2u,8u,9u,7u})check_rail(window,i,i==0); // the five dock entries
        SendMessageW(phase_button,BM_CLICK,0,0);check(value(phase_button).find(L"Sí")!=std::wstring::npos,"phase view enabled");
        const auto phase_checked=[&](){
            auto popup=GetSubMenu(app_menu(window),2);
            SendMessageW(window,WM_INITMENUPOPUP,reinterpret_cast<WPARAM>(popup),MAKELPARAM(2,0));
            const auto state=GetMenuState(popup,121,MF_BYCOMMAND);
            check(state!=UINT(-1),"phase menu entry available");
            return (state&MF_CHECKED)!=0;
        };
        check(phase_checked(),"menu reflects active phase overlay");
        UpdateWindow(window);SendMessageW(phase_button,BM_CLICK,0,0);check(value(phase_button)==L"Fase","phase view disabled");
        check(!phase_checked(),"menu clears inactive phase overlay");
        std::cerr<<"[editor] 31-band layout\n";
        const auto original_count=SendMessageW(GetDlgItem(window,100),CB_GETCURSEL,0,0);
        const auto band_combo=GetDlgItem(window,100);
        constexpr int choices[]={12,16,18,24,28,31};
        constexpr int last_choice=static_cast<int>(std::size(choices))-1;
        check(SendMessageW(band_combo,CB_GETCOUNT,0,0)==last_choice+1,"short band menu");
        for(int i=0;i<=last_choice;++i){
            wchar_t label[32]{};
            check(SendMessageW(band_combo,CB_GETLBTEXTLEN,i,0)<32&&
                  SendMessageW(band_combo,CB_GETLBTEXT,i,reinterpret_cast<LPARAM>(label))>0&&
                  std::to_wstring(choices[i])+L" bandas"==label,"correct band labels and order");
        }
        const auto apply_pending_count=[&](){
            MSG change{};
            constexpr auto msg=studio_ui::apply_band_count;
            check(PeekMessageW(&change,window,msg,msg,PM_REMOVE)!=FALSE,"count change queued");
            DispatchMessageW(&change);
            check(!PeekMessageW(&change,window,msg,msg,PM_NOREMOVE),"one count message per selection");
        };
        // The design chooses the count in its own menu; the combo stays hidden
        // and keeps coalescing the choice into one queued bank refresh.
        check(!IsWindowVisible(band_combo),"count lives in the design menu");
        using Clock=std::chrono::steady_clock;
        const auto start_choice=Clock::now();
        SendMessageW(window,WM_COMMAND,6700+choices[last_choice],0);
        check(SendMessageW(band_combo,CB_GETCURSEL,0,0)==last_choice,"menu entry selects 31");
        apply_pending_count();
        const auto applied=Clock::now();
        RedrawWindow(window,nullptr,nullptr,RDW_UPDATENOW|RDW_ALLCHILDREN);
        const auto painted=Clock::now();
        const auto micros=[](auto elapsed){return std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count();};
        std::cerr<<"[editor] band selection us: apply="<<micros(applied-start_choice)<<" paint="<<micros(painted-applied)<<"\n";
        check(IsWindowVisible(GetDlgItem(window,6530)),"last frequency button");
        SendMessageW(window,WM_COMMAND,6471,0);
        for(int i=0;i<31;++i){
            const auto h=GetDlgItem(window,6420+i);
            RECT bounds{};
            check(h&&IsWindowVisible(h)&&GetClientRect(h,&bounds)&&bounds.right>1&&bounds.bottom>14,"usable fader in every lane");
        }
        const auto last=GetDlgItem(window,6450);
        RECT last_rect{};
        check(GetWindowRect(last,&last_rect),"read last fader bounds");
        const auto covered_point=MAKELPARAM((last_rect.left+last_rect.right)/2,last_rect.top+2);
        SendMessageW(window,WM_COMMAND,6643,0);
        check(SendMessageW(last,WM_NCHITTEST,0,covered_point)==HTTRANSPARENT,"observations panel covers the fader");
        SendMessageW(window,WM_COMMAND,6643,0);
        check(SendMessageW(last,WM_NCHITTEST,0,covered_point)==HTCLIENT,"closing observations restores the fader");
        const auto last_gain=SendMessageW(last,TBM_GETPOS,0,0);
        SendMessageW(last,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(5,0));
        SendMessageW(last,WM_LBUTTONUP,0,MAKELPARAM(5,3000));
        check(GetCapture()!=last&&value(gain)==L"-24"&&SendMessageW(last,TBM_GETPOS,0,0)==480,
              "last fader uses final pointer position even without a move");
        SendMessageW(window,WM_COMMAND,400,0);
        check(SendMessageW(last,TBM_GETPOS,0,0)==last_gain,"single undo restores the last fader");
        SendMessageW(GetDlgItem(window,6503),BM_CLICK,0,0);
        SendMessageW(window,WM_COMMAND,6470,0);
        const auto notify_count=[&](WORD event){
            SendMessageW(window,WM_COMMAND,MAKEWPARAM(100,event),reinterpret_cast<LPARAM>(band_combo));
        };
        unsigned bank_reads=0;
        const auto first_fader=GetDlgItem(window,6420);
        check(SetWindowSubclass(first_fader,count_position_reads,72,reinterpret_cast<DWORD_PTR>(&bank_reads))!=FALSE,
              "observe count selection work");
        notify_count(CBN_DROPDOWN);
        for(int n=last_choice-1;n>=0;--n)select(window,100,n);
        notify_count(CBN_SELENDCANCEL);
        notify_count(CBN_CLOSEUP);
        check(!bank_reads&&SendMessageW(band_combo,CB_GETCURSEL,0,0)==last_choice&&IsWindowVisible(GetDlgItem(window,6530)),
              "cancel browsing all counts without changing the bank");
        notify_count(CBN_DROPDOWN);
        for(int n=last_choice-1;n>=0;--n)select(window,100,n);
        check(!bank_reads&&IsWindowVisible(GetDlgItem(window,6530)),"highlights do not resize the bank");
        const double spread_from=std::stod(value(hz));
        notify_count(CBN_SELENDOK);
        notify_count(CBN_CLOSEUP);
        notify_count(CBN_SELCHANGE); // Windows can deliver the last notification after close.
        check(!bank_reads&&IsWindowVisible(GetDlgItem(window,6530)),"no inline rebuild on dropdown close");
        apply_pending_count();
        RemoveWindowSubclass(first_fader,count_position_reads,72);
        check(bank_reads==1&&!IsWindowVisible(GetDlgItem(window,6530)),"one bank refresh for the final count");
        // The bands are spread again: the selection stays by its frequency.
        check(std::abs(std::log(std::stod(value(hz))/spread_from))<.45,"selection follows the frequency");
        SendMessageW(window,WM_COMMAND,400,0);
        check(SendMessageW(GetDlgItem(window,100),CB_GETCURSEL,0,0)==last_choice,"undo resize");
        for(int index=last_choice-1;index>=0;--index)select(window,100,index);
        check(IsWindowVisible(GetDlgItem(window,6530)),"closed combo coalesces rapid notifications");
        apply_pending_count();
        check(!IsWindowVisible(GetDlgItem(window,6530)),"last queued count wins");
        SendMessageW(window,WM_COMMAND,400,0);
        check(IsWindowVisible(GetDlgItem(window,6530)),"undo coalesced selection in one step");
        if(original_count!=last_choice)SendMessageW(window,WM_COMMAND,400,0);
        check(SendMessageW(GetDlgItem(window,100),CB_GETCURSEL,0,0)==original_count,"restore original layout");
        for(int i=1;i<last_choice;++i){
            select(window,100,i);apply_pending_count();
            check(IsWindowVisible(GetDlgItem(window,6500+choices[i]-1))&&
                  !IsWindowVisible(GetDlgItem(window,6500+choices[i])),"menu row creates its exact number of bands");
            SendMessageW(window,WM_COMMAND,400,0);
            check(SendMessageW(band_combo,CB_GETCURSEL,0,0)==original_count,"undo restores original row");
        }
        std::cerr<<"[editor] split channels\n";
        const auto domain=GetDlgItem(window,122),channel=GetDlgItem(window,123);
        check(domain&&channel&&!IsWindowEnabled(channel),"linked editor controls");
        SendMessageW(domain,BM_CLICK,0,0);
        check(value(domain)==L"EQ L/R"&&IsWindowEnabled(channel),"select independent LR");
        const auto left=value(gain);
        SendMessageW(channel,BM_CLICK,0,0);
        check(value(channel)==L"Derecha"&&value(gain)==left,"clone original on entering LR");
        SetFocus(gain);SetWindowTextW(gain,L"-8");SetFocus(hz);
        SendMessageW(channel,BM_CLICK,0,0);
        check(value(channel)==L"Izquierda"&&value(gain)==left,"right edit preserves left");
        SendMessageW(channel,BM_CLICK,0,0);
        check(value(gain)==L"-8","right edit survives selection");
        SendMessageW(domain,BM_CLICK,0,0);
        check(value(domain)==L"EQ M/S"&&value(channel)==L"Mid","select MS");
        SendMessageW(channel,BM_CLICK,0,0);
        check(value(channel)==L"Side"&&value(gain)==L"-8","second domain retained");
        SendMessageW(domain,BM_CLICK,0,0);
        check(value(domain)==L"EQ estéreo"&&value(gain)==left,"return to linked primary");
        // A music preset must not keep a hidden M/S channel or preamp.
        SendMessageW(domain,BM_CLICK,0,0);
        SendMessageW(domain,BM_CLICK,0,0);
        check(value(domain)==L"EQ M/S","enter MS for preset regression");
        SendMessageW(channel,BM_CLICK,0,0);
        SetFocus(preamp);SetWindowTextW(preamp,L"-14.2");SetFocus(hz);
        check(std::abs(std::stod(value(preamp))+14.2)<.01,"hidden side attenuation fixture");
        select(window,113,1);
        check(value(domain)==L"EQ estéreo"&&!IsWindowEnabled(channel)&&
              std::abs(std::stod(value(preamp)))<.001&&std::abs(std::stod(value(gain)))<.001,
              "flat preset exits split mode and clears attenuation");
        SendMessageW(window,WM_COMMAND,400,0);
        check(value(domain)==L"EQ M/S"&&value(channel)==L"Side"&&
              std::abs(std::stod(value(preamp))+14.2)<.01,"undo preserves previous complete split profile");
        SendMessageW(window,WM_COMMAND,400,0); // undo the attenuation fixture
        SendMessageW(domain,BM_CLICK,0,0);
        check(value(domain)==L"EQ estéreo"&&value(gain)==left,"restore linked editing fixture");
        const auto prior_hz=value(hz),prior_gain=value(gain);
        const auto prior_preset=SendMessageW(GetDlgItem(window,113),CB_GETCURSEL,0,0);
        const auto prior_preamp=value(GetDlgItem(window,108));
        const auto prior_menu=app_menu(window);
        const auto sidebar_switch=GetDlgItem(window,6472),inspector_switch=GetDlgItem(window,6473);
        const auto panel_state=[&](UINT id){return GetMenuState(GetSubMenu(app_menu(window),3),id,MF_BYCOMMAND);};
        // The design hides panels from the View menu or F8/F9, not with buttons.
        for(int id:{6472,6473})check(!IsWindowVisible(GetDlgItem(window,id))&&
            panel_state(id)!=UINT(-1)&&(panel_state(id)&MF_CHECKED),"panels visible by default");
        RECT first_tab{};
        check(GetWindowRect(GetDlgItem(window,6470),&first_tab),"original panel geometry");
        SetFocus(gain);
        SendMessageW(window,WM_COMMAND,6473,0);
        check(GetFocus()==window&&IsWindowVisible(GetDlgItem(window,6400))&&
              !(panel_state(6473)&MF_CHECKED),"hide only band panel and move focus");
        for(int id:{102,103,104,105,106,107,111,122,123,125,6490,6491,6492})
            check(!IsWindowVisible(GetDlgItem(window,id)),"hide all band panel controls");
        // Headroom compensation belongs to the output column, not to the band panel.
        check(IsWindowVisible(GetDlgItem(window,120)),"output headroom stays with the master column");
        SetFocus(GetDlgItem(window,6400));
        SendMessageW(window,WM_COMMAND,6472,0);
        check(GetFocus()==window&&!(panel_state(6472)&MF_CHECKED),"hide navigation and move focus");
        for(int id=6400;id<=6409;++id)check(!IsWindowVisible(GetDlgItem(window,id)),"hide navigation controls");
        RECT now{};
        check(GetWindowRect(GetDlgItem(window,6470),&now)&&now.left<first_tab.left,
              "give the dock width back to the graph");
        check(value(gain)==prior_gain&&value(hz)==prior_hz&&value(preamp)==prior_preamp,"hiding panels leaves EQ intact");
        const auto only_panel=[&](){
            if(GetMenu(window))return false; // never attached
            for(int id:{400,401,6470,6471})if(!IsWindowVisible(GetDlgItem(window,id)))return false;
            for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
                if(!(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE))continue;
                const auto id=GetDlgCtrlID(child);
                if(id!=400&&id!=401&&id!=6470&&id!=6471)return false;
            }
            return true;
        };
        std::cerr<<"[editor] compact editor\n";
        RECT normal{};GetWindowRect(window,&normal);
        RECT compact_bounds{0,0,dpi.px(460),dpi.px(280)};
        AdjustWindowRectExForDpi(&compact_bounds,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,TRUE,WS_EX_CONTROLPARENT,dpi.dpi);
        const auto master=GetDlgItem(window,126);
        const auto master_tick=SendMessageW(master,TBM_GETPOS,0,0);
        SetCapture(master);
        SetWindowPos(window,nullptr,0,0,compact_bounds.right-compact_bounds.left,compact_bounds.bottom-compact_bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        std::cerr<<"[editor] compact resize complete\n";
        check(!GetMenu(window),"curve-only compact detaches menu");
        for(HWND child=GetWindow(window,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))
            check(!IsWindowVisible(child),"curve-only view hides all controls");
        check(GetCapture()!=master,"curve-only releases master");
        SendMessageW(window,WM_COMMAND,6342,0); // F11
        check(only_panel(),"compact shows just the EQ panel, tabs, undo and redo");
        check(GetCapture()!=master,"compact releases the hidden master slider");
        SendMessageW(master,TBM_SETPOS,TRUE,master_tick<120?master_tick+10:master_tick-10);
        SendMessageW(window,WM_HSCROLL,TB_THUMBPOSITION,reinterpret_cast<LPARAM>(master));
        SendMessageW(window,WM_HSCROLL,TB_ENDTRACK,reinterpret_cast<LPARAM>(master));
        check(value(preamp)==prior_preamp&&SendMessageW(master,TBM_GETPOS,0,0)==master_tick,
              "late master notification cannot change the preamp in compact view");
        select(window,113,prior_preset==2?5:2);
        check(SendMessageW(GetDlgItem(window,113),CB_GETCURSEL,0,0)==prior_preset&&
              value(hz)==prior_hz&&value(gain)==prior_gain&&value(preamp)==prior_preamp,
              "late selection from the hidden preset cannot replace the compact EQ");
        std::cerr<<"[editor] compact gestures\n";
        RECT compact_client{};GetClientRect(window,&compact_client);
        UpdateWindow(window);
        const auto reduced=view_of(window);
        check(reduced.compact&&reduced.area.y>=42,"compact keys above curve");
        const auto compact_point=[&](double f,double db){return reduced.point(f,db);};
        const double f=std::stod(prior_hz),db=std::stod(prior_gain);
        const auto origin=compact_point(f,db),horizontal=compact_point(f*1.5,db);
        SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,origin);
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,horizontal);
        SendMessageW(window,WM_LBUTTONUP,0,horizontal);
        check(value(hz)==prior_hz&&value(gain)==prior_gain,"compact horizontal motion must not change filters");
        const auto vertical=compact_point(f*1.5,db-3);
        SendMessageW(window,WM_LBUTTONDOWN,MK_LBUTTON,origin);
        SendMessageW(window,WM_MOUSEMOVE,MK_LBUTTON,vertical);
        SendMessageW(window,WM_LBUTTONUP,0,vertical);
        check(value(hz)==prior_hz&&std::abs(std::stod(value(gain))-(db-3))<1,"compact vertical drag changes gain only");
        const auto compact_gain=value(gain);
        SendMessageW(GetDlgItem(window,400),BM_CLICK,0,0);
        check(value(gain)==prior_gain,"compact undo");
        SendMessageW(GetDlgItem(window,401),BM_CLICK,0,0);
        check(value(gain)==compact_gain,"compact redo");
        SendMessageW(GetDlgItem(window,400),BM_CLICK,0,0);
        SendMessageW(GetDlgItem(window,6471),BM_CLICK,0,0);
        std::cerr<<"[editor] compact faders\n";
        auto compact_fader=GetDlgItem(window,6423);
        check(IsWindowVisible(compact_fader)&&IsWindowVisible(GetDlgItem(window,6503))&&
              !IsWindowVisible(GetDlgItem(window,113))&&!IsWindowVisible(GetDlgItem(window,126))&&
              !IsWindowVisible(gain)&&!GetMenu(window),"compact faders stay inside the EQ panel");
        const int compact_tick=static_cast<int>(SendMessageW(compact_fader,TBM_GETPOS,0,0));
        const int new_tick=compact_tick<240?compact_tick+10:compact_tick-10;
        SendMessageW(compact_fader,TBM_SETPOS,TRUE,new_tick);
        SendMessageW(window,WM_VSCROLL,TB_THUMBPOSITION,reinterpret_cast<LPARAM>(compact_fader));
        check(std::abs(std::stod(value(gain))-(24.-new_tick/10.))<.001&&value(hz)==prior_hz,
              "compact fader edits the same band");
        SendMessageW(GetDlgItem(window,400),BM_CLICK,0,0);
        SendMessageW(GetDlgItem(window,6470),BM_CLICK,0,0);
        check(only_panel()&&value(gain)==prior_gain,"return from compact faders");
        SetWindowPos(window,nullptr,0,0,normal.right-normal.left,normal.bottom-normal.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        check(value(hz)==prior_hz&&value(gain)==prior_gain&&SendMessageW(GetDlgItem(window,113),CB_GETCURSEL,0,0)==prior_preset,"expand preserves selected curve and profile with panel hidden");
        check(app_menu(window)==prior_menu&&IsWindowVisible(GetDlgItem(window,113))&&IsWindowVisible(GetDlgItem(window,126)),
              "restore native menu, preset and master gain");
        check(!IsWindowVisible(GetDlgItem(window,6400))&&!IsWindowVisible(gain),
              "compact round trip keeps both panels hidden");
        SendMessageW(window,WM_COMMAND,6473,0);
        check(IsWindowVisible(gain)&&IsWindowVisible(GetDlgItem(window,6491))&&!IsWindowVisible(GetDlgItem(window,6400))&&
              (panel_state(6473)&MF_CHECKED)&&value(gain)==prior_gain&&value(hz)==prior_hz,
              "restore just the band panel with the original gain and frequency");
        SendMessageW(window,WM_COMMAND,6472,0);
        check(IsWindowVisible(GetDlgItem(window,6400))&&(panel_state(6472)&MF_CHECKED),"restore navigation");
        SendMessageW(compact_fader,TBM_SETPOS,TRUE,new_tick);
        SendMessageW(window,WM_VSCROLL,TB_THUMBPOSITION,reinterpret_cast<LPARAM>(compact_fader));
        SendMessageW(window,WM_VSCROLL,TB_ENDTRACK,reinterpret_cast<LPARAM>(compact_fader));
        check(value(gain)==prior_gain&&value(hz)==prior_hz,"late fader notification cannot edit the restored curve");
        // Also enter from Faders by reducing only the height. The extra menu
        // space must not bring back the console or hide any nodes.
        SendMessageW(window,WM_COMMAND,6471,0);
        check(IsWindowVisible(GetDlgItem(window,6420)),"start compact transition from Faders");
        check(SendMessageW(compact_fader,TBM_GETPOS,0,0)==compact_tick,"restored fader matches the original band");
        GetClientRect(window,&client);
        std::cerr<<"[editor] height-only resize\n";
        const int short_height=normal.bottom-normal.top-client.bottom-dpi.px(1)+dpi.px(610);
        for(unsigned pass=0;pass<3;++pass){
            SetCapture(compact_fader);
            SetWindowPos(window,nullptr,0,0,normal.right-normal.left,short_height,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
            check(GetCapture()!=compact_fader,"compact curve releases the hidden fader");
            check(only_panel(),"height-only resize stays compact when menu space is reclaimed");
            SetWindowPos(window,nullptr,0,0,normal.right-normal.left,normal.bottom-normal.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
            check(app_menu(window)==prior_menu&&IsWindowVisible(GetDlgItem(window,6420)),"restore Faders on expansion");
        }
        SendMessageW(window,WM_COMMAND,6470,0);
        check(value(hz)==prior_hz&&value(gain)==prior_gain&&value(GetDlgItem(window,108))==prior_preamp&&
              SendMessageW(GetDlgItem(window,113),CB_GETCURSEL,0,0)==prior_preset,"resizing preserves settings");
        // La consola amplia usa perillas nativas. Comprobar el último punto
        // incluso si Windows agrupa todos los mensajes de movimiento.
        RECT wide_bounds{0,0,dpi.px(1280),dpi.px(800)};
        check(AdjustWindowRectExForDpi(&wide_bounds,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,TRUE,WS_EX_CONTROLPARENT,dpi.dpi),"dimensiones de la consola");
        check(SetWindowSubclass(window,allow_console_size,1,0),"preparar consola de prueba");
        // Reverse direction without pumping queued paints, as in a border drag.
        std::cerr<<"[editor] wide resize\n";
        SendMessageW(window,WM_ENTERSIZEMOVE,0,0);
        SetFocus(hz);
        SendMessageW(hz,EM_SETSEL,0,1);
        const auto selection=SendMessageW(hz,EM_GETSEL,0,0);
        check(GetFocus()==hz&&LOWORD(selection)==0&&HIWORD(selection)==1,"select a digit before resizing");
        bool resized=true;
        for(int offset:{0,72,-230,18,-318,64,101,320,99,100,0}){
            resized=resized&&SetWindowPos(window,nullptr,0,0,wide_bounds.right-wide_bounds.left+dpi.px(offset),
                wide_bounds.bottom-wide_bounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
            check_resize_background(window);
            if(!high_contrast)check_resize_fields(window,FieldUpdate::full);
        }
        SendMessageW(window,WM_EXITSIZEMOVE,0,0);
        check(GetFocus()==hz&&SendMessageW(hz,EM_GETSEL,0,0)==selection&&value(hz)==prior_hz,
              "wide resize preserves native selection and field text");
        SetFocus(window);
        if(!high_contrast){
            check_resize_fields(window,FieldUpdate::clean);
            check_resize_fields(window,FieldUpdate::partial);
        }
        RemoveWindowSubclass(window,allow_console_size,1);
        RECT wide_client{};
        check(resized&&GetClientRect(window,&wide_client),"redimensionar consola");
        const auto console=view_of(window);
        check(!console.compact,"activar consola amplia");
        const auto within=[&](int id,ljeq::design::Rect r){
            RECT bounds{};auto control=GetDlgItem(window,id);
            if(!control||!IsWindowVisible(control)||!GetWindowRect(control,&bounds))return false;
            MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&bounds),2);
            const auto k=console.scale; // one pixel of rounding on each edge
            return bounds.left>=r.x*k-1&&bounds.top>=r.y*k-1&&
                   bounds.right<=r.right()*k+1&&bounds.bottom<=r.bottom()*k+1;
        };
        const auto& l=console.layout;
        check(within(104,l.editor())&&within(6491,l.editor()),"gain and dial share the band panel");
        check(within(108,l.output())&&within(126,l.output()),"numeric and slider preamp share the output column");
        check(!IsWindowVisible(GetDlgItem(window,6420))&&within(6500,l.strip()),"parametric view keeps the band selectors");
        SendMessageW(GetDlgItem(window,6471),BM_CLICK,0,0);
        auto graphic=l;graphic.graphic=true;
        check(within(6420,graphic.fader_area())&&IsWindowVisible(GetDlgItem(window,6500)),"faders view shows the bank");
        check(value(hz)==prior_hz&&value(gain)==prior_gain,"view switch preserves selection and gain");
        std::cerr<<"[editor] fader tracking\n";
        check_fader_tracking(window,gain,hz);
        std::cerr<<"[editor] precision dial\n";
        const auto dial=GetDlgItem(window,6491);
        check(dial!=nullptr,"crear perilla de ganancia");
        check(IsWindowVisible(dial),"perilla de ganancia visible");
        check(IsWindowEnabled(dial),"perilla de ganancia habilitada");
        const auto tick=static_cast<int>(SendMessageW(dial,TBM_GETPOS,0,0));
        const auto anchor=MAKELPARAM(dpi.px(30),dpi.px(40));
        const auto up=MAKELPARAM(dpi.px(30),dpi.px(4));
        SendMessageW(dial,WM_LBUTTONDOWN,MK_LBUTTON|MK_SHIFT,anchor);
        check(GetCapture()==dial,"captura de la perilla");
        select(window,113,5);
        check(SendMessageW(GetDlgItem(window,113),CB_GETCURSEL,0,0)==prior_preset,"conservar perfil durante el gesto");
        SendMessageW(dial,WM_LBUTTONUP,0,up);
        const auto fine_tick=ljeq::dial_drag_tick(tick,dpi.px(4)-dpi.px(40),dpi.dpi,true);
        check(GetCapture()!=dial&&SendMessageW(dial,TBM_GETPOS,0,0)==fine_tick,"ajuste fino hasta soltar el botón");
        const auto target_gain=ljeq::dial_value(ljeq::DialKind::gain,ljeq::dial_ticks-fine_tick);
        check(std::abs(std::stod(value(gain))-target_gain)<.0001&&value(hz)==prior_hz,"ganancia final sin cambio de frecuencia");
        SendMessageW(window,WM_COMMAND,400,0);
        check(value(gain)==prior_gain,"deshacer ajuste fino");
        SendMessageW(dial,WM_LBUTTONDOWN,MK_LBUTTON,anchor);
        SendMessageW(dial,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(dpi.px(30),dpi.px(32)));
        SendMessageW(dial,WM_LBUTTONUP,0,up);
        check(std::stod(value(gain))>target_gain,"recorrido normal de la perilla");
        SendMessageW(window,WM_COMMAND,400,0);
        check(value(gain)==prior_gain&&value(hz)==prior_hz,"un solo paso por arrastre");
        // Click a frequency without moving the fader, then return to the
        // original band. The selected profile and values must be unchanged.
        SendMessageW(GetDlgItem(window,6500),BM_CLICK,0,0);
        check(value(hz)!=prior_hz,"frequency button selects first band");
        SendMessageW(GetDlgItem(window,6503),BM_CLICK,0,0);
        check(value(hz)==prior_hz&&value(gain)==prior_gain,"frequency selection preserves gain");
        check(SendMessageW(GetDlgItem(window,113),CB_GETCURSEL,0,0)==prior_preset,"frequency selection preserves profile");
        SendMessageW(window,WM_COMMAND,6322,0);
        check(value(GetDlgItem(window,6500))==L"01"&&IsWindowVisible(GetDlgItem(window,6420)),"hidden frequencies keep numbered band controls");
        SendMessageW(window,WM_COMMAND,6322,0);
        check(value(GetDlgItem(window,6500))!=L"01","frequency preference restored");
        SendMessageW(GetDlgItem(window,6470),BM_CLICK,0,0);
        check(!IsWindowVisible(GetDlgItem(window,6420))&&value(hz)==prior_hz&&value(gain)==prior_gain,"return to parametric view");
        std::cerr<<"[editor] comparison and workspace\n";
        SendMessageW(window,WM_COMMAND,403,0); // Save reference A
        const auto overlay=[&](){return GetMenuState(GetSubMenu(app_menu(window),3),6343,MF_BYCOMMAND);};
        check(overlay()!=UINT(-1)&&(overlay()&MF_CHECKED),"comparison overlay enabled");
        SendMessageW(window,WM_COMMAND,6343,0);UpdateWindow(window);
        check(!(overlay()&MF_CHECKED)&&value(gain)==prior_gain,"overlay switch leaves gain intact");
        SendMessageW(window,WM_COMMAND,6343,0);UpdateWindow(window);
        check((overlay()&MF_CHECKED)&&value(hz)==prior_hz,"restored overlay preserves frequency");
        // Save a layout with both optional views off. Verify restore after a
        // menu rebuild and confirm that neither action edits the current EQ.
        const auto curve_only=[&](){return GetMenuState(GetSubMenu(app_menu(window),3),6342,MF_BYCOMMAND);};
        check(curve_only()!=UINT(-1)&&!(curve_only()&MF_CHECKED),"F11 preference survived menu rebuild");
        SendMessageW(window,WM_COMMAND,6343,0);
        const auto toggle_panels=[&](){
            SendMessageW(window,WM_COMMAND,6472,0);
            SendMessageW(window,WM_COMMAND,6473,0);
        };
        toggle_panels();
        SendMessageW(window,WM_COMMAND,6327,0); // Save workspace
        toggle_panels();
        SendMessageW(window,WM_COMMAND,6342,0);
        SendMessageW(window,WM_COMMAND,6343,0);
        check((curve_only()&MF_CHECKED)&&(overlay()&MF_CHECKED),"alternate view settings");
        SendMessageW(window,WM_COMMAND,6328,0); // Restore workspace
        check(!(curve_only()&MF_CHECKED)&&!(overlay()&MF_CHECKED),"restore both view settings");
        check(!IsWindowVisible(GetDlgItem(window,6400))&&!IsWindowVisible(gain)&&
              !(panel_state(6472)&MF_CHECKED)&&!(panel_state(6473)&MF_CHECKED),"restore hidden panels from custom workspace");
        toggle_panels();
        check(value(gain)==prior_gain&&value(hz)==prior_hz&&value(preamp)==prior_preamp,"saved layout excludes EQ values");
        std::cerr<<"[editor] real effects and apps commands\n";
        check_audio_commands(window);
        check(value(gain)==prior_gain&&value(hz)==prior_hz&&value(preamp)==prior_preamp,"cancel effects preserves curve");
        check_secondary_windows(window);
        std::cerr<<"[editor] tray and shutdown\n";
        check_tray();
        check(GetMenuState(GetSubMenu(app_menu(window),0),studio_ui::exit_studio,MF_BYCOMMAND)!=UINT(-1),
              "explicit exit remains accessible");
        const auto saved_gain=value(gain),saved_hz=value(hz);
        for(int attempt=0;attempt<2;++attempt){
            if(attempt==0)SendMessageW(window,WM_SYSCOMMAND,SC_CLOSE,0);
            else SendMessageW(window,WM_CLOSE,0,0);
            check(IsWindow(window)&&(!IsWindowVisible(window)||IsIconic(window)),"close keeps editor alive");
            SendMessageW(window,studio_ui::show_studio,0,0);
            check(IsWindowVisible(window)&&!IsIconic(window),"launching again restores the same editor");
            check(value(gain)==saved_gain&&value(hz)==saved_hz,"close and restore preserve EQ");
        }
        exercised=true;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';}
    if(IsWindow(window))PostMessageW(window,WM_COMMAND,studio_ui::exit_studio,0);
}
}

int main(){
    wchar_t dir[MAX_PATH]{},file[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,dir)||!GetTempFileNameW(dir,L"LEQ",0,file))return 1;
    DeleteFileW(file);
    struct Cleanup {
        const wchar_t* file;
        ~Cleanup(){
            DeleteFileW(file);
            DeleteFileW(studio_ui::profile_backup(file).c_str());
            for(const auto* key:{L".game",L".movies",L".voice"}){
                auto mode=std::filesystem::path(file);mode+=key;
                DeleteFileW(mode.c_str());DeleteFileW(studio_ui::profile_backup(mode).c_str());
                mode+=L".tone";DeleteFileW(mode.c_str());
            }
            DeleteFileW((std::wstring(file)+L".listening-mode").c_str());
            for(const auto* suffix:{L".shortcuts",L".preferences",L".workspace-view",L".workspace-custom",L".tone",L".theme",L".advisor-visibility"}){
                auto path=std::filesystem::path(file);
                path+=suffix;
                DeleteFileW(path.c_str());
            }
        }
    } cleanup{file};
    test_session=file;
#ifdef LJEQ_NATIVE_PREFLIGHT
    check_native_draft(file);
#endif
    if(!SetTimer(nullptr,0,100,exercise))return 1;
    if(studio_ui::run_editor(GetModuleHandleW(nullptr),SW_SHOWNA,file,false)!=0||!exercised)return 1;
    auto keys=std::filesystem::path(file);keys+=L".shortcuts";
    std::string saved_keys;
    check(studio_ui::read_profile_bytes(keys,saved_keys)&&saved_keys=="LJEQ-KEYS-1\nQYSLBARP","custom shortcuts persist independently");
    auto prefs=std::filesystem::path(file);prefs+=L".preferences";
    std::string saved_prefs;
    check(studio_ui::read_profile_bytes(prefs,saved_prefs)&&saved_prefs=="LJEQ-PREFS-1\n100\n0\n","analyzer and update preferences persist independently");
    auto current=std::filesystem::path(file),custom=current;
    current+=L".workspace-view";custom+=L".workspace-custom";
    std::string visible,stored;
    check(studio_ui::read_profile_bytes(current,visible)&&studio_ui::read_profile_bytes(custom,stored)&&
          stored=="LJEQ-VIEW-4\n11110000\n"&&visible=="LJEQ-VIEW-3\n111100\n","workspace flags persist separately from the audio profile");
    ljeq_settings_v1 result{},defaults{};
    unsigned selected=0;
    check(studio_ui::load_profile(file,48000,result,selected)&&selected==3,"persist the last valid edit");
    ljeq::EditorModel rock;
    check(ljeq_defaults(&defaults,sizeof(defaults))==LJEQ_OK&&rock.bind(48000,defaults)&&rock.new_flat_layout(12)&&ljeq::apply_music_preset(rock,1),"reference profile");
    auto expected=rock.draft();
    check(result.bands[3].hz==expected.bands[3].hz,"saved centre remains exactly at its preset frequency");
    expected.bands[3].gain_db=result.bands[3].gain_db;
    expected.bands[3].q=1.75;
    check(std::abs(result.bands[3].hz-dragged_hz)<.01&&std::abs(result.bands[3].gain_db-dragged_gain)<.0001,"persist graph coordinates");
    check(ljeq::ProfileCodec::encode(expected,selected,48000)==ljeq::ProfileCodec::encode(result,selected,48000),"preserve the other bands and global settings");
    ljeq::AdvancedProfile saved{};
    std::string mode;
    check(studio_ui::read_profile_bytes(std::wstring(file)+L".listening-mode",mode)&&mode=="music","remember selected mode");
    check(studio_ui::load_advanced_profile(std::wstring(file)+L".game",48000,saved)&&
          saved.first.bands[saved.first_selected].gain_db==-3,"game edits persisted independently");
    check(studio_ui::load_advanced_profile(std::wstring(file)+L".movies",48000,saved)&&
          saved.domain==LJEQ_EQ_MS,"movie channel split persisted independently");
    std::cout<<"OK: real Windows edit notifications, filter type, mid-drag updates, grouped undo, and full saved curve\n";
}
