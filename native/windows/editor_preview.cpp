// Native Windows Studio; explicit opt-in WASAPI route and muted signal test.
#include "studio_chrome.hpp"
#include "studio_tray.hpp"
#include "gain_fader_paint.hpp"
#include "precision_dial_control.hpp"
#include "startup_preferences.hpp"
#include <windows.h>
#include <psapi.h>
#include <commctrl.h>
#include <uxtheme.h>
#include <iterator>
#include <shellapi.h>
#include <windowsx.h>
#include <dwmapi.h>
#include "studio_render.hpp"
#include "child_layout.hpp"
#include "system_usage.hpp"
#include "default_output.hpp"
#include "output_handoff.hpp"
#include "apo_link.hpp"
#include "dependency_install.hpp"
#ifdef LJEQ_AUTO_DEVICE_ENROLL
#include "auto_device_enroll.hpp"
#endif
#include <ljeq/recovery_budget.hpp>
#include "update_check.hpp"
#include "studio_resources.h"
#include "studio_message.hpp"
#include "editor_window.hpp"
#ifdef LJEQ_NATIVE_PREFLIGHT
#include "native_preflight.hpp"
#include "studio_native_route.hpp"
#include "native_advanced_dialog.hpp"
#include <future>
#include <thread>
#endif
#include <ljeq/dpi_geometry.hpp>
#include <ljeq/studio_layout.hpp>
#include <ljeq/menu_layout.hpp>
#include <ljeq/console_meter.hpp>
#include <ljeq/studio_analysis.hpp>
#include <ljeq/workspace_visibility.hpp>
#include <ljeq/workspace_presets.hpp>
#include <ljeq/graph_geometry.hpp>
#include <ljeq/editor_model.hpp>
#include <ljeq/band_preview.hpp>
#include <ljeq/gain_slider.hpp>
#include <ljeq/edit_history.hpp>
#include <ljeq/music_presets.hpp>
#include <ljeq/equipment_presets.hpp>
#include <ljeq/vocal_presets.hpp>
#include <ljeq/crossfeed_profile.hpp>
#include <ljeq/listening_scene.hpp>
#include <ljeq/night_mode.hpp>
#include <ljeq/adaptive_bass.hpp>
#include <ljeq/ab_profile_level.hpp>
#include "stereo_dialog.hpp"
#include "tone_dialog.hpp"
#include <ljeq/tone_session.hpp>
#include "app_mixer.hpp"
#include "dynamic_dialog.hpp"
#include <ljeq/studio_session.hpp>
#include "route_dialog.hpp"
#include "room_dialog.hpp"
#include <numbers>
#include <ljeq/headroom.hpp>
#include <ljeq/curve_readout.hpp>
#include <ljeq/audio_advisor.hpp>
#include <ljeq/spectrum_advisor.hpp>
#include <limits>
#include "profile_dialog.hpp"
#include "device_profile.hpp"
#include "hifi_workspace_window.hpp"
#include <array>
#include <string>
#include <cwchar>
#include <cwctype>
#include <cerrno>
#include <algorithm>
#include <initializer_list>
#include <memory>
#include <vector>
#include <chrono>
#include <cstring>

namespace {
namespace palette=studio_ui::palette;
constexpr UINT count_id=100,list_id=101,kind_id=102,hz_id=103,gain_id=104,q_id=105,slope_id=106,enable_id=107,preamp_id=108,bypass_id=109,flat_id=111,preset_id=113,save_id=114,load_id=115,test_id=116,route_id=117,stereo_id=118,update_id=119,headroom_id=120,phase_id=121,domain_id=122,channel_id=123,dynamic_id=124,solo_id=125,gain_slider_id=126;
constexpr UINT_PTR signal_timer=41,autosave_timer=42,system_timer=43,notice_timer=44;
constexpr UINT curve_only_cmd=6342,overlay_cmd=6343;
constexpr UINT mixer_cmd=6345,tone_cmd=6346;
static_assert(studio_ui::exit_studio!=tone_cmd&&studio_ui::exit_studio!=mixer_cmd&&tone_cmd!=mixer_cmd);
constexpr UINT scene_base=6350,scene_steps=static_cast<UINT>(ljeq::scene_levels.size());
constexpr UINT scene_count=scene_steps*static_cast<UINT>(ljeq::listening_scenes.size());
constexpr UINT adaptive_bass_base=6370,room_cmd=6395,night_base=6396;
static_assert(room_cmd!=studio_ui::exit_studio);
static_assert(scene_base+scene_count<=adaptive_bass_base&&adaptive_bass_base+ljeq::adaptive_bass_names.size()<=room_cmd);
static_assert(ljeq::adaptive_bass_start+2<=ljeq::night_start&&night_base+ljeq::night_names.size()<=6400);
constexpr UINT undo_cmd=400,redo_cmd=401,compare_cmd=402,store_a_cmd=403;
// Shortcuts are application-local, never global OS hooks.
struct ShortcutAction {UINT command;const wchar_t* name;char initial;};
constexpr std::array<ShortcutAction,8> shortcut_actions{{
    {undo_cmd,L"Deshacer",'Z'},{redo_cmd,L"Rehacer",'Y'},
    {save_id,L"Guardar perfil",'S'},{load_id,L"Cargar perfil",'L'},
    {bypass_id,L"Bypass",'B'},{compare_cmd,L"Comparar A/B",'A'},
    {store_a_cmd,L"Guardar referencia A",'R'},{phase_id,L"Mostrar fase",'P'}
}};
constexpr UINT shortcut_base=6000,shortcut_reset=6300,help_cmd=6301,spectrum_hold_cmd=6302,spectrum_speed_base=6310,auto_updates_cmd=6313,native_advanced_cmd=6314,hifi_workspace_cmd=6315,startup_cmd=6316,copy_diagnostics_cmd=6317,band_multicolor_cmd=6318,band_uniform_cmd=6319,view_spectrum_cmd=6320,view_meters_cmd=6321,view_frequencies_cmd=6322,view_gain_labels_cmd=6323,view_minimal_cmd=6324,view_balanced_cmd=6325,view_professional_cmd=6326,view_save_cmd=6327,view_restore_cmd=6328,advisor_cmd=6329,advisor_visibility_cmd=6330,crossfeed_base=6331,ab_level_cmd=6334,spectrum_advisor_cmd=6335,device_save_cmd=6336,device_load_cmd=6337,retry_recovery_cmd=6338,status_details_cmd=6339,auto_device_profile_cmd=6340,spectrum_peak_cmd=6341;
constexpr UINT console_nav_base=6400,console_band_base=6420,console_dial_base=6490,console_select_base=6500,view_curve=6470,view_graphic=6471,sidebar_cmd=6472,inspector_cmd=6473;
constexpr std::array<UINT,ljeq::ConsoleLayout::navigation_count> console_commands{
    0,hifi_workspace_cmd,dynamic_id,phase_id,compare_cmd,load_id,route_id,advisor_cmd,tone_cmd,mixer_cmd};
static_assert(console_nav_base+console_commands.size()<=console_band_base);
using Shortcuts=std::array<char,shortcut_actions.size()>;
constexpr Shortcuts default_shortcuts(){Shortcuts keys{};for(unsigned i=0;i<keys.size();++i)keys[i]=shortcut_actions[i].initial;return keys;}
bool valid_shortcuts(const Shortcuts& keys){
    for(unsigned i=0;i<keys.size();++i){
        if(keys[i]!='-'&&(keys[i]<'A'||keys[i]>'Z'))return false;
        for(unsigned j=0;j<i;++j)if(keys[i]!='-'&&keys[i]==keys[j])return false;
    }
    return true;
}
std::filesystem::path shortcuts_path(std::filesystem::path session){
    if(!session.empty())session+=L".shortcuts";
    return session;
}
Shortcuts load_shortcuts(const std::filesystem::path& session){
    try{
        std::string raw;const auto path=shortcuts_path(session);
        if(path.empty()||!studio_ui::read_profile_bytes(path,raw)||!raw.starts_with("LJEQ-KEYS-1\n")||
           raw.size()!=12+shortcut_actions.size())return default_shortcuts();
        Shortcuts keys{};std::copy_n(raw.begin()+12,keys.size(),keys.begin());
        if(valid_shortcuts(keys))return keys;
    }catch(...){}
    return default_shortcuts();
}
bool save_shortcuts(const std::filesystem::path& session,const Shortcuts& keys){
    try{
        const auto path=shortcuts_path(session);
        return !path.empty()&&valid_shortcuts(keys)&&studio_ui::save_profile(path,std::string("LJEQ-KEYS-1\n")+std::string(keys.begin(),keys.end()));
    }catch(...){return false;}
}
// Missing or unreadable preferences must not opt a new PC into network access.
struct Preferences {unsigned spectrum_ms=50;bool auto_updates=false;};
std::filesystem::path preferences_path(std::filesystem::path session){
    if(!session.empty())session+=L".preferences";
    return session;
}
Preferences load_preferences(const std::filesystem::path& session){
    try{
        std::string raw;const auto path=preferences_path(session);
        if(path.empty()||!studio_ui::read_profile_bytes(path,raw))return {};
        for(unsigned ms:{50u,100u,200u})for(bool auto_update:{false,true})
            if(raw=="LJEQ-PREFS-1\n"+std::to_string(ms)+"\n"+(auto_update?"1\n":"0\n"))return {ms,auto_update};
    }catch(...){}
    return {};
}
bool save_preferences(const std::filesystem::path& session,const Preferences& p){
    try{
        const auto path=preferences_path(session);
        return !path.empty()&&(p.spectrum_ms==50||p.spectrum_ms==100||p.spectrum_ms==200)&&
            studio_ui::save_profile(path,"LJEQ-PREFS-1\n"+std::to_string(p.spectrum_ms)+"\n"+(p.auto_updates?"1\n":"0\n"));
    }catch(...){return false;}
}
// Independent appearance setting: older versions can still read audio and other preferences.
std::filesystem::path band_appearance_path(std::filesystem::path session){
    if(!session.empty())session+=L".band-appearance";
    return session;
}
bool load_uniform_bands(const std::filesystem::path& session){
    try{
        std::string raw;const auto path=band_appearance_path(session);
        return path.empty()||!studio_ui::read_profile_bytes(path,raw)||raw!="LJEQ-BANDS-1\nmulticolor\n";
    }catch(...){return true;}
}
bool save_uniform_bands(const std::filesystem::path& session,bool uniform){
    try{
        const auto path=band_appearance_path(session);
        return !path.empty()&&studio_ui::save_profile(path,uniform?"LJEQ-BANDS-1\nuniform\n":"LJEQ-BANDS-1\nmulticolor\n");
    }catch(...){return false;}
}
std::filesystem::path workspace_view_path(std::filesystem::path session){
    if(!session.empty())session+=L".workspace-view";
    return session;
}
ljeq::WorkspaceVisibility load_workspace_view(const std::filesystem::path& session){
    try{
        std::string raw;const auto path=workspace_view_path(session);
        if(!path.empty()&&studio_ui::read_profile_bytes(path,raw))return ljeq::WorkspaceVisibility::decode(raw);
    }catch(...){}
    return {};
}
bool save_workspace_view(const std::filesystem::path& session,const ljeq::WorkspaceVisibility& view){
    try{
        const auto path=workspace_view_path(session);
        return !path.empty()&&studio_ui::save_profile(path,std::string(view.encode()));
    }catch(...){return false;}
}
std::filesystem::path saved_workspace_path(std::filesystem::path session){
    if(!session.empty())session+=L".workspace-custom";
    return session;
}
bool read_saved_workspace(const std::filesystem::path& session,ljeq::WorkspaceVisibility& view){
    try{
        std::string raw;const auto path=saved_workspace_path(session);
        return !path.empty()&&studio_ui::read_profile_bytes(path,raw)&&ljeq::decode_saved_workspace(raw,view);
    }catch(...){return false;}
}
bool write_saved_workspace(const std::filesystem::path& session,const ljeq::WorkspaceVisibility& view){
    try{
        const auto path=saved_workspace_path(session);
        return !path.empty()&&studio_ui::save_profile(path,view.encode());
    }catch(...){return false;}
}
std::filesystem::path advisor_visibility_path(std::filesystem::path session){
    if(!session.empty())session+=L".advisor-visibility";
    return session;
}
bool load_advisor_visibility(const std::filesystem::path& session){
    try{
        std::string raw;const auto path=advisor_visibility_path(session);
        return path.empty()||!studio_ui::read_profile_bytes(path,raw)||raw!="LJEQ-ADVISOR-1\nhidden\n";
    }catch(...){return true;}
}
bool save_advisor_visibility(const std::filesystem::path& session,bool visible){
    try{
        const auto path=advisor_visibility_path(session);
        return !path.empty()&&studio_ui::save_profile(path,visible?"LJEQ-ADVISOR-1\nvisible\n":"LJEQ-ADVISOR-1\nhidden\n");
    }catch(...){return false;}
}
struct EditSnapshot {ljeq_settings_v1 settings{};unsigned selected=0;ljeq_settings_v1 other{};unsigned other_selected=0,domain=0,active=0;ljeq::DynamicBands dynamic{};std::shared_ptr<const ljeq::ToneLayer> tone{};};
constexpr unsigned test_rate=48000,test_frames=2400;
constexpr COLORREF bg=palette::canvas, panel=palette::panel, grid=palette::rule, fg=palette::silver, muted=palette::muted, accent=palette::aqua;
constexpr std::array<COLORREF,LJEQ_MAX_BANDS> colors={RGB(242,151,112),RGB(235,184,104),RGB(190,209,112),RGB(111,209,155),RGB(68,222,194),RGB(83,196,230),RGB(110,162,247),RGB(157,145,248),RGB(204,145,240),RGB(241,144,191),RGB(239,139,143),RGB(219,192,131),RGB(255,127,181),RGB(139,218,243),RGB(160,225,113),RGB(184,163,255),
    RGB(245,157,101),RGB(247,184,112),RGB(226,200,117),RGB(192,212,130),RGB(139,219,154),
    RGB(91,216,188),RGB(81,205,218),RGB(91,183,239),RGB(129,162,252),RGB(160,151,246),
    RGB(191,143,239),RGB(223,143,216),RGB(245,142,182),RGB(244,146,152),RGB(245,180,132)};
HFONT font(int size,int weight=FW_NORMAL){return CreateFontW(-size,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");}
COLORREF tint(COLORREF c,COLORREF base,int percent){
    const auto mix=[&](int a,int b){return (a*percent+b*(100-percent))/100;};
    return RGB(mix(GetRValue(c),GetRValue(base)),mix(GetGValue(c),GetGValue(base)),mix(GetBValue(c),GetBValue(base)));
}
// Keep native menu interaction, but render the application palette ourselves.
// Original strings remain in the menu for accessibility and inspection.
struct MenuLabel {std::wstring text,shortcut;UINT32 mnemonic=UINT32(-1);};
MenuLabel menu_label(const std::wstring& raw){
    MenuLabel result;
    for(size_t i=0;i<raw.size();++i){
        if(raw[i]==L'\t'){result.shortcut=raw.substr(i+1);break;}
        if(raw[i]==L'&'&&i+1<raw.size()){
            if(raw[i+1]==L'&'){result.text+=L'&';++i;continue;}
            if(result.mnemonic==UINT32(-1))result.mnemonic=static_cast<UINT32>(result.text.size());
            continue;
        }
        result.text+=raw[i];
    }
    return result;
}
struct MenuPaintItem {
    std::wstring label;
    MenuLabel parts;
    bool bar=false,submenu=false;
    int glyph=-1;
    mutable UINT measured_width=0;
    mutable float key_width=-1;
};
using MenuPaintItems=std::vector<std::unique_ptr<MenuPaintItem>>;
const MenuPaintItem* owned_menu_item(ULONG_PTR data,const MenuPaintItems& owned,const MenuPaintItems* pending=nullptr){
    if(!data)return nullptr;
    const auto find=[&](const MenuPaintItems& items)->const MenuPaintItem*{
        const auto match=std::find_if(items.begin(),items.end(),[&](const auto& p){return reinterpret_cast<ULONG_PTR>(p.get())==data;});
        return match==items.end()?nullptr:match->get();
    };
    if(const auto* item=find(owned))return item;
    return pending?find(*pending):nullptr;
}
bool theme_menu(HMENU menu,HBRUSH bar_background,HBRUSH popup_background,MenuPaintItems& items,bool bar){
    MENUINFO info{};info.cbSize=sizeof(info);info.fMask=MIM_BACKGROUND;info.hbrBack=bar?bar_background:popup_background;
    if(!SetMenuInfo(menu,&info))return false;
    for(int i=0;i<GetMenuItemCount(menu);++i){
        wchar_t label[256]{};
        MENUITEMINFOW mi{};mi.cbSize=sizeof(mi);mi.fMask=MIIM_FTYPE|MIIM_SUBMENU|MIIM_STRING;mi.dwTypeData=label;mi.cch=255;
        if(!GetMenuItemInfoW(menu,i,TRUE,&mi))return false;
        if(mi.fType&MFT_SEPARATOR)continue;
        auto data=std::make_unique<MenuPaintItem>();data->label=label;data->parts=menu_label(data->label);data->bar=bar;data->submenu=mi.hSubMenu!=nullptr;data->glyph=bar?i:-1;
        auto* ptr=data.get();items.push_back(std::move(data));
        MENUITEMINFOW style{};style.cbSize=sizeof(style);style.fMask=MIIM_FTYPE|MIIM_DATA;
        style.fType=mi.fType|MFT_OWNERDRAW;style.dwItemData=reinterpret_cast<ULONG_PTR>(ptr);
        if(!SetMenuItemInfoW(menu,i,TRUE,&style))return false;
        if(mi.hSubMenu&&!theme_menu(mi.hSubMenu,bar_background,popup_background,items,false))return false;
    }
    return true;
}
int menu_px(HWND hwnd,int n){return MulDiv(n,GetDpiForWindow(hwnd)?GetDpiForWindow(hwnd):96,96);}
using ljeq::MenuStyle;
studio_ui::Canvas& menu_canvas(){static thread_local studio_ui::Canvas canvas;return canvas;}
// A single regular-weight type scale for the menu and its drop-downs.
HFONT menu_font(HWND hwnd,bool){
    return CreateFontW(-menu_px(hwnd,14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");
}
bool measure_menu(HWND hwnd,MEASUREITEMSTRUCT& m,const MenuPaintItems& owned,const MenuPaintItems* pending){
    if(m.CtlType!=ODT_MENU)return false;
    const auto* data=owned_menu_item(m.itemData,owned,pending);if(!data)return false;
    const auto& item=*data;
    const auto& label_text=item.parts;
    float label_width=0,shortcut_width=0;
    auto& canvas=menu_canvas();
    if(canvas.menu_measure(label_text.text.c_str(),static_cast<UINT32>(label_text.text.size()),label_width)&&
       (label_text.shortcut.empty()||canvas.menu_measure(label_text.shortcut.c_str(),static_cast<UINT32>(label_text.shortcut.size()),shortcut_width))){
        item.key_width=shortcut_width;
        m.itemWidth=static_cast<UINT>(menu_px(hwnd,MenuStyle::width(item.bar,label_width,shortcut_width)));
        item.measured_width=m.itemWidth;
        m.itemHeight=static_cast<UINT>(menu_px(hwnd,MenuStyle::height(item.bar)));return true;
    }
    auto dc=GetDC(hwnd);if(!dc)return false;
    auto f=menu_font(hwnd,item.bar);auto prev=f?SelectObject(dc,f):nullptr;
    const auto tab=item.label.find(L'\t');
    RECT label{};DrawTextW(dc,item.label.c_str(),tab==std::wstring::npos?-1:static_cast<int>(tab),&label,DT_CALCRECT|DT_SINGLELINE);
    int width=label.right-label.left;
    if(tab!=std::wstring::npos){
        RECT shortcut{};DrawTextW(dc,item.label.c_str()+tab+1,-1,&shortcut,DT_CALCRECT|DT_SINGLELINE);
        width+=shortcut.right-shortcut.left+menu_px(hwnd,MenuStyle::shortcut_gap);
    }
    if(prev)SelectObject(dc,prev);if(f)DeleteObject(f);ReleaseDC(hwnd,dc);
    // USER32 may constrain the physical bar height; drawing fits the actual row.
    m.itemWidth=static_cast<UINT>(width+menu_px(hwnd,MenuStyle::padding(item.bar)+MenuStyle::text_reserve));
    item.measured_width=m.itemWidth;
    m.itemHeight=static_cast<UINT>(menu_px(hwnd,MenuStyle::height(item.bar)));
    return true;
}
// Vector paths use a 16-DIP viewport; Direct2D rasterizes at the current
// monitor DPI, with per-primitive antialiasing. No stored bitmap/icon font.
void paint_menu_vector(studio_ui::Canvas& canvas,float left,float top,float size,int glyph,COLORREF fg_color,COLORREF backdrop){
    if(glyph<0||glyph>4||size<8.f)return;
    const float scale=size/16.f;
    const auto path=[&](std::initializer_list<D2D1_POINT_2F> points){
        std::array<D2D1_POINT_2F,32> mapped{};
        if(points.size()>mapped.size())return;
        size_t index=0;for(const auto& p:points)mapped[index++]={left+p.x*scale,top+p.y*scale};
        canvas.menu_path(std::span<const D2D1_POINT_2F>(mapped.data(),index),fg_color,1.35f*scale);
    };
    const auto line=[&](float x,float y,float xx,float yy){const std::array<D2D1_POINT_2F,2> points{{{left+x*scale,top+y*scale},{left+xx*scale,top+yy*scale}}};canvas.menu_path(points,fg_color,1.35f*scale);};
    const auto circle=[&](float x,float y,float radius){canvas.circle(left+x*scale,top+y*scale,radius*scale,backdrop,fg_color,1.4f*scale);};
    switch(glyph){
    case 0: // Folder
        path({{1.5f,13},{1.5f,3.5f},{6,3.5f},{8,5.5f},{14.5f,5.5f},{14.5f,13},{1.5f,13}});break;
    case 1: // Audio
        path({{1,8},{3,8},{5,3},{8,13},{11,5},{13,8},{15,8}});break;
    case 2: // Tools
        for(int i=0;i<3;++i){
            const float x=3.f+5.f*i,y=i==1?10.f:5.f;
            line(x,1.5f,x,y-1.8f);line(x,y+1.8f,x,14.5f);
            path({{x-1.7f,y-1.8f},{x+1.7f,y-1.8f},{x+1.7f,y+1.8f},{x-1.7f,y+1.8f},{x-1.7f,y-1.8f}});
        }break;
    case 3: // Settings: cog silhouette and bore
        path({{6,1.5f},{10,1.5f},{10.5f,3.7f},{12,4.5f},{14,4},{15.2f,7},{13.5f,8.5f},{13.5f,10},{14.5f,11.5f},{12.3f,14},{10.2f,13.2f},{8.5f,14.5f},{6,14.5f},{5.5f,12.8f},{3.5f,12},{1.5f,12.5f},{.8f,9.5f},{2.5f,8},{2.5f,6.5f},{1.5f,4.8f},{4,3},{5.5f,3.5f},{6,1.5f}});
        circle(8,8,2.5f);break;
    case 4: // Help
        circle(8,8,6.5f);
        path({{5.7f,5.8f},{6.5f,4.7f},{9.4f,4.7f},{10.5f,6.1f},{9.5f,7.4f},{8,8.5f},{8,9.7f}});
        line(8,11.5f,8,12.5f);break;
    }
}
bool paint_menu_d2d(HWND hwnd,const DRAWITEMSTRUCT& d,const MenuPaintItem& item){
    const unsigned dpi=GetDpiForWindow(hwnd)?GetDpiForWindow(hwnd):96;
    const float factor=96.f/static_cast<float>(dpi);
    const float width=(d.rcItem.right-d.rcItem.left)*factor,height=(d.rcItem.bottom-d.rcItem.top)*factor;
    if(width<=0||height<=0)return false;
    auto& canvas=menu_canvas();
    if(!canvas.begin(d.hDC,d.rcItem,dpi))return false;
    const bool disabled=(d.itemState&(ODS_DISABLED|ODS_GRAYED))!=0;
    const bool highlighted=!disabled&&(d.itemState&(ODS_SELECTED|ODS_HOTLIGHT))!=0;
    const COLORREF background=item.bar?bg:panel;
    const COLORREF highlight=palette::hover;
    const COLORREF text_color=disabled?palette::disabled:highlighted?palette::light:palette::silver;
    canvas.clear(background);
    if(highlighted){const float inset=item.bar?2.f:4.f;canvas.menu_fill(inset,1.5f,width-2.f*inset,height-3.f,highlight,4.f);}
    const auto& label=item.parts;
    BOOL always_cues=FALSE;
    if(item.bar)SystemParametersInfoW(SPI_GETKEYBOARDCUES,0,&always_cues,0);
    const bool hide_cues=ljeq::hide_mnemonics(item.bar,always_cues!=FALSE,(GetKeyState(VK_MENU)&0x8000)!=0,(d.itemState&ODS_NOACCEL)!=0);
    const float shift=item.bar&&item.measured_width?MenuStyle::offset(width,item.measured_width*factor):0.f;
    const float left=shift+static_cast<float>(item.bar?MenuStyle::bar_left:MenuStyle::popup_left),right=static_cast<float>(item.bar?MenuStyle::bar_right:MenuStyle::popup_right);
    if(item.bar){
        const float size=std::min(static_cast<float>(MenuStyle::icon_size),height-4.f);
        paint_menu_vector(canvas,shift+MenuStyle::inset+(MenuStyle::icon_size-size)*.5f,(height-size)*.5f,size,item.glyph,
            disabled?palette::disabled:highlighted?text_color:palette::muted,highlighted?highlight:background);
    }
    // Cache the shortcut width in DIPs. Rebuilding the menu for a new
    // binding or monitor also rebuilds the parsed strings and measurements.
    bool ok=true;
    if(!label.shortcut.empty()&&item.key_width<0)
        ok=canvas.menu_measure(label.shortcut.c_str(),static_cast<UINT32>(label.shortcut.size()),item.key_width);
    const float shortcut_width=std::max(0.f,item.key_width);
    const float label_width=width-left-right-(label.shortcut.empty()?0.f:shortcut_width+static_cast<float>(MenuStyle::shortcut_gap));
    ok=canvas.menu_text(label.text.c_str(),static_cast<UINT32>(label.text.size()),left,0,label_width,height,text_color,false,hide_cues?UINT32(-1):label.mnemonic)&&ok;
    if(!label.shortcut.empty()&&ok){
        const float key_x=width-right-shortcut_width;
        const float key_h=std::min(float(MenuStyle::key_height),height-4.f);
        canvas.menu_fill(key_x-MenuStyle::key_padding,(height-key_h)*.5f,
            shortcut_width+2.f*MenuStyle::key_padding,key_h,highlighted?palette::inset:palette::raised,4.f);
        ok=canvas.menu_text(label.shortcut.c_str(),static_cast<UINT32>(label.shortcut.size()),
            key_x-1.f,0,shortcut_width+1.f,height,disabled?palette::disabled:highlighted?palette::light:muted,true);
    }
    if(!item.bar&&(d.itemState&ODS_CHECKED)){
        const float mid=height*.5f;
        const std::array<D2D1_POINT_2F,3> check{{{9.f,mid},{12.f,mid+3.f},{18.f,mid-3.f}}};
        canvas.menu_fill(5.f,mid-8.f,17.f,16.f,disabled?palette::raised:palette::active,4.f);
        canvas.menu_path(check,disabled?palette::disabled:accent,1.6f);
    }
    // USER32 owns the submenu arrow and menu window boundary. Keep native
    // input, focus and accessibility; fall back to GDI if the D2D target fails.
    const bool painted=canvas.end();
    return ok&&painted;
}
void draw_menu_vector(HWND hwnd,HDC dc,RECT pixels,int glyph,COLORREF fg_color,COLORREF backdrop){
    if(glyph<0||glyph>4)return;
    auto& canvas=menu_canvas();
    const auto render_dpi=static_cast<unsigned>(std::max(1,MulDiv(pixels.right-pixels.left,96,16)));
    if(!canvas.begin(dc,pixels,render_dpi))return;
    canvas.clear(backdrop);
    paint_menu_vector(canvas,0,0,16.f,glyph,fg_color,backdrop);
    canvas.end();
}
bool draw_menu(HWND hwnd,const DRAWITEMSTRUCT& d,HBRUSH bar_background,HBRUSH popup_background,const MenuPaintItems& owned,const MenuPaintItems* pending){
    if(d.CtlType!=ODT_MENU)return false;
    const auto* data=owned_menu_item(d.itemData,owned,pending);if(!data)return false;
    const auto& item=*data;
    if(paint_menu_d2d(hwnd,d,item))return true;
    const bool selected=(d.itemState&ODS_SELECTED)!=0,disabled=(d.itemState&(ODS_DISABLED|ODS_GRAYED))!=0;
    const auto dc=d.hDC;const int saved=SaveDC(dc);if(!saved)return false;
    FillRect(dc,&d.rcItem,item.bar?bar_background:popup_background);
    const bool highlighted=!disabled&&(selected||(d.itemState&ODS_HOTLIGHT)!=0);
    if(highlighted){
        RECT tile=d.rcItem;
        InflateRect(&tile,-menu_px(hwnd,item.bar?2:3),-std::max(1,menu_px(hwnd,item.bar?1:2)));
        if(tile.right>tile.left&&tile.bottom>tile.top){
            if(auto brush=CreateSolidBrush(palette::hover)){
                const auto old_brush=SelectObject(dc,brush);
                const auto old_pen=SelectObject(dc,GetStockObject(NULL_PEN));
                RoundRect(dc,tile.left,tile.top,tile.right,tile.bottom,menu_px(hwnd,5),menu_px(hwnd,5));
                SelectObject(dc,old_pen);SelectObject(dc,old_brush);DeleteObject(brush);
            }
        }
    }
    auto f=menu_font(hwnd,item.bar);if(f)SelectObject(dc,f);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,disabled?palette::disabled:highlighted?palette::light:palette::silver);
    RECT r=d.rcItem;
    if(item.bar){
        const int available=static_cast<int>(r.bottom-r.top)-2*std::max(1,menu_px(hwnd,2));
        const int size=std::min(menu_px(hwnd,MenuStyle::icon_size),available);
        if(item.measured_width)r.left+=static_cast<int>(MenuStyle::offset(float(r.right-r.left),float(item.measured_width)));
        const int left=r.left+menu_px(hwnd,MenuStyle::inset)+(menu_px(hwnd,MenuStyle::icon_size)-size)/2,top=(r.top+r.bottom-size)/2;
        const RECT glyph_rect{left,top,left+size,top+size};
        if(size>=menu_px(hwnd,8)&&glyph_rect.right<=r.right&&glyph_rect.bottom<=r.bottom){
            draw_menu_vector(hwnd,dc,glyph_rect,item.glyph,
                disabled?palette::disabled:highlighted?palette::light:palette::muted,
                highlighted?palette::hover:bg);
        }
        r.left+=menu_px(hwnd,MenuStyle::bar_left);r.right-=menu_px(hwnd,MenuStyle::bar_right);
    }else{r.left+=menu_px(hwnd,MenuStyle::popup_left);r.right-=menu_px(hwnd,MenuStyle::popup_right);}
    const auto tab=item.label.find(L'\t');
    // Keep the native mnemonic strings and handling; hide visual cues on the
    // bar until Alt is pressed, unless the user prefers permanent cues.
    BOOL always_cues=FALSE;
    if(item.bar)SystemParametersInfoW(SPI_GETKEYBOARDCUES,0,&always_cues,0);
    const bool hide_cues=ljeq::hide_mnemonics(item.bar,always_cues!=FALSE,(GetKeyState(VK_MENU)&0x8000)!=0,(d.itemState&ODS_NOACCEL)!=0);
    const UINT flags=DT_SINGLELINE|DT_VCENTER|(hide_cues?DT_HIDEPREFIX:0);
    if(tab==std::wstring::npos)DrawTextW(dc,item.label.c_str(),-1,&r,flags|DT_LEFT);
    else{
        RECT key=r;
        DrawTextW(dc,item.label.c_str()+tab+1,-1,&key,DT_SINGLELINE|DT_CALCRECT|DT_NOPREFIX);
        const int key_width=key.right-key.left;
        key=r;key.left=key.right-key_width;
        RECT face=key;
        InflateRect(&face,menu_px(hwnd,MenuStyle::key_padding),0);
        const int mid=(key.top+key.bottom)/2;
        const auto half=std::min(menu_px(hwnd,MenuStyle::key_height/2),std::max(1,int(key.bottom-key.top)/2-2));
        face.top=mid-half;face.bottom=mid+half;
        studio_ui::chrome::fill(dc,face,highlighted?palette::inset:palette::raised);
        r.right=key.left-menu_px(hwnd,MenuStyle::shortcut_gap);
        DrawTextW(dc,item.label.c_str(),static_cast<int>(tab),&r,flags|DT_LEFT|DT_END_ELLIPSIS);
        SetTextColor(dc,disabled?palette::disabled:highlighted?palette::light:muted);
        DrawTextW(dc,item.label.c_str()+tab+1,-1,&key,DT_SINGLELINE|DT_VCENTER|DT_RIGHT|DT_NOPREFIX);
    }
    if(!item.bar&&(d.itemState&ODS_CHECKED)){
        RECT mark=d.rcItem;mark.right=mark.left+menu_px(hwnd,MenuStyle::popup_left);
        SetTextColor(dc,accent);DrawTextW(dc,L"✓",-1,&mark,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
    }
    // The native menu manager draws the submenu arrow outside our text area.
    RestoreDC(dc,saved);if(f)DeleteObject(f);
    return true;
}
// Owner-drawn menus need explicit mnemonic handling. Only use item data
// belonging to this Studio instance; leave the system menu to Windows.
std::optional<LRESULT> menu_mnemonic(HMENU menu,wchar_t key,const MenuPaintItems& owned){
    for(int i=0;i<GetMenuItemCount(menu);++i){
        MENUITEMINFOW mi{};mi.cbSize=sizeof(mi);mi.fMask=MIIM_DATA|MIIM_STATE|MIIM_FTYPE;
        if(!GetMenuItemInfoW(menu,i,TRUE,&mi)||!(mi.fType&MFT_OWNERDRAW)||(mi.fState&(MFS_DISABLED|MFS_GRAYED)))continue;
        const auto match=std::find_if(owned.begin(),owned.end(),[&](const auto& p){return reinterpret_cast<ULONG_PTR>(p.get())==mi.dwItemData;});
        if(match==owned.end())continue;
        const auto& label=(*match)->label;
        for(size_t k=0;k+1<label.size();++k){
            if(label[k]!=L'&')continue;
            if(label[k+1]==L'&'){++k;continue;}
            if(std::towupper(label[k+1])==std::towupper(key))return MAKELRESULT(i,MNC_EXECUTE);
            break;
        }
    }
    return {};
}
struct App {
    ljeq::EditorModel model;
    studio_ui::HiFiWorkspaceWindow hifi_workspace;
    ljeq_settings_v1 other{};
    unsigned other_selected=0,domain=0,active=0;
    ljeq::DynamicBands dynamic{};
    ljeq::EditHistory<EditSnapshot> history;
    std::optional<EditSnapshot> compare_slot;
    std::shared_ptr<const ljeq::ToneLayer> tone;
    bool editing_a=false;
    HWND invalid_field=nullptr;
    const wchar_t* allowed_range=nullptr;
    unsigned reference_rate=0;
    std::array<double,1025> reference_curve{};
    bool reference_valid=false;
    wchar_t notice[192]{};
    bool notice_warning=false,resizing=false;
    bool drag_recorded=false,session_dirty=false,session_ready=false;
    studio_ui::Recovery session_recovery=studio_ui::Recovery::missing;
    std::filesystem::path session_path;
    Shortcuts shortcuts=default_shortcuts();
    Preferences preferences;
    bool auto_device_profiles=false;
    studio_ui::AutomaticDeviceProfileGate auto_device_gate;
    const wchar_t* auto_device_result=L"No automatic selection yet";
    bool uniform_bands=true;
    bool advisor_visible=true;
    ljeq::WorkspaceVisibility workspace_view;
    MenuPaintItems menu_paint_items;
    const MenuPaintItems* pending_menu_paint_items=nullptr;
    bool menu_loop_active=false,menu_dpi_dirty=false,switching_menu=false;
    HMENU detached_menu=nullptr;
    int menu_pixels=0;
    unsigned menu_dpi=0;
    HMENU main_menu(HWND hwnd)const noexcept{return detached_menu?detached_menu:GetMenu(hwnd);}
    ljeq::StudioSession session;
    studio_ui::live_detail::LiveRoute live;
    studio_ui::StudioTray tray;
    studio_ui::DefaultOutput monitor;
    std::future<studio_ui::auto_output::Route> output_scan;
    studio_ui::handoff::ReturnPath return_path;
    bool return_checked=false,return_starting=false;
    std::wstring live_output_id,auto_output_id,auto_master_id,auto_capture_id;
    bool auto_paused=false;
    std::unique_ptr<studio_ui::auto_output::Watcher> output_watcher;
    ljeq::OutputRecovery output_recovery;
    bool stale_output_scan=false;
    studio_ui::ApoLink apo;
    studio_ui::DependencyInstall dependency;
#ifdef LJEQ_AUTO_DEVICE_ENROLL
    studio_ui::AutoDeviceEnroll auto_enroll;
#endif
    ljeq::RecoveryBudget profile_recovery;
    unsigned long long recovery_failures=0,recovery_successes=0,recovery_manual_requests=0;
    bool profile_retry_outstanding=false,dependency_offered=false,dependency_prompt=false,factory_offer_shown=false;
    studio_ui::UpdateCheck updates;
#ifdef LJEQ_NATIVE_PREFLIGHT
    std::future<ljeq::windows::NativePreflightReport> native_scan;
    std::optional<ljeq::windows::NativePreflightReport> native_report;
    studio_ui::NativeScanBinding native_requested;
    ULONGLONG native_retry=0;
    std::unique_ptr<ljeq::windows::StudioNativeRoute> native_route;
    bool native_lab_failed=false;
    bool native_trial_fallback_consent=false;
    std::wstring native_fallback_notice;
#endif
    bool background_services=true,system_dirty=true,native_lab=false;
    const wchar_t* monitor_label=L"Buscando salida";
    bool minimized=false;
    unsigned long long minimized_live_visual_ticks_skipped=0;
    studio_ui::SystemUsageSampler system_usage_sampler;
    studio_ui::SystemUsage system_usage;
    ULONGLONG next_system_usage=0;
    uint64_t next_idle_visual=0;
    ULONGLONG startup_deadline=0;
    std::string output_guid;
    std::wstring output_id;
    unsigned output_channels=0;
    ljeq::deployment::NativePresence output_native=ljeq::deployment::NativePresence::unknown;
    ljeq::ApoStage output_stage=ljeq::ApoStage::post_mix;
    ULONGLONG next_profile_retry=0,next_update_check=0,next_apo_discovery=0,next_monitor_retry=0;
    unsigned live_rate=48000;
    std::wstring live_format,live_device,display_output;
    unsigned display_rate=0;
    ljeq::StudioSession::Reading reading{};
    std::array<float,test_frames*2> signal_in{},signal_out{};
    uint64_t signal_position=0;
    bool session_pending=false;
    bool solo=false;ULONGLONG solo_deadline=0;
    bool audio_probe=false;ULONGLONG probe_deadline=0;
    studio_ui::BackBuffer main_buffer,control_buffer;
    studio_ui::Canvas main_canvas,control_canvas;
    ljeq::EditorCurveCache curve_cache;
    ljeq::CurveReadout curve_readout;
    bool vector_rendered=false,curve_valid=false,curve_has_phase=false;
    std::array<double,4096> cached_curve{},cached_phase{};
    // App lives on the heap. Reuse one polyline per renderer for fill,
    // response and phase instead of large arrays on nested Win32 callbacks.
    std::array<POINT,4098> gdi_path{};
    std::array<D2D1_POINT_2F,4098> vector_path{};
    bool painting=false,paint_again=false;
    unsigned curve_count=601;
    bool show_phase=false;
    std::optional<ljeq::StudioSession::Reading> frozen_spectrum,spectrum_display;
    ULONGLONG next_spectrum_sample=0;
    bool peak_hold=false;
    ljeq::analysis::SpectrumPeaks peaks;
    HWND count{},kind{},hz{},gain{},q{},slope{},enabled{},preamp{},bypass{},edit_hint{},headroom{},phase{},domain_button{},channel_button{},dynamic_button{},solo_button{},flat{},status{},preset{},save{},load{},test{},route{},stereo{},update{};
    HWND gain_slider{},tooltips{};
    bool gain_tracking=false;
    std::array<HWND,LJEQ_MAX_BANDS> band_faders{},band_values{};
    std::array<HWND,3> precision_dials{};
    int dial_tracking=-1;
    std::array<HWND,console_commands.size()> console_nav{};
    int band_tracking=-1,bank_width=0,bank_height=0;
    unsigned bank_count=0,bank_selection=LJEQ_MAX_BANDS;
    bool bank_uniform=true,bank_meters=true,bank_frequencies=true;
    std::wstring saved_name,custom_label=L"Personalizado";
    unsigned active_preset=0;
    std::array<HWND,6> labels{};
    std::array<HWND,4> history_buttons{};
    HFONT body=font(14),title=font(25,FW_SEMIBOLD),value=font(19,FW_SEMIBOLD),caption_font=font(12);
    HFONT native_body=nullptr,native_caption=nullptr;
    bool graphic=false,compact_graphic=false;
    HWND view_buttons[2]{},sidebar_toggle=nullptr,inspector_toggle=nullptr;
    unsigned focus_band=LJEQ_MAX_BANDS;
    std::array<double,321> focus_curve{};
    bool focus_valid=false;
    bool edit_enabled=true,edit_bypass=false,syncing_fields=false;
    bool band_menu_open=false,band_menu_cancelled=false,band_change_queued=false;
    HWND typing_group=nullptr;
    HBRUSH background=CreateSolidBrush(bg);
    HBRUSH field_background=CreateSolidBrush(panel);
    unsigned selected=0,hovered_band=LJEQ_MAX_BANDS;
    ljeq::analysis::FrozenPeak frozen_peak{};
    std::optional<ljeq::CurveProbe> curve_probe;
    void clear_graph_hover() noexcept{hovered_band=LJEQ_MAX_BANDS;curve_probe.reset();}
    ljeq::GraphDrag graph_drag{};
    bool dragging=false;
    std::chrono::steady_clock::time_point next_drag_visual{};
    ULONGLONG next_drag_meter=0;
    HMONITOR display_monitor=nullptr;
    unsigned display_hz=60;
    ~App(){if(detached_menu)DestroyMenu(detached_menu);if(background)DeleteObject(background);if(field_background)DeleteObject(field_background);for(auto f:{body,title,value,caption_font,native_body,native_caption})if(f)DeleteObject(f);}
    App()=default;
    App(const App&)=delete;
    App& operator=(const App&)=delete;
};
// Native menu bar keeps existing command handlers and exposes shortcuts visibly.
bool install_main_menu(HWND hwnd,App& a){
    const auto& keys=a.shortcuts;const bool frozen=a.frozen_spectrum.has_value();
    HMENU root=CreateMenu();if(!root)return false;
    const auto group=[](HMENU parent,const wchar_t* name){
        HMENU child=CreatePopupMenu();if(!child)return static_cast<HMENU>(nullptr);
        if(!AppendMenuW(parent,MF_POPUP,reinterpret_cast<UINT_PTR>(child),name)){DestroyMenu(child);return static_cast<HMENU>(nullptr);}
        return child;
    };
    const auto item=[&](HMENU parent,UINT command,const wchar_t* name){
        if(!parent)return false;
        std::wstring label=name;
        for(unsigned i=0;i<keys.size();++i)if(shortcut_actions[i].command==command&&keys[i]!='-'){
            label+=L"\tCtrl+";label+=static_cast<wchar_t>(keys[i]);break;
        }
        return AppendMenuW(parent,MF_STRING,command,label.c_str())!=FALSE;
    };
    const auto separate=[](HMENU parent){return AppendMenuW(parent,MF_SEPARATOR,0,nullptr)!=FALSE;};
    HMENU file=group(root,L"&Archivo"),audio=group(root,L"A&udio"),tools=group(root,L"&Herramientas"),
          config=group(root,L"&Configuración"),help=group(root,L"A&yuda");
    bool ok=file&&audio&&tools&&config&&help;
    if(ok)ok=item(file,save_id,L"Guardar perfil")&&item(file,load_id,L"Cargar perfil")&&
        separate(file)&&item(file,device_save_cmd,L"Guardar perfil de esta salida")&&item(file,device_load_cmd,L"Cargar perfil de esta salida")&&
        item(audio,hifi_workspace_cmd,L"Hi-Fi multicanal · Perfiles")&&item(audio,route_id,L"Ruta de audio")&&item(audio,status_details_cmd,L"Estado del audio y edición")&&item(audio,retry_recovery_cmd,L"Reintentar reparación del EQ")&&
        separate(audio)&&item(audio,mixer_cmd,L"Volumen por aplicación…")&&item(audio,tone_cmd,L"Bass Boost y fidelidad…")&&item(audio,room_cmd,L"Espacio para audífonos…")&&item(audio,stereo_id,L"Estéreo")&&item(audio,test_id,L"Prueba de señal")&&
        item(tools,undo_cmd,L"Deshacer")&&item(tools,redo_cmd,L"Rehacer")&&item(tools,bypass_id,L"Bypass")&&
        separate(tools)&&item(tools,compare_cmd,L"Comparar A/B")&&item(tools,ab_level_cmd,L"A/B · Estimar compensación de nivel")&&item(tools,store_a_cmd,L"Guardar referencia A")&&item(tools,phase_id,L"Mostrar fase")&&
        item(config,dynamic_id,L"EQ dinámica")&&item(config,route_id,L"Configurar audio")&&
        AppendMenuW(config,MF_STRING|(frozen?MF_CHECKED:0)|(a.workspace_view.spectrum?0:MF_GRAYED),spectrum_hold_cmd,L"Congelar espectro")&&
        (!a.advisor_visible||(separate(tools)&&item(tools,advisor_cmd,L"LJ Intelligence · Analizar perfil")&&item(tools,spectrum_advisor_cmd,L"LJ Intelligence · Analizar espectro")))&&
        item(help,help_cmd,L"Audio Windows / TIDAL")&&item(help,copy_diagnostics_cmd,L"Copiar diagnóstico del motor")&&item(help,update_id,L"Buscar actualizaciones");
    if(ok)ok=AppendMenuW(file,MF_SEPARATOR,0,nullptr)&&item(file,studio_ui::exit_studio,L"Salir de LJ-EQ");
    if(ok){
        auto bass=group(audio,L"Graves adaptativos");ok=bass!=nullptr;
        for(unsigned i=0;ok&&i<ljeq::adaptive_bass_names.size();++i)
            ok=item(bass,adaptive_bass_base+i,ljeq::adaptive_bass_names[i]);
    }
    if(ok){
        auto night=group(audio,L"Modo nocturno");ok=night!=nullptr;
        for(unsigned i=0;ok&&i<ljeq::night_names.size();++i)
            ok=item(night,night_base+i,ljeq::night_names[i]);
    }
    if(ok){
        auto scenes=group(audio,L"Escenas de escucha");ok=scenes!=nullptr;
        for(unsigned i=0;ok&&i<ljeq::listening_scenes.size();++i){
            auto scene=group(scenes,ljeq::listening_scenes[i].name);ok=scene!=nullptr;
            for(unsigned k=0;ok&&k<scene_steps;++k)ok=item(scene,scene_base+i*scene_steps+k,ljeq::scene_levels[k]);
        }
    }
    if(ok)ok=separate(audio)&&AppendMenuW(audio,MF_STRING|(a.auto_device_profiles?MF_CHECKED:0)|
        (a.background_services&&!a.native_lab?0:MF_GRAYED),auto_device_profile_cmd,L"Cargar perfil por dispositivo automáticamente")!=FALSE;
    if(ok){
        auto crossfeed=group(audio,L"Crossfeed · Audífonos");ok=crossfeed!=nullptr;
        const wchar_t* names[]={L"Suave",L"Moderado",L"Intenso"};
        for(unsigned i=0;ok&&i<3;++i)ok=item(crossfeed,crossfeed_base+i,names[i]);
    }
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(ok)ok=item(audio,native_advanced_cmd,L"APO propio · Configuración de laboratorio");
#endif
    if(ok){
        auto speed=group(config,L"Velocidad del espectro");ok=speed!=nullptr;
        const unsigned periods[]={50,100,200};
        const wchar_t* names[]={L"Fluida (20 FPS)",L"Equilibrada (10 FPS)",L"Económica (5 FPS)"};
        for(unsigned i=0;ok&&i<3;++i)ok=AppendMenuW(speed,MF_STRING|(a.preferences.spectrum_ms==periods[i]?MF_CHECKED:0),spectrum_speed_base+i,names[i])!=FALSE;
        if(ok)ok=AppendMenuW(config,MF_STRING|(a.peak_hold?MF_CHECKED:0)|(a.workspace_view.spectrum?0:MF_GRAYED),
            spectrum_peak_cmd,L"Retener picos del espectro · 1,5 s")!=FALSE;
        if(ok)ok=AppendMenuW(config,MF_STRING|(a.preferences.auto_updates?MF_CHECKED:0),auto_updates_cmd,L"Buscar actualizaciones automáticamente")!=FALSE;
        if(ok&&a.background_services&&!a.native_lab)ok=AppendMenuW(config,MF_STRING|(studio_ui::startup::enabled()?MF_CHECKED:0),startup_cmd,L"Iniciar con Windows · minimizado")!=FALSE;
    }
    if(ok){
        ok=separate(config);
    }
    if(ok){
        auto appearance=group(config,L"Color de las bandas");ok=appearance!=nullptr;
        if(ok)ok=AppendMenuW(appearance,MF_STRING|(!a.uniform_bands?MF_CHECKED:0),band_multicolor_cmd,L"Multicolor")!=FALSE;
        if(ok)ok=AppendMenuW(appearance,MF_STRING|(a.uniform_bands?MF_CHECKED:0),band_uniform_cmd,L"Color uniforme")!=FALSE;
    }
    if(ok){
        auto view=group(config,L"Personalizar espacio de trabajo");ok=view!=nullptr;
        if(ok)ok=AppendMenuW(view,MF_STRING|(a.workspace_view.sidebar?MF_CHECKED:0),sidebar_cmd,L"Mostrar barra lateral\tF9")!=FALSE;
        if(ok)ok=AppendMenuW(view,MF_STRING|(a.workspace_view.band_panel?MF_CHECKED:0),inspector_cmd,L"Mostrar panel de banda\tF8")!=FALSE;
        if(ok)ok=AppendMenuW(view,MF_STRING|(a.workspace_view.spectrum?MF_CHECKED:0),view_spectrum_cmd,L"Mostrar espectro")!=FALSE;
        if(ok)ok=AppendMenuW(view,MF_STRING|(a.workspace_view.meters?MF_CHECKED:0),view_meters_cmd,L"Mostrar medidores")!=FALSE;
        if(ok)ok=AppendMenuW(view,MF_STRING|(a.workspace_view.frequencies?MF_CHECKED:0),view_frequencies_cmd,L"Mostrar escala de frecuencias")!=FALSE;
        if(ok)ok=AppendMenuW(view,MF_STRING|(a.workspace_view.gain_labels?MF_CHECKED:0),view_gain_labels_cmd,L"Mostrar escala de ganancia (dB)")!=FALSE;
        if(ok)ok=AppendMenuW(view,MF_STRING|(a.advisor_visible?MF_CHECKED:0),advisor_visibility_cmd,L"Mostrar LJ Intelligence")!=FALSE;
        if(ok)ok=AppendMenuW(view,MF_STRING|(a.workspace_view.curve_only?MF_CHECKED:0),curve_only_cmd,L"Solo curva al reducir\tF11")!=FALSE;
        if(ok)ok=AppendMenuW(view,MF_STRING|(a.workspace_view.reference_overlay?MF_CHECKED:0),overlay_cmd,L"Superponer referencia A/B")!=FALSE;
        const auto mask=ljeq::workspace_mask(a.workspace_view);
        if(ok)ok=AppendMenuW(view,MF_SEPARATOR,0,nullptr)!=FALSE;
        if(ok)ok=AppendMenuW(view,MF_STRING|(mask==ljeq::workspace_minimal?MF_CHECKED:0),view_minimal_cmd,L"Minimalista")!=FALSE;
        if(ok)ok=AppendMenuW(view,MF_STRING|(mask==ljeq::workspace_balanced?MF_CHECKED:0),view_balanced_cmd,L"Equilibrado")!=FALSE;
        if(ok)ok=AppendMenuW(view,MF_STRING|(mask==ljeq::workspace_professional?MF_CHECKED:0),view_professional_cmd,L"Profesional")!=FALSE;
        if(ok)ok=item(view,view_save_cmd,L"Guardar mi espacio");
        if(ok)ok=item(view,view_restore_cmd,L"Restaurar mi espacio");
    }
    if(ok){
        auto bindings=group(config,L"Atajos de teclado");ok=bindings!=nullptr;
        for(unsigned i=0;ok&&i<keys.size();++i){
            std::wstring label=shortcut_actions[i].name;label+=L" · ";
            if(keys[i]=='-')label+=L"Sin atajo";else{label+=L"Ctrl+";label+=static_cast<wchar_t>(keys[i]);}
            auto choices=group(bindings,label.c_str());if(!choices){ok=false;break;}
            for(unsigned k=0;k<27&&ok;++k){
                const char key=k==26?'-':static_cast<char>('A'+k);
                std::wstring option=key=='-'?L"Sin atajo":L"Ctrl+";if(key!='-')option+=static_cast<wchar_t>(key);
                bool occupied=false;for(unsigned j=0;j<keys.size();++j)if(j!=i&&key!='-'&&keys[j]==key)occupied=true;
                ok=AppendMenuW(choices,MF_STRING|(keys[i]==key?MF_CHECKED:0)|(occupied?MF_GRAYED:0),shortcut_base+i*27+k,option.c_str())!=FALSE;
            }
        }
        if(ok)ok=AppendMenuW(bindings,MF_SEPARATOR,0,nullptr)&&item(bindings,shortcut_reset,L"Restablecer atajos");
    }
    MenuPaintItems painted;
    // Respect Windows high contrast instead of overriding accessibility colors.
    HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
    const bool high_contrast=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&(hc.dwFlags&HCF_HIGHCONTRASTON);
    if(ok&&!high_contrast)ok=theme_menu(root,a.background,a.field_background,painted,true);
    const auto previous=a.main_menu(hwnd);
    if(!ok){DestroyMenu(root);return false;}
    // SetMenu may synchronously request measurements of the staged menu.
    // Both ownership lists remain alive until Windows has switched menus.
    a.pending_menu_paint_items=&painted;
    const bool installed=a.detached_menu||SetMenu(hwnd,root)!=FALSE;
    if(a.detached_menu)a.detached_menu=root;
    a.pending_menu_paint_items=nullptr;
    if(!installed){DestroyMenu(root);return false;}
    if(previous)DestroyMenu(previous);
    a.menu_paint_items=std::move(painted);
    if(!a.detached_menu)DrawMenuBar(hwnd);
    return true;
}
HWND control(HWND parent,const wchar_t* cls,const wchar_t* title,DWORD style,UINT id=0,DWORD ex=0){
    auto h=CreateWindowExW(ex,cls,title,WS_CHILD|WS_VISIBLE|style,0,0,1,1,parent,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
    if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),FALSE);
    return h;
}
ljeq::DpiGeometry dpi(HWND hwnd){return {GetDpiForWindow(hwnd)};}
void place(studio_ui::ChildLayoutBatch* moves,HWND h,int x,int y,int w,int height,bool dropdown=false){
    const auto d=dpi(GetParent(h));
    const int left=d.px(x),top=d.px(y),width=d.px(x+w)-left,rows=d.px(y+height)-top;
    if(moves)moves->add(h,left,top,width,rows,dropdown);
    else studio_ui::place_child_pixels(h,left,top,width,rows,dropdown);
}
// Share the exact face between normal painting and WM_PRINTCLIENT. The
// latter borrows a caller's DC and must never validate a pending WM_PAINT.
struct ControlPaint {
    HWND window;
    PAINTSTRUCT ps{};
    HDC dc=nullptr;
    int saved=0;
    ControlPaint(HWND h,UINT message,WPARAM wp,LPARAM lp):window(message==WM_PAINT?h:nullptr){
        if(window)dc=BeginPaint(h,&ps);
        else if(wp&&(!(lp&PRF_CHECKVISIBLE)||IsWindowVisible(h))){
            dc=reinterpret_cast<HDC>(wp);
            saved=SaveDC(dc);
            if(!saved)dc=nullptr;
        }
    }
    ControlPaint(const ControlPaint&)=delete;
    ControlPaint& operator=(const ControlPaint&)=delete;
    ~ControlPaint(){
        if(window)EndPaint(window,&ps);
        else if(saved)RestoreDC(dc,saved);
    }
};
// Keep native ComboBox keyboard/accessibility and popup behavior; paint the
// closed face ourselves so Windows cannot show a white themed arrow.
LRESULT CALLBACK combo_face(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR){
    if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,combo_face,id);return DefSubclassProc(h,msg,wp,lp);}
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT||msg==WM_PRINTCLIENT){
        ControlPaint paint(h,msg,wp,lp);auto dc=paint.dc;
        RECT r{};if(!dc||!GetClientRect(h,&r))return 0;
        const auto d=dpi(h);const bool opened=SendMessageW(h,CB_GETDROPPEDSTATE,0,0)!=0;
        const bool enabled=IsWindowEnabled(h)!=FALSE;
        const bool focused=enabled&&(GetFocus()==h||opened);
        // Use the same vector renderer as the editor, preserving the real
        // combobox and its keyboard, accessibility and dropdown behavior.
        wchar_t vector_label[256]{};const auto index=SendMessageW(h,CB_GETCURSEL,0,0);
        if(index>=0){const auto n=SendMessageW(h,CB_GETLBTEXTLEN,index,0);if(n>=0&&n<256)SendMessageW(h,CB_GETLBTEXT,index,reinterpret_cast<LPARAM>(vector_label));}
        static thread_local studio_ui::Canvas face_canvas;
        static thread_local studio_ui::BackBuffer face_buffer;
        const int pw=r.right-r.left,ph=r.bottom-r.top;
        auto buffer=face_buffer.acquire_at_least(dc,pw,ph);
        if(buffer&&face_canvas.begin(buffer,r,d.dpi)){
            const float w=static_cast<float>(d.dip(pw)),height=static_cast<float>(d.dip(ph));
            face_canvas.clear(panel);
            face_canvas.surface(0,0,w,height,opened&&enabled?palette::active:palette::canvas,focused?accent:grid,5.f);
            face_canvas.label(vector_label,10.f,0,w-36.f,height,IsWindowEnabled(h)?fg:muted,studio_ui::Canvas::body);
            const float x=w-13.f,y=height*.5f;
            const float direction=opened?-1.f:1.f;
            const std::array<D2D1_POINT_2F,3> arrow{{{x-4.f,y-2.f*direction},{x,y+2.f*direction},{x+4.f,y-2.f*direction}}};
            face_canvas.menu_path(arrow,focused?accent:muted,1.4f);
            if(face_canvas.end()&&BitBlt(dc,0,0,pw,ph,buffer,0,0,SRCCOPY))return 0;
        }
        HBRUSH b=CreateSolidBrush(opened&&enabled?palette::active:panel);if(b){FillRect(dc,&r,b);DeleteObject(b);}
        HBRUSH edge=CreateSolidBrush(focused?accent:grid);if(edge){FrameRect(dc,&r,edge);DeleteObject(edge);}
        const int arrow=d.px(26),cx=r.right-arrow/2,cy=(r.top+r.bottom)/2;
        HPEN pen=CreatePen(PS_SOLID,std::max(1,d.px(2)),focused?accent:muted);
        const int direction=opened?-1:1;
        if(pen){auto old=SelectObject(dc,pen);MoveToEx(dc,cx-d.px(4),cy-direction*d.px(2),nullptr);LineTo(dc,cx,cy+direction*d.px(2));LineTo(dc,cx+d.px(4),cy-direction*d.px(2));SelectObject(dc,old);DeleteObject(pen);}
        auto font=reinterpret_cast<HFONT>(SendMessageW(h,WM_GETFONT,0,0));auto oldfont=font?SelectObject(dc,font):nullptr;
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,IsWindowEnabled(h)?fg:muted);
        RECT textrect{r.left+d.px(10),r.top,r.right-arrow,r.bottom};
        DrawTextW(dc,vector_label,-1,&textrect,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        if(oldfont)SelectObject(dc,oldfont);return 0;
    }
    const auto result=DefSubclassProc(h,msg,wp,lp);
    if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_ENABLE||msg==CB_SETCURSEL||msg==CB_SHOWDROPDOWN||msg==WM_KEYDOWN||msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP)
        InvalidateRect(h,nullptr,FALSE);
    return result;
}
void sync_fonts(HWND hwnd,App& a){
    const auto d=dpi(hwnd);
    // Match DirectWrite's grayscale smoothing on the remaining native input
    // and label text; keep the existing sizes and normal weight.
    const auto native_font=[&](int size){return CreateFontW(-d.px(size),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");};
    auto body=native_font(14),caption=native_font(12);
    if(!body||!caption){if(body)DeleteObject(body);if(caption)DeleteObject(caption);return;}
    for(auto h:{a.count,a.kind,a.hz,a.gain,a.q,a.slope,a.preamp,a.enabled,a.bypass,a.edit_hint,a.headroom,a.phase,a.domain_button,a.channel_button,a.dynamic_button,a.solo_button,a.flat,a.status,a.preset,a.save,a.load,a.test,a.route,a.stereo,a.update})if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(body),TRUE);
    for(auto h:a.labels)if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(caption),TRUE);
    for(auto h:a.history_buttons)if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(caption),TRUE);
    SendMessageW(a.edit_hint,WM_SETFONT,reinterpret_cast<WPARAM>(caption),TRUE);
    for(auto h:a.band_values)if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(body),TRUE);
    for(auto h:a.precision_dials)if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(caption),TRUE);
    for(auto h:a.view_buttons)if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(body),TRUE);
    for(auto h:a.console_nav)if(h)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(body),TRUE);
    for(auto h:{a.hz,a.gain,a.q,a.slope,a.preamp})if(h)SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(d.px(8),d.px(8)));
    for(auto h:{a.count,a.kind,a.preset})if(h){SendMessageW(h,CB_SETITEMHEIGHT,0,d.px(32));SendMessageW(h,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),d.px(26));}
    SendMessageW(a.preset,CB_SETDROPPEDWIDTH,d.px(264),0);SendMessageW(a.kind,CB_SETDROPPEDWIDTH,d.px(180),0);
    if(a.tooltips)SendMessageW(a.tooltips,WM_SETFONT,reinterpret_cast<WPARAM>(caption),TRUE);
    if(a.native_body)DeleteObject(a.native_body);if(a.native_caption)DeleteObject(a.native_caption);a.native_body=body;a.native_caption=caption;
}
// Optional, native tooltip control; static text outlives each registered tool.
// This changes presentation only and leaves native keyboard interaction intact.
void install_tooltips(HWND hwnd,App& a){
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_WIN95_CLASSES};
    if(!InitCommonControlsEx(&controls))return;
    auto tip=CreateWindowExW(WS_EX_TOPMOST|WS_EX_NOACTIVATE,TOOLTIPS_CLASSW,nullptr,
        WS_POPUP|TTS_NOPREFIX,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,
        hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!tip)return;
    a.tooltips=tip;
    HIGHCONTRASTW hc{};hc.cbSize=sizeof(hc);
    if(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0)&&!(hc.dwFlags&HCF_HIGHCONTRASTON)){
        SetWindowTheme(tip,L"",L"");
        SendMessageW(tip,TTM_SETTIPBKCOLOR,palette::raised,0);
        SendMessageW(tip,TTM_SETTIPTEXTCOLOR,palette::silver,0);
    }
    SendMessageW(tip,TTM_SETDELAYTIME,TTDT_INITIAL,650);
    SendMessageW(tip,TTM_SETDELAYTIME,TTDT_RESHOW,150);
    SendMessageW(tip,TTM_SETDELAYTIME,TTDT_AUTOPOP,6500);
    SendMessageW(tip,TTM_SETMAXTIPWIDTH,0,dpi(hwnd).px(300));
    RECT margin{8,5,8,5};
    SendMessageW(tip,TTM_SETMARGIN,0,reinterpret_cast<LPARAM>(&margin));
    if(a.native_caption)SendMessageW(tip,WM_SETFONT,reinterpret_cast<WPARAM>(a.native_caption),TRUE);
    const auto add=[&](HWND h,const wchar_t* label){
        if(!h)return;
        TTTOOLINFOW info{};info.cbSize=sizeof(info);info.uFlags=TTF_IDISHWND|TTF_SUBCLASS;
        info.hwnd=hwnd;info.uId=reinterpret_cast<UINT_PTR>(h);info.lpszText=const_cast<wchar_t*>(label);
        SendMessageW(tip,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&info));
    };
    add(a.hz,L"Frecuencia central del filtro, en Hz.");
    add(a.gain,L"Ganancia del filtro, en dB.");
    add(a.q,L"Factor Q: anchura de la banda del filtro.");
    add(a.preamp,L"Ganancia previa de la salida o perfil.");
    add(a.slope,L"Pendiente del filtro.");
    add(a.headroom,L"Ajustar automáticamente el margen de ganancia.");
    add(a.bypass,L"Omitir la ecualización de la curva.");
    add(a.solo_button,L"Escuchar la banda seleccionada cuando la ruta lo permite.");
    add(a.phase,L"Mostrar u ocultar la respuesta de fase.");
    add(a.dynamic_button,L"Abrir los controles de ecualización dinámica.");
    add(a.inspector_toggle,L"Mostrar u ocultar el panel de banda (F8).");
    add(a.sidebar_toggle,L"Mostrar u ocultar la barra lateral (F9).");
    add(a.view_buttons[0],L"Mostrar la curva paramétrica.");
    add(a.view_buttons[1],L"Mostrar los faders de las bandas.");
    add(a.route,L"Abre la ruta de audio o detiene el envío a la salida física si ya está en marcha.");
    add(a.gain_slider,L"Ajusta el preamplificador del EQ entre −24 y 0 dB. El volumen de Windows se controla por separado.");
    constexpr const wchar_t* navigation_help[]={
        L"Volver a la curva del ecualizador.",L"Editar perfiles de altavoces en el espacio Hi-Fi.",
        L"Configurar la ecualización dinámica.",L"Mostrar u ocultar la fase de los filtros.",
        L"Comparar la edición actual con la referencia guardada.",L"Abrir un perfil guardado.",
        L"Consultar el dispositivo y el estado del audio o configurar una ruta si está detenida.",
        L"Revisar el análisis de la señal.",L"Ajustar Bass Boost y Fidelidad.",
        L"Ver salidas, volumen y silencio de las aplicaciones con audio."};
    static_assert(std::size(navigation_help)==console_commands.size());
    for(unsigned i=0;i<console_commands.size();++i)add(a.console_nav[i],navigation_help[i]);
    add(a.count,L"Seleccionar el número de bandas.");
    add(a.kind,L"Seleccionar el tipo de filtro.");
    add(a.preset,L"Seleccionar un perfil de ecualización.");
    add(a.precision_dials[0],L"Frecuencia: arrastra verticalmente; Mayús para ajuste fino.");
    add(a.precision_dials[1],L"Ganancia: arrastra verticalmente; Mayús para ajuste fino.");
    add(a.precision_dials[2],L"Arrastra para ajustar Q o la pendiente. Mantén Mayús para un ajuste fino.");
}
bool set_text_if_changed(HWND h,const wchar_t* text){
    // Engine diagnostic/status lines routinely exceed 255 characters.
    // Avoid sending WM_SETTEXT (and invalidating the child) on every tick.
    wchar_t current[1024]{};
    const auto length=std::wcslen(text);
    if(length<1024&&GetWindowTextLengthW(h)==static_cast<int>(length)&&
       GetWindowTextW(h,current,1024)==static_cast<int>(length)&&std::wcscmp(current,text)==0)return false;
    return SetWindowTextW(h,text)!=FALSE;
}
void set_combo_if_changed(HWND h,WPARAM index){
    if(SendMessageW(h,CB_GETCURSEL,0,0)!=static_cast<LRESULT>(index))SendMessageW(h,CB_SETCURSEL,index,0);
}
// Only the unfocused presentation is rounded. Keep the editable text,
// the model, native caret, selection, clipboard and undo history intact.
LRESULT CALLBACK numeric_face(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    if(msg==WM_NCDESTROY)RemoveWindowSubclass(h,numeric_face,id);
    // ETO_OPAQUE replaces the whole field in one pass. Preserve normal
    // native painting while typing, including caret, selection and IME.
    if(msg==WM_ERASEBKGND&&GetFocus()!=h)return 1;
    if((msg==WM_PRINTCLIENT||(msg==WM_PAINT&&GetUpdateRect(h,nullptr,FALSE)))&&GetFocus()!=h){
        const auto& a=*reinterpret_cast<const App*>(data);
        const auto& s=a.model.draft();
        if(a.selected<s.count){
            const auto& b=s.bands[a.selected];
            const double value=h==a.hz?b.hz:h==a.gain?b.gain_db:h==a.q?b.q:h==a.slope?b.slope:s.preamp_db;
            wchar_t text[64]{};
            swprintf_s(text,h==a.gain&&value>=.005?L"%+.2f":L"%.2f",std::abs(value)<.005?0.:value);
            ControlPaint paint(h,msg,wp,lp);auto dc=paint.dc;
            RECT r{};if(!dc||!GetClientRect(h,&r))return 0;
            auto font=reinterpret_cast<HFONT>(SendMessageW(h,WM_GETFONT,0,0));
            auto old=font?SelectObject(dc,font):nullptr;
            const bool enabled=IsWindowEnabled(h)!=FALSE;
            SetBkColor(dc,enabled?palette::inset:panel);SetTextColor(dc,enabled?fg:palette::disabled);
            SIZE size{};const auto count=static_cast<int>(std::wcslen(text));
            GetTextExtentPoint32W(dc,text,count,&size);
            ExtTextOutW(dc,std::max<LONG>(0,r.right-dpi(h).px(7)-size.cx),(r.bottom-size.cy)/2,
                        ETO_OPAQUE|ETO_CLIPPED,&r,text,count,nullptr);
            if(old)SelectObject(dc,old);
            return 0;
        }
    }
    const auto result=DefSubclassProc(h,msg,wp,lp);
    if(msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_SETTEXT||msg==WM_ENABLE)InvalidateRect(h,nullptr,FALSE);
    return result;
}
void set_number(HWND h,double value){wchar_t text[64]{};swprintf_s(text,L"%.6g",value);set_text_if_changed(h,text);}
bool number(HWND h,double& value){
    wchar_t text[64]{};const int len=GetWindowTextLengthW(h);
    if(len<=0||len>=64||GetWindowTextW(h,text,64)!=len)return false;
    std::replace(text,text+len,L',',L'.');
    wchar_t* end=nullptr;errno=0;const double x=std::wcstod(text,&end);
    if(end==text||errno==ERANGE||!std::isfinite(x))return false;
    while(*end&&std::iswspace(*end))++end;
    if(*end)return false;
    value=x;return true;
}
constexpr unsigned music_count=static_cast<unsigned>(ljeq::music_presets.size());
constexpr unsigned normal_presets=music_count+static_cast<unsigned>(ljeq::equipment_presets.size());
constexpr unsigned total_presets=normal_presets+10;
constexpr unsigned first_scene=total_presets+1;
bool apply_named_preset(ljeq::EditorModel& m,unsigned index){
    if(index==0||index>normal_presets)return false;
    return index<=music_count?ljeq::apply_music_preset(m,index-1):ljeq::apply_equipment_preset(m,index-1-music_count);
}
const wchar_t* preset_name(unsigned index){
    if(index==0||index>total_presets)return L"Personalizado";
    if(index==normal_presets+1)return L"Atenuar voz (centro)";
    if(index==normal_presets+2)return L"Enfocar voz (centro)";
    if(index==normal_presets+3)return L"Atenuar voz · natural";
    if(index==normal_presets+4)return L"Enfocar voz · natural";
    if(index>normal_presets+4){
        constexpr const wchar_t* names[]={L"Atenuar voz · 25 %",L"Enfocar voz · 25 %",L"Atenuar voz · 50 %",L"Enfocar voz · 50 %",L"Atenuar voz · 75 %",L"Enfocar voz · 75 %"};
        return names[index-normal_presets-5];
    }
    constexpr const wchar_t* music_es[]={L"Plano",L"Rock",L"Metal",L"Salsa",L"Hip-Hop",L"Jazz",L"Clásica",L"Electrónica",L"Reguetón",L"Blues",L"Voces / acústico",L"Contorno suave",L"Detalle de guitarra"};
    constexpr const wchar_t* equipment_es[]={L"Portátil / PC pequeño",L"Altavoces de escritorio",L"Audífonos Hi-Fi",L"Sistema 2.1 (solo EQ)",L"Exterior / PA",L"Referencia Hi-Fi"};
    static_assert(std::size(music_es)==music_count&&std::size(equipment_es)==normal_presets-music_count);
    return index<=music_count?music_es[index-1]:equipment_es[index-1-music_count];
}
const wchar_t* kind_name(unsigned k){return k==LJEQ_LOW?L"Estante grave":k==LJEQ_HIGH?L"Estante agudo":L"Campana";}
const wchar_t* edit_hint(const App& a){
    const auto& s=a.model.draft();
    if(s.bypass)return L"EQ omitido";
    if(!s.bands[a.selected].enabled)return L"Banda inactiva";
    return L"Edición directa";
}
// All faders, the graph and the inspector edit the same model.
bool has_precision_dials(const App& a) noexcept {
    return std::all_of(a.precision_dials.begin(),a.precision_dials.end(),[](HWND h){return h!=nullptr;});
}
ljeq::DialKind precision_kind(unsigned i,const ljeq_band_v1& b) noexcept {
    return i==0?ljeq::DialKind::frequency:i==1?ljeq::DialKind::gain:b.kind==LJEQ_BELL?ljeq::DialKind::quality:ljeq::DialKind::slope;
}
const wchar_t* precision_name(unsigned i,const ljeq_band_v1& b) noexcept {
    return i==0?L"Frecuencia":i==1?L"Ganancia":b.kind==LJEQ_BELL?L"Q":L"Pendiente";
}
ljeq::StudioLayout studio(HWND hwnd);
void sync_frequency_label(App& a,unsigned i,const ljeq::ConsoleLayout& c){
    const auto& s=a.model.draft();
    const auto& b=s.bands[i];
    wchar_t value[32]{};
    if(!a.workspace_view.frequencies||c.lane(i,s.count).w<34)swprintf_s(value,L"%02u",i+1);
    else if(b.hz==31.5)wcscpy_s(value,L"31.5");
    else if(b.hz>=1000.)swprintf_s(value,c.lane(i,s.count).w<50?L"%.2gk":L"%.3gk",b.hz/1000.);
    else swprintf_s(value,L"%.0f",b.hz);
    if(a.band_values[i])set_text_if_changed(a.band_values[i],value);
}
void sync_console_bank(App& a,studio_ui::ChildLayoutBatch* moves=nullptr){
    if(!a.status)return;
    const auto c=studio(GetParent(a.status)).console();
    const auto& s=a.model.draft();
    const bool reflow=c.width!=a.bank_width||c.height!=a.bank_height||s.count!=a.bank_count||
        a.bank_meters!=c.show_meters||a.bank_frequencies!=a.workspace_view.frequencies;
    // Count changes outside layout() also move up to 62 sibling windows.
    // Apply position and visibility together before allowing any repaint.
    studio_ui::ChildLayoutBatch local;
    auto* batch=moves?moves:(reflow?&local:nullptr);
    const auto visible=[&](HWND h,bool show){
        if(batch)batch->visible(h,show);
        else studio_ui::show_child_if_changed(h,show);
    };
    const bool palette_changed=a.bank_uniform!=a.uniform_bands;
    a.bank_uniform=a.uniform_bands;a.bank_meters=c.show_meters;a.bank_frequencies=a.workspace_view.frequencies;
    a.bank_width=c.width;a.bank_height=c.height;a.bank_count=s.count;
    for(unsigned i=0;i<a.band_faders.size();++i){
        const auto h=a.band_faders[i],label=a.band_values[i];
        if(!h||!label)continue;
        const bool show=c.bank_visible()&&i<s.count;
        if(reflow){
            if(show){
                const auto r=c.fader(i,s.count),v=c.frequency(i,s.count);
                if(c.graphic)place(batch,h,r.x,r.y,r.w,r.h);
                place(batch,label,v.x,v.y,v.w,v.h);
            }
            visible(h,show&&c.graphic);visible(label,show);
        }
        if(!show)continue;
        const auto& b=s.bands[i];
        const auto pos=static_cast<int>(std::lround((24.-b.gain_db)*10.));
        if(SendMessageW(h,TBM_GETPOS,0,0)!=pos)SendMessageW(h,TBM_SETPOS,!reflow,pos);
        const bool enabled=b.enabled&&!s.bypass&&!a.solo&&!a.audio_probe;
        const bool changed=(IsWindowEnabled(h)!=FALSE)!=enabled;
        if(changed)EnableWindow(h,enabled);
        if((IsWindowEnabled(label)!=FALSE)!=(!a.solo&&!a.audio_probe))EnableWindow(label,!a.solo&&!a.audio_probe);
        sync_frequency_label(a,i,c);
        if(reflow||changed||palette_changed||((i==a.selected)!=(i==a.bank_selection))){
            InvalidateRect(h,nullptr,FALSE);InvalidateRect(label,nullptr,FALSE);
        }
    }
    const bool selection_changed=a.bank_selection!=a.selected;
    a.bank_selection=a.selected;
    if(!moves&&c.inspector_visible()&&a.selected<s.count){
        // The third dial and its edit always expose the same parameter.
        const bool bell=s.bands[a.selected].kind==LJEQ_BELL;
        for(unsigned i:{3u,4u}){
            const bool show=(i==3)==bell;
            for(HWND field:{a.labels[i],i==3?a.q:a.slope})
                visible(field,show);
        }
    }
    if(has_precision_dials(a)&&a.selected<s.count){
        const auto& b=s.bands[a.selected];
        const double values[]={b.hz,b.gain_db,b.kind==LJEQ_BELL?b.q:b.slope};
        for(unsigned i=0;i<a.precision_dials.size();++i){
            const auto h=a.precision_dials[i];
            if(reflow){
                if(c.inspector_visible()){const auto p=c.dial(i);place(batch,h,p.x,p.y,p.w,p.h);}
                visible(h,c.inspector_visible());
            }
            const int tick=ljeq::dial_ticks-ljeq::dial_position(precision_kind(i,b),values[i]);
            const bool position_changed=SendMessageW(h,TBM_GETPOS,0,0)!=tick;
            if(position_changed)SendMessageW(h,TBM_SETPOS,!reflow,tick);
            const auto* name=precision_name(i,b);
            wchar_t previous[64]{};GetWindowTextW(h,previous,64);
            const bool name_changed=std::wcscmp(previous,name)!=0;
            if(name_changed)set_text_if_changed(h,name);
            const bool enabled=b.enabled&&!s.bypass&&!a.solo&&!a.audio_probe;
            const bool enable_changed=(IsWindowEnabled(h)!=FALSE)!=enabled;
            if(enable_changed)EnableWindow(h,enabled);
            if(reflow||selection_changed||palette_changed||position_changed||name_changed||enable_changed)InvalidateRect(h,nullptr,FALSE);
        }
    }
    for(unsigned i=0;i<a.console_nav.size();++i)if(a.console_nav[i]){
        const bool show=c.enabled()&&c.sidebar&&(i!=7||a.advisor_visible);
        visible(a.console_nav[i],show);
        if(c.enabled()&&c.sidebar&&reflow){const auto n=c.navigation_item(i);place(batch,a.console_nav[i],n.x,n.y,n.w,n.h);}
    }
    if(batch==&local)local.apply();
}
void fields(App& a,HWND typing=nullptr){
    a.invalid_field=nullptr;
    a.allowed_range=nullptr;
    const auto& s=a.model.draft();const auto& b=s.bands[a.selected];
    // WM_SETTEXT synchronously generates EN_CHANGE. Only user edits publish settings.
    a.syncing_fields=true;
    set_combo_if_changed(a.kind,b.kind);
    const auto show=[&](HWND field,double value){if(field!=typing)set_number(field,value);};
    show(a.hz,b.hz);show(a.gain,b.gain_db);show(a.q,b.q);show(a.slope,b.slope);
    EnableWindow(a.q,b.kind==LJEQ_BELL);
    EnableWindow(a.slope,b.kind!=LJEQ_BELL);
    if(a.edit_enabled!=(b.enabled!=0)){a.edit_enabled=b.enabled!=0;InvalidateRect(a.enabled,nullptr,FALSE);}
    if(a.edit_bypass!=(s.bypass!=0)){a.edit_bypass=s.bypass!=0;InvalidateRect(a.bypass,nullptr,FALSE);}
    show(a.preamp,s.preamp_db);
    if(a.gain_slider){
        const auto pos=ljeq::gain_slider_position(s.preamp_db);
        if(SendMessageW(a.gain_slider,TBM_GETPOS,0,0)!=pos)SendMessageW(a.gain_slider,TBM_SETPOS,TRUE,pos);
        EnableWindow(a.gain_slider,!s.bypass&&!a.solo&&!a.audio_probe);
    }
    set_text_if_changed(a.edit_hint,edit_hint(a));
    sync_console_bank(a);
    a.syncing_fields=false;
}
EditSnapshot snapshot(const App& a){return {a.model.draft(),a.selected,a.other,a.other_selected,a.domain,a.active,a.dynamic,a.tone};}
ljeq::AdvancedProfile advanced(const App& a){
    ljeq::AdvancedProfile p{};p.domain=a.domain;p.active=a.active;
    p.first=a.active?a.other:a.model.draft();p.second=a.active?a.model.draft():a.other;
    p.first_selected=a.active?a.other_selected:a.selected;p.second_selected=a.active?a.selected:a.other_selected;p.dynamic=a.dynamic;
    return p;
}
bool restore(App& a,const EditSnapshot& s){
    if(!a.model.edit(s.settings))return false;
    a.selected=s.selected;a.other=s.other;a.other_selected=s.other_selected;a.domain=s.domain;a.active=s.active;a.dynamic=s.dynamic;a.tone=s.tone;return true;
}
bool edit_recorded(App& a,const ljeq_settings_v1& settings){
    const auto before=snapshot(a);
    if(!a.model.edit(settings))return false;
    a.history.record(before);return true;
}
std::filesystem::path tone_path(std::filesystem::path session){
    session+=L".tone";
    return session;
}
void restore_tone(App& a,const ljeq::AdvancedProfile& profile) noexcept {
    try{
        std::string data;
        ljeq::ToneLayer layer{};
        if(studio_ui::read_profile_bytes(tone_path(a.session_path),data)&&
           ljeq::ToneSession::decode(data,profile,layer))a.tone=std::make_shared<const ljeq::ToneLayer>(layer);
    }catch(...){a.tone.reset();}
}
void save_tone(const App& a) noexcept {
    // A metadata failure must never prevent closing or restoring the audio.
    try{
        const auto path=tone_path(a.session_path);
        if(a.tone&&!a.domain&&ljeq::same_curve(a.tone->rendered,a.model.draft()))
            studio_ui::save_profile(path,ljeq::ToneSession::encode(*a.tone,a.live_rate));
        else if(GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES)
            studio_ui::save_profile(path,"off");
    }catch(...){}
}
bool save_session(App& a){
    if(!a.session_dirty)return true;
    if(a.session_path.empty())return false;
    try{
        if(!studio_ui::save_profile_protected(a.session_path,ljeq::AdvancedProfileCodec::encode_for_storage(advanced(a),a.live_rate),a.live_rate,true))return false;
        save_tone(a);a.session_dirty=false;return true;
    }catch(...){return false;}
}
void queue_session(HWND hwnd,App& a){
    if(!a.session_ready)return;
    a.session_dirty=true;
    if(!SetTimer(hwnd,autosave_timer,900,nullptr))save_session(a);
}
void update_history_buttons(App& a){
    const bool enabled[]={a.history.can_undo(),a.history.can_redo(),a.compare_slot.has_value(),true};
    for(unsigned i=0;i<a.history_buttons.size();++i){
        const auto h=a.history_buttons[i];
        if(h&&(IsWindowEnabled(h)!=FALSE)!=enabled[i]){EnableWindow(h,enabled[i]);InvalidateRect(h,nullptr,FALSE);}
    }
}
void layout(HWND hwnd,App& a);
// Query the current desktop mode only on monitor/desktop transitions, not
// inside paint or the audio callback. Variable refresh remains OS-managed.
void update_display_mode(HWND hwnd,App& a,bool force=false){
    const auto monitor=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
    if(!force&&monitor==a.display_monitor)return;
    a.display_monitor=monitor;a.display_hz=60;
    MONITORINFOEXW info{};info.cbSize=sizeof(info);
    DEVMODEW mode{};mode.dmSize=sizeof(mode);
    if(monitor&&GetMonitorInfoW(monitor,reinterpret_cast<MONITORINFO*>(&info))&&
       EnumDisplaySettingsW(info.szDevice,ENUM_CURRENT_SETTINGS,&mode))
        a.display_hz=ljeq::display_paint_hz(mode.dmDisplayFrequency);
    a.next_drag_visual={};
}
// A new edit must not discard an already visible failed publication before
// the GUI's periodic recovery supervisor has accounted for it.
void observe_external_recovery(App& a,ULONGLONG now){
    if(!a.profile_retry_outstanding)return;
    using W=studio_ui::ApoLink::WriteState;
    const auto state=a.apo.state();
    if(state==W::applied){
        if(a.profile_recovery.failures())++a.recovery_successes;
        a.profile_recovery.reset();a.profile_retry_outstanding=false;
    }else if(state==W::failed){
        ++a.recovery_failures;a.profile_recovery.failure(now);
        a.profile_retry_outstanding=false;a.system_dirty=true;
    }
}
// Only a verified physical endpoint with the external effect in a usable
// stage may participate. This does not authorize any installation or driver change.
bool automatic_device_eligible(App& a,const studio_ui::DefaultReading& m){
    using E=studio_ui::EndpointEffect;
    return a.auto_device_profiles&&a.background_services&&!a.native_lab&&!a.live.active()&&!a.session.running()&&
        !a.dependency.running()&&a.apo.linked()&&a.monitor.running()&&m.endpoint_ready&&!m.cable&&!m.id.empty()&&!m.name.empty()&&
        ljeq::endpoint_guid(m.guid)&&ljeq::deployment::output_format(m.rate,m.channels).supported()&&
        m.id==a.output_id&&m.guid==a.output_guid&&m.rate==a.live_rate&&m.channels==a.output_channels&&
        ljeq::deployment::allow_external_profile(m.native)&&ljeq::deployment::allow_external_profile(a.output_native)&&
        ((m.effect==E::post_mix&&a.output_stage==ljeq::ApoStage::post_mix)||
         (m.effect==E::pre_mix&&a.apo.supports_pre_mix()&&a.output_stage==ljeq::ApoStage::pre_mix));
}
void keep_current_device_curve(App& a){
    if(!a.auto_device_profiles||!a.session_ready||!a.monitor.running())return;
    const auto current=a.monitor.read();
    if(current.id==a.output_id&&current.guid==a.output_guid&&!current.cable&&ljeq::endpoint_guid(current.guid)){
        a.auto_device_gate.keep_current(studio_ui::device_profile_path(a.session_path,current.guid));
        a.auto_device_result=L"Current curve retained after explicit action";
    }
}
void submit_system_profile(App& a,bool priority=false,const ljeq_settings_v1* preview=nullptr){
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(a.native_lab){
        if(a.system_dirty&&a.native_route&&!a.native_lab_failed&&
           a.native_route->submit(a.output_id,a.live_rate,a.output_channels,advanced(a)))
            a.system_dirty=false;
        return;
    }
#endif
    // A final drag event can arrive after the dirty edit was already queued.
    // Revalidate the binding and promote the latest complete profile.
    if((!a.system_dirty&&!priority)||!a.monitor.running()||!a.apo.linked()||GetTickCount64()<a.next_profile_retry)return;
    const auto current=a.monitor.read();
    // Compare the same derived binding used by monitor_tick. Unknown format,
    // virtual endpoints and empty GUIDs must remove stale filters, not leave
    // the previous non-neutral profile behind.
    const bool usable=!current.id.empty()&&!current.name.empty()&&!current.cable&&
        ljeq::endpoint_guid(current.guid)&&ljeq::deployment::output_format(current.rate,current.channels).supported();
    const auto stage=current.effect==studio_ui::EndpointEffect::pre_mix&&a.apo.supports_pre_mix()?ljeq::ApoStage::pre_mix:ljeq::ApoStage::post_mix;
    const bool same=current.id==a.output_id&&current.guid==a.output_guid&&
        current.rate==a.live_rate&&current.channels==a.output_channels&&stage==a.output_stage;
    using namespace ljeq::deployment;
    if(external_profile_action(current.native,usable,same)!=ExternalProfileAction::apply||
       !allow_external_profile(a.output_native)){
        // A newer monitor snapshot can arrive mid-edit. If the previous
        // binding is still eligible, retry on the next tick even if Windows
        // restores it before we ever observe the intermediate format again.
        a.apo.publish(std::string(ljeq::system_profile_header),true);
        a.system_dirty=!a.output_guid.empty()&&a.output_channels!=0&&allow_external_profile(a.output_native);
        return;
    }
    observe_external_recovery(a,GetTickCount64());
    if(!a.profile_recovery.allowed(GetTickCount64()))return;
    if(automatic_device_eligible(a,current)){
        const auto identity=studio_ui::device_profile_path(a.session_path,current.guid);
        // Keep the previous endpoint-scoped file during the short settling
        // period, instead of writing the previous device's curve to this one.
        // The existing publisher still handles every normal edit after lookup.
        if(!identity.empty()&&!a.auto_device_gate.resolved(identity))return;
    }
    auto output=advanced(a);
    if(preview&&!output.domain)output.first=*preview;
    const auto trim=ljeq::playback_attenuation(output,a.live_rate);
    auto data=ljeq::safe_system_profile(output,a.live_rate,a.output_channels,a.output_guid,a.output_stage,trim);
    if(a.audio_probe&&!a.output_guid.empty())data=ljeq::diagnostic_profile(output,a.live_rate,a.output_channels,a.output_guid,a.output_stage,trim);
    if(a.solo&&!a.output_guid.empty())data=ljeq::audition_profile(a.model.draft().bands[std::min(a.selected,a.model.draft().count-1)],a.live_rate,a.output_channels,a.output_guid,a.output_stage);
    // A temporary audition can also become invalid during a device change.
    // Never retain a previous temporary profile when the new one is rejected.
    if(data.empty())data=std::string(ljeq::system_profile_header);
    a.apo.publish(std::move(data),priority);
    a.profile_retry_outstanding=true;
    a.system_dirty=false;
}
void cancel_solo(App& a){
    if(!a.solo)return;a.solo=false;a.solo_deadline=0;
    if(a.gain_slider)EnableWindow(a.gain_slider,!a.model.draft().bypass&&!a.audio_probe);
    sync_console_bank(a);
    set_text_if_changed(a.solo_button,L"Solo");a.system_dirty=true;submit_system_profile(a,true);
}
void cancel_audio_probe(App& a){
    if(!a.audio_probe)return;a.audio_probe=false;a.probe_deadline=0;
    if(a.gain_slider)EnableWindow(a.gain_slider,!a.model.draft().bypass&&!a.solo);
    sync_console_bank(a);
    a.system_dirty=true;a.next_profile_retry=0;submit_system_profile(a,true);
}
void publish_editor_change(App& a,HWND typing){
    // A manual filter edit commits the visible curve. Never undo a user's
    // subsequent changes by applying an obsolete tone snapshot.
    if(a.tone&&(a.domain||!ljeq::same_curve(a.tone->rendered,a.model.draft())))a.tone.reset();
    if(a.console_nav[8])InvalidateRect(a.console_nav[8],nullptr,FALSE);
    keep_current_device_curve(a);
    cancel_audio_probe(a);
    a.system_dirty=true;
    submit_system_profile(a);
    a.typing_group=typing;
    a.clear_graph_hover();
    a.curve_valid=false;
    if(a.session.running())a.session_pending=true;
    if(a.live.active())a.live.update(advanced(a));
}
constexpr std::array<unsigned,6> band_choices{12,16,18,24,28,31};
static_assert(band_choices.front()==ljeq::studio_min_bands&&band_choices.back()==LJEQ_MAX_BANDS);
bool add_band_choice(HWND combo,unsigned count){
    const auto label=std::to_wstring(count)+L" bandas";
    const auto row=SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));
    return row>=0&&SendMessageW(combo,CB_SETITEMDATA,row,count)!=CB_ERR;
}
void sync_band_count(HWND combo,unsigned count){
    constexpr auto extra=static_cast<LRESULT>(band_choices.size());
    const auto choice=std::find(band_choices.begin(),band_choices.end(),count);
    // Keep a nonstandard profile intact, without rebuilding its row on every edit.
    if(SendMessageW(combo,CB_GETCOUNT,0,0)>extra&&SendMessageW(combo,CB_GETITEMDATA,extra,0)!=count)
        SendMessageW(combo,CB_DELETESTRING,extra,0);
    if(choice==band_choices.end()&&SendMessageW(combo,CB_GETCOUNT,0,0)==extra)
        add_band_choice(combo,count);
    set_combo_if_changed(combo,static_cast<int>(choice-band_choices.begin()));
}
void refresh(HWND hwnd,App& a,HWND typing=nullptr){
    publish_editor_change(a,typing);
    set_text_if_changed(a.dynamic_button,advanced(a).dynamic_enabled()?L"Dinámica activa":L"EQ dinámica");
    set_text_if_changed(a.domain_button,a.domain==LJEQ_EQ_LR?L"EQ L/R":a.domain==LJEQ_EQ_MS?L"EQ M/S":L"EQ estéreo");
    set_text_if_changed(a.channel_button,a.domain==LJEQ_EQ_MS?(a.active?L"Side":L"Mid"):a.domain==LJEQ_EQ_LR?(a.active?L"Derecha":L"Izquierda"):L"Enlazados");
    EnableWindow(a.channel_button,a.domain!=0);EnableWindow(a.stereo,a.domain==0);EnableWindow(a.domain_button,!a.live.active()||a.live.supports_split());
    const auto& s=a.model.draft();a.selected=std::min(a.selected,s.count-1);
    if(!a.band_menu_open)sync_band_count(a.count,s.count);
    const std::wstring label=a.saved_name.empty()?L"Personalizado":a.saved_name.substr(0,48);
    if(label!=a.custom_label){
        SendMessageW(a.preset,CB_DELETESTRING,0,0);
        SendMessageW(a.preset,CB_INSERTSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));a.custom_label=label;
    }
    set_combo_if_changed(a.preset,a.active_preset);
    fields(a,typing);update_history_buttons(a);InvalidateRect(hwnd,nullptr,FALSE);queue_session(hwnd,a);
}
void notify_editor(HWND hwnd,App& a,const wchar_t* message,bool warning=false);
bool create(HWND hwnd,App& a){
    if(!a.background||!a.field_background)return false;
    ljeq_settings_v1 initial{};
    if(ljeq_defaults(&initial,sizeof(initial))!=LJEQ_OK||!a.model.bind(48000,initial)||
       !a.model.new_flat_layout(ljeq::studio_min_bands))return false;
    try{
        if(!a.session_path.empty()){
            ljeq::AdvancedProfile restored{};
            a.session_recovery=studio_ui::recover_advanced_profile(a.session_path,48000,restored);
            if(a.session_recovery==studio_ui::Recovery::primary||a.session_recovery==studio_ui::Recovery::backup){
                EditSnapshot next{restored.active?restored.second:restored.first,restored.active?restored.second_selected:restored.first_selected,
                    restored.active?restored.first:restored.second,restored.active?restored.first_selected:restored.second_selected,restored.domain,restored.active,restored.dynamic};
                if(!restore(a,next)){a.session_recovery=studio_ui::Recovery::unavailable;a.session_path.clear();}
                else if(a.session_recovery==studio_ui::Recovery::primary)restore_tone(a,restored);
            }else if(a.session_recovery==studio_ui::Recovery::unavailable)a.session_path.clear();
        }
    }catch(...){a.session_path.clear();}
    a.count=control(hwnd,L"COMBOBOX",L"",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_TABSTOP|WS_VSCROLL,count_id);
    a.preset=control(hwnd,L"COMBOBOX",L"",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_TABSTOP|WS_VSCROLL,preset_id);
    a.save=control(hwnd,L"BUTTON",L"Guardar",BS_OWNERDRAW|WS_TABSTOP,save_id);
    a.load=control(hwnd,L"BUTTON",L"Mis perfiles",BS_OWNERDRAW|WS_TABSTOP,load_id);
    a.test=control(hwnd,L"BUTTON",L"Probar señal",BS_OWNERDRAW|WS_TABSTOP,test_id);
    a.route=control(hwnd,L"BUTTON",L"Ruta de audio",BS_OWNERDRAW|WS_TABSTOP,route_id);
    a.stereo=control(hwnd,L"BUTTON",L"Estéreo",BS_OWNERDRAW|WS_TABSTOP,stereo_id);
    constexpr const wchar_t* names_history[]={L"Deshacer",L"Rehacer",L"A/B",L"Guardar A"};
    for(unsigned i=0;i<a.history_buttons.size();++i){
        a.history_buttons[i]=control(hwnd,L"BUTTON",names_history[i],BS_OWNERDRAW|WS_TABSTOP,undo_cmd+i);
        if(!a.history_buttons[i])return false;
    }
    if(!a.preset||!a.save||!a.load||!a.test||!a.route||!a.stereo)return false;
    SendMessageW(a.preset,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Personalizado"));
    for(unsigned i=1;i<=total_presets;++i){
        const auto name=(i<=music_count||i>normal_presets?std::wstring{}:std::wstring(L"Equipo: "))+preset_name(i);
        SendMessageW(a.preset,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));
    }
    for(const auto& scene:ljeq::listening_scenes)for(const auto* level:ljeq::scene_levels){
        const auto name=std::wstring(scene.name)+L" · "+level;
        if(SendMessageW(a.preset,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()))<0)return false;
    }
    a.kind=control(hwnd,L"COMBOBOX",L"",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_TABSTOP,kind_id);
    auto edit=[&](UINT id){return control(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,id);};
    a.hz=edit(hz_id);a.gain=edit(gain_id);a.q=edit(q_id);a.slope=edit(slope_id);a.preamp=edit(preamp_id);
    // Optional control: if common controls are unavailable, keep numeric preamp.
    INITCOMMONCONTROLSEX gain_controls{sizeof(INITCOMMONCONTROLSEX),ICC_BAR_CLASSES};
    if(InitCommonControlsEx(&gain_controls)){
        a.gain_slider=control(hwnd,TRACKBAR_CLASSW,L"Ganancia del canal o perfil seleccionado (preamp)",TBS_HORZ|TBS_NOTICKS|WS_TABSTOP,gain_slider_id);
        if(a.gain_slider&&!studio_ui::install_trackbar_paint(a.gain_slider)){
            DestroyWindow(a.gain_slider);a.gain_slider=nullptr;
        }
        if(a.gain_slider){
            SendMessageW(a.gain_slider,TBM_SETRANGE,TRUE,MAKELPARAM(0,ljeq::gain_slider_max));
            SendMessageW(a.gain_slider,TBM_SETLINESIZE,0,1);
            SendMessageW(a.gain_slider,TBM_SETPAGESIZE,0,10);
        }
    }
    a.enabled=control(hwnd,L"BUTTON",L"Banda activa",BS_OWNERDRAW|WS_TABSTOP,enable_id);
    a.bypass=control(hwnd,L"BUTTON",L"Omitir EQ",BS_OWNERDRAW|WS_TABSTOP,bypass_id);
    a.edit_hint=control(hwnd,L"STATIC",L"",SS_RIGHT|SS_CENTERIMAGE|SS_ENDELLIPSIS);
    a.headroom=control(hwnd,L"BUTTON",L"Auto Preamp",BS_OWNERDRAW|WS_TABSTOP,headroom_id);
    a.phase=control(hwnd,L"BUTTON",L"Fase",BS_OWNERDRAW|WS_TABSTOP,phase_id);
    a.domain_button=control(hwnd,L"BUTTON",L"EQ estéreo",BS_OWNERDRAW|WS_TABSTOP,domain_id);
    a.channel_button=control(hwnd,L"BUTTON",L"Izquierda",BS_OWNERDRAW|WS_TABSTOP,channel_id);
    a.dynamic_button=control(hwnd,L"BUTTON",L"EQ dinámica",BS_OWNERDRAW|WS_TABSTOP,dynamic_id);
    a.solo_button=control(hwnd,L"BUTTON",L"Solo",BS_OWNERDRAW|WS_TABSTOP,solo_id);
    a.flat=control(hwnd,L"BUTTON",L"Restablecer",BS_OWNERDRAW|WS_TABSTOP,flat_id);
    a.update=control(hwnd,L"BUTTON",L"Buscar actualizaciones",BS_OWNERDRAW|WS_TABSTOP,update_id);
    a.status=control(hwnd,L"STATIC",L"Sin audio | Ningún dispositivo activo",SS_LEFT|SS_CENTERIMAGE|SS_ENDELLIPSIS);
    a.view_buttons[0]=control(hwnd,L"BUTTON",L"Curva",BS_OWNERDRAW|WS_TABSTOP,view_curve);
    a.view_buttons[1]=control(hwnd,L"BUTTON",L"Faders",BS_OWNERDRAW|WS_TABSTOP,view_graphic);
    a.sidebar_toggle=control(hwnd,L"BUTTON",L"",BS_OWNERDRAW|WS_TABSTOP,sidebar_cmd);
    a.inspector_toggle=control(hwnd,L"BUTTON",L"",BS_OWNERDRAW|WS_TABSTOP,inspector_cmd);
    if(!a.view_buttons[0]||!a.view_buttons[1]||!a.sidebar_toggle||!a.inspector_toggle)return false;
    const wchar_t* nav_names[]={L"EQ",L"Hi-Fi",L"Dinámica",L"Fase",L"A/B",L"Perfiles",L"Audio",L"Análisis",L"Efectos",L"Apps"};
    static_assert(std::size(nav_names)==console_commands.size());
    for(unsigned i=0;i<a.console_nav.size();++i){
        a.console_nav[i]=control(hwnd,L"BUTTON",nav_names[i],BS_OWNERDRAW|WS_TABSTOP,console_nav_base+i);
        if(a.console_nav[i])ShowWindow(a.console_nav[i],SW_HIDE);
    }
    INITCOMMONCONTROLSEX bank_controls{sizeof(INITCOMMONCONTROLSEX),ICC_BAR_CLASSES};
    if(InitCommonControlsEx(&bank_controls))for(unsigned i=0;i<a.band_faders.size();++i){
        auto name=L"Ganancia del filtro "+std::to_wstring(i+1);
        auto h=control(hwnd,TRACKBAR_CLASSW,name.c_str(),TBS_VERT|TBS_NOTICKS|WS_TABSTOP,console_band_base+i);
        if(!h)continue;
        auto label=control(hwnd,L"BUTTON",L"",BS_OWNERDRAW|WS_TABSTOP,console_select_base+i);
        if(!label){DestroyWindow(h);continue;}
        SetWindowSubclass(h,studio_ui::fader_hit,1,0);
        a.band_faders[i]=h;a.band_values[i]=label;
        SendMessageW(h,TBM_SETRANGE,TRUE,MAKELPARAM(0,480));
        SendMessageW(h,TBM_SETLINESIZE,0,1);SendMessageW(h,TBM_SETPAGESIZE,0,10);
        ShowWindow(h,SW_HIDE);ShowWindow(label,SW_HIDE);
    }
    if(InitCommonControlsEx(&bank_controls)){
        const wchar_t* dial_names[]={L"Frecuencia",L"Ganancia",L"Q"};
        for(unsigned i=0;i<a.precision_dials.size();++i){
            auto h=control(hwnd,TRACKBAR_CLASSW,dial_names[i],TBS_VERT|TBS_NOTICKS|WS_TABSTOP,console_dial_base+i);
            if(!h)break;
            if(!studio_ui::install_trackbar_paint(h)||!studio_ui::install_dial_drag(h)){DestroyWindow(h);break;}
            a.precision_dials[i]=h;
            SendMessageW(h,TBM_SETRANGE,TRUE,MAKELPARAM(0,ljeq::dial_ticks));
            SendMessageW(h,TBM_SETLINESIZE,0,1);SendMessageW(h,TBM_SETPAGESIZE,0,10);
            ShowWindow(h,SW_HIDE);
        }
        if(!has_precision_dials(a))for(auto& h:a.precision_dials){if(h)DestroyWindow(h);h=nullptr;}
    }
    const wchar_t* names[]={L"Tipo de filtro",L"Frecuencia (Hz)",L"Ganancia (dB)",L"Factor Q",L"Pendiente",L"Preamp (dB)"};
    for(unsigned i=0;i<6;++i)a.labels[i]=control(hwnd,L"STATIC",names[i],SS_LEFT);
    for(auto h:{a.count,a.kind,a.hz,a.gain,a.q,a.slope,a.enabled,a.preamp,a.bypass,a.edit_hint,a.headroom,a.phase,a.domain_button,a.channel_button,a.dynamic_button,a.solo_button,a.flat,a.status,a.preset,a.save,a.load,a.test,a.route,a.stereo,a.update})if(!h)return false;
    for(auto h:a.labels)if(!h)return false;
    for(auto h:{a.count,a.kind,a.hz,a.gain,a.q,a.slope,a.enabled,a.preamp,a.bypass,a.edit_hint,a.headroom,a.phase,a.domain_button,a.channel_button,a.dynamic_button,a.solo_button,a.flat,a.status,a.preset,a.save,a.load,a.test,a.route,a.stereo,a.update})if(a.body)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(a.body),FALSE);
    for(auto h:a.labels)if(a.caption_font)SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(a.caption_font),FALSE);
    for(auto h:{a.hz,a.gain,a.q,a.slope,a.preamp})SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(8,8));
    for(unsigned n:band_choices)if(!add_band_choice(a.count,n))return false;
    for(unsigned n=0;n<3;++n)SendMessageW(a.kind,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(kind_name(n)));
    HIGHCONTRASTW contrast{};contrast.cbSize=sizeof(contrast);
    if(!(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0)&&(contrast.dwFlags&HCF_HIGHCONTRASTON)))
        for(auto h:{a.hz,a.gain,a.q,a.slope,a.preamp})
            SetWindowSubclass(h,numeric_face,1,reinterpret_cast<DWORD_PTR>(&a));
    for(auto h:{a.count,a.kind,a.preset})if(!SetWindowSubclass(h,combo_face,1,0))return false;
    for(auto h:{a.count,a.kind,a.preset})studio_ui::install_combo_scroll(h);
    sync_fonts(hwnd,a);layout(hwnd,a);refresh(hwnd,a);install_tooltips(hwnd,a);a.session_ready=true;
    if(a.session_recovery==studio_ui::Recovery::backup){notify_editor(hwnd,a,L"Sesión recuperada desde copia");SetWindowTextW(a.status,L"Sesión recuperada desde copia de seguridad");queue_session(hwnd,a);}
    if(a.session_recovery==studio_ui::Recovery::unavailable)SetWindowTextW(a.status,L"Sesión no recuperable | Archivos conservados; guarda un perfil manual");

    return true;
}
ljeq::StudioLayout studio(HWND hwnd){
    RECT r{};GetClientRect(hwnd,&r);const auto d=dpi(hwnd);
    const auto* app=reinterpret_cast<const App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    int reserve=0;
    if(app&&app->detached_menu){
        const int pixels=app->menu_dpi==d.dpi&&app->menu_pixels>0?app->menu_pixels:
            std::max(d.px(MenuStyle::bar_height),GetSystemMetricsForDpi(SM_CYMENU,d.dpi));
        reserve=d.extent(r.bottom)-d.extent(r.bottom-pixels);
    }
    ljeq::StudioLayout result{d.extent(r.right),d.extent(r.bottom),!app||app->workspace_view.meters,app&&app->graphic,reserve};
    result.band_panel=!app||app->workspace_view.band_panel;
    result.sidebar=!app||app->workspace_view.sidebar;
    if(app&&result.compact()){
        result.curve_only=app->workspace_view.curve_only;
        result.graphic=!result.curve_only&&app->compact_graphic;
    }
    return result;
}
void place_console(App& a,const ljeq::ConsoleLayout& c,bool minimal,studio_ui::ChildLayoutBatch& moves){
    const auto toggle=[&](HWND button,ljeq::ConsoleRect r,const wchar_t* name){
        moves.visible(button,c.enabled());
        if(!c.enabled())return;
        place(&moves,button,r.x,r.y,r.w,r.h);
        set_text_if_changed(button,name);
        InvalidateRect(button,nullptr,FALSE);
    };
    toggle(a.sidebar_toggle,c.sidebar_toggle(),c.sidebar?L"Ocultar barra lateral":L"Mostrar barra lateral");
    toggle(a.inspector_toggle,c.inspector_toggle(),c.band_panel?L"Ocultar panel de banda":L"Mostrar panel de banda");
    for(auto h:a.view_buttons)moves.visible(h,!minimal);
    if(minimal){
        for(auto h:a.history_buttons)moves.visible(h,false);
        return;
    }
    const auto put=[&moves](HWND h,ljeq::ConsoleRect r){if(h)place(&moves,h,r.x,r.y,r.w,r.h);};
    for(unsigned i=0;i<2;++i){put(a.view_buttons[i],c.view(i));InvalidateRect(a.view_buttons[i],nullptr,FALSE);}
    for(unsigned i=0;i<a.history_buttons.size();++i){
        const auto r=c.history(i);
        if(r.w)put(a.history_buttons[i],r);
        moves.visible(a.history_buttons[i],r.w!=0);
    }
    if(!c.enabled())return;
    const auto filter=c.filter(),preamp=c.preamp();
    const auto profile=c.profile(),count=c.count();
    place(&moves,a.preset,profile.x,profile.y,profile.w,440,true);
    place(&moves,a.count,count.x,count.y,count.w,264,true);
    put(a.save,c.save());put(a.stereo,c.stereo());
    put(a.route,c.route());put(a.test,c.test());
    put(a.bypass,c.bypass());put(a.gain_slider,c.gain());put(a.preamp,preamp);
    if(!c.inspector_visible())return;
    place(&moves,a.kind,filter.x,filter.y,filter.w,160,true);
    HWND fields[]={a.hz,a.gain,a.q,a.slope};
    for(unsigned i=0;i<4;++i){
        const auto r=c.field(std::min(i,2u));
        put(fields[i],r);place(&moves,a.labels[i+1],r.x,r.y-23,r.w,18);
    }
    HWND commands[]={a.enabled,a.solo_button,a.domain_button,a.channel_button,a.headroom,a.flat};
    for(unsigned i=0;i<std::size(commands);++i)put(commands[i],c.command(i));
}
// SetMenu changes the client height and can synchronously send WM_SIZE.
// Keep the native menu and its keyboard bindings alive while the EQ panel fills
// the window. Measure the actual single-row height to avoid oscillation.
void sync_compact_menu(HWND hwnd,App& a){
    if(a.menu_loop_active||a.pending_menu_paint_items||IsIconic(hwnd))return;
    a.switching_menu=true;
    if(a.detached_menu&&!studio(hwnd).compact()&&SetMenu(hwnd,a.detached_menu))
        a.detached_menu=nullptr;
    if(const auto menu=GetMenu(hwnd);menu&&studio(hwnd).compact()){
        RECT before{},after{};GetClientRect(hwnd,&before);
        if(SetMenu(hwnd,nullptr)){
            a.detached_menu=menu;
            GetClientRect(hwnd,&after);
            const auto d=dpi(hwnd);
            // A narrow window may have wrapped the menu onto multiple rows.
            if(d.extent(before.right)>=ljeq::ConsoleLayout::min_width){
                a.menu_pixels=after.bottom-before.bottom;
                a.menu_dpi=d.dpi;
            }
        }
    }
    a.switching_menu=false;
}
void layout(HWND hwnd,App& a){
    if(a.switching_menu)return;
    sync_compact_menu(hwnd,a);
    const auto s=studio(hwnd);
    const bool compact=s.compact();
    const auto captured=GetCapture();
    if(captured){
        const bool hide_master=compact&&captured==a.gain_slider;
        const bool hide_fader=!s.graphic&&std::find(a.band_faders.begin(),a.band_faders.end(),captured)!=a.band_faders.end();
        if(hide_master)a.gain_tracking=false;
        if(hide_fader)a.band_tracking=-1;
        if(hide_master||hide_fader||std::find(a.precision_dials.begin(),a.precision_dials.end(),captured)!=a.precision_dials.end())ReleaseCapture();
    }
    // The isolated response is independent of the window dimensions.
    a.bank_width=0;a.clear_graph_hover();
    // Resize is presentation-only. Move focus before hiding the active editor.
    if(compact){
        const HWND focus=GetFocus();
        if(IsChild(hwnd,focus)&&(s.minimal()||(focus!=a.view_buttons[0]&&focus!=a.view_buttons[1]&&
           focus!=a.history_buttons[0]&&focus!=a.history_buttons[1])))SetFocus(hwnd);
    }
    if(!compact&&!s.sidebar){
        const auto focus=GetFocus();
        if(focus&&std::find(a.console_nav.begin(),a.console_nav.end(),focus)!=a.console_nav.end())
            SetFocus(a.sidebar_toggle);
    }
    if(compact&&a.tooltips)SendMessageW(a.tooltips,TTM_POP,0,0);
    studio_ui::ChildLayoutBatch moves;
    // Set the final visibility directly. Do not expose menu-only controls
    // or the unused overlapping Q/slope editor even for a single resize.
    const bool bell=a.model.draft().bands[a.selected].kind==LJEQ_BELL;
    for(auto h:{a.phase,a.dynamic_button,a.load,a.update,a.labels[0],a.labels[5],a.status,a.edit_hint})
        moves.visible(h,false);
    const bool inspector=s.console().inspector_visible();
    for(auto h:{a.kind,a.hz,a.gain,a.q,a.slope,a.enabled,a.headroom,a.domain_button,a.channel_button,a.solo_button,a.flat,a.labels[1],a.labels[2]}){
        if(!compact&&!inspector&&GetFocus()==h)SetFocus(a.inspector_toggle);
        if(h!=a.q&&h!=a.slope)moves.visible(h,inspector);
    }
    if(!compact&&!inspector)for(auto dial:a.precision_dials)
        if(dial&&GetFocus()==dial)SetFocus(a.inspector_toggle);
    for(auto h:{a.q,a.labels[3]})moves.visible(h,inspector&&bell);
    for(auto h:{a.slope,a.labels[4]})moves.visible(h,inspector&&!bell);
    for(auto h:{a.count,a.preamp,a.bypass,a.preset,a.gain_slider,a.save,a.test,a.route,a.stereo})
        moves.visible(h,!compact);
    // Both sizes use the same native tabs and history commands. Enter the
    // compact panel on Curva and restore the full console's own tab on exit.
    if(!compact)a.compact_graphic=false;
    sync_console_bank(a,&moves);
    place_console(a,s.console(),s.minimal(),moves);
    moves.apply();
}
// A bounded one-shot message leaves diagnostics and device state untouched.
void notify_editor(HWND hwnd,App& a,const wchar_t* message,bool warning){
    if(!SetTimer(hwnd,notice_timer,3500,nullptr))return;
    wcsncpy_s(a.notice,message,_TRUNCATE);
    a.notice_warning=warning;
    InvalidateRect(hwnd,nullptr,FALSE);
}
void text(HDC dc,int x,int y,const wchar_t* s,COLORREF c){
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,c);TextOutW(dc,x,y,s,static_cast<int>(std::wcslen(s)));
}
void line(HDC dc,int x,int y,int x2,int y2,COLORREF c,int width=1){
    HPEN pen=CreatePen(PS_SOLID,width,c);if(!pen)return;
    auto old=SelectObject(dc,pen);MoveToEx(dc,x,y,nullptr);LineTo(dc,x2,y2);SelectObject(dc,old);DeleteObject(pen);
}
ljeq::GraphGeometry geometry(HWND hwnd){
    return studio(hwnd).graph();
}
bool ensure_curve(HWND hwnd,App& a,const ljeq::StudioLayout& layout){
    const auto g=layout.graph();
    const auto n=ljeq::curve_samples_for_frame((g.right-g.left)*dpi(hwnd).factor(),a.resizing,a.curve_valid,a.curve_count);
    const bool resize_curve=n!=a.curve_count;
    a.curve_count=n;
    // Render one filter separately in a copy. The live model and the audio
    // submission queue are never touched by this visual comparison.
    const bool minimal=layout.minimal();
    if(minimal){
        if(!a.curve_valid)a.focus_band=LJEQ_MAX_BANDS;
    }else if(!a.curve_valid||a.focus_band!=a.selected){
        a.focus_band=a.selected;
        a.focus_valid=ljeq::band_preview(a.model,a.selected,a.focus_curve);
    }
    const bool phase=a.show_phase&&!minimal;
    if(resize_curve||!a.curve_valid)a.curve_probe.reset();
    if(resize_curve||!a.curve_valid||(phase&&!a.curve_has_phase)){
        a.curve_valid=a.model.curve(std::span(a.cached_curve).first(n),
            std::span(a.cached_phase).first(phase?n:0),&a.curve_cache);
        a.curve_has_phase=phase&&a.curve_valid;
        const auto& s=a.model.draft();
        a.curve_readout=a.curve_valid?ljeq::curve_readout(std::span(a.cached_curve).first(n),s.preamp_db,s.bypass!=0):ljeq::CurveReadout{};
    }
    if(!minimal&&a.compare_slot&&a.workspace_view.reference_overlay&&a.reference_rate!=a.live_rate){
        // Compute the other static response once per comparison or rate change.
        // Never send this preview to the audio queue.
        ljeq::EditorModel reference;
        a.reference_rate=a.live_rate;
        a.reference_valid=reference.bind(a.live_rate,a.compare_slot->settings)&&reference.curve(a.reference_curve);
    }
    return a.curve_valid;
}
void frequency_label(wchar_t (&out)[32],double hz){
    if(hz>=1000)swprintf_s(out,L"%.2f kHz",hz/1000.);
    else swprintf_s(out,L"%.2f Hz",hz);
}
void band_readout_label(wchar_t (&out)[96],const App& a,const ljeq_band_v1& b,bool minimal){
    if(!minimal&&a.curve_valid){
        const auto db=ljeq::plotted_gain(std::span(a.cached_curve).first(a.curve_count),b.hz);
        if(db){
            wchar_t gain[32]{};
            if(b.enabled)swprintf_s(gain,L"%+.1f dB",std::abs(b.gain_db)<.05?0.:b.gain_db);
            else wcscpy_s(gain,L"inactiva");
            swprintf_s(out,L"%.1f Hz   ·   Banda %ls   ·   EQ %+.1f dB",b.hz,gain,std::abs(*db)<.05?0.:*db);
            return;
        }
    }
    swprintf_s(out,L"%.2f Hz   ·   %+.2f dB",b.hz,std::abs(b.gain_db)<.005?0.:b.gain_db);
}
void node(HDC dc,const ljeq::GraphGeometry& g,const ljeq_band_v1& b,unsigned index,bool selected,bool uniform=false,bool hovered=false){
    const int x=static_cast<int>(std::lround(g.x(b.hz))),y=static_cast<int>(std::lround(g.y(b.gain_db))),radius=selected?8:5;
    const auto c=b.enabled?(uniform?(selected?palette::selection:accent):colors[index]):muted;
    const auto circle=[&](int r,COLORREF fill,COLORREF edge,int width){
        auto p=CreatePen(PS_SOLID,width,edge);auto brush=CreateSolidBrush(fill);
        if(p&&brush){auto op=SelectObject(dc,p),ob=SelectObject(dc,brush);Ellipse(dc,x-r,y-r,x+r+1,y+r+1);SelectObject(dc,ob);SelectObject(dc,op);}
        if(p)DeleteObject(p);if(brush)DeleteObject(brush);
    };
    if(selected)circle(radius+5,tint(c,panel,12),tint(c,panel,48),1);
    else if(hovered)circle(radius+3,tint(c,panel,12),tint(c,panel,55),1);
    circle(radius,b.enabled?c:bg,c,selected?2:1);
    if(selected&&b.enabled)circle(3,bg,bg,1);
}
void fill_rect(HDC dc,RECT r,COLORREF color){auto b=CreateSolidBrush(color);if(b){FillRect(dc,&r,b);DeleteObject(b);}}
void surface(HDC dc,ljeq::StudioRect r,COLORREF color,COLORREF edge){
    auto b=CreateSolidBrush(color);auto p=CreatePen(PS_SOLID,1,edge);
    if(b&&p){auto ob=SelectObject(dc,b),op=SelectObject(dc,p);RoundRect(dc,r.x,r.y,r.x+r.w,r.y+r.h,12,12);SelectObject(dc,op);SelectObject(dc,ob);}
    if(b)DeleteObject(b);if(p)DeleteObject(p);
}
// Color the combined response by its nearest band on the logarithmic axis.
// Runs share an endpoint so the total response stays continuous; this is UI only.
template<class Draw>
void response_color_runs(const ljeq::GraphGeometry& g,const ljeq_settings_v1& s,unsigned samples,Draw draw,bool uniform=false){
    if(samples<2)return;
    if(s.bypass||!s.count){draw(0u,samples-1,muted);return;}
    if(uniform&&std::all_of(s.bands,s.bands+s.count,[](const auto& b){return b.enabled!=0;})){
        draw(0u,samples-1,accent);
        return;
    }
    ljeq::response_band_runs(g,s,samples,[&](unsigned first,unsigned last,unsigned band){
        draw(first,last,s.bands[band].enabled?(uniform?accent:colors[band]):muted);
    });
}
// Use the same spectrum projection for Direct2D and the GDI fallback.
// Keep peak/loudness measurements live; independently decimate only the
// published FFT view, never the audio callback or analysis worker.
void publish_reading(App& a,const ljeq::StudioSession::Reading& next){
    if(a.minimized)return;
    a.reading=next;
    const auto now=GetTickCount64();
    if(!next.running||next.analysis.spectrum_status!=LJEQ_OK||!ljeq::analysis::valid(next.analysis.spectrum)){
        if(!a.frozen_spectrum)a.peaks.clear();
        a.spectrum_display.reset();a.next_spectrum_sample=0;return;
    }
    if(!a.spectrum_display||now>=a.next_spectrum_sample){
        a.spectrum_display=next;
        if(a.peak_hold&&a.workspace_view.spectrum&&!a.show_phase&&!a.frozen_spectrum)
            a.peaks.observe(next.analysis.spectrum);
        a.next_spectrum_sample=now+a.preferences.spectrum_ms;
    }
}
constexpr unsigned spectrum_points=ljeq::analysis::plot_points;
template<class Point>
bool spectrum_projection(const App& a,Point point){
    if(!a.workspace_view.spectrum||(!a.frozen_spectrum&&!a.spectrum_display))return false;
    const auto& r=a.frozen_spectrum?*a.frozen_spectrum:*a.spectrum_display;const auto& spec=r.analysis.spectrum;
    if(a.show_phase||!r.running||r.analysis.spectrum_status!=LJEQ_OK||!ljeq::analysis::valid(spec))return false;
    if(a.peak_hold&&a.peaks.ready()){
        for(unsigned k=0;k<spectrum_points;++k)
            point(k,ljeq::analysis::plot_frequency(double(k)/(spectrum_points-1)),a.peaks.live(k));
    }else{
        ljeq::analysis::project(spec,spectrum_points,[&](unsigned k,double hz,double mag){
            point(k,hz,ljeq::analysis::plot_level(mag));
        });
    }
    return true;
}
void clear_spectrum_hold(HWND hwnd,App& a){
    a.peaks.clear();
    a.spectrum_display.reset();a.next_spectrum_sample=0;
    if(!a.frozen_spectrum)return;
    a.frozen_spectrum.reset();a.frozen_peak={};
    if(auto config=GetSubMenu(a.main_menu(hwnd),3))CheckMenuItem(config,spectrum_hold_cmd,MF_BYCOMMAND|MF_UNCHECKED);
    InvalidateRect(hwnd,nullptr,FALSE);
}
// The graph must identify the actual signal source rather than imply that
// Windows loopback alone proves the native system effect is executing.
const wchar_t* graph_source(const App& a){
    if(a.live.active()){
        if(a.live.edit_rejected())return L"DSP · Edición rechazada";
        const auto processed=a.live.processed();
        if(!processed)return L"DSP · Esperando PCM";
        if(processed<a.live.requested())return L"DSP · Actualizando";
        return L"DSP nativo · WASAPI";
    }
    if(a.session.running())return L"Señal de prueba";
    if(a.monitor.running())return a.monitor_label;
    return L"Sin señal";
}
COLORREF graph_source_color(const App& a){return a.live.active()?accent:a.session.running()?RGB(205,159,245):muted;}
// Draw only the already published measurement. No extra audio capture or DSP.
template<class Box,class Label>
void paint_console_meter(const App& a,const ljeq::ConsoleLayout& l,Box box,Label label){
    const auto p=l.meter();const auto& m=a.reading.meter.audio.audio;
    const bool available=a.reading.running&&a.reading.meter_status==LJEQ_OK&&m.frames>0;
    const int left=p.x+20,w=p.w-68;
    for(int db:{-60,-48,-36,-24,-12,-6,0}){
        if(w<245&&(db==-6||db==-48||db==-24))continue;
        wchar_t v[12]{};swprintf_s(v,L"%d",db);
        label(v,left+w*(60+db)/60-14,p.y,28,17,muted);
    }
    label(L"dBFS",left+w+5,p.y,40,17,muted);
    for(unsigned ch=0;ch<2;++ch){
        const auto level=ljeq::console_meter_linear(ch?m.peak_r:m.peak_l,available);
        const int y=p.y+20+int(ch)*19;
        label(ch?L"R":L"L",p.x,y-4,15,18,fg);
        for(unsigned j=0;j<40;++j){
            const int x=left+w*int(j)/40,next=left+w*int(j+1)/40;
            const auto zone=j>=38?palette::overload:j>=34?palette::warning:palette::level;
            const auto ink=!level.valid||j>=level.lit?tint(zone,grid,6):zone;
            box(x,y,next-x-1,10,ink);
        }
        if(level.overload)box(left+w+1,y-1,3,12,palette::overload);
        wchar_t v[24]{};
        if(!level.valid)wcscpy_s(v,L"—");
        else if(!std::isfinite(level.db))wcscpy_s(v,L"−∞");
        else swprintf_s(v,L"%.1f",level.db);
        label(v,left+w+2,y-4,46,18,level.overload?palette::overload:fg);
    }
}
// Resumen de la curva visible. Las mediciones de la señal se muestran aparte.
const wchar_t* response_mode(const App& a,wchar_t (&label)[64]){
    const wchar_t* channel=a.domain==LJEQ_EQ_LR?(a.active?L"Derecha":L"Izquierda"):
        a.domain==LJEQ_EQ_MS?(a.active?L"Side":L"Mid"):L"Estéreo";
    const auto rate=a.live.active()?a.live_rate:a.session.running()?test_rate:a.monitor.running()?a.display_rate:0u;
    const auto suffix=a.model.draft().bypass?L" · BYPASS":L"";
    if(rate)swprintf_s(label,L"%ls · %.5g kHz%ls",channel,rate/1000.,suffix);
    else swprintf_s(label,L"%ls%ls",channel,suffix);
    return label;
}
const wchar_t* graph_legend(const App& a,bool abbreviated){
    if(a.compare_slot&&a.workspace_view.reference_overlay&&a.reference_valid)
        return a.editing_a?L"B · Referencia":L"A · Referencia";
    if(abbreviated){
        if(a.show_phase)return L"EQ dB / Fase °";
        if(a.workspace_view.spectrum&&(a.frozen_spectrum||a.spectrum_display))
            return a.frozen_spectrum?L"EQ dB / FFT fija":a.peak_hold?L"FFT + picos":L"EQ dB / FFT dBFS";
        return L"EQ · dB";
    }
    if(a.show_phase)return L"EQ · dB     /     Fase · ±180°";
    if(a.workspace_view.spectrum&&(a.frozen_spectrum||a.spectrum_display))
        return a.frozen_spectrum?L"EQ en vivo · FFT congelada":a.peak_hold?L"FFT · dBFS + picos 1,5 s":L"EQ · dB     /     FFT · dBFS";
    return L"Vertical · ganancia    Ctrl · ajuste en Hz";
}
COLORREF response_summary(const App& a,wchar_t (&label)[96]){
    const auto& r=a.curve_readout;
    if(a.model.draft().bypass){wcscpy_s(label,L"BYPASS · EQ omitido");return muted;}
    if(!a.curve_valid||!r.valid){wcscpy_s(label,L"Curva no disponible");return muted;}
    // Only show a live trim once this revision has processed audio.
    // External configuration writes alone cannot confirm playback.
    if(a.live.active()&&!a.live.edit_rejected()&&a.live.attenuation_db()>=.05&&
       a.live.requested()!=0&&a.live.processed()==a.live.requested()){
        swprintf_s(label,L"EQ %+.1f dB · Auto −%.1f dB",r.peak_db,a.live.attenuation_db());
        return r.limited?palette::warning:accent;
    }
    if(r.limited)swprintf_s(label,L"Máx. EQ %+.1f dB · Reduce realces",r.peak_db);
    else if(r.hz>0){
        wchar_t hz[32]{};frequency_label(hz,r.hz);
        swprintf_s(label,L"Máx. EQ %+.1f dB · %ls",r.peak_db,hz);
    }else swprintf_s(label,L"Curva plana · %+.1f dB",r.peak_db);
    return r.limited?palette::overload:r.boost?RGB(235,184,104):accent;
}
const wchar_t* output_label(const App& a){
    if(a.live.active())return a.live_device.empty()?L"Salida WASAPI":a.live_device.c_str();
    if(a.session.running())return L"PCM interno · sin salida física";
    if(!a.monitor.running()||a.display_output.empty())return L"Salida de Windows";
    return a.display_output.c_str();
}
COLORREF band_ink(const App& a,unsigned i){
    const auto& s=a.model.draft();
    return !s.bands[i].enabled||s.bypass?palette::disabled:a.uniform_bands?(a.selected==i?palette::selection:accent):colors[i];
}
// Draw the same scale, selection and units on the Direct2D and GDI paths.
// Native controls occupy the rectangles returned by ConsoleLayout.
template<class Box,class Label>
void paint_eq_panel(const App& a,const ljeq::StudioLayout& layout,Box box,Label label){
    using F=studio_ui::Canvas;
    const auto c=layout.console();
    const auto& s=a.model.draft();
    if(layout.minimal())return;
    if(layout.curve_visible()){
        const auto selected=band_ink(a,a.selected);
        const auto caption=[&](const wchar_t* text,int x,int y,int w,COLORREF ink){
            label(text,x,y,w,18,ink,F::caption,false);
        };
        if(layout.zone_ruler()&&a.workspace_view.frequencies){
            const auto zone=ljeq::frequency_zone(s.bands[a.selected].hz);
            for(unsigned i=0;i<ljeq::zone_names.size();++i){
                const auto cell=layout.zone_cell(i);
                const bool current=i==zone;
                const auto ink=current?selected:muted;
                if(current)box(cell.x,cell.y,cell.w,cell.h,tint(selected,bg,11));
                box(cell.x+1,cell.y+cell.h-2,cell.w-2,current?2:1,current?selected:grid);
                label(ljeq::zone_names[i],cell.x,cell.y,cell.w,cell.h-2,ink,F::caption,true);
            }
        }
        // Read the active filter without moving the eye away from the plot.
        const auto title=layout.graph_title();
        const auto& b=s.bands[a.selected];
        const bool layers=title.w>=440;
        const int width=layers?434:std::min(title.w,260);
        const int left=title.x+(title.w-width)/2;
        const int x=left+(layers?104:0);
        const int span=layers?224:width;
        wchar_t band[16]{},hz[32]{},gain[24]{};
        swprintf_s(band,L"%02u",a.selected+1);
        frequency_label(hz,b.hz);
        if(!b.enabled)wcscpy_s(gain,L"Inactiva");
        else swprintf_s(gain,L"%+.1f dB",std::abs(b.gain_db)<.05?0.:b.gain_db);
        box(x,title.y+1,span,28,tint(selected,bg,8));
        box(x,title.y+1,30,28,tint(selected,bg,20));
        label(band,x,title.y+1,30,28,selected,F::body,true);
        label(hz,x+32,title.y+1,span-112,28,fg,F::body,true);
        box(x+span-79,title.y+8,1,14,tint(selected,grid,28));
        label(gain,x+span-78,title.y+1,78,28,selected,F::body,true);
        if(layers){
            box(left,title.y+14,14,2,accent);
            caption(L"EQ + preamp",left+20,title.y+6,82,fg);
            const bool overlay=a.show_phase||a.workspace_view.spectrum;
            const auto ink=a.show_phase?RGB(205,159,245):overlay?palette::spectrum:selected;
            box(x+span+15,title.y+14,14,2,ink);
            caption(a.show_phase?L"Fase":overlay?L"Espectro":L"Banda",x+span+35,title.y+6,70,ink);
        }
    }
    if(!c.bank_visible())return;
    const auto p=c.panel(),b=c.bank();
    // Frequencies select a band without moving a gain fader.
    box(b.x,b.y,b.w,b.h,panel);box(b.x,b.y,b.w,1,grid);
    if(b.w>=760&&c.lane(0,s.count).h>=60){
        const auto freq=c.frequency(0,s.count),value=c.value(0,s.count),slider=c.fader(0,s.count);
        label(a.workspace_view.frequencies?L"Hz":L"Nº",b.x,freq.y,42,freq.h,muted,F::caption,true);
        if(a.workspace_view.gain_labels){
            label(L"dB",b.x,value.y,42,value.h,muted,F::caption,true);
            if(c.graphic){
                label(L"+24",b.x,slider.y,42,18,muted,F::caption,true);
                label(L"0",b.x,slider.y+slider.h/2-9,42,18,fg,F::caption,true);
                label(L"−24",b.x,slider.y+slider.h-18,42,18,muted,F::caption,true);
            }
        }
    }
    for(unsigned i=0;i<s.count;++i){
        const auto lane=c.lane(i,s.count),v=c.value(i,s.count);
        const auto& band=s.bands[i];const auto ink=band_ink(a,i);
        if(lane.x>c.lane(0,s.count).x)box(lane.x-1,lane.y+6,1,lane.h-12,grid);
        if(i==a.selected){
            box(lane.x,lane.y,lane.w-1,lane.h,tint(ink,panel,11));
            box(lane.x,lane.y,lane.w-1,2,ink);
        }
        wchar_t value[32]{};
        if(!band.enabled)wcscpy_s(value,L"OFF");
        else if(a.workspace_view.gain_labels)swprintf_s(value,L"%+.1f",band.gain_db);
        if(value[0]&&v.w)label(value,v.x,v.y,v.w,v.h,i==a.selected?ink:muted,lane.w<53?F::caption:F::body,true);
        if(!c.graphic&&a.workspace_view.gain_labels){
            const int x=lane.x+lane.w/2;const int d=int((lane.w-10)*band.gain_db/48.);
            box(lane.x+5,lane.y+lane.h-6,lane.w-10,2,palette::outline);
            box(x-1,lane.y+lane.h-7,2,4,muted);
            if(d&&band.enabled)box(x+std::min(d,0),lane.y+lane.h-7,std::abs(d),4,ink);
        }
    }
    if(c.meters())box(p.x,b.y+b.h,p.w,c.metric_height(),palette::rail);
}
template<class Box,class Label>
void paint_console(const App& a,const ljeq::StudioLayout& layout,Box box,Label label){
    using F=studio_ui::Canvas;
    const auto c=layout.console();
    if(!c.enabled()){paint_eq_panel(a,layout,box,label);return;}
    const auto p=c.panel(),r=c.inspector(),f=c.footer(),g=c.gain();
    const auto& s=a.model.draft();const auto& chosen=s.bands[a.selected];
    const auto selected=band_ink(a,a.selected);
    const auto caption=[&](const wchar_t* text,int x,int y,int w,COLORREF ink){
        label(text,x,y,w,18,ink,F::caption,false);
    };
    const auto zone=ljeq::frequency_zone(chosen.hz);
    if(c.sidebar)box(0,0,c.rail(),c.height,palette::rail);
    box(c.rail(),0,c.width-c.rail(),c.content_top(),panel);
    if(c.inspector_visible()){box(r.x,r.y,r.w,r.h,panel);box(r.x-1,r.y,1,r.h,grid);}
    box(f.x,f.y,f.w,f.h,panel);
    box(c.rail(),0,1,c.height,grid);
    box(c.rail(),p.y-1,f.w,1,grid);box(f.x,f.y,f.w,1,grid);
    if(c.expanded_nav()){
        label(L"LJ-EQ",64,10,c.rail()-68,28,fg,F::value,false);
        caption(L"S T U D I O",65,37,c.rail()-69,accent);
        constexpr const wchar_t* sections[]={L"PROCESADO",L"ESCUCHA",L"SESIÓN"};
        for(unsigned i=0;i<3;++i){
            const auto heading=c.navigation_heading(i);
            caption(sections[i],heading.x,heading.y,heading.w,muted);
            box(heading.x+83,heading.y+9,heading.w-83,1,grid);
        }
    }else if(c.sidebar)for(unsigned index:{9u,5u}){
        box(17,c.navigation_item(index).y-8,c.rail()-34,1,grid);
    }
    label(layout.graphic?L"EQ gráfico":L"EQ paramétrico",c.header_origin()+18,7,178,30,fg,F::value,false);
    // Pin both effects to the top bar whenever there is room beside the profile.
    const int effects_x=c.header_origin()+208;
    if(c.profile().x-effects_x>=244){
        const unsigned values[]={a.tone?a.tone->knobs.bass:0u,a.tone?a.tone->knobs.fidelity:0u};
        for(int j=0;j<2;++j){
            const int x=effects_x+94*j;
            const auto ink=values[j]?(j?selected:accent):muted;
            caption(j?L"Fidelidad":L"Bass Boost",x,14,84,ink);
            box(x,40,80,4,grid);
            if(values[j])box(x,40,std::max(1,int(80*values[j]/100)),4,ink);
        }
    }
    wchar_t mode[64]{};
    box(c.header_origin()+20,44,6,6,s.bypass?palette::warning:accent);
    caption(response_mode(a,mode),c.header_origin()+33,38,162,s.bypass?palette::warning:muted);
    if(c.profile().x>c.header_origin()+274)caption(L"Perfil",c.profile().x-43,25,40,muted);
    paint_eq_panel(a,layout,box,label);
    const auto frame=[&](ljeq::ConsoleRect rect,HWND h){
        const bool focused=GetFocus()==h;
        const auto ink=focused&&a.invalid_field==h?palette::warning:focused?accent:palette::outline;
        // Keep native edits in place and outside the decorative edges.
        box(rect.x-1,rect.y-1,rect.w+2,1,ink);
        box(rect.x-1,rect.y,1,rect.h,ink);
        box(rect.x+rect.w,rect.y,1,rect.h,ink);
        box(rect.x-1,rect.y+rect.h,rect.w+2,focused?2:1,ink);
    };
    if(c.inspector_visible()){
        const auto filter=c.filter();
        wchar_t name[64]{};
        swprintf_s(name,L"%02u",a.selected+1);
        const auto head=c.band_heading();
        const bool tall=head.h>=70;
        const auto state_ink=s.bypass||!chosen.enabled?muted:a.solo?palette::warning:selected;
        const wchar_t* state=s.bypass?L"Bypass":!chosen.enabled?L"Inactiva":a.solo?L"Solo":L"Activa";
        const int band_size=tall?44:32;
        const int y=head.y+(head.h-band_size)/2;
        box(head.x,head.y,head.w,head.h-4,palette::rail);
        box(head.x+13,y-2,band_size,band_size,state_ink);
        label(name,head.x+13,y-2,band_size,band_size,bg,tall?F::value:F::body,true);
        const int x=head.x+band_size+23;
        const int right=head.x+head.w-11;
        wchar_t frequency[32]{},gain[32]{};
        frequency_label(frequency,chosen.hz);
        swprintf_s(gain,L"%+.1f dB",std::abs(chosen.gain_db)<.05?0.:chosen.gain_db);
        const int top=head.y+(tall?10:2);
        caption(ljeq::zone_names[zone],x,top,right-x-62,selected);
        label(state,right-61,top,61,18,state_ink,F::caption,true);
        const int h=tall?32:22;
        const auto size=tall&&head.w>=260?F::value:F::body;
        label(frequency,x,top+18,right-x-60,h,fg,size,false);
        label(gain,right-61,top+18,61,h,selected,F::caption,true);
        const HWND editors[]={a.hz,a.gain,chosen.kind==LJEQ_BELL?a.q:a.slope};
        for(unsigned i=0;i<3;++i){
            const auto row=c.parameter(i);
            if(i&&c.dial_row())box(row.x,row.y+6,1,row.h-70,grid);
            else if(i)box(row.x+4,row.y,row.w-8,1,grid);
            const auto scale=c.parameter_range(i);
            if(scale.w){
                const wchar_t* bounds=i==0?L"20 Hz – 20 kHz":i==1?L"−24 a +24 dB":
                    chosen.kind==LJEQ_BELL?L"0,25 a 10":L"0,1 a 1";
                caption(bounds,scale.x+1,scale.y,scale.w-1,muted);
            }
            frame(c.field(i),editors[i]);
        }
        const int gap=c.command(0).y-c.parameter(2).y-c.parameter(2).h;
        if(gap>50){
            box(filter.x,c.command(0).y-45,filter.w,1,grid);
            caption(L"Banda y canal",filter.x,c.command(0).y-30,filter.w,muted);
        }
        const auto detail=c.band_detail();
        if(detail.w){
            caption(L"Respuesta de la banda",detail.x,detail.y,190,fg);
            caption(L"Sin preamp",detail.x+detail.w-72,detail.y,72,muted);
            const int left=detail.x+12,top=detail.y+28,w=detail.w-24,h=detail.h-55;
            box(detail.x,top-4,detail.w,h+8,palette::inset);
            box(left,top+h/2,w,1,palette::steel);
            for(int k=1;k<=2;++k)box(left+k*w/3,top,1,h,grid);
            if(a.focus_valid){
                // The main graph already sampled this filter. Downsample it to
                // the inspector's physical columns, with a symmetric dB scale.
                double limit=3.;
                for(double db:a.focus_curve)limit=std::max(limit,std::abs(db));
                limit=3.*std::ceil(limit/3.);
                const int zero=top+h/2;
                int last=zero;
                for(int j=0;j<w;++j){
                    const auto index=(j*(a.focus_curve.size()-1)+(w-1)/2)/(w-1);
                    const int y=zero-int(std::lround(a.focus_curve[index]*(h/2-2)/limit));
                    if(y!=zero)box(left+j,std::min(y,zero),1,std::abs(zero-y),tint(selected,palette::inset,22));
                    if(!j)last=y;
                    box(left+j,std::min(last,y),1,std::abs(last-y)+2,selected);
                    last=y;
                }
                wchar_t scale[24]{};swprintf_s(scale,L"±%.0f dB",limit);
                label(scale,left+w/2-44,top+h+6,88,19,muted,F::caption,true);
            }else label(s.bypass?L"EQ omitido":L"Banda inactiva",left,top,w,h,muted,F::body,true);
            caption(L"20 Hz",detail.x,top+h+6,70,muted);
            caption(L"20 kHz",detail.x+detail.w-45,top+h+6,45,muted);
        }
        if(const auto tips=c.tips();tips.w){
            box(tips.x,tips.y,tips.w,1,grid);
            caption(L"Al arrastrar un punto",tips.x,tips.y+11,tips.w,fg);
            for(int row=0;row<2;++row){
                const int y=tips.y+37+row*27;
                box(tips.x,y,54,21,palette::raised);
                label(row?L"Ctrl":L"Vertical",tips.x,y,54,21,fg,F::caption,true);
                caption(row?L"Ajuste fino en Hz":L"Solo ganancia",tips.x+65,y+1,tips.w-65,muted);
            }
        }
    }
    const auto pre=c.preamp(),output=c.output(),route=c.route();
    const bool live=a.live.active();
    const int level=live?a.live.cable_level():-1;
    const bool silent=level==-2||level==0;
    const auto indicator=silent?palette::warning:live?accent:muted;
    // A speaker silhouette identifies the output independently of the device name.
    box(route.x+1,f.y+16,4,6,indicator);
    for(int i=0;i<5;++i)box(route.x+5+i,f.y+16-i,1,6+2*i,indicator);
    if(silent){
        for(int i=0;i<5;++i){
            box(route.x+12+i,f.y+17+i,1,1,indicator);
            box(route.x+12+i,f.y+21-i,1,1,indicator);
        }
    }else box(route.x+12,f.y+16,2,6,indicator);
    const int badge=level==-1?0:output.w>=325?98:62;
    if(badge){
        const int right=output.x+output.w-badge;
        wchar_t volume[32]{};
        if(level==-2)wcscpy_s(volume,L"Silencio");
        else swprintf_s(volume,badge>62?L"CABLE  %d%%":L"%d%%",level);
        box(right,output.y+2,badge,output.h-4,tint(indicator,panel,12));
        label(volume,right,output.y+2,badge,output.h-4,indicator,F::caption,true);
    }
    label(output_label(a),output.x+22,output.y,output.w-26-badge,output.h,
          silent?palette::warning:fg,output.w>=348?F::body:F::caption,false);

    if(c.meters()){
        const auto m=c.meter();
        box(m.x-12,m.y+4,1,m.h-8,grid);
        paint_console_meter(a,c,box,[&](const wchar_t* t,int x,int y,int w,int h,COLORREF ink){
            label(t,x,y,w,h,ink,F::caption,true);
        });
    }
    box(g.x-12,f.y+10,1,53,grid);
    const auto title=c.gain_title();
    const wchar_t* scope=a.domain==LJEQ_EQ_MS?(a.active?L"Preamp · Side":L"Preamp · Mid"):
        a.domain==LJEQ_EQ_LR?(a.active?L"Preamp · Derecho":L"Preamp · Izquierdo"):L"Preamp · Máster";
    label(scope,title.x,title.y,title.w,title.h,fg,title.w<175?F::caption:F::body,false);
    if(title.w>=235)caption(L"−24 a 0 dB",title.x+title.w-76,title.y+1,76,muted);
    frame(pre,a.preamp);caption(L"dB",pre.x+pre.w+5,pre.y+4,28,muted);
    box(f.x,f.y+71,f.w,1,grid);
    box(f.x,f.y+72,f.w,f.h-72,palette::rail);
    const auto usage=c.system_usage();
    if(usage.w){
        wchar_t bat[32]{},cpu[24]{},ram[24]{};
        const auto& u=a.system_usage;
        if(u.battery==-2)wcscpy_s(bat,L"Sin batería");
        else if(u.battery<0)wcscpy_s(bat,L"Bat —");
        else swprintf_s(bat,L"Bat %d%%%ls",u.battery,u.ac==1?L" AC":L"");
        if(u.cpu<0)wcscpy_s(cpu,L"CPU —");else swprintf_s(cpu,L"CPU %d%%",u.cpu);
        if(u.ram<0)wcscpy_s(ram,L"RAM —");else swprintf_s(ram,L"RAM %d%%",u.ram);
        // Small monochrome symbols, drawn with the same primitives on GDI
        // and Direct2D. No fonts, image resources or animated controls.
        const int x=usage.x,y=usage.y+5;
        box(x,y+1,14,9,muted);box(x+1,y+2,12,7,palette::rail);box(x+14,y+3,2,5,muted);
        if(u.battery>=0)box(x+2,y+3,10*u.battery/100,5,muted);
        const auto info=c.feedback(),margin=c.margin_readout();
        const bool has_ab=a.compare_slot.has_value();
        const int ab_width=has_ab?94:0;
        box(info.x-9,info.y+4,1,14,grid);
        if(has_ab){
            caption(a.editing_a?L"A  ·  En edición":L"B  ·  En edición",info.x,info.y+2,ab_width,accent);
        }
        const auto notice_ink=a.notice_warning?palette::warning:palette::light;
        const bool correcting=a.invalid_field&&a.invalid_field==GetFocus()&&a.allowed_range;
        const auto message=correcting?a.allowed_range:a.notice[0]?a.notice:graph_source(a);
        const auto ink=correcting?palette::warning:a.notice[0]?notice_ink:graph_source_color(a);
        caption(message,info.x+ab_width,info.y+2,info.w-ab_width,ink);
        box(margin.x-6,margin.y+4,1,14,grid);
        wchar_t headroom[48]{};
        const bool valid=a.curve_valid&&a.curve_readout.valid&&!s.bypass;
        if(valid)swprintf_s(headroom,L"Margen EQ  %+.1f dB",a.curve_readout.peak_db==0?0.:-a.curve_readout.peak_db);
        caption(valid?headroom:s.bypass?L"EQ en bypass":L"Margen EQ  —",margin.x+4,margin.y+2,margin.w-4,
                valid&&a.curve_readout.boost?palette::warning:muted);
        caption(bat,x+21,usage.y+2,88,muted);
        box(x+113,y,11,11,muted);box(x+115,y+2,7,7,palette::rail);
        for(int i=0;i<3;++i){box(x+111,y+2+3*i,2,1,muted);box(x+124,y+2+3*i,2,1,muted);}
        caption(cpu,x+132,usage.y+2,68,muted);
        box(x+205,y+2,15,8,muted);box(x+206,y+3,13,4,palette::rail);
        for(int i=0;i<4;++i)box(x+207+3*i,y+7,1,3,muted);
        caption(ram,x+227,usage.y+2,83,muted);
    }
}
void metric_value(wchar_t (&buf)[32],bool valid,double value){
    if(!valid||std::isnan(value)||value==INFINITY)wcscpy_s(buf,L"—");
    else if(!std::isfinite(value))wcscpy_s(buf,L"−∞");
    else swprintf_s(buf,L"%.1f",value);
}
template<class Box,class Label>
void paint_metrics(const App& a,const ljeq::StudioLayout& l,Box box,Label label){
    using F=studio_ui::Canvas;
    const auto& r=a.reading;
    const auto& m=r.meter.audio.audio;const auto& loud=r.analysis.loudness;
    const bool meters=r.running&&r.meter_status==LJEQ_OK&&m.frames>0;
    const bool lu=r.running&&r.analysis.loudness_status==LJEQ_OK;
    const auto peak=ljeq::analysis::channel_maximum(m.peak_l,m.peak_r,meters);
    const auto rms=ljeq::analysis::channel_maximum(m.rms_l,m.rms_r,meters);
    const auto flags=lu?ljeq::analysis::usable_loudness(loud):0u;
    const wchar_t* names[]={L"PICO dBFS",L"RMS dBFS",L"M LUFS",L"S LUFS",L"I LUFS",(flags&LJEQ_LOUD_R_60S)?L"LRA LU":L"LRA* LU"};
    const double values[]={peak.db,rms.db,loud.momentary,loud.short_term,loud.integrated,loud.range};
    const bool valid[]={peak.valid,rms.valid,bool(flags&LJEQ_LOUD_M_READY),bool(flags&LJEQ_LOUD_S_READY),
                        bool(flags&LJEQ_LOUD_I_READY),bool(flags&LJEQ_LOUD_R_READY)};
    for(unsigned i=0;i<6;++i){
        const auto cell=l.metric(i);
        const bool overload=i==0&&valid[i]&&values[i]>=0.;
        if(!a.workspace_view.meters){
            if(overload)label(L"SATURACIÓN",l.console().preamp().x-40,l.console().footer().y+7,130,20,palette::overload,F::caption,true);
            continue;
        }
        if(overload)box(cell.x,cell.y,cell.w,cell.h,RGB(58,32,32));
        if(i)box(cell.x,cell.y+7,1,cell.h-14,grid);
        if(valid[i]&&i<2&&std::isfinite(values[i])){
            const auto amount=std::clamp((values[i]+60.)/60.,0.,1.);
            const int width=int((cell.w-24)*amount);
            box(cell.x+12,cell.y+cell.h-3,cell.w-24,2,grid);
            if(width)box(cell.x+12,cell.y+cell.h-3,width,2,overload?palette::overload:i?palette::spectrum:accent);
        }
        wchar_t val[32]{};metric_value(val,valid[i],values[i]);
        const auto ink=overload?palette::overload:valid[i]?fg:muted;
        if(l.graph_panel().w>=6*166){
            label(names[i],cell.x+6,cell.y,75,cell.h,muted,F::caption,true);
            label(val,cell.x+81,cell.y,cell.w-87,cell.h,ink,F::value,true);
        }else{
            label(names[i],cell.x,cell.y+1,cell.w,17,muted,F::caption,true);
            label(val,cell.x,cell.y+17,cell.w,24,ink,F::value,true);
        }
    }
}
// Only the explicit readout is clickable. The FFT never intercepts a
// drag on an EQ node, even if the two happen to overlap.
unsigned frozen_band(const App& a,const ljeq::StudioLayout& l){
    if(!a.frozen_spectrum||a.show_phase||!a.workspace_view.spectrum||a.dragging||
       a.solo||a.audio_probe||a.model.draft().bypass||l.compact()||l.probe_caption().w<232)
        return LJEQ_MAX_BANDS;
    return a.frozen_peak.nearest(a.model.draft());
}
unsigned frozen_band_at(HWND hwnd,const App& a,double x,double y){
    if(!a.frozen_spectrum)return LJEQ_MAX_BANDS;
    const auto l=studio(hwnd);
    const auto r=l.probe_caption();
    if(x<r.x||x>=r.x+r.w||y<r.y||y>=r.y+r.h)return LJEQ_MAX_BANDS;
    return frozen_band(a,l);
}
// Use the legend row for the readout so it cannot obscure a nearby node,
// the response peak or a clipping warning. The marker is behind the handles.
template<class Box,class Label>
bool paint_curve_probe(const App& a,const ljeq::StudioLayout& l,Box box,Label label){
    if(a.dragging||a.model.draft().bypass||!a.curve_valid)return false;
    const auto area=l.probe_caption();
    if(!a.curve_probe){
        const unsigned band=frozen_band(a,l);
        if(band>=LJEQ_MAX_BANDS)return false;
        const auto g=l.graph();
        const int x=int(std::lround(g.x(a.frozen_peak.hz)));
        const int y=int(std::lround(g.top-(g.bottom-g.top)*std::clamp(a.frozen_peak.db,-100.,0.)/100.));
        const auto ink=palette::spectrum;
        box(x,int(g.top),1,int(g.bottom-g.top),tint(ink,grid,58));
        box(x-3,y-3,7,7,ink);
        box(x-1,y-1,3,3,palette::inset);
        wchar_t value[96]{};
        swprintf_s(value,L"FFT  %.0f Hz   %.1f dBFS    →   Banda %02u",a.frozen_peak.hz,a.frozen_peak.db,band+1);
        box(area.x,area.y,area.w,area.h,tint(ink,panel,12));
        box(area.x,area.y,2,area.h,ink);
        label(value,area.x+3,area.y,area.w-4,area.h,fg,studio_ui::Canvas::caption,true);
        return true;
    }
    if(area.w<100)return false;
    const auto& probe=*a.curve_probe;
    const auto g=l.graph();
    const int x=int(std::lround(probe.x)),y=int(std::lround(probe.y));
    const auto ink=palette::light;
    box(x,int(g.top),1,int(g.bottom-g.top),tint(accent,grid,55));
    box(x-4,y-4,9,9,palette::inset);
    box(x-3,y-3,7,7,ink);
    box(x-1,y-1,3,3,palette::inset);
    const double db=std::abs(probe.db)<.05?0.:probe.db;
    wchar_t text[96]{},hz[32]{};
    if(area.w>=220){
        frequency_label(hz,probe.hz);
        const auto zone=area.w>=336?ljeq::zone_names[ljeq::frequency_zone(probe.hz)]:L"";
        swprintf_s(text,L"%ls%ls%ls   ·   EQ + preamp  %+.1f dB",zone,*zone?L"   ·   ":L"",hz,db);
    }else{
        if(probe.hz>=1000.)swprintf_s(hz,L"%.1fk",probe.hz/1000.);
        else swprintf_s(hz,L"%.0f Hz",probe.hz);
        swprintf_s(text,area.w>=150?L"%ls  ·  EQ %+.1f dB":L"%ls  %+.1f dB",hz,db);
    }
    box(area.x,area.y,area.w,area.h,palette::active);
    box(area.x,area.y,2,area.h,accent);
    label(text,area.x+3,area.y,area.w-4,area.h,ink,studio_ui::Canvas::caption,true);
    return true;
}
// The background follows the same logarithmic edges as the region ruler.
// Paint before the traces so the selection never hides a curve or handle.
template<class Box>
void paint_frequency_focus(const App& a,const ljeq::StudioLayout& l,Box box){
    if(!l.zone_ruler()||!a.workspace_view.frequencies||a.model.draft().bypass)return;
    const auto& b=a.model.draft().bands[a.selected];
    const auto g=l.graph();
    const auto cell=l.zone_cell(ljeq::frequency_zone(b.hz));
    const auto ink=band_ink(a,a.selected);
    box(cell.x,int(g.top),cell.w,int(g.bottom-g.top),tint(ink,palette::inset,5));
    const auto x=std::clamp(int(std::lround(g.x(b.hz))),int(g.left)+4,int(g.right)-4);
    box(x-4,int(g.top),8,2,ink);
    box(x-2,int(g.top)+2,4,2,ink);
    box(x-4,int(g.bottom)-2,8,2,ink);
}
void paint_content(HWND hwnd,App& a,HDC dc){
    const auto l=studio(hwnd);RECT r{0,0,l.width,l.height};FillRect(dc,&r,a.background);
    auto oldfont=SelectObject(dc,a.title?a.title:GetStockObject(DEFAULT_GUI_FONT));
    const auto box=[&](int x,int y,int w,int h,COLORREF ink){fill_rect(dc,{x,y,x+w,y+h},ink);};
    const auto label=[&](const wchar_t* t,int x,int y,int w,int h,COLORREF ink,studio_ui::Canvas::Text style,bool center){
        const auto font=style==studio_ui::Canvas::title?a.title:style==studio_ui::Canvas::value?a.value:style==studio_ui::Canvas::caption?a.caption_font:a.body;
        auto previous=font?SelectObject(dc,font):nullptr;
        RECT rect{x,y,x+w,y+h};SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);
        DrawTextW(dc,t,-1,&rect,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX|(center?DT_CENTER:DT_LEFT));
        if(previous)SelectObject(dc,previous);
    };
    const bool curve_ready=l.curve_visible()&&ensure_curve(hwnd,a,l);
    paint_console(a,l,box,label);
    if(!l.compact())paint_metrics(a,l,box,label);
    SelectObject(dc,a.caption_font?a.caption_font:GetStockObject(DEFAULT_GUI_FONT));
    const auto g=l.graph();
    const int left=static_cast<int>(g.left),right=static_cast<int>(g.right),top=static_cast<int>(g.top),bottom=static_cast<int>(g.bottom);
    bool probing=false;
    if(right>left&&bottom>top){
        RECT graph{left,top,right,bottom};fill_rect(dc,graph,l.minimal()?bg:palette::inset);
        paint_frequency_focus(a,l,box);
        const auto px=[&](double hz){return static_cast<int>(std::lround(g.x(hz)));};
        const auto py=[&](double db){return static_cast<int>(std::lround(g.y(db)));};
        if(!l.minimal())for(int db=-36;db<=36;db+=6){const int y=py(db);line(dc,left,y,right,y,db?grid:muted);if(a.workspace_view.gain_labels&&(!l.sparse_graph_labels()||db%12==0)){wchar_t label[24]{};swprintf_s(label,db?L"%+d":L"%d",db);text(dc,left-37,y-7,label,muted);}}
        if(!l.minimal())for(double hz:{20.,50.,100.,200.,500.,1000.,2000.,5000.,10000.,20000.}){
            const int x=px(hz);line(dc,x,top,x,bottom,grid);if(a.workspace_view.frequencies){wchar_t label[24]{};if(hz>=1000)swprintf_s(label,L"%.0fk",hz/1000);else swprintf_s(label,L"%.0f",hz);text(dc,x-8,bottom+5,label,muted);}
        }
        if(curve_ready){
            const auto curve=std::span(a.cached_curve).first(a.curve_count);
            auto points=std::span(a.gdi_path).first(curve.size());
            for(unsigned i=0;i<points.size();++i)points[i]={left+static_cast<LONG>((right-left)*double(i)/(points.size()-1)),py(curve[i])};
            const int clip=SaveDC(dc);
            if(clip){IntersectClipRect(dc,left,top,right+1,bottom+1);
                auto area=std::span(a.gdi_path).first(points.size()+2);
                area[points.size()]={right,py(0)};area[points.size()+1]={left,py(0)};
                auto shade=l.minimal()?nullptr:CreateSolidBrush(tint(a.uniform_bands?accent:muted,palette::inset,18));
                if(shade){auto ob=SelectObject(dc,shade),op=SelectObject(dc,GetStockObject(NULL_PEN));Polygon(dc,area.data(),static_cast<int>(area.size()));SelectObject(dc,op);SelectObject(dc,ob);DeleteObject(shade);}
                std::array<POINT,spectrum_points> spectrum{};
                if(!l.minimal()&&spectrum_projection(a,[&](unsigned k,double hz,double level){
                    spectrum[k]={px(hz),bottom-static_cast<LONG>(std::lround(level*(bottom-top)))};
                })){
                    if(a.peak_hold&&a.peaks.ready()){
                        auto trace=spectrum;
                        for(unsigned i=0;i<trace.size();++i)
                            trace[i].y=bottom-static_cast<LONG>(std::lround(a.peaks.level(i)*(bottom-top)));
                        auto peak_pen=CreatePen(PS_SOLID,1,palette::warning);
                        if(peak_pen){auto prev=SelectObject(dc,peak_pen);Polyline(dc,trace.data(),static_cast<int>(trace.size()));SelectObject(dc,prev);DeleteObject(peak_pen);}
                    }
                    auto pen=CreatePen(PS_SOLID,1,palette::spectrum);
                    if(pen){auto previous=SelectObject(dc,pen);Polyline(dc,spectrum.data(),static_cast<int>(spectrum.size()));SelectObject(dc,previous);DeleteObject(pen);}
                }
                if(!l.minimal()&&a.focus_valid){
                    std::array<POINT,321> isolated{};
                    for(unsigned i=0;i<isolated.size();++i)
                        isolated[i]={left+LONG((right-left)*i/(isolated.size()-1)),py(a.focus_curve[i])};
                    if(auto pen=CreatePen(PS_SOLID,1,band_ink(a,a.selected))){
                        auto previous=SelectObject(dc,pen);Polyline(dc,isolated.data(),static_cast<int>(isolated.size()));
                        SelectObject(dc,previous);DeleteObject(pen);
                    }
                }
                if(!l.minimal()&&a.workspace_view.reference_overlay&&a.compare_slot&&a.reference_valid){
                    std::array<POINT,1025> ref{};
                    for(unsigned i=0;i<ref.size();++i)
                        ref[i]={left+LONG((right-left)*i/(ref.size()-1)),py(a.reference_curve[i])};
                    if(auto pen=CreatePen(PS_DASH,1,palette::reference)){
                        auto old=SelectObject(dc,pen);const auto mode=SetBkMode(dc,TRANSPARENT);
                        Polyline(dc,ref.data(),int(ref.size()));SetBkMode(dc,mode);
                        SelectObject(dc,old);DeleteObject(pen);
                    }
                }
                response_color_runs(g,a.model.draft(),static_cast<unsigned>(points.size()),[&](unsigned first,unsigned last,COLORREF color){
                    auto pen=CreatePen(PS_SOLID,2,color);
                    if(pen){auto old=SelectObject(dc,pen);Polyline(dc,points.data()+first,static_cast<int>(last-first+1));SelectObject(dc,old);DeleteObject(pen);}
                },a.uniform_bands);
                if(!l.minimal()&&a.show_phase){
                    const auto yp=[&](double v){return top+static_cast<int>(std::lround((180.-v)/360.*(bottom-top)));};
                    // Reutilizar el trazado y una sola pluma GDI por cuadro.
                    if(auto pen=CreatePen(PS_SOLID,1,RGB(205,159,245))){
                        const auto old=SelectObject(dc,pen);
                        unsigned first=0;
                        for(unsigned i=0;i<a.curve_count;++i){
                            points[i].y=yp(a.cached_phase[i]);
                            if(i&&std::abs(a.cached_phase[i]-a.cached_phase[i-1])>180){
                                if(i-first>1)Polyline(dc,points.data()+first,static_cast<int>(i-first));
                                first=i;
                            }
                        }
                        if(a.curve_count-first>1)Polyline(dc,points.data()+first,static_cast<int>(a.curve_count-first));
                        SelectObject(dc,old);DeleteObject(pen);
                    }
                }
                RestoreDC(dc,clip);
            }
            const auto& s=a.model.draft();const auto& b=s.bands[a.selected];
            if(!l.minimal())line(dc,px(b.hz),top,px(b.hz),bottom,tint(band_ink(a,a.selected),grid,46));
            probing=paint_curve_probe(a,l,box,label);
            for(unsigned i=0;i<s.count;++i)if(i!=a.selected)node(dc,g,s.bands[i],i,false,a.uniform_bands,!a.dragging&&i==a.hovered_band);
            node(dc,g,b,a.selected,true,a.uniform_bands);
            const auto preview=a.dragging?a.selected:a.hovered_band;
            if(preview<s.count){
                const auto& readout=s.bands[preview];
                const auto tag=l.band_readout(readout.hz,readout.gain_db);
                if(tag.w){
                    wchar_t value[96]{};band_readout_label(value,a,readout,l.minimal());
                    surface(dc,tag,panel,band_ink(a,preview));
                    RECT bounds{tag.x,tag.y,tag.x+tag.w,tag.y+tag.h};
                    const auto font_before=SelectObject(dc,a.caption_font?a.caption_font:GetStockObject(DEFAULT_GUI_FONT));
                    SetTextColor(dc,fg);SetBkMode(dc,TRANSPARENT);
                    DrawTextW(dc,value,-1,&bounds,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
                    SelectObject(dc,font_before);
                }
            }
        }
        if(l.minimal()){SelectObject(dc,oldfont);return;}
        {
            wchar_t summary[96]{};
            const auto color=response_summary(a,summary);
            SelectObject(dc,a.caption_font?a.caption_font:GetStockObject(DEFAULT_GUI_FONT));
            const int split=right-l.summary_width();
            RECT legend{left,bottom+21,split-6,bottom+39},readout{split,bottom+21,right,bottom+39};
            SetBkMode(dc,TRANSPARENT);
            SetTextColor(dc,a.frozen_spectrum&&!a.show_phase?accent:muted);
            if(!probing)DrawTextW(dc,graph_legend(a,l.short_units()),-1,&legend,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
            SetTextColor(dc,color);
            DrawTextW(dc,summary,-1,&readout,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        }
        if(a.show_phase){
            text(dc,right+3,top-7,L"+180°",RGB(205,159,245));text(dc,right+3,(top+bottom)/2-7,L"0°",RGB(205,159,245));text(dc,right+3,bottom-7,L"-180°",RGB(205,159,245));
        }else if(a.workspace_view.spectrum&&(a.frozen_spectrum||a.spectrum_display)){
            const COLORREF fft_color=palette::spectrum;
            text(dc,right+3,top-7,L"0",fft_color);
            text(dc,right+3,(top+bottom)/2-7,L"-50",fft_color);
            text(dc,right+3,bottom-7,L"-100",fft_color);
        }
    }
    SelectObject(dc,oldfont);
}
void paint_vector(HWND hwnd,App& a,studio_ui::Canvas& c){
    using F=studio_ui::Canvas;
    const auto l=studio(hwnd);c.clear(bg);
    const auto box=[&](int x,int y,int w,int h,COLORREF ink){c.box(x,y,w,h,ink);};
    const auto label=[&](const wchar_t* t,int x,int y,int w,int h,COLORREF ink,F::Text style,bool center){
        if(style==F::value&&center)c.instrument_number(t,x,y,w,h,ink);
        else c.label(t,x,y,w,h,ink,style,center);
    };
    const bool curve_ready=l.curve_visible()&&ensure_curve(hwnd,a,l);
    paint_console(a,l,box,label);
    if(!l.compact())paint_metrics(a,l,box,label);
    const auto g=l.graph();if(!g.valid())return;
    const float left=static_cast<float>(g.left),right=static_cast<float>(g.right),top=static_cast<float>(g.top),bottom=static_cast<float>(g.bottom);
    bool probing=false;
    if(!l.minimal())c.box(left,top,right-left,bottom-top,palette::inset);
    paint_frequency_focus(a,l,box);
    const auto px=[&](double hz){return static_cast<float>(g.x(hz));};
    const auto py=[&](double db){return static_cast<float>(g.y(db));};
    if(!l.minimal())for(int db=-36;db<=36;db+=6){
        const float yy=py(db);c.line(left,yy,right,yy,db?tint(grid,bg,db%12?40:66):palette::steel,db?.75f:1.1f);
        if(a.workspace_view.gain_labels&&(!l.sparse_graph_labels()||db%12==0)){
            wchar_t label[24]{};swprintf_s(label,db?L"%+d":L"%d",db);c.label(label,left-42,yy-10,37,20,muted,F::caption,true);
        }
    }
    if(!l.minimal())for(double hz:{20.,50.,100.,200.,500.,1000.,2000.,5000.,10000.,20000.}){
        const float xx=px(hz);c.line(xx,top,xx,bottom,tint(grid,bg,hz==100.||hz==1000.||hz==10000.?72:45),.8f);
        if(a.workspace_view.frequencies){wchar_t label[24]{};if(hz>=1000)swprintf_s(label,L"%.0fk",hz/1000);else swprintf_s(label,L"%.0f",hz);
        c.label(label,xx-23,bottom+2,46,20,muted,F::caption,true);}
    }
    if(curve_ready){
        const auto curve=std::span(a.cached_curve).first(a.curve_count);
        auto points=std::span(a.vector_path).first(curve.size()+2);
        for(unsigned i=0;i<curve.size();++i)points[i]=D2D1::Point2F(left+(right-left)*i/static_cast<float>(curve.size()-1),py(curve[i]));
        points[curve.size()]=D2D1::Point2F(right,py(0));points[curve.size()+1]=D2D1::Point2F(left,py(0));
        c.push_clip(left,top,right-left,bottom-top);
        std::array<D2D1_POINT_2F,spectrum_points> spectrum{};
        if(!l.minimal()&&spectrum_projection(a,[&](unsigned k,double hz,double level){
            spectrum[k]=D2D1::Point2F(px(hz),bottom-static_cast<float>(level)*(bottom-top));
        })){
            std::array<D2D1_POINT_2F,spectrum_points+2> area{};
            std::copy(spectrum.begin(),spectrum.end(),area.begin());
            area[spectrum_points]=D2D1::Point2F(right,bottom);
            area[spectrum_points+1]=D2D1::Point2F(left,bottom);
            c.path(area,palette::spectrum,true,1.f,.38f,top,bottom);
            if(a.peak_hold&&a.peaks.ready()){
                auto trace=spectrum;
                for(unsigned i=0;i<trace.size();++i)
                    trace[i].y=bottom-static_cast<float>(a.peaks.level(i))*(bottom-top);
                c.path(trace,palette::warning,false,1.f,.85f);
            }
            c.path(spectrum,palette::spectrum,false,1.25f,.85f);
        }
        if(!l.minimal()&&a.focus_valid){
            std::array<D2D1_POINT_2F,323> isolated{};
            const auto n=a.focus_curve.size();
            for(unsigned i=0;i<n;++i)isolated[i]=D2D1::Point2F(left+(right-left)*i/(n-1),py(a.focus_curve[i]));
            isolated[n]={right,py(0)};isolated[n+1]={left,py(0)};
            const auto color=band_ink(a,a.selected);
            c.path(isolated,color,true,1.f,.18f);
            c.path(std::span<const D2D1_POINT_2F>(isolated.data(),n),color,false,1.5f,.8f);
        }
        if(!l.minimal()&&a.workspace_view.reference_overlay&&a.compare_slot&&a.reference_valid){
            std::array<D2D1_POINT_2F,1025> ref{};
            for(unsigned i=0;i<ref.size();++i)
                ref[i]={left+(right-left)*i/(ref.size()-1),py(a.reference_curve[i])};
            c.path(ref,palette::reference,false,1.6f,.92f);
        }
        if(!l.minimal())c.path(points,a.uniform_bands?accent:muted,true,1.f,.22f);
        const auto& s=a.model.draft();
        response_color_runs(g,s,static_cast<unsigned>(curve.size()),[&](unsigned first,unsigned last,COLORREF color){
            c.menu_path(std::span<const D2D1_POINT_2F>(points.data()+first,last-first+1),color,2.5f);
        },a.uniform_bands);
        if(!l.minimal()&&a.show_phase){
            const auto yp=[&](double v){return top+static_cast<float>((180.-v)/360.)*(bottom-top);};
            auto phase=points.first(curve.size());
            unsigned first=0;
            for(unsigned i=0;i<phase.size();++i){
                phase[i].y=yp(a.cached_phase[i]);
                if(i&&std::abs(a.cached_phase[i]-a.cached_phase[i-1])>180){
                    if(i-first>1)c.path(std::span<const D2D1_POINT_2F>(phase.data()+first,i-first),RGB(205,159,245),false,1.6f);
                    first=i;
                }
            }
            if(phase.size()-first>1)c.path(std::span<const D2D1_POINT_2F>(phase.data()+first,phase.size()-first),RGB(205,159,245),false,1.6f);
        }
        if(!l.minimal())c.line(px(s.bands[a.selected].hz),top,px(s.bands[a.selected].hz),bottom,tint(band_ink(a,a.selected),grid,46),1.f);
        c.pop_clip();
        probing=paint_curve_probe(a,l,box,label);
        const auto draw_node=[&](unsigned i){
            const auto& b=s.bands[i];const bool selected=i==a.selected;
            const float xx=px(b.hz),yy=py(b.gain_db),radius=selected?7.5f:5.f;const auto edge=band_ink(a,i);
            if(selected){
                c.circle(xx,yy,radius+5,tint(edge,panel,11),tint(edge,panel,58),1.f);
                if(!l.minimal()){
                    c.line(xx-4,yy-16,xx+4,yy-16,edge,1.5f);
                    c.line(xx-4,yy+16,xx+4,yy+16,edge,1.5f);
                }
            }
            else if(!a.dragging&&i==a.hovered_band)c.circle(xx,yy,radius+3,tint(edge,panel,12),tint(edge,panel,55),1.f);
            c.circle(xx,yy,radius,selected?edge:palette::inset,edge,selected?2.f:1.8f);
            if(selected&&b.enabled)c.circle(xx,yy,2.f,bg,bg,1.f);
        };
        for(unsigned i=0;i<s.count;++i)if(i!=a.selected)draw_node(i);
        draw_node(a.selected);
        const auto preview=a.dragging?a.selected:a.hovered_band;
        if(preview<s.count){
            const auto& b=s.bands[preview];
            const auto tag=l.band_readout(b.hz,b.gain_db);
            if(tag.w){
                wchar_t value[96]{};band_readout_label(value,a,b,l.minimal());
                c.surface(tag.x,tag.y,tag.w,tag.h,palette::raised,band_ink(a,preview),7.f);
                c.label(value,tag.x,tag.y,tag.w,tag.h,fg,F::caption,true);
            }
        }
    }
    if(l.minimal())return;
    wchar_t summary[96]{};
    const auto color=response_summary(a,summary);
    const int summary_width=l.summary_width();
    if(!probing)c.label(graph_legend(a,l.short_units()),left,bottom+23,right-left-summary_width-6,18,a.frozen_spectrum&&!a.show_phase?accent:muted,F::caption);
    c.menu_text(summary,static_cast<UINT32>(std::wcslen(summary)),right-summary_width,bottom+21,summary_width,18,color,true);
    if(a.show_phase){
        c.label(L"+180°",right+3,top-9,40,18,RGB(205,159,245),F::caption);
        c.label(L"0°",right+3,(top+bottom)/2-9,40,18,RGB(205,159,245),F::caption);
        c.label(L"-180°",right+3,bottom-9,40,18,RGB(205,159,245),F::caption);
    }else if(a.workspace_view.spectrum&&(a.frozen_spectrum||a.spectrum_display)){
        c.label(L"0",right+3,top-9,37,18,palette::spectrum,F::caption);
        c.label(L"-50",right+3,(top+bottom)/2-9,37,18,palette::spectrum,F::caption);
        c.label(L"-100",right+3,bottom-9,37,18,palette::spectrum,F::caption);
    }
}
// GDI fallback uses logical coordinates mapped directly onto physical pixels.
void logical_dc(HDC dc,unsigned dpi_value){
    SetMapMode(dc,MM_ANISOTROPIC);SetWindowExtEx(dc,96,96,nullptr);
    const int d=static_cast<int>(dpi_value?dpi_value:96);SetViewportExtEx(dc,d,d,nullptr);
}
void paint(HWND hwnd,App& a){
    // A synchronous resize can request another frame before EndPaint.
    // Finish the active canvas before touching its bitmap or geometry again.
    if(a.painting){a.paint_again=true;ValidateRect(hwnd,nullptr);return;}
    a.painting=true;
    PAINTSTRUCT ps{};auto dc=BeginPaint(hwnd,&ps);const auto l=studio(hwnd);
    if(dc&&!IsRectEmpty(&ps.rcPaint)&&l.width>0&&l.height>0){
        RECT physical{};GetClientRect(hwnd,&physical);
        // Render into an unclipped offscreen surface; only the final GDI copy
        // reaches the parent paint DC, respecting WS_CLIPCHILDREN and update region.
        a.vector_rendered=false;
        auto mem=a.main_buffer.acquire_window(dc,physical.right,physical.bottom,a.resizing);
        const auto scale=dpi(hwnd).dpi;
        const auto fallback=[&](HDC target){
            // Fill physical bounds first, including any fractional-DPI strip
            // outside the rounded logical client size.
            FillRect(target,&physical,a.background);
            const int saved=SaveDC(target);
            if(!saved)return false;
            logical_dc(target,scale);paint_content(hwnd,a,target);RestoreDC(target,saved);
            return true;
        };
        bool presented=false;
        if(mem){
            // paint_vector clears the entire target. Avoid a redundant full
            // bitmap fill on every animation, meter tick and border movement.
            if(a.main_canvas.begin(mem,a.main_buffer.bounds(),scale)){
                paint_vector(hwnd,a,a.main_canvas);a.vector_rendered=a.main_canvas.end();
            }
            if(a.vector_rendered||fallback(mem)){
                const auto& r=ps.rcPaint;
                presented=BitBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,mem,r.left,r.top,SRCCOPY)!=FALSE;
            }
        }
        if(!presented){
            a.vector_rendered=false;
            fallback(dc);
        }
    }
    EndPaint(hwnd,&ps);
    a.painting=false;
    if(a.paint_again){a.paint_again=false;InvalidateRect(hwnd,nullptr,FALSE);}
}
void choose_listening_scene(HWND hwnd,App& a,unsigned offset){
    const auto reject=[&](const wchar_t* reason){
        set_combo_if_changed(a.preset,a.active_preset);
        notify_editor(hwnd,a,reason,true);
    };
    if(offset>=scene_count)return;
    if(a.native_lab||a.session.running()||a.solo||a.audio_probe||
       (a.live.active()?!a.live.supports_split():a.monitor.running()&&a.output_channels!=2)){
        reject(L"Las escenas requieren una salida estéreo sin pruebas activas");return;
    }
    const auto scene=offset/scene_steps,level=offset%scene_steps;
    const auto source=advanced(a);
    if(source.first.bypass||(source.domain&&source.second.bypass)){
        reject(L"Activa el EQ antes de aplicar una escena");return;
    }
    if(source.dynamic_enabled()){
        reject(L"Desactiva la EQ dinámica para usar escenas");return;
    }
    ljeq::AdvancedProfile next{};
    if(!ljeq::listening_scene(source,a.live_rate,scene,level,next)){
        reject(L"Usa EQ enlazado o M/S con balance centrado y amplitud al 100 %");return;
    }
    const auto before=snapshot(a);
    const EditSnapshot target{next.active?next.second:next.first,next.active?next.second_selected:next.first_selected,
        next.active?next.first:next.second,next.active?next.first_selected:next.second_selected,next.domain,next.active,next.dynamic};
    if(!restore(a,target)){reject(L"Escena incompatible con el formato actual");return;}
    a.history.record(before);a.active_preset=first_scene+offset;a.saved_name.clear();
    refresh(hwnd,a);
    wchar_t message[128]{};
    swprintf_s(message,L"%ls · %ls · M/S · Preamp %+.1f dB",ljeq::listening_scenes[scene].name,
               ljeq::scene_levels[level],next.first.preamp_db);
    SetWindowTextW(a.status,message);notify_editor(hwnd,a,message);
}
bool commit_band_edit(HWND hwnd,App& a,const ljeq_settings_v1& settings,bool record,HWND typing=nullptr){
    const auto before=snapshot(a);
    if(!a.model.edit(settings))return false;
    if(record)a.history.record(before);
    a.active_preset=0;
    a.saved_name.clear();
    refresh(hwnd,a,typing);
    return true;
}
void edit_field(HWND hwnd,App& a,HWND field){
    auto settings=a.model.draft();
    auto& band=settings.bands[a.selected];
    double* target=nullptr;
    const wchar_t* range=nullptr;
    if(field==a.hz){target=&band.hz;range=L"20 a 20 000 Hz";}
    else if(field==a.gain){target=&band.gain_db;range=L"−24 a +24 dB";}
    else if(field==a.q){target=&band.q;range=L"Q de 0,25 a 10";}
    else if(field==a.slope){target=&band.slope;range=L"De 0,1 a 1";}
    else if(field==a.preamp){target=&settings.preamp_db;range=L"−24 a 0 dB";}
    else return;
    double value=0;
    if(number(field,value)){
        if(value==*target){
            if(a.invalid_field){
                a.invalid_field=nullptr;a.allowed_range=nullptr;InvalidateRect(hwnd,nullptr,FALSE);
            }
            set_text_if_changed(a.edit_hint,edit_hint(a));return;
        }
        *target=value;
        if(field!=a.preamp)band.enabled=1;
        if(commit_band_edit(hwnd,a,settings,a.typing_group!=field,field))return;
    }
    // Keep incomplete/out-of-range text editable; the DSP keeps the last valid value.
    if(a.invalid_field!=field){
        a.invalid_field=field;a.allowed_range=range;
        InvalidateRect(hwnd,nullptr,FALSE);
    }
    set_text_if_changed(a.edit_hint,range);
}
unsigned hit_band(HWND hwnd,const App& a,double x,double y){
    const auto g=geometry(hwnd);const auto& s=a.model.draft();
    return ljeq::nearest_band(g,s.bands,s.count,a.selected,x,y,13.);
}
void begin_drag(HWND hwnd,App& a,double x,double y,WPARAM modifiers){
    const auto g=geometry(hwnd);if(!g.valid())return;
    const auto& s=a.model.draft();const unsigned hit=hit_band(hwnd,a,x,y);
    if(hit==s.count)return;
    SetFocus(hwnd);a.clear_graph_hover();
    a.selected=hit;
    if(a.solo){a.system_dirty=true;submit_system_profile(a,true);}
    fields(a);
    const bool frequency=(modifiers&MK_CONTROL)&&!(modifiers&MK_SHIFT);
    a.graph_drag=ljeq::GraphDrag::begin(g,s,hit,x,y,frequency);
    SetCapture(hwnd);a.dragging=GetCapture()==hwnd;a.drag_recorded=false;a.next_drag_visual={};a.next_drag_meter=0;
    if(a.dragging)SetCursor(LoadCursorW(nullptr,frequency?IDC_SIZEWE:IDC_SIZENS));
    InvalidateRect(hwnd,nullptr,FALSE);
    SetWindowTextW(a.status,frequency?L"Ajuste de frecuencia · Hasta un semitono por arrastre":
        L"Solo ganancia · Ctrl al iniciar para ajustar la frecuencia");
}
void finish_graph_drag(HWND hwnd,App& a){
    if(!a.dragging)return;
    a.dragging=false;
    if(GetCapture()==hwnd)ReleaseCapture();
    // The final pointer position is already in the model. Promote the
    // external write or retry a pending native edit without duplicating CAPX.
    if(a.drag_recorded)submit_system_profile(a,true);
    InvalidateRect(hwnd,nullptr,FALSE);
}
void reset_node(HWND hwnd,App& a,double x,double y){
    const unsigned hit=hit_band(hwnd,a,x,y);
    auto s=a.model.draft();if(hit>=s.count)return;
    SetFocus(hwnd);a.selected=hit;if(a.solo){a.system_dirty=true;submit_system_profile(a,true);}
    if(s.bands[hit].gain_db!=0){s.bands[hit].gain_db=0;commit_band_edit(hwnd,a,s,true);}
    fields(a);
    InvalidateRect(hwnd,nullptr,FALSE);
    set_text_if_changed(a.status,L"Ganancia de la banda restablecida a 0 dB");
}
bool graph_key(HWND hwnd,App& a,WPARAM key){
    if(a.dragging)return false;
    if(key==VK_PRIOR||key==VK_NEXT){
        const auto count=a.model.draft().count;
        if(!count)return false;
        a.selected=(a.selected+count+(key==VK_NEXT?1:count-1))%count;
        if(a.solo){a.system_dirty=true;submit_system_profile(a,true);}
        fields(a);InvalidateRect(hwnd,nullptr,FALSE);return true;
    }
    auto s=a.model.draft();auto& b=s.bands[a.selected];const bool fine=(GetKeyState(VK_SHIFT)&0x8000)!=0;
    if(key==VK_UP||key==VK_DOWN)b.gain_db=std::clamp(b.gain_db+(key==VK_UP?1.:-1.)*(fine?.1:1.),-LJEQ_MAX_BAND_GAIN_DB,LJEQ_MAX_BAND_GAIN_DB);
    else if(key==VK_LEFT||key==VK_RIGHT){
        const auto range=ljeq::graph_frequency_range(geometry(hwnd),s,a.selected);
        b.hz=range.limit(b.hz*std::exp2((key==VK_RIGHT?1.:-1.)/(fine?120.:12.)));
    }
    else return false;
    const auto& old=a.model.draft().bands[a.selected];
    if(b.hz!=old.hz||b.gain_db!=old.gain_db){b.enabled=1;commit_band_edit(hwnd,a,s,true);}
    return true;
}
// WM_TIMER and WM_PAINT have low queue priority and can be delayed by a
// sustained stream of mouse messages. Pull only the already published audio
// snapshot at a bounded cadence; never run FFT, route discovery or restart
// the audio stream from a mouse handler.
bool drag_frame_due(App& a){
    const auto now=std::chrono::steady_clock::now();
    if(now<a.next_drag_visual)return false;
    a.next_drag_visual=now+std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double,std::milli>(ljeq::display_paint_interval_ms(a.display_hz)));
    return true;
}
void drag_visual_tick(HWND hwnd,App& a){
    const auto meter_now=GetTickCount64();
    if(meter_now>=a.next_drag_meter){
        a.next_drag_meter=meter_now+50;
        if(a.live.active())publish_reading(a,a.live.read());
        else if(a.monitor.running()&&!a.session.running()){
            const auto current=a.monitor.read();
            // Do not show old-device samples against a different endpoint curve.
            publish_reading(a,current.status==S_OK&&current.id==a.output_id&&current.rate==a.live_rate&&current.channels==a.output_channels?
                current.audio:ljeq::StudioSession::Reading{});
        }
    }
    if(!drag_frame_due(a))return;
    InvalidateRect(hwnd,nullptr,FALSE);
    UpdateWindow(hwnd);
}
// The first accepted edit already recorded undo, selected the custom
// preset and refreshed the controls. Subsequent samples publish immediately.
// Only mirror the fields that changed, never write back to the captured thumb.
enum class MovingControl { node, dial, fader, preamp };
bool continue_gesture(HWND hwnd,App& a,const ljeq_settings_v1& settings,MovingControl source){
    const auto index=a.selected;
    const auto before=a.model.draft().bands[index];
    if(!a.model.edit(settings))return false;
    publish_editor_change(a,nullptr);
    const auto& b=settings.bands[index];
    a.syncing_fields=true;
    const auto mirror_dial=[&](unsigned i,double value){
        const auto h=a.precision_dials[i];
        if(!h||source==MovingControl::dial)return;
        const auto tick=ljeq::dial_ticks-ljeq::dial_position(precision_kind(i,b),value);
        SendMessageW(h,TBM_SETPOS,FALSE,tick);InvalidateRect(h,nullptr,FALSE);
    };
    if(source==MovingControl::preamp)set_number(a.preamp,settings.preamp_db);
    if(before.hz!=b.hz){
        set_number(a.hz,b.hz);mirror_dial(0,b.hz);
        sync_frequency_label(a,index,studio(hwnd).console());
    }
    if(before.gain_db!=b.gain_db){
        set_number(a.gain,b.gain_db);mirror_dial(1,b.gain_db);
        if(const auto slider=a.band_faders[index];slider&&source!=MovingControl::fader){
            const auto tick=static_cast<int>(std::lround((24.-b.gain_db)*10.));
            SendMessageW(slider,TBM_SETPOS,FALSE,tick);
            if(IsWindowVisible(slider))InvalidateRect(slider,nullptr,FALSE);
        }
    }
    if(before.q!=b.q)set_number(a.q,b.q);
    if(before.slope!=b.slope)set_number(a.slope,b.slope);
    a.syncing_fields=false;
    queue_session(hwnd,a);
    // Invalidate even the last sample before a stationary pointer. USER32
    // coalesces paints. drag_visual_tick also handles a saturated input queue.
    if(source!=MovingControl::fader||drag_frame_due(a))InvalidateRect(hwnd,nullptr,FALSE);
    return true;
}
void drag(HWND hwnd,App& a,double x,double y){
    if(!a.dragging)return;
    const auto g=geometry(hwnd);if(!g.valid())return;
    auto s=a.model.draft();
    if(a.graph_drag.move(g,x,y,s.bands[a.selected])){
        if(a.drag_recorded)continue_gesture(hwnd,a,s,MovingControl::node);
        else a.drag_recorded=commit_band_edit(hwnd,a,s,true);
    }
    drag_visual_tick(hwnd,a);
}
// Share glyphs, active indicators and text placement across Direct2D and
// the software fallback. All coordinates here are logical pixels.
struct RailStyle {
    bool current,horizontal;
    COLORREF fill,ink,text;
    float x,y;
};
RailStyle rail_style(const DRAWITEMSTRUCT& d,const App& a,float width,float height){
    const unsigned index=d.CtlID-console_nav_base;
    const bool current=index==0||(index==3&&a.show_phase);
    const bool disabled=(d.itemState&ODS_DISABLED)!=0;
    const bool down=(d.itemState&ODS_SELECTED)!=0;
    const auto fill=disabled?palette::rail:down?palette::pressed_surface:
        studio_ui::hover_color(d.hwndItem,current?palette::active:palette::rail,palette::hover);
    const auto ink=disabled?palette::disabled:current||down||studio_ui::hovered(d.hwndItem)?accent:muted;
    // Allow for the two independent pixel roundings of the child edges.
    const bool horizontal=width>=ljeq::ConsoleLayout::horizontal_nav_width-1.f;
    return {current,horizontal,fill,ink,disabled?palette::disabled:current?palette::light:fg,
            horizontal?14.f:(width-20.f)*.5f,(height-(horizontal?20.f:43.f))*.5f};
}
template<class Surface>
void paint_console_nav_icon(Surface& c,unsigned index,float x,float y,COLORREF color,COLORREF backdrop){
    const auto stroke=[&](std::initializer_list<D2D1_POINT_2F> raw){
        std::array<D2D1_POINT_2F,16> pts{};
        if(raw.size()>pts.size())return;
        size_t i=0;for(const auto& p:raw)pts[i++]={x+p.x*1.4f,y+p.y*1.4f};
        c.menu_path(std::span<const D2D1_POINT_2F>(pts.data(),i),color,1.65f);
    };
    const auto dot=[&](float a,float b,float r){c.circle(x+a*1.4f,y+b*1.4f,r*1.4f,backdrop,color,1.4f);};
    switch(index){
    case 0:stroke({{.8f,11},{4,5},{7.5f,8},{11,3},{14,5}});dot(4,5,1.2f);dot(11,3,1.2f);break;
    case 1:stroke({{2,2},{12,2},{12,12},{2,12},{2,2}});dot(7,5,1);dot(7,9,2);break;
    case 2:stroke({{1,12},{5,8},{8,8},{13,2}});stroke({{9,2},{13,2},{13,6}});break;
    case 3:stroke({{1,7},{2,4},{3,3},{4,3},{5,4},{7,7},{9,10},{10,11},{11,11},{12,10},{13,7}});break;
    case 4:stroke({{1,3},{6,3},{6,11},{1,11},{1,3}});stroke({{8,3},{13,3},{13,11},{8,11},{8,3}});break;
    case 5:stroke({{1,12},{1,3},{5,3},{7,5},{13,5},{13,12},{1,12}});break;
    case 6: // Audio output
        stroke({{2,10},{2,6},{3,4},{5,2.5f},{7,2},{9,2.5f},{11,4},{12,6},{12,10}});
        stroke({{2,8},{4,8},{4,12},{2,12},{2,10}});
        stroke({{12,8},{10,8},{10,12},{12,12},{12,10}});break;
    case 7:stroke({{2,12},{2,8}});stroke({{5,12},{5,4}});stroke({{8,12},{8,6}});stroke({{11,12},{11,2}});break;
    case 8:
        stroke({{1,7},{3,7},{5,2},{7,12},{9,4},{11,7},{13,7}});break;
    case 9:
        for(float col:{2.f,7.f,12.f}){
            const float y0=col==7.f?9.f:4.f;
            stroke({{col,1},{col,y0-1.5f}});stroke({{col,y0+1.5f},{col,13}});
            dot(col,y0,1.45f);
        }
        break;
    }
}
struct RailGdi {
    HDC dc;
    void menu_path(std::span<const D2D1_POINT_2F> raw,COLORREF,float)const{
        std::array<POINT,16> pts{};
        if(raw.size()>pts.size())return;
        for(size_t i=0;i<raw.size();++i)pts[i]={std::lround(raw[i].x),std::lround(raw[i].y)};
        Polyline(dc,pts.data(),static_cast<int>(raw.size()));
    }
    void circle(float x,float y,float radius,COLORREF,COLORREF,float)const{
        Ellipse(dc,std::lround(x-radius),std::lround(y-radius),std::lround(x+radius)+1,std::lround(y+radius)+1);
    }
};
// draw_control saves and restores the entire logical DC, including stock
// objects. Only the two-DIP outline pen here is owned by this draw call.
void draw_rail_gdi(const DRAWITEMSTRUCT& d,const App& a){
    auto dc=d.hDC;
    const auto r=d.rcItem;
    const auto style=rail_style(d,a,float(r.right-r.left),float(r.bottom-r.top));
    const auto brush=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    SelectObject(dc,brush);SelectObject(dc,GetStockObject(NULL_PEN));
    SetDCBrushColor(dc,palette::rail);FillRect(dc,&r,brush);
    SetDCBrushColor(dc,style.fill);
    RoundRect(dc,r.left+2,r.top+1,r.right-2,r.bottom-1,16,16);
    if(style.current){
        const auto cy=(r.top+r.bottom)/2;
        SetDCBrushColor(dc,accent);
        RoundRect(dc,r.left+2,cy-12,r.left+5,cy+12,3,3);
        SetDCBrushColor(dc,style.fill);
    }
    const auto pen=CreatePen(PS_SOLID,2,style.ink);
    SelectObject(dc,pen?pen:GetStockObject(DC_PEN));
    if(!pen)SetDCPenColor(dc,style.ink);
    RailGdi surface{dc};
    paint_console_nav_icon(surface,d.CtlID-console_nav_base,r.left+style.x,r.top+style.y,style.ink,style.fill);
    SelectObject(dc,GetStockObject(NULL_PEN));
    if(pen)DeleteObject(pen);
    wchar_t label[128]{};GetWindowTextW(d.hwndItem,label,128);
    const auto font=style.horizontal?a.body:a.caption_font;
    if(font)SelectObject(dc,font);
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,style.text);
    auto text=r;
    if(style.horizontal){
        text.left+=44;text.right-=5;
        if(d.CtlID==console_nav_base+8)wcscpy_s(label,L"Graves y detalle");
        if(d.CtlID==console_nav_base)wcscpy_s(label,L"Ecualizador");
        if(d.CtlID==console_nav_base+4)wcscpy_s(label,L"Comparar");
        if(d.CtlID==console_nav_base+9)wcscpy_s(label,L"Mezclador");
    }else{text.top+=std::lround(style.y)+23;text.bottom=text.top+20;}
    DrawTextW(dc,label,-1,&text,DT_SINGLELINE|DT_VCENTER|(style.horizontal?DT_LEFT:DT_CENTER)|DT_NOPREFIX|DT_END_ELLIPSIS);
    if(d.itemState&ODS_FOCUS){auto focus=r;InflateRect(&focus,-3,-3);DrawFocusRect(dc,&focus);}
}
bool draw_control_logical(const DRAWITEMSTRUCT& d,App& a){
    if(!(d.CtlID>=undo_cmd&&d.CtlID<=store_a_cmd)&&d.CtlID!=view_curve&&d.CtlID!=view_graphic&&d.CtlID!=solo_id&&d.CtlID!=dynamic_id&&d.CtlID!=domain_id&&d.CtlID!=channel_id&&d.CtlID!=phase_id&&d.CtlID!=headroom_id&&d.CtlID!=flat_id&&d.CtlID!=count_id&&d.CtlID!=kind_id&&d.CtlID!=preset_id&&d.CtlID!=save_id&&d.CtlID!=load_id&&d.CtlID!=test_id&&d.CtlID!=route_id&&d.CtlID!=stereo_id&&d.CtlID!=update_id&&d.CtlID!=enable_id&&d.CtlID!=bypass_id&&!(d.CtlID>=console_nav_base&&d.CtlID<console_nav_base+console_commands.size()))return false;
    const bool button=d.CtlType==ODT_BUTTON;
    if(button&&d.CtlID>=console_nav_base&&d.CtlID<console_nav_base+console_commands.size()){
        draw_rail_gdi(d,a);return true;
    }
    const bool disabled=(d.itemState&ODS_DISABLED)!=0;
    const bool down=button&&!disabled&&(d.itemState&ODS_SELECTED)!=0;
    const bool highlighted=!disabled&&((d.itemState&ODS_SELECTED)!=0||(button&&studio_ui::hovered(d.hwndItem)));
    RECT r=d.rcItem;const auto dc=d.hDC;
    const bool toggle=d.CtlID==enable_id||d.CtlID==bypass_id;
    const bool on=d.CtlID==enable_id?a.edit_enabled:a.edit_bypass;
    const bool current=(d.CtlID==view_curve||d.CtlID==view_graphic)&&
        (d.CtlID==view_graphic)==studio(GetParent(d.hwndItem)).graphic;
    const bool history=d.CtlID==undo_cmd||d.CtlID==redo_cmd;
    const auto normal=history?bg:d.CtlID==bypass_id&&on?palette::selected:current||(toggle&&on)?palette::active:panel;
    const bool power=d.CtlID==bypass_id&&!on&&!disabled;
    const auto c=disabled?panel:power?(down?palette::pressed:highlighted?palette::light:accent):down?palette::pressed_surface:button?studio_ui::hover_color(d.hwndItem,normal,palette::hover):highlighted?palette::hover:normal;
    auto brush=CreateSolidBrush(c);if(brush){FillRect(dc,&r,brush);DeleteObject(brush);}else FillRect(dc,&r,a.field_background);
    if(button&&(!history||highlighted)){
        auto border=CreateSolidBrush(highlighted?palette::steel:grid);if(border){FrameRect(dc,&r,border);DeleteObject(border);}
    }
    wchar_t label[128]{};
    if(toggle)wcscpy_s(label,d.CtlID==enable_id?(on?L"Activa":L"Inactiva"):(on?L"EQ omitido":L"EQ activo"));
    else if(button)GetWindowTextW(d.hwndItem,label,128);
    else if(d.itemID!=static_cast<UINT>(-1)&&SendMessageW(d.hwndItem,CB_GETLBTEXTLEN,d.itemID,0)<128)SendMessageW(d.hwndItem,CB_GETLBTEXT,d.itemID,reinterpret_cast<LPARAM>(label));
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,(d.itemState&ODS_DISABLED)?muted:power?bg:fg);
    if(!button){r.left+=10;if(highlighted){RECT bar=d.rcItem;bar.right=bar.left+3;fill_rect(dc,bar,accent);}}
    DrawTextW(dc,label,-1,&r,DT_SINGLELINE|DT_VCENTER|(button?DT_CENTER:DT_LEFT)|DT_END_ELLIPSIS);
    if(d.itemState&ODS_FOCUS){RECT focus=d.rcItem;InflateRect(&focus,-3,-3);DrawFocusRect(dc,&focus);}
    return true;
}
bool draw_control_vector(const DRAWITEMSTRUCT& d,App& a){
    using F=studio_ui::Canvas;
    const bool toggle=d.CtlID==enable_id||d.CtlID==bypass_id;
    if(!toggle&&!(d.CtlID>=undo_cmd&&d.CtlID<=store_a_cmd)&&d.CtlID!=view_curve&&d.CtlID!=view_graphic&&d.CtlID!=solo_id&&d.CtlID!=dynamic_id&&d.CtlID!=domain_id&&d.CtlID!=channel_id&&d.CtlID!=phase_id&&d.CtlID!=headroom_id&&d.CtlID!=flat_id&&d.CtlID!=count_id&&d.CtlID!=kind_id&&d.CtlID!=preset_id&&d.CtlID!=save_id&&d.CtlID!=load_id&&d.CtlID!=test_id&&d.CtlID!=route_id&&d.CtlID!=stereo_id&&d.CtlID!=update_id&&!(d.CtlID>=console_nav_base&&d.CtlID<console_nav_base+console_commands.size()))return false;
    const bool button=d.CtlType==ODT_BUTTON,disabled=(d.itemState&ODS_DISABLED)!=0;
    const bool down=button&&!disabled&&(d.itemState&ODS_SELECTED)!=0;
    const bool highlighted=!disabled&&((d.itemState&ODS_SELECTED)!=0||(button&&studio_ui::hovered(d.hwndItem)));
    const bool on=d.CtlID==enable_id?a.edit_enabled:a.edit_bypass;
    wchar_t label[128]{};
    if(toggle)wcscpy_s(label,d.CtlID==enable_id?(on?L"Activa":L"Inactiva"):(on?L"EQ omitido":L"EQ activo"));
    else if(button)GetWindowTextW(d.hwndItem,label,128);
    else if(d.itemID!=static_cast<UINT>(-1)){const auto n=SendMessageW(d.hwndItem,CB_GETLBTEXTLEN,d.itemID,0);if(n>=0&&n<128)SendMessageW(d.hwndItem,CB_GETLBTEXT,d.itemID,reinterpret_cast<LPARAM>(label));}
    const auto dscale=dpi(d.hwndItem);const auto r=d.rcItem;
    const float w=static_cast<float>(dscale.dip(r.right-r.left)),height=static_cast<float>(dscale.dip(r.bottom-r.top));
    auto& c=a.control_canvas;if(!c.begin(d.hDC,r,dscale.dpi))return false;
    c.clear(panel);
    {
        const bool nav=d.CtlID>=console_nav_base&&d.CtlID<console_nav_base+console_commands.size();
        if(nav&&button){
            const unsigned index=d.CtlID-console_nav_base;
            const auto style=rail_style(d,a,w,height);
            c.clear(palette::rail);
            c.menu_fill(2,1,w-4,height-2,style.fill,4);
            if(style.current)c.menu_fill(2,(height-24)*.5f,3,24,accent,1.5f);
            paint_console_nav_icon(c,index,style.x,style.y,style.ink,style.fill);
            if(style.horizontal){
                const auto* name=index==0?L"Ecualizador":index==4?L"Comparar":index==9?L"Mezclador":label;
                if(index==8){
                    c.label(L"Bass Boost",44,height*.5f-19,w-48,19,style.text,F::body);
                    c.label(L"Fidelidad",44,height*.5f,w-48,18,a.tone?palette::selection:muted,F::caption);
                }else c.label(name,44,0,w-49,height,style.text,F::body);
            }else c.label(label,0,style.y+23,w,20,style.text,F::caption,true);
        }else if(d.CtlID==view_curve||d.CtlID==view_graphic){
            const bool current=(d.CtlID==view_graphic)==studio(GetParent(d.hwndItem)).graphic;
            c.clear(bg);
            const auto ink=disabled?palette::disabled:current?palette::light:muted;
            const auto face=disabled?bg:down?palette::pressed_surface:studio_ui::hover_color(d.hwndItem,current?palette::active:bg,palette::hover);
            c.menu_fill(0,0,w,height,face,3.f);
            const float y=height*.5f;
            if(d.CtlID==view_graphic)paint_menu_vector(c,9,y-8,16,2,ink,face);
            else{
                const std::array<D2D1_POINT_2F,7> wave{{{9,y+3},{12,y+3},{15,y},{17,y-4},{19,y-4},{22,y+1},{25,y+1}}};
                c.menu_path(wave,ink,1.5f);c.circle(18,y-4,1.8f,face,ink,1.3f);
            }
            c.label(label,26,0,w-31,height,ink,F::body,true);
            if(current)c.menu_fill(0,height-2,w,2,accent,0);
        }else if(button&&(d.CtlID==undo_cmd||d.CtlID==redo_cmd)){
            const bool undo=d.CtlID==undo_cmd;
            const auto ink=disabled?palette::disabled:highlighted?palette::light:muted;
            c.clear(bg);
            if(highlighted)c.menu_fill(0,0,w,height,down?palette::pressed_surface:palette::hover,5);
            const float y=height*.5f+(down?1:0);
            const auto x=[&](float dx){return 11.f+(undo?dx:-dx);};
            const std::array<D2D1_POINT_2F,6> arrow{{{x(6),y+5},{x(6),y+2},{x(4),y-1},{x(1),y-2},{x(-6),y-2},{x(-2),y-6}}};
            c.menu_path(arrow,ink,1.5f);c.line(x(-6),y-2,x(-2),y+2,ink,1.5f);
            c.label(label,21,down?1.f:0.f,w-22,height,ink,F::caption,true);
        }else if(button&&(d.CtlID==route_id||d.CtlID==test_id)){
            const bool route=d.CtlID==route_id;
            const bool stop=route?a.live.active():a.session.running();
            const auto ink=disabled?palette::disabled:stop?palette::warning:highlighted?palette::light:fg;
            const auto face=disabled?panel:down?palette::pressed_surface:
                studio_ui::hover_color(d.hwndItem,stop?palette::selected:palette::raised,palette::hover);
            c.surface(0,0,w,height,face,disabled?grid:highlighted?ink:face,5);
            const float y=height*.5f;
            if(stop)c.menu_fill(11,y-4.5f,9,9,ink,1.5f);
            else paint_menu_vector(c,8,y-8,16,route?2:1,disabled?ink:accent,face);
            c.label(label,25,down?1.f:0.f,w-30,height,ink,w<142?F::caption:F::body,true);
        }else if(button&&d.CtlID==bypass_id){
            const auto ink=disabled?palette::disabled:on?palette::warning:bg;
            const auto face=disabled?panel:on?studio_ui::hover_color(d.hwndItem,palette::selected,palette::hover):
                down?palette::pressed:studio_ui::hover_color(d.hwndItem,accent,palette::light);
            c.surface(0,0,w,height,face,highlighted?ink:face,5);
            const float y=height*.5f;
            c.circle(17,y,6.5f,face,ink,1.6f);
            c.box(14,y-9,6,6,face);
            c.line(17,y-8,17,y-.5f,ink,1.8f);
            c.label(label,28,down?1.f:0.f,w-33,height,ink,on?F::caption:F::body,true);
        }else{
            const bool save=button&&d.CtlID==save_id;
            const bool active=(toggle&&on)||(d.CtlID==solo_id&&a.solo);
            const auto normal=active?palette::active:palette::raised;
            const auto fill=disabled?panel:down?palette::pressed_surface:button?studio_ui::hover_color(d.hwndItem,normal,palette::hover):highlighted?palette::hover:normal;
            if(button){
                c.surface(0,0,w,height,fill,disabled?palette::rule:active||highlighted?palette::pressed:save?palette::steel:fill,5);
            }
            else {c.box(0,0,w,height,fill);if(highlighted)c.box(0,2,3,height-4,accent);c.line(9,height-.5f,w-8,height-.5f,grid,.7f);}
            c.label(label,button?3.f:8.f,down?1.f:0.f,w-(button?6.f:10.f),height,(d.itemState&ODS_DISABLED)?palette::disabled:save||active?palette::light:fg,w<99?F::caption:F::body,button);
        }
    }
    if(!c.end())return false;
    if(d.itemState&ODS_FOCUS){RECT focus=r;InflateRect(&focus,-dscale.px(3),-dscale.px(3));DrawFocusRect(d.hDC,&focus);}
    return true;
}
bool draw_control(const DRAWITEMSTRUCT& physical,App& a){
    if(physical.CtlType==ODT_BUTTON&&(physical.CtlID==sidebar_cmd||physical.CtlID==inspector_cmd)){
        const auto dc=physical.hDC;
        const auto r=physical.rcItem;
        const bool right=physical.CtlID==inspector_cmd;
        const bool opened=right?a.workspace_view.band_panel:a.workspace_view.sidebar;
        const bool focused=(physical.itemState&ODS_FOCUS)!=0;
        const auto face=(physical.itemState&ODS_SELECTED)?palette::pressed_surface:
            studio_ui::hover_color(physical.hwndItem,palette::raised,palette::hover);
        const auto ink=focused||studio_ui::hovered(physical.hwndItem)?palette::light:fg;
        const auto d=dpi(physical.hwndItem);
        const int cx=(r.left+r.right)/2,cy=(r.top+r.bottom)/2;
        const auto rect=[&](int x,int y,int w,int h,COLORREF color){
            if(right)x=-x-w;
            fill_rect(dc,{cx+d.px(x),cy+d.px(y),cx+d.px(x+w),cy+d.px(y+h)},color);
        };
        fill_rect(dc,r,!right&&opened?palette::rail:panel);
        rect(-19,-17,38,34,focused?accent:palette::outline);
        rect(-18,-16,36,32,face);
        rect(-11,-8,22,16,ink);
        rect(-10,-7,20,14,face);
        rect(-9,-6,opened?5:1,12,accent);
        for(int i=0;i<=3;++i){
            const int x=opened?1+i:3-i;
            rect(x,i-1,2,2,ink);
            rect(x,-i-1,2,2,ink);
        }
        return true;
    }
    // The list sends a synchronous WM_DRAWITEM for every exposed row.
    // Draw text directly to its clipped DC, without a D2D flush per row.
    if(physical.CtlType==ODT_COMBOBOX&&physical.CtlID==count_id&&
       !(physical.itemState&ODS_COMBOBOXEDIT)){
        auto dc=physical.hDC;
        const int saved=SaveDC(dc);
        if(saved){
            auto r=physical.rcItem;
            const auto scale=dpi(physical.hwndItem);
            const bool selected=(physical.itemState&ODS_SELECTED)!=0;
            fill_rect(dc,r,selected?palette::hover:panel);
            if(selected){auto bar=r;bar.right=bar.left+scale.px(3);fill_rect(dc,bar,accent);}
            if(a.native_body)SelectObject(dc,a.native_body);
            SetBkMode(dc,TRANSPARENT);
            SetTextColor(dc,(physical.itemState&ODS_DISABLED)?muted:fg);
            wchar_t label[32]{};
            const auto n=SendMessageW(physical.hwndItem,CB_GETLBTEXTLEN,physical.itemID,0);
            if(n>0&&n<32){
                SendMessageW(physical.hwndItem,CB_GETLBTEXT,physical.itemID,reinterpret_cast<LPARAM>(label));
                r.left+=scale.px(10);
                DrawTextW(dc,label,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
            }
            if(physical.itemState&ODS_FOCUS){
                auto focus=physical.rcItem;InflateRect(&focus,-scale.px(3),-scale.px(3));DrawFocusRect(dc,&focus);
            }
            RestoreDC(dc,saved);
            return true;
        }
    }
    if(physical.CtlType==ODT_BUTTON&&physical.CtlID>=console_select_base&&physical.CtlID<console_select_base+LJEQ_MAX_BANDS){
        const auto index=physical.CtlID-console_select_base;
        if(index>=a.model.draft().count)return true;
        const bool selected=a.selected==index;
        const bool disabled=(physical.itemState&ODS_DISABLED)!=0;
        const bool down=!disabled&&(physical.itemState&ODS_SELECTED)!=0;
        const auto dc=physical.hDC;auto r=physical.rcItem;
        fill_rect(dc,r,disabled?panel:down?palette::pressed_surface:studio_ui::hover_color(physical.hwndItem,selected?tint(band_ink(a,index),panel,11):panel,palette::hover));
        wchar_t name[32]{};GetWindowTextW(physical.hwndItem,name,32);
        const auto font=(r.right-r.left<dpi(physical.hwndItem).px(51))?a.native_caption:a.native_body;
        const auto old=SelectObject(dc,font?font:GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,(physical.itemState&ODS_DISABLED)?palette::disabled:
                     selected||!a.uniform_bands||!a.model.draft().bands[index].enabled?band_ink(a,index):fg);
        DrawTextW(dc,name,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        SelectObject(dc,old);
        if(physical.itemState&ODS_FOCUS)DrawFocusRect(dc,&r);
        return true;
    }
    // Owner-drawn children may receive a partially clipped paint DC.
    // Render a full dark control offscreen before copying the visible region.
    const auto r=physical.rcItem;
    const int w=r.right-r.left,h=r.bottom-r.top;
    if(w>0&&h>0){
        auto mem=a.control_buffer.acquire_at_least(physical.hDC,w,h);
        if(mem){
            RECT area{0,0,w,h};FillRect(mem,&area,a.field_background);
            auto item=physical;item.hDC=mem;item.rcItem=area;
            if(draw_control_vector(item,a)&&BitBlt(physical.hDC,r.left,r.top,w,h,mem,0,0,SRCCOPY))return true;
        }
    }
    const int saved=SaveDC(physical.hDC);if(!saved)return false;
    const auto d=dpi(physical.hwndItem);logical_dc(physical.hDC,d.dpi);
    POINT points[]={{physical.rcItem.left,physical.rcItem.top},{physical.rcItem.right,physical.rcItem.bottom}};
    DPtoLP(physical.hDC,points,2);
    auto logical=physical;logical.rcItem={points[0].x,points[0].y,points[1].x,points[1].y};
    const bool result=draw_control_logical(logical,a);RestoreDC(physical.hDC,saved);return result;
}
void profile_file(HWND hwnd,App& a,bool save){
    cancel_audio_probe(a);cancel_solo(a);
    try{
        const auto path=studio_ui::choose_profile(hwnd,save);if(path.empty())return;
        bool recovered=false;
        if(save){
            const auto raw=ljeq::AdvancedProfileCodec::encode_for_storage(advanced(a),a.live_rate);
            if(!studio_ui::save_profile_protected(path,raw,a.live_rate)){SetWindowTextW(a.status,L"No se pudo guardar el perfil");notify_editor(hwnd,a,L"No se pudo guardar el perfil",true);return;}
        }else{
            ljeq::AdvancedProfile p{};
            const auto recovery=studio_ui::recover_advanced_profile(path,a.live_rate,p);
            recovered=recovery==studio_ui::Recovery::backup;
            if(recovery!=studio_ui::Recovery::primary&&!recovered){SetWindowTextW(a.status,L"Perfil inválido o inaccesible | Ajustes conservados");return;}
            if(p.domain&&a.live.active()&&!a.live.supports_split()){SetWindowTextW(a.status,L"L/R y M/S requieren una ruta estéreo");return;}
            if(recovered&&studio_ui::message(hwnd,L"Recuperar perfil",L"El original no se puede leer. ¿Cargar la última copia válida?",L"Cargar copia",L"Cancelar",true)!=IDYES)return;
            if(a.session_dirty&&!save_session(a)){SetWindowTextW(a.status,L"No se pudo guardar la sesión actual");return;}
            const auto before=snapshot(a);
            EditSnapshot next{p.active?p.second:p.first,p.active?p.second_selected:p.first_selected,p.active?p.first:p.second,p.active?p.first_selected:p.second_selected,p.domain,p.active,p.dynamic};
            if(!restore(a,next))return;a.history.record(before);
        }
        a.active_preset=0;a.saved_name=path.stem().wstring();
        refresh(hwnd,a);const auto message=(save?std::wstring(L"Guardado: "):recovered?std::wstring(L"Recuperado: "):std::wstring(L"Cargado: "))+a.saved_name;
        SetWindowTextW(a.status,message.c_str());notify_editor(hwnd,a,message.c_str());
    }catch(const std::exception&){SetWindowTextW(a.status,L"Error al gestionar el perfil");}
}
// Explicit commands only. No change to automatic switching, publication,
// autosave or device drivers. Recheck the endpoint after modal UI and disk reads.
bool device_profile_available(App& a,const studio_ui::DefaultReading& m){
    return a.background_services&&!a.native_lab&&!a.live.active()&&!a.session.running()&&
        a.monitor.running()&&m.endpoint_ready&&!m.cable&&!m.id.empty()&&!m.name.empty()&&
        ljeq::endpoint_guid(m.guid)&&ljeq::deployment::output_format(m.rate,m.channels).supported()&&
        m.id==a.output_id&&m.guid==a.output_guid&&m.rate==a.live_rate&&m.channels==a.output_channels&&
        ljeq::deployment::allow_external_profile(m.native)&&a.apo.linked()&&!a.solo&&!a.audio_probe;
}
void device_profile_command(HWND hwnd,App& a,bool save){
    try{
        const auto m=a.monitor.read();
        if(!device_profile_available(a,m)){
            SetWindowTextW(a.status,L"Selecciona una salida física compatible y vinculada antes de gestionar su perfil");return;
        }
        const auto path=studio_ui::device_profile_path(a.session_path,m.guid);
        if(path.empty()){SetWindowTextW(a.status,L"Almacenamiento de perfiles no disponible");return;}
        const auto unchanged=[&]{
            const auto current=a.monitor.read();
            return device_profile_available(a,current)&&current.id==m.id&&current.guid==m.guid&&
                current.rate==m.rate&&current.channels==m.channels;
        };
        ljeq::AdvancedProfile p{};
        const auto recovery=studio_ui::recover_advanced_profile(path,m.rate,p);
        if(save){
            if(a.domain&&m.channels!=2){SetWindowTextW(a.status,L"L/R y M/S requieren una salida estéreo");return;}
            if(recovery==studio_ui::Recovery::unavailable||recovery==studio_ui::Recovery::incompatible){
                SetWindowTextW(a.status,L"Perfil de dispositivo ilegible; archivos conservados");return;
            }
            if(recovery!=studio_ui::Recovery::missing&&studio_ui::message(hwnd,L"Perfil de dispositivo",
                (L"¿Reemplazar el perfil guardado de "+m.name+L"? Se conservará una copia de seguridad.").c_str(),
                L"Guardar",L"Cancelar",true)!=IDYES)return;
            if(!unchanged()){SetWindowTextW(a.status,L"Cambió la salida; guardado cancelado");return;}
            const auto raw=ljeq::AdvancedProfileCodec::encode_for_storage(advanced(a),m.rate);
            SetWindowTextW(a.status,studio_ui::save_profile_protected(path,raw,m.rate,true)?
                L"Perfil de esta salida guardado":L"No se pudo guardar el perfil de esta salida");
            return;
        }
        if(recovery!=studio_ui::Recovery::primary&&recovery!=studio_ui::Recovery::backup){
            SetWindowTextW(a.status,L"No hay un perfil válido guardado para esta salida; EQ conservado");return;
        }
        if(p.domain&&m.channels!=2){SetWindowTextW(a.status,L"El perfil requiere una salida estéreo");return;}
        if(studio_ui::message(hwnd,L"Perfil de dispositivo",
            (std::wstring(recovery==studio_ui::Recovery::backup?L"Se recuperó una copia válida de ":L"Cargar perfil de ")+m.name+
             L". Baja el volumen físico antes de aplicar una curva diferente.").c_str(),
            L"Cargar",L"Cancelar",true)!=IDYES)return;
        if(!unchanged()){SetWindowTextW(a.status,L"Cambió la salida; carga cancelada");return;}
        if(a.session_dirty&&!save_session(a)){SetWindowTextW(a.status,L"No se pudo guardar la sesión actual");return;}
        if(!unchanged()){SetWindowTextW(a.status,L"Cambió la salida; carga cancelada");return;}
        const auto before=snapshot(a);
        EditSnapshot next{p.active?p.second:p.first,p.active?p.second_selected:p.first_selected,
            p.active?p.first:p.second,p.active?p.first_selected:p.second_selected,p.domain,p.active,p.dynamic};
        if(!restore(a,next)){SetWindowTextW(a.status,L"Perfil incompatible; EQ conservado");return;}
        a.history.record(before);a.active_preset=0;a.saved_name=L"Perfil de dispositivo";
        refresh(hwnd,a);
        SetWindowTextW(a.status,recovery==studio_ui::Recovery::backup?L"Copia de dispositivo recuperada":L"Perfil de esta salida cargado");
    }catch(...){SetWindowTextW(a.status,L"No se pudo gestionar el perfil de dispositivo");}
}
void start_default(App& a){
    if(!a.background_services||a.live.active()||a.session.running()||GetTickCount64()<a.startup_deadline)return;
    a.monitor.set_analysis_enabled(!a.minimized);
    if(a.monitor.running())return;
    a.output_native=ljeq::deployment::NativePresence::unknown;
    a.output_id.clear();a.output_guid.clear();a.output_channels=0;a.system_dirty=true;a.next_profile_retry=0;a.next_apo_discovery=0;
    a.monitor_label=L"Buscando salida";a.display_output.clear();a.display_rate=0;
    a.monitor.start();
}
bool pause_default(HWND hwnd,App& a){
    if(a.native_lab){
        SetWindowTextW(a.status,L"Prueba APO propio: cierra Studio antes de cambiar de ruta.");
        return false;
    }
    cancel_audio_probe(a);cancel_solo(a);
    if(!a.apo.neutral()){
        SetWindowTextW(a.status,L"No se pudo retirar el perfil del sistema. Revisa los permisos de Equalizer APO antes de cambiar de ruta.");return false;
    }
    clear_spectrum_hold(hwnd,a);a.monitor.stop();a.reading={};a.output_guid.clear();a.output_id.clear();return true;
}
#ifdef LJEQ_NATIVE_PREFLIGHT
// One bounded outstanding scan, with no HWND or App pointer in the worker.
// The future from packaged_task never blocks the GUI on destruction.
void native_scan_tick(App& a,const studio_ui::DefaultReading& reading,bool refresh=false){
    try{
        const auto& current=reading.id;
        if(!a.native_requested.matches(reading)){
            a.native_report.reset();
            a.native_requested={};
        }
        if(a.native_scan.valid()){
            if(a.native_scan.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            a.native_report=a.native_scan.get();
            const auto& scan=*a.native_report;
            if(!a.native_requested.matches(reading)||scan.code==5||scan.endpoint!=current||
               (scan.rate&&(scan.rate!=reading.rate||scan.channels!=reading.channels)))a.native_report.reset();
        }
        if(current.empty())return;
        const auto now=GetTickCount64();
        if(!refresh&&a.native_requested.matches(reading)&&
           (a.native_report&&a.native_report->endpoint==current||now<a.native_retry))return;
        a.native_requested=studio_ui::NativeScanBinding(reading);a.native_report.reset();a.native_retry=now+10000;
        std::packaged_task<ljeq::windows::NativePreflightReport()> task([]{return ljeq::windows::inspect_native_audio();});
        auto future=task.get_future();
        std::thread worker(std::move(task));worker.detach();
        a.native_scan=std::move(future);
    }catch(...){a.native_report.reset();a.native_retry=GetTickCount64()+10000;}
}
// Both entry points require the same completed scan. Neither a registry
// reference nor a successful loopback capture admits a CAPX writer.
bool native_trial_ready(const App& a,const studio_ui::DefaultReading& m){
    return a.native_report&&a.native_requested.matches(m)&&m.native_trial_possible()&&
        a.native_report->permits_trial(m.id,m.rate,m.channels);
}
const wchar_t* native_trial_status(const App& a,const studio_ui::DefaultReading& m){
    if(!a.native_report||!a.native_requested.matches(m))return L"Comprobando la salida de Windows";
    return ljeq::windows::trial_status(*a.native_report,m.id,m.rate,m.channels,m.native_trial_possible());
}
ljeq::deployment::RuntimeSelection normal_engine_selection(App&,const studio_ui::DefaultReading&);
void native_status_dialog(HWND hwnd,App& a){
    const auto shown=a.monitor.read();
    const auto& current=shown.id;
    native_scan_tick(a,shown);
    if(a.native_report&&a.native_report->code!=5&&a.native_report->endpoint==current&&!current.empty()){
        const bool candidate=native_trial_ready(a,shown);
        auto detail=std::wstring(native_trial_status(a,shown));
        if(!a.native_lab&&!a.live.active()&&!a.session.running())
            detail+=normal_engine_selection(a,shown).engine==ljeq::deployment::RuntimeEngine::external?
                L"\r\nEqualizer APO está disponible como respaldo. Falta comprobar el audio real.":
                L"\r\nRespaldo de Equalizer APO bloqueado o sin confirmar en esta salida.";
        detail+=L"\r\nEl instalador estándar no registra el APO propio. Este diagnóstico no modifica controladores.\r\n\r\n";
        const auto stages=ljeq::windows::preflight_stage_summary(*a.native_report,current);
        if(!stages.empty())detail+=L"Última comprobación: "+stages+L"\r\n\r\n";
        for(wchar_t c:a.native_report->detail){if(c==L'\n')detail+=L'\r';detail+=c;}
        if(candidate&&!a.native_lab){
            detail+=L"\r\n\r\nSalida candidata para prueba aislada CAPX. No demuestra firma, instalación correcta ni audición. La prueba no instala el APO.";
            const auto choice=studio_ui::message(hwnd,L"Motor nativo | Compatibilidad",detail.c_str(),L"Probar nativo",L"Cerrar");
            if(choice!=IDYES)return;
            if(studio_ui::message(hwnd,L"Prueba aislada del APO propio",
                L"Se guardarán la curva y la EQ dinámica en el perfil CAPX de la salida actual si sigue siendo compatible y no tiene otros APO detectados. "
                L"Los cambios pueden persistir después de cerrar. Usa volumen bajo. Antes de terminar, desactiva la dinámica y activa Bypass en cada canal. "
                L"Primero se dejará neutro el perfil de Studio en Equalizer APO si está vinculado. "
                L"Si falla la ruta nativa, Studio podrá recuperar Equalizer APO sin reiniciar solamente en una salida donde el APO propio no esté registrado y el respaldo ya esté disponible. "
                L"Si no es seguro, detendrá el control y conservará el aviso. No se instala ni elimina ningún controlador.",
                L"Probar",L"Cancelar",true)!=IDYES)return;
            const auto m=a.monitor.read();
            if(a.native_lab||a.live.active()||a.session.running()||a.dependency.running()||a.dependency_prompt||
               !studio_ui::NativeScanBinding(shown).matches(m)||!native_trial_ready(a,m)
#ifdef LJEQ_AUTO_DEVICE_ENROLL
               ||a.auto_enroll.running()
#endif
               ){
                studio_ui::message(hwnd,L"Motor nativo",L"La salida cambió o hay otra operación de audio activa. No se inició la prueba.",L"Entendido");
                return;
            }
            // The existing worker independently revalidates the exact endpoint
            // and isolated native effect inventory before every CAPX write.
            // No automatic handoff from an external or ambiguous effect chain.
            cancel_audio_probe(a);cancel_solo(a);
            if(!a.apo.prepare_native_handoff()){
                a.system_dirty=true;
                studio_ui::message(hwnd,L"Motor nativo",L"No se pudo neutralizar el perfil externo. No se inició la prueba.",L"Entendido");
                return;
            }
            const auto after=a.monitor.read();
            if(!studio_ui::NativeScanBinding(m).matches(after)||!native_trial_ready(a,after)){
                studio_ui::message(hwnd,L"Motor nativo",L"La salida cambió mientras se preparaba la prueba. Revisa Audio.",L"Entendido");
                a.system_dirty=true;return;
            }
            try{
                auto route=std::make_unique<ljeq::windows::StudioNativeRoute>(after.id,after.rate,after.channels);
                if(!route->start_lab_default(true,ljeq::windows::verify_native_lab_endpoint)){
                    studio_ui::message(hwnd,L"Motor nativo",L"No se pudo iniciar el trabajador CAPX. No se modificaron controladores.",L"Entendido");
                    a.system_dirty=true;return;
                }
                a.native_route=std::move(route);a.native_lab=true;a.native_lab_failed=false;
                a.native_trial_fallback_consent=true;a.native_fallback_notice.clear();
                a.system_dirty=true;
                set_text_if_changed(a.status,L"APO propio · prueba aislada · verificando perfil CAPX");
                InvalidateRect(hwnd,nullptr,FALSE);
            }catch(...){
                a.system_dirty=true;
                studio_ui::message(hwnd,L"Motor nativo",L"No se pudo preparar la prueba aislada.",L"Entendido");
            }
            return;
        }
        detail+=L"\r\n\r\nNOT READY se refiere únicamente al APO propio experimental. Para el motor externo, consulta Audio > Diagnóstico y Ayuda > Copiar diagnóstico del motor.";
        const auto choice=studio_ui::message(hwnd,L"Motor nativo | Compatibilidad",detail.c_str(),L"Actualizar",L"Cerrar");
        if(choice==IDYES)native_scan_tick(a,a.monitor.read(),true);
    }else studio_ui::message(hwnd,L"Motor nativo | Compatibilidad",
        L"Analizando la salida de Windows en segundo plano. Vuelve a abrir este diagnóstico cuando esté disponible. No se han modificado los controladores.",L"Entendido");
}
#endif
void offer_dependency(HWND hwnd,App& a){
    if(a.native_lab||a.dependency.running()||a.dependency_prompt||a.apo.installed()||
        !ljeq::deployment::allow_external_profile(a.monitor.read().native))return;
    a.dependency_offered=true;a.dependency_prompt=true;
    struct Guard{bool& flag;~Guard(){flag=false;}} guard{a.dependency_prompt};
    if(studio_ui::message(hwnd,L"Preparar motor de respaldo",
        L"Falta Equalizer APO. LJ-EQ puede descargar la versión verificada y abrir su instalador oficial. "
        L"Windows solicitará autorización de administrador; el instalador puede pedir seleccionar la salida y reiniciar.",
        L"Instalar",L"Más tarde",true)!=IDYES)return;
    if(!a.dependency.start(hwnd))
        studio_ui::message(hwnd,L"Motor de respaldo",a.dependency.state==studio_ui::DependencyInstall::State::unavailable?
            L"El asistente verificado requiere LJ-EQ instalado en Program Files. La edición portátil no ejecuta scripts elevados.":
            L"No se inició el instalador. Puedes volver a intentar desde Ruta de audio.",L"Entendido");
}
// Recheck the actual endpoint after modal UI and before temporary changes.
// The monitoring thread can publish a different format while the dialog is open.
bool audition_available(App& a,const studio_ui::DefaultReading& m){
    using E=studio_ui::EndpointEffect;
    return !a.native_lab&&!a.live.active()&&!a.session.running()&&a.monitor.running()&&
        a.apo.linked()&&!m.cable&&!m.name.empty()&&!m.id.empty()&&m.id==a.output_id&&
        !a.output_guid.empty()&&m.guid==a.output_guid&&
        ljeq::deployment::audition_format(m.rate,m.channels,a.live_rate,a.output_channels,a.domain!=0)&&
        ljeq::deployment::allow_external_profile(m.native)&&ljeq::deployment::allow_external_profile(a.output_native)&&
        a.profile_recovery.allowed(GetTickCount64())&&m.effect!=E::disabled&&m.effect!=E::absent&&
        (m.effect==E::pre_mix?(a.apo.supports_pre_mix()&&a.output_stage==ljeq::ApoStage::pre_mix):
                             a.output_stage==ljeq::ApoStage::post_mix);
}
void automatic_device_tick(HWND hwnd,App& a,const studio_ui::DefaultReading& m,ULONGLONG now){
    if(!a.auto_device_profiles)return;
    if(!automatic_device_eligible(a,m)){a.auto_device_gate.suspend();return;}
    try{
        const auto identity=studio_ui::device_profile_path(a.session_path,m.guid);
        if(identity.empty()||a.auto_device_gate.resolved(identity))return;
        if(a.dragging||GetCapture()||a.typing_group||a.gain_tracking||a.band_tracking>=0||
           a.dial_tracking>=0||a.menu_loop_active||!IsWindowEnabled(hwnd)||a.solo||a.audio_probe||
           a.profile_recovery.exhausted()){
            a.auto_device_gate.keep_current(identity);
            a.auto_device_result=L"Current curve retained during interaction or recovery";
            a.system_dirty=true;return;
        }
        if(!a.auto_device_gate.observe(true,true,identity,now))return;
        a.system_dirty=true;
        ljeq::AdvancedProfile p{};
        const auto recovery=studio_ui::read_automatic_device_profile(a.session_path,m.guid,m.rate,m.channels,p);
        if(recovery!=studio_ui::Recovery::primary&&recovery!=studio_ui::Recovery::backup){
            a.auto_device_result=recovery==studio_ui::Recovery::missing?L"No saved profile; current curve retained":L"Invalid or incompatible profile; current curve retained";
            return;
        }
        const auto same=[&]{
            const auto current=a.monitor.read();
            return automatic_device_eligible(a,current)&&current.id==m.id&&current.guid==m.guid&&
                current.rate==m.rate&&current.channels==m.channels&&current.effect==m.effect;
        };
        if(!same()||(a.session_dirty&&!save_session(a))||!same()){
            a.auto_device_result=L"Output changed or session save failed; current curve retained";return;
        }
        const auto before=snapshot(a);
        EditSnapshot next{p.active?p.second:p.first,p.active?p.second_selected:p.first_selected,
            p.active?p.first:p.second,p.active?p.first_selected:p.second_selected,p.domain,p.active,p.dynamic};
        if(!restore(a,next)){a.auto_device_result=L"Profile rejected; current curve retained";return;}
        a.history.record(before);a.active_preset=0;a.saved_name=L"Perfil de dispositivo";
        refresh(hwnd,a);
        a.auto_device_result=recovery==studio_ui::Recovery::backup?L"Saved backup selected":L"Saved device profile selected";
    }catch(...){a.auto_device_result=L"Automatic lookup failed; current curve retained";}
}
// Normal Studio has no production native handoff evidence yet. Reflect
// the actual existing external route admission, never infer playback from
// a detected CLSID, a CAPX write, or a successful monitor.
ljeq::deployment::RuntimeSelection normal_engine_selection(App& a,const studio_ui::DefaultReading& m){
    using namespace ljeq::deployment;
    using E=studio_ui::EndpointEffect;
    using W=studio_ui::ApoLink::WriteState;
    const bool eligible=m.endpoint_ready&&!m.id.empty()&&!m.name.empty()&&!m.cable&&
        ljeq::endpoint_guid(m.guid)&&output_format(m.rate,m.channels).supported()&&
        (!a.domain||m.channels==2)&&a.apo.linked()&&!a.profile_recovery.exhausted()&&
        a.apo.state()!=W::failed&&
        (m.effect==E::post_mix||(m.effect==E::pre_mix&&a.apo.supports_pre_mix()));
    return runtime_selection({false,false,false,eligible,allow_external_profile(m.native)},m.native);
}
void monitor_tick(HWND hwnd,App& a){
    if(!a.background_services||a.dependency_prompt){a.auto_device_gate.suspend();return;}
    const bool audio_busy=a.live.active()||a.session.running()||!IsWindowEnabled(a.test);
    const auto now=GetTickCount64();
    if(now<a.startup_deadline)return;
    // Completion of the elevated helper is independent of audio monitoring.
    // Otherwise a test route can leave a finished installation marked running.
    if(a.dependency.poll()){
        a.next_apo_discovery=0;a.system_dirty=true;a.next_profile_retry=0;a.profile_recovery.reset();
        a.profile_retry_outstanding=false;
        if(!audio_busy)SetWindowTextW(a.status,a.dependency.state==studio_ui::DependencyInstall::State::success?
            L"Instalador finalizado; comprobando motor":L"Instalación no completada; reintenta desde Ruta de audio");
    }
#ifdef LJEQ_AUTO_DEVICE_ENROLL
    if(a.auto_enroll.poll()){
        a.next_apo_discovery=0;a.system_dirty=true;a.next_profile_retry=0;
        a.profile_recovery.reset();a.profile_retry_outstanding=false;
    }
#endif
    if(audio_busy){a.auto_device_gate.suspend();return;}
    if(a.solo&&now>=a.solo_deadline)cancel_solo(a);
    if(a.audio_probe&&now>=a.probe_deadline)cancel_audio_probe(a);
    if(!a.monitor.running()){
        a.auto_device_gate.suspend();
        // Drop stale meter and spectrum readings during a monitor retry, even without a GUID.
        if(a.reading.running||a.spectrum_display||a.frozen_spectrum||a.display_rate||!a.display_output.empty()){
            clear_spectrum_hold(hwnd,a);a.reading={};a.display_rate=0;a.display_output.clear();
            a.monitor_label=L"Sin señal";InvalidateRect(hwnd,nullptr,FALSE);
        }
#ifdef LJEQ_NATIVE_PREFLIGHT
        if(a.native_lab&&a.native_route){a.native_route->stop();a.native_lab_failed=true;}
#endif
        cancel_audio_probe(a);cancel_solo(a);
        if(!a.output_guid.empty()){
            if(!a.native_lab)a.apo.publish(std::string(ljeq::system_profile_header),true);
            a.output_guid.clear();a.output_id.clear();a.output_channels=0;
            a.system_dirty=true;a.next_profile_retry=0;
        }
        if(now<a.next_monitor_retry)return;
        a.next_monitor_retry=now+2000;start_default(a);
        if(!a.monitor.running()){set_text_if_changed(a.status,L"No se pudo iniciar el monitor de Windows; reintentando");return;}
    }
    const auto m=a.monitor.read();
    // Update admission before any profile submission, including cancellation of
    // temporary audition on a changed endpoint. A stale device must not authorize writes.
    const auto presence=m.id.empty()?ljeq::deployment::NativePresence::unknown:m.native;
    if(presence!=a.output_native){a.output_native=presence;a.system_dirty=true;a.next_profile_retry=0;a.next_apo_discovery=0;}
    if(!a.native_lab&&now>=a.next_apo_discovery){
        a.next_apo_discovery=now+5000;
        // Re-read the root configuration even when previously linked.
        const bool linked=a.apo.linked();
        a.apo.discover();
        if(!linked&&a.apo.linked())a.next_profile_retry=0;
        // Also recover a previously published profile after external changes.
        if(a.apo.linked())a.system_dirty=true;
    }
    // Stock demo attenuation is unrelated to the user's Studio profile.
    // Offer one reversible cleanup, with a volume warning, never during
    // background startup, a drag, an elevated setup, or native trial.
    if(!a.native_lab&&!a.minimized&&!a.dragging&&!a.factory_offer_shown&&
       IsWindowEnabled(hwnd)&&m.endpoint_ready&&!m.cable&&!m.id.empty()&&
       ljeq::deployment::allow_external_profile(m.native)&&a.apo.linked()&&
       a.apo.factory_defaults()&&!a.dependency.running()
#ifdef LJEQ_AUTO_DEVICE_ENROLL
       &&!a.auto_enroll.running()
#endif
       ){
        a.factory_offer_shown=true;a.dependency_prompt=true;
        struct PromptGuard{bool& flag;~PromptGuard(){flag=false;}} guard{a.dependency_prompt};
        if(studio_ui::message(hwnd,L"Configuración de sonido de fábrica",
            L"Equalizer APO conserva el ejemplo original: -6 dB y dos filtros de graves ajenos a Studio. "
            L"Pueden alterar la curva y el volumen. Baja el volumen físico antes de continuar. "
            L"Studio puede desactivarlos en todas las salidas gestionadas por Equalizer APO y guardar una copia de seguridad. "
            L"No cambiará perfiles personalizados ni controladores.",
            L"Corregir",L"Conservar",true)==IDYES){
            const auto current=a.monitor.read();
            if(current.id==m.id&&current.endpoint_ready&&!current.cable&&
               ljeq::deployment::allow_external_profile(current.native)&&a.apo.neutralize_factory()){
                a.next_apo_discovery=0;a.system_dirty=true;a.next_profile_retry=0;
            }else{
                studio_ui::message(hwnd,L"Configuración de sonido",L"No se pudo completar la corrección: cambió la configuración o faltan permisos. No se sobrescriben ajustes personalizados.",L"Entendido");
            }
        }
        return;
    }
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(!a.minimized||(a.native_lab&&!a.native_route&&!a.native_lab_failed))native_scan_tick(a,m);
    else if(!a.native_requested.matches(m)){
        a.native_report.reset();a.native_requested={};
    }
#endif
    const bool ready=m.status==S_OK&&m.rate&&m.channels;
    // Loopback is a meter, not the playback effect. A transient capture failure
    // must not remove a valid profile from the still-present playback endpoint.
    const bool identified=!m.id.empty()&&!m.name.empty();
    const auto format=ljeq::deployment::output_format(m.rate,m.channels);
    const bool format_known=format.supported();
    const unsigned rate=format.graph_rate,channels=format.channels;
    const auto guid=identified&&!m.cable&&ljeq::endpoint_guid(m.guid)?m.guid:std::string{};
    const auto stage=m.effect==studio_ui::EndpointEffect::pre_mix&&a.apo.supports_pre_mix()?ljeq::ApoStage::pre_mix:ljeq::ApoStage::post_mix;
    if((a.audio_probe||a.solo)&&!audition_available(a,m)){
        cancel_audio_probe(a);cancel_solo(a);
    }
    const bool visual_active=a.reading.running||m.audio.running||a.spectrum_display.has_value();
    bool visual_changed=a.display_output!=(identified?m.name:std::wstring{})||
        a.display_rate!=(identified?m.rate:0u);
    const auto previous_monitor_label=a.monitor_label;
    // Cache only the display name and observed rate from this monitor tick.
    // A fallback graph rate is never evidence of a connected output.
    if(identified){if(a.display_output!=m.name)a.display_output=m.name;}
    else a.display_output.clear();
    a.display_rate=identified?m.rate:0;
    if(!identified)a.monitor_label=L"Sin salida identificada";
    else if(!format_known)a.monitor_label=L"EQ suspendido · formato";
    else if(!ready)a.monitor_label=L"Medidor no disponible";
#ifdef LJEQ_NATIVE_PREFLIGHT
    else if(a.native_lab)a.monitor_label=a.native_lab_failed?L"APO propio · detenido":
        a.native_route?L"APO propio · prueba":L"APO propio · pendiente";
#endif
    else if(m.cable&&!a.native_lab)a.monitor_label=a.auto_paused?L"Audio en pausa":L"Buscando salida física";
    else if(m.native==ljeq::deployment::NativePresence::present)a.monitor_label=L"APO propio · detectado";
    else if(!ljeq::deployment::allow_external_profile(m.native))a.monitor_label=L"Efectos sin confirmar";
    else if(m.cable||guid.empty()||!a.apo.linked()||
            m.effect==studio_ui::EndpointEffect::disabled||m.effect==studio_ui::EndpointEffect::absent||
            (m.effect==studio_ui::EndpointEffect::pre_mix&&!a.apo.supports_pre_mix())||(a.domain&&channels!=2))
        a.monitor_label=L"Solo medición · Windows";
    else if(a.apo.state()==studio_ui::ApoLink::WriteState::failed)a.monitor_label=L"Error al guardar EQ";
    else a.monitor_label=L"EQ externo · sin verificar";
    visual_changed|=std::wcscmp(previous_monitor_label,a.monitor_label)!=0;
    if(m.id!=a.output_id||rate!=a.live_rate||guid!=a.output_guid||channels!=a.output_channels||stage!=a.output_stage){
        visual_changed=true;
        // Do not carry drag coordinates or a selected-band edit across a
        // device/format rebind. Any already accepted settings remain intact.
        if(a.dragging){a.dragging=false;if(GetCapture()==hwnd)ReleaseCapture();}
        cancel_audio_probe(a);cancel_solo(a);
        clear_spectrum_hold(hwnd,a);
        if(m.id!=a.output_id&&!m.id.empty())notify_editor(hwnd,a,L"Salida de Windows detectada");
        a.output_id=m.id;a.output_guid=guid;a.live_rate=rate;a.output_channels=channels;a.output_stage=stage;
        a.profile_recovery.reset();a.profile_retry_outstanding=false;
        auto settings=a.model.draft();a.model.bind(rate,settings);a.curve_valid=false;
        a.system_dirty=true;a.next_profile_retry=0;
    }
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(a.native_lab){
        // Optional loopback may restart or fail without affecting playback.
        // The native route independently revalidates endpoint and format.
        if(a.native_route&&!a.native_lab_failed&&
           (!m.native_trial_possible()||!a.native_route->observe(m.id,m.rate,m.channels))){
            a.native_route->stop();a.native_lab_failed=true;
        }
        if(!a.native_route&&!a.native_lab_failed&&identified&&native_trial_ready(a,m)){
            try{
                const bool prepared=a.apo.prepare_native_handoff();
                const auto after=a.monitor.read();
                if(!prepared||!studio_ui::NativeScanBinding(m).matches(after)||!native_trial_ready(a,after)){
                    a.native_lab_failed=true;
                }else{
                    a.native_route=std::make_unique<ljeq::windows::StudioNativeRoute>(after.id,after.rate,after.channels);
                    if(!a.native_route->start_lab_default(true,ljeq::windows::verify_native_lab_endpoint))
                        a.native_lab_failed=true;
                }
                a.system_dirty=true;
            }catch(...){a.native_lab_failed=true;}
        }
        if(a.native_route&&a.native_lab_failed&&a.native_trial_fallback_consent){
            const auto stopped=a.native_route->snapshot();
            const auto current=a.monitor.read();
            const bool same=current.id==m.id&&current.guid==m.guid&&
                current.rate==m.rate&&current.channels==m.channels&&current.effect==m.effect&&
                current.endpoint_ready&&current.native==m.native&&!current.cable;
            // Recheck registration only after a terminal worker failure and
            // a viable, already linked external route. Never re-enable a
            // possibly live native stage or force enrollment as recovery.
            if(!stopped.running&&same&&current.matches_render_guid()&&
               ljeq::deployment::allow_external_profile(current.native)&&now>=a.next_apo_discovery){
                a.next_apo_discovery=now+1000;
                a.apo.discover();
                const bool eligible=normal_engine_selection(a,current).engine==ljeq::deployment::RuntimeEngine::external;
                using namespace ljeq::deployment;
                const auto fresh=studio_ui::native_presence(current.guid);
                const auto latest=a.monitor.read();
                const bool unchanged=latest.id==current.id&&latest.guid==current.guid&&
                    latest.rate==current.rate&&latest.channels==current.channels&&
                    latest.effect==current.effect&&latest.native==current.native&&
                    latest.endpoint_ready&&!latest.cable;
                if(resume_external_after_native_failure(a.native_trial_fallback_consent,a.native_lab_failed,!stopped.running,
                    unchanged,current.native,fresh,eligible)){
                    // Keep the stopped route for its diagnostic snapshot.
                    // No join on the GUI thread, no native writes after this.
                    a.native_fallback_notice=L"Fallo de ruta nativa; retomando Equalizer APO";
                    if(FAILED(stopped.status)&&stopped.status!=HRESULT_FROM_WIN32(ERROR_CANCELLED))
                        a.native_fallback_notice+=L" (HRESULT "+std::to_wstring(static_cast<unsigned long>(stopped.status))+L")";
                    a.native_lab=false;a.native_trial_fallback_consent=false;
                    a.profile_recovery.reset();a.profile_retry_outstanding=false;
                    a.next_profile_retry=0;a.next_apo_discovery=0;a.system_dirty=true;
                    // The next normal monitor tick revalidates before
                    // submitting. Do not claim the profile is already stored.
                    set_text_if_changed(a.status,a.native_fallback_notice.c_str());
                    return;
                }
            }
        }
        submit_system_profile(a);
        if(a.minimized)return; // CAPX control stays active without loopback or repaint.
        publish_reading(a,m.audio);
        std::wstring status=L"APO propio · "+m.name;
        if(a.native_route){
            const auto state=a.native_route->snapshot();
            if(a.native_lab_failed||!state.running){
                status+=L" · Error de LJ-EQ Native · Respaldo bloqueado: neutralización no verificada. Reabre Studio.";
                status+=L" · HRESULT "+std::to_wstring(static_cast<unsigned long>(state.status));
            }else if(state.stored&&state.stored==state.requested)
                status+=L" · Perfil CAPX guardado · Audición sin verificar";
            else status+=L" · Enviando perfil CAPX";
        }else if(a.native_lab_failed)status+=L" · Ruta no disponible";
        else{status+=L" · ";status+=native_trial_status(a,m);}
        const bool status_changed=set_text_if_changed(a.status,status.c_str());
        if(ljeq::analysis::monitor_repaint_due(now,a.next_idle_visual,visual_active,visual_changed||status_changed))
            InvalidateRect(hwnd,nullptr,FALSE);
        return; // No external profile write while the isolated trial owns control.
    }
#endif
    using WriteState=studio_ui::ApoLink::WriteState;
    observe_external_recovery(a,now);
    if(!a.minimized&&!a.dependency_offered&&!a.dependency.running()&&identified&&format_known&&!m.cable&&!a.apo.installed()&&
        ljeq::deployment::allow_external_profile(m.native)){offer_dependency(hwnd,a);return;}
#ifdef LJEQ_AUTO_DEVICE_ENROLL
    // Only the current physical Windows render endpoint; never capture, never
    // auto-repair a disabled/unknown/conflicting effect chain, never prompt
    // during a modal dialog, startup minimization or another installation.
    if(!a.minimized&&IsWindowEnabled(hwnd)&&!a.dragging&&identified&&format_known&&m.endpoint_ready&&
       !m.cable&&!guid.empty()&&m.effect==studio_ui::EndpointEffect::absent&&
       ljeq::deployment::allow_external_profile(m.native)&&a.apo.installed()&&a.apo.linked()&&
       !a.dependency.running()&&!a.auto_enroll.running()&&!a.auto_enroll.tried(guid)){
        a.auto_enroll.start(hwnd,guid);
    }
#endif
    automatic_device_tick(hwnd,a,m,now);
    submit_system_profile(a);
    if(a.minimized)return; // No visual analysis or repaint while minimized.
    publish_reading(a,m.audio);
    const auto selection=normal_engine_selection(a,m);
    std::wstring status=L"Salida de Windows";
    if(identified&&!m.cable){
        status+=L" · ";status+=ljeq::deployment::native_unavailable_text(selection.reason);
        if(selection.engine==ljeq::deployment::RuntimeEngine::external)
            status+=L" · Respaldo: Equalizer APO";
        else status+=L" · Respaldo no disponible o bloqueado";
    }
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(!a.native_fallback_notice.empty()){
        status+=L" · ";status+=a.native_fallback_notice;
    }
#endif
    if(!m.name.empty())status+=L" · "+m.name;
    if(!identified)status+=m.status==E_PENDING?L" · Detectando dispositivo":L" · Esperando una salida mono o estéreo disponible";
    else if(m.native==ljeq::deployment::NativePresence::present)status+=L" · APO propio detectado; filtros externos bloqueados. Activación y neutralización pendientes de verificar";
    else if(m.native==ljeq::deployment::NativePresence::unknown)status+=L" · Inventario de efectos sin confirmar; perfil externo suspendido";
    else if(m.cable)status+=a.auto_paused?L" · Audio en pausa. Elige Usar salida automática para reanudar":L" · Buscando salida física para VB-CABLE";
    else if(a.dependency.running())status+=L" · Instalando motor de respaldo";
    else if(!a.apo.linked())status+=a.apo.installed()?L" · Solo medición · Audio > Ruta de audio > Vincular APO externo":L" · Solo medición · Motor de respaldo no instalado (Audio)";
    else if(guid.empty())status+=L" · Solo medición · Windows no devolvió el identificador del dispositivo";
    else if(!format_known)status+=L" · EQ suspendido · Se requiere formato mono o estéreo de 44,1 a 192 kHz";
    else if(a.domain&&channels!=2)status+=L" · EQ avanzado suspendido · Se requiere estéreo";
    else if(a.profile_recovery.exhausted())status+=L" · Reparación agotada · Abre Ruta de audio para reintentar";
    else if(a.profile_recovery.failures()){
        status+=L" · Recuperación EQ "+std::to_wstring(a.profile_recovery.failures())+L"/"+std::to_wstring(ljeq::RecoveryBudget::max_attempts);
        if(a.profile_recovery.wait_ms(now))status+=L" · Esperando reintento";
    }
    else if(a.apo.state()==WriteState::failed)status+=L" · Recuperando perfil de Equalizer APO";
    else if(m.effect==studio_ui::EndpointEffect::disabled)status+=L" · Mejoras de audio desactivadas en Windows";
    else if(m.effect==studio_ui::EndpointEffect::absent){
        status+=L" · APO no registrado en esta salida";
#ifdef LJEQ_AUTO_DEVICE_ENROLL
        if(a.auto_enroll.target==guid){status+=L" · ";status+=a.auto_enroll.status();}
#endif
    }
    else if(m.effect==studio_ui::EndpointEffect::pre_mix&&!a.apo.supports_pre_mix())status+=L" · APO pre-mix: falta vincular la etapa (permisos)";
    else if(m.effect==studio_ui::EndpointEffect::unknown)status+=L" · Registro del APO externo sin confirmar · Revisa Audio";
    else status+=!a.system_dirty&&a.apo.state()==WriteState::applied?(a.output_stage==ljeq::ApoStage::pre_mix?L" · APO externo: filtros pre-mix guardados (audición no verificada)":L" · APO externo: filtros post-mix guardados (audición no verificada)"):L" · Actualizando perfil";
    if(identified&&!ready)status+=L" · Medidor no disponible";
    if(format_known&&(!a.domain||channels==2)&&a.apo.linked()&&!guid.empty()&&a.curve_valid&&a.curve_readout.valid&&a.curve_readout.peak_db>0.5)
        status+=a.curve_readout.limited?L" · Reduce los realces":L" · Riesgo de saturación: baja Preamp";
    if(a.apo.factory_defaults())status+=L" · Ajustes de ejemplo externos activos";
    if(a.domain){
        status+=a.domain==LJEQ_EQ_LR?L" · L/R":L" · M/S";
        if(channels==2)status+=L" · Sin limitador en APO externo";
        const auto p=advanced(a);
        if(a.domain==LJEQ_EQ_MS&&std::abs((p.first.bypass?0.:p.first.preamp_db)-(p.second.bypass?0.:p.second.preamp_db))>=6.)
            status+=L" · M/S: diferencia de preamp >= 6 dB";
    }
    if(a.solo)status+=L" · SOLO temporal | -12 dB | Pulsa Solo para volver";
    if(a.audio_probe)status+=L" · PRUEBA -18 dB temporal · No cambia tu perfil";
    if(advanced(a).dynamic_enabled())status+=L" · Dynamic EQ no disponible en APO externo";
    if(a.model.draft().bypass)status+=a.domain?L" · BYPASS canal editado":L" · BYPASS";
    const bool status_changed=set_text_if_changed(a.status,status.c_str());
    if(ljeq::analysis::monitor_repaint_due(now,a.next_idle_visual,visual_active,visual_changed||status_changed))
        InvalidateRect(hwnd,nullptr,FALSE);
}
void update_tick(App& a){
    using State=studio_ui::UpdateCheck::State;
    const auto now=GetTickCount64();
    if(a.preferences.auto_updates&&now>=a.next_update_check){a.updates.start();a.next_update_check=now+6ULL*60*60*1000;}
    std::wstring label;
    switch(a.updates.state()){
        case State::checking:label=L"Buscando versión…";break;
        case State::current:label=L"Al día · v" LJEQ_VERSION_W;break;
        case State::available:label=L"Nueva versión · "+studio_ui::utf8_text(a.updates.available()->version);break;
        case State::offline:label=L"Sin conexión · Reintentar";break;
        case State::channel_behind:label=L"Canal anterior · v"+studio_ui::utf8_text(a.updates.published_version());break;
        case State::invalid_channel:label=L"Canal no válido · Reintentar";break;
        case State::archive_missing:label=L"Versión sin paquete · Reintentar";break;
        default:label=L"Buscar actualizaciones";break;
    }
    set_text_if_changed(a.update,label.c_str());
}
void update_clicked(HWND hwnd,App& a){
    if(const auto* release=a.updates.available()){
        const auto url=studio_ui::download_url(*release);
        const bool installer=release->package==ljeq::WindowsPackage::signed_installer;
        const auto message=L"Instalada: " LJEQ_VERSION_W L"    Disponible: "+studio_ui::utf8_text(release->version)+
            L"\r\n\r\n"+studio_ui::utf8_text(release->notes)+
            (installer?L"\r\n\r\nAntes de instalar, comprueba la firma y contrasta el SHA-256 con una fuente de confianza. "
                       L"El canal indica\r\n"+studio_ui::utf8_text(release->sha256):
                       std::wstring(L"\r\n\r\nEl canal antiguo no incluye un hash del ZIP. Verifica el archivo por separado antes de usarlo."));
        if(studio_ui::message(hwnd,L"Actualización disponible",message.c_str(),L"Abrir descarga",L"Más tarde")!=IDYES)return;
        // Persist the user's real profile before handing off to a new version.
        // Never save temporary audition/probe settings or stop the current audio.
        if(!save_session(a)){
            studio_ui::message(hwnd,L"No se pudo guardar la sesión",L"La descarga no se abrirá hasta guardar tus ajustes. Conserva LJ-EQ abierto y vuelve a intentarlo.",L"Entendido");
            return;
        }
        if(reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd,L"open",url.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
            studio_ui::message(hwnd,L"No se abrió la descarga",L"Intenta abrir el enlace nuevamente desde el actualizador.",L"Entendido");
    }else{
        using State=studio_ui::UpdateCheck::State;
        const auto state=a.updates.state();
        if(state==State::channel_behind){
            const auto msg=L"Versión instalada: " LJEQ_VERSION_W L"\nVersión publicada: "+studio_ui::utf8_text(a.updates.published_version())+L"\n\nTu compilación es más reciente que el canal de descargas. No se instalará una versión anterior.";
            studio_ui::message(hwnd,L"Estado de actualización",msg.c_str(),L"Entendido");
        }
        a.updates.start();a.next_update_check=GetTickCount64()+6ULL*60*60*1000;update_tick(a);
    }
}
void stop_signal(HWND hwnd,App& a,const wchar_t* message){
    clear_spectrum_hold(hwnd,a);KillTimer(hwnd,signal_timer);a.session.stop();a.reading={};a.session_pending=false;
    SetWindowTextW(a.test,L"Probar señal");InvalidateRect(a.test,nullptr,FALSE);InvalidateRect(hwnd,nullptr,FALSE);
    SetWindowTextW(a.status,message);start_default(a);
}
void toggle_signal(HWND hwnd,App& a){
    if(a.live.active()){SetWindowTextW(a.status,L"Detén el audio antes de iniciar la prueba interna");return;}
    if(a.session.running()){stop_signal(hwnd,a,L"Prueba detenida | Sin audio activo");return;}
    if(!pause_default(hwnd,a))return;
    if(a.session.start(test_rate,2,test_frames,advanced(a))!=LJEQ_OK){
        SetWindowTextW(a.status,L"No se pudo iniciar la prueba DSP");start_default(a);return;
    }
    a.signal_position=0;a.session_pending=false;
    if(!SetTimer(hwnd,signal_timer,50,nullptr)){stop_signal(hwnd,a,L"No se pudo iniciar el temporizador de prueba");return;}
    SetWindowTextW(a.test,L"Detener prueba");InvalidateRect(a.test,nullptr,FALSE);InvalidateRect(hwnd,nullptr,FALSE);
    SetWindowTextW(a.status,L"Prueba interna | Sin reproducción ni captura");
}
void finish_route(HWND hwnd,App& a,const wchar_t* message){
    a.return_starting=false;a.return_path={};a.live_output_id.clear();
    a.auto_output_id.clear();a.auto_master_id.clear();a.auto_capture_id.clear();
    a.output_recovery.next=0;a.stale_output_scan=true;
    clear_spectrum_hold(hwnd,a);KillTimer(hwnd,signal_timer);a.live.stop();a.reading={};
    const auto settings=a.model.draft();a.model.bind(48000,settings);a.live_rate=48000;a.curve_valid=false;
    SetWindowTextW(a.route,L"Ruta de audio");EnableWindow(a.domain_button,TRUE);EnableWindow(a.test,TRUE);InvalidateRect(a.route,nullptr,FALSE);
    SetWindowTextW(a.status,message);InvalidateRect(hwnd,nullptr,FALSE);start_default(a);
}
// Manual, read-only diagnostic. No GUIDs, device names, paths, account
// names, profile values or captured samples are included in the clipboard.
bool copy_engine_diagnostic(HWND hwnd,App& a){
    try{
        const auto m=a.monitor.read();
        using E=studio_ui::EndpointEffect;using W=studio_ui::ApoLink::WriteState;
        const auto presence=m.native==ljeq::deployment::NativePresence::present?L"present":m.native==ljeq::deployment::NativePresence::absent_in_inspected_slots?L"absent in inspected slots":L"unknown";
        const auto effect=m.effect==E::post_mix?L"post-mix":m.effect==E::pre_mix?L"pre-mix":m.effect==E::disabled?L"disabled":m.effect==E::absent?L"absent":L"unknown";
        const auto w=a.apo.state();
        std::wstring report=L"LJ-EQ Studio " LJEQ_VERSION_W L" | Windows\r\n";
        if(a.live.active()){
            report+=L"Cable WASAPI: "+a.live_format;
            report+=L"\r\nAutomatic routing: ";report+=a.auto_output_id.empty()?L"no":L"yes";
            report+=L"\r\nSource rate: "+std::to_wstring(a.live_rate);
            const auto level=a.live.cable_level();
            report+=L"\r\nCABLE Input volume: ";
            if(level<0)report+=level==-2?L"muted":L"not bound";
            else report+=std::to_wstring(level)+L"%";
            report+=L"\r\nDevice notifications: ";
            report+=a.output_watcher&&a.output_watcher->watching()?L"active":L"unavailable";
            report+=L"\r\nDSP requested / processed: "+std::to_wstring(a.live.requested())+L" / "+std::to_wstring(a.live.processed());
            report+=L"\r\nAutomatic headroom (dB): "+std::to_wstring(a.live.attenuation_db());
            report+=L"\r\nDSP edit rejected: ";report+=a.live.edit_rejected()?L"yes":L"no";
            report+=L"\r\nMissing / dropped / discontinuities: "+std::to_wstring(a.live.missing_frames())+L" / "+std::to_wstring(a.live.dropped_frames())+L" / "+std::to_wstring(a.live.discontinuities());
        }else{
            report+=L"Native APO: ";report+=presence;report+=L"\r\nExternal effect: ";report+=effect;
            report+=L"\r\nPCM rate / channels: "+std::to_wstring(m.rate)+L" / "+std::to_wstring(m.channels);
            report+=L"\r\nEndpoint metadata verified: ";report+=m.endpoint_ready?L"yes":L"no";
            report+=L"\r\nMonitor HRESULT: "+std::to_wstring(static_cast<unsigned long>(m.status));
        }
#ifdef LJEQ_AUTO_DEVICE_ENROLL
        report+=L"\r\nAutomatic enrollment: ";report+=a.auto_enroll.status();
        report+=L"\r\nAutomatic enrollment exit code: "+std::to_wstring(a.auto_enroll.exit_code);
#endif
        report+=L"\r\nPreferred engine: LJ-EQ Native";
        if(!a.native_lab&&!a.live.active()&&!a.session.running()){
            const auto selection=normal_engine_selection(a,m);
            report+=L"\r\nNative availability: ";report+=ljeq::deployment::native_unavailable_text(selection.reason);
            report+=L"\r\nFallback route: ";
            report+=selection.engine==ljeq::deployment::RuntimeEngine::external?
                L"Equalizer APO eligible; audible processing not verified":L"unavailable or blocked; no automatic effect changes";
        }
        report+=L"\r\nExternal configuration present: ";report+=a.apo.installed()?L"yes":L"no";
        report+=L"\r\nStock external demo attenuation detected: ";report+=a.apo.factory_defaults()?L"yes":L"no (custom settings may still exist)";
        const auto diagnostic_eq=advanced(a);
        report+=L"\r\nAdaptive bass profile (0-3): "+std::to_wstring(ljeq::adaptive_bass_level(diagnostic_eq.dynamic));
        report+=L"\r\nEQ mode: ";report+=diagnostic_eq.domain==LJEQ_EQ_MS?L"M/S":diagnostic_eq.domain==LJEQ_EQ_LR?L"L/R":L"Stereo linked";
        report+=L"\r\nEQ first preamp dB: "+std::to_wstring(diagnostic_eq.first.preamp_db);
        if(diagnostic_eq.domain)report+=L"\r\nEQ second preamp dB: "+std::to_wstring(diagnostic_eq.second.preamp_db);
        report+=L"\r\nExternal selector available: ";report+=a.apo.selector_path().empty()?L"no":L"yes";
        report+=L"\r\nExternal link: ";report+=a.apo.linked()?L"yes":L"no";
        report+=L"\r\nExternal pre-mix hook: ";report+=a.apo.supports_pre_mix()?L"yes":L"no";
        report+=L"\r\nExternal write access root / profile (0 = OK): "+std::to_wstring(a.apo.write_access(true))+L" / "+std::to_wstring(a.apo.write_access(false));
        report+=L"\r\nExternal profile authorized: ";report+=!a.native_lab&&ljeq::deployment::allow_external_profile(m.native)?L"yes":L"no";
        report+=L"\r\nEditor bypass: ";report+=a.model.draft().bypass?L"yes":L"no";
        report+=L"\r\nExternal last queue-to-store ms (not audible latency): "+std::to_wstring(a.apo.last_store_ms());
        report+=L"\r\nExternal last store quick retries: "+std::to_wstring(a.apo.last_store_retries());
        const auto external_stats=a.apo.diagnostics();
        report+=L"\r\nExternal session submitted / coalesced: "+std::to_wstring(external_stats.submitted)+L" / "+std::to_wstring(external_stats.coalesced);
        report+=L"\r\nExternal session rewritten / verified unchanged / unsuccessful cycles: "+std::to_wstring(external_stats.rewrites)+L" / "+std::to_wstring(external_stats.verified_only)+L" / "+std::to_wstring(external_stats.unsuccessful_cycles);
        report+=L"\r\nExternal unsuccessful cycles: superseded during retry / other unsuccessful: "+
            std::to_wstring(external_stats.superseded_retry_cycles)+L" / "+std::to_wstring(external_stats.terminal_write_cycles());
        report+=L"\r\nExternal last / max actual rewrite ms (not audible latency): "+std::to_wstring(external_stats.last_rewrite_ms)+L" / "+std::to_wstring(external_stats.max_rewrite_ms);
        report+=L"\r\nExternal session quick retries: "+std::to_wstring(external_stats.quick_retries);
        report+=L"\r\nExternal session watcher notifications OK / failed: "+std::to_wstring(external_stats.notifications)+L" / "+std::to_wstring(external_stats.notification_failures);
        report+=L"\r\nExternal recovery budget failures / limit: "+std::to_wstring(a.profile_recovery.failures())+L" / "+std::to_wstring(ljeq::RecoveryBudget::max_attempts);
        report+=L"\r\nExternal recovery exhausted: ";report+=a.profile_recovery.exhausted()?L"yes":L"no";
        report+=L"\r\nExternal recovery wait ms: "+std::to_wstring(a.profile_recovery.wait_ms(GetTickCount64()));
        report+=L"\r\nExternal recovery observed failures / recovered / manual requests: "+std::to_wstring(a.recovery_failures)+L" / "+std::to_wstring(a.recovery_successes)+L" / "+std::to_wstring(a.recovery_manual_requests);
        report+=L"\r\nAutomatic device profiles: ";report+=a.auto_device_profiles?L"enabled":L"disabled";
        report+=L"\r\nAutomatic device selection: ";report+=a.auto_device_result;
        report+=L"\r\nExternal profile write: ";report+=w==W::applied?L"stored":w==W::failed?L"failed":w==W::pending?L"pending":L"idle";
        report+=L"\r\nNative lab: ";report+=a.native_lab?L"yes":L"no";
        report+=L"\r\nVisual analysis: ";report+=a.minimized?L"suspended":L"visible";
        report+=L"\r\nMinimized cable UI ticks skipped (session): "+std::to_wstring(a.minimized_live_visual_ticks_skipped);
        // On-demand process-only resource evidence. No sampler, timers,
        // audio-worker changes, persistent log or system-wide enumeration.
        PROCESS_MEMORY_COUNTERS_EX process_memory{};
        process_memory.cb=sizeof(process_memory);
        if(K32GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&process_memory),sizeof(process_memory))){
            report+=L"\r\nStudio working set / peak / private commit KiB: "+
                std::to_wstring(process_memory.WorkingSetSize/1024)+L" / "+
                std::to_wstring(process_memory.PeakWorkingSetSize/1024)+L" / "+
                std::to_wstring(process_memory.PrivateUsage/1024);
        }else report+=L"\r\nStudio memory counters: unavailable";
        FILETIME created{},exited{},kernel{},user{};
        if(GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)){
            const auto ticks=[](const FILETIME& t){ULARGE_INTEGER n{};n.LowPart=t.dwLowDateTime;n.HighPart=t.dwHighDateTime;return n.QuadPart;};
            report+=L"\r\nStudio CPU time user / kernel ms: "+std::to_wstring(ticks(user)/10000)+L" / "+std::to_wstring(ticks(kernel)/10000);
        }else report+=L"\r\nStudio CPU time: unavailable";
        report+=L"\r\nResource sample monotonic ms: "+std::to_wstring(GetTickCount64());
        report+=L"\r\nResource counters exclude the Windows audio engine and external APO host.";
#ifdef LJEQ_NATIVE_PREFLIGHT
        if(a.native_report&&a.native_requested.matches(m)&&!a.live.active()&&!a.session.running()){
            report+=L"\r\nÚltima revisión para prueba nativa: ";report+=native_trial_status(a,m);
            const auto stages=ljeq::windows::preflight_stage_summary(*a.native_report,m.id);
            if(!stages.empty())report+=L"\r\nLast native preflight (historical read-only evidence): "+stages;
        }
        if(!a.native_fallback_notice.empty())report+=L"\r\nLast native recovery: "+a.native_fallback_notice;
        if(a.native_route){
            const auto n=a.native_route->snapshot();
            report+=L"\r\nNative requested / stored / revision: "+std::to_wstring(n.requested)+L" / "+std::to_wstring(n.stored)+L" / "+std::to_wstring(n.revision);
            report+=L"\r\nNative HRESULT: "+std::to_wstring(static_cast<unsigned long>(n.status));
            report+=L"\r\nNative static confirmed writes / superseded edits: "+std::to_wstring(n.confirmed_writes)+L" / "+std::to_wstring(n.superseded_edits);
            if(n.confirmed_writes){
                report+=L"\r\nNative submit-to-confirmed-store last / max us: "+std::to_wstring(n.last_submit_to_store_us)+L" / "+std::to_wstring(n.max_submit_to_store_us);
                report+=L"\r\nNative last successful attempt resolver / commit us: "+std::to_wstring(n.last_resolve_us)+L" / "+std::to_wstring(n.last_commit_us);
                report+=L"\r\nResolver may begin before the final coalesced edit. These durations are not additive or audible latency.";
            }else report+=L"\r\nNative control latency: no confirmed static write";
        }
#endif
        report+=L"\r\nStored revisions are not physical listening verification.\r\n";
        const auto bytes=(report.size()+1)*sizeof(wchar_t);
        auto memory=GlobalAlloc(GMEM_MOVEABLE,bytes);if(!memory)return false;
        void* dst=GlobalLock(memory);if(!dst){GlobalFree(memory);return false;}
        std::memcpy(dst,report.c_str(),bytes);GlobalUnlock(memory);
        if(!OpenClipboard(hwnd)){GlobalFree(memory);return false;}
        const bool ok=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,memory)!=nullptr;
        CloseClipboard();if(!ok)GlobalFree(memory);return ok;
    }catch(...){return false;}
}
// Explicit snapshot analysis; no callbacks, route changes or profile writes.
void show_spectrum_advice(HWND hwnd,App& a){
    // Use the existing latest measurement only. Never start capture or use
    // a frozen display, generated test tone or temporary solo/diagnostic.
    ljeq::StudioSession::Reading reading{};
    if(!a.session.running()&&!a.solo&&!a.audio_probe){
        if(a.live.active())reading=a.live.read();
        else if(a.monitor.running()){
            const auto current=a.monitor.read();
            if(current.status==S_OK&&current.id==a.output_id&&current.rate==a.live_rate)reading=current.audio;
        }
    }
    const auto& spec=reading.analysis.spectrum;
    ljeq::SpectrumAdvice report{};
    if(!reading.running||reading.analysis.spectrum_status!=LJEQ_OK||!spec.end_frame||
       spec.dropped_frames||spec.gaps||spec.bins>LJEQ_SPECTRUM_MAX_BINS||
       !ljeq::spectrum_advice_linear(std::span<const float>(spec.left,spec.bins),std::span<const float>(spec.right,spec.bins),spec.fft_size,spec.rate,report)){
        studio_ui::message(hwnd,L"LJ Intelligence · Espectro",L"No hay una captura válida sin pérdidas. Reproduce música por una ruta de medición existente. Audio sin cambios.");return;
    }
    if(!report.signal){studio_ui::message(hwnd,L"LJ Intelligence · Espectro",L"Señal demasiado débil para describir esta captura. Audio sin cambios.");return;}
    wchar_t line[320]{};
    swprintf_s(line,L"Máximo espectral L: %.1f dBFS\nMáximo espectral R: %.1f dBFS\nIntervalo visual más destacado: %.0f–%.0f Hz\nResolución FFT: %.1f Hz por bin\n",report.left_db,report.right_db,report.lo_hz,report.hi_hz,double(spec.rate)/spec.fft_size);
    std::wstring body=line;
    body+=L"\nÚltima captura disponible, no una medición de toda la canción. Los intervalos visuales pueden compartir bins, especialmente en graves. No es potencia integrada, pico real ni diagnóstico de balance. Ningún ajuste aplicado.";
    studio_ui::message(hwnd,L"LJ Intelligence · Espectro",body.c_str());
}
void show_audio_advice(HWND hwnd,const App& a){
    const auto& settings=a.model.draft();
    if(a.domain||settings.bypass||settings.mode!=LJEQ_STEREO||settings.width!=100||settings.balance!=0){
        studio_ui::message(hwnd,L"LJ Intelligence",L"El análisis inicial requiere EQ activo, estéreo enlazado y controles estéreo neutros. No se ha cambiado tu configuración.");
        return;
    }
    ljeq::Headroom headroom{};
    if(!settings.count||settings.count>LJEQ_MAX_BANDS||!ljeq::estimate_headroom(settings,a.live_rate,headroom)){
        studio_ui::message(hwnd,L"LJ Intelligence",L"No se pudo calcular una respuesta válida. Audio sin cambios.");return;
    }
    std::array<ljeq::AdvisorBand,LJEQ_MAX_BANDS> bands{};
    for(unsigned i=0;i<settings.count;++i){const auto& b=settings.bands[i];bands[i]={b.hz,b.gain_db,b.enabled!=0};}
    ljeq::AudioAdvice report{};
    if(!ljeq::audio_advice(headroom.peak_db,settings.preamp_db,std::span<const ljeq::AdvisorBand>(bands.data(),settings.count),report)){
        studio_ui::message(hwnd,L"LJ Intelligence",L"No hay datos válidos para recomendar ajustes.");return;
    }
    wchar_t line[256]{};
    ljeq::PeakContributions peak{};
    if(!ljeq::peak_contributions(settings,a.live_rate,peak)){
        studio_ui::message(hwnd,L"LJ Intelligence",L"No se pudo calcular el aporte de las bandas.");return;
    }
    const auto trim=ljeq::playback_attenuation(advanced(a),a.live_rate);
    swprintf_s(line,L"Preamp actual %+.1f dB   ·   Sugerido %+.1f dB\r\n",
               report.current_preamp_db,report.recommended_preamp_db);
    std::wstring body=line;
    if(peak.peak_db>=.05){
        swprintf_s(line,L"Realce combinado %+.1f dB a %.1f Hz (%u Hz de muestreo)\r\n",
                   peak.peak_db,peak.hz,a.live_rate);
        body+=line;
        if(peak.strongest[0].db>0)body+=L"Mayores aportes en esa frecuencia\r\n";
        for(const auto& band:peak.strongest){
            if(band.db<=0)break;
            swprintf_s(line,L"  Banda %02u   ·   %.1f Hz   ·   %+.1f dB\r\n",
                       band.index+1,settings.bands[band.index].hz,band.db);
            body+=line;
        }
        if(std::abs(peak.other_db)>=.05){
            swprintf_s(line,L"  Resto de las bandas   ·   %+.1f dB\r\n",peak.other_db);body+=line;
        }
        if(peak.strongest[1].db>0&&trim>=1.)
            body+=L"Para recuperar nivel, prueba a reducir uno de esos realces y compara A/B.\r\n";
    }else body+=L"Sin realces combinados apreciables.\r\n";
    swprintf_s(line,L"\r\nCon protección automática del cable o perfil APO externo\r\n"
                   L"Atenuación adicional %.1f dB   ·   Preamp efectivo %+.1f dB\r\n",
                   trim,settings.preamp_db-trim);
    body+=line;
    if(report.margin_limited)body+=L"El preamp manual por sí solo no cubre el realce.\r\n";
    body+=L"El preamp sugerido contempla varias tasas de muestreo. Estimación estática, sin medir la música ni cambiar el perfil.";
    studio_ui::message(hwnd,L"LJ Intelligence",body.c_str());
}
void audio_diagnostic(HWND hwnd,App& a){
    if(a.native_lab)return;
    cancel_audio_probe(a);cancel_solo(a);
    const auto m=a.monitor.read();
    if(!ljeq::deployment::allow_external_profile(m.native)){
        SetWindowTextW(a.status,L"No se autoriza una prueba del APO externo mientras el APO propio esté presente o sin clasificar.");return;
    }
    a.apo.discover();
    using E=studio_ui::EndpointEffect;using W=studio_ui::ApoLink::WriteState;
    const wchar_t* effect=m.effect==E::post_mix?L"Post-mix registrado":m.effect==E::pre_mix?L"Pre-mix registrado":m.effect==E::disabled?L"Mejoras desactivadas":m.effect==E::absent?L"No registrado":L"No determinado";
    const auto state=a.apo.state();
    std::wstring report=L"Salida: "+(m.name.empty()?std::wstring(L"No detectada"):m.name);
    report+=L"\nGUID: "+std::wstring(m.guid.begin(),m.guid.end());
    report+=L"\nFormato: "+std::to_wstring(m.rate)+L" Hz / "+std::to_wstring(m.channels)+L" canales";
    report+=L"\nEfecto: "+std::wstring(effect);
    report+=L"\nConfiguración: "+a.apo.config_path().wstring();
    report+=a.apo.linked()?L"\nInclude: vinculado":L"\nInclude: NO vinculado";
    report+=L"\nAcceso escritura raíz / perfil (0 = OK): "+std::to_wstring(a.apo.write_access(true))+L" / "+std::to_wstring(a.apo.write_access(false));
    report+=state==W::applied?L"\nÚltima escritura: verificada":state==W::failed?L"\nÚltima escritura: error":state==W::pending?L"\nÚltima escritura: pendiente":L"\nÚltima escritura: sin cambios";
    report+=L"\nBypass del canal editado: "+std::wstring(a.model.draft().bypass?L"Sí":L"No");
    const bool possible=audition_available(a,m)&&!ljeq::diagnostic_profile(advanced(a),a.live_rate,a.output_channels,a.output_guid,a.output_stage).empty();
    if(!possible){report+=L"\n\nNo se puede iniciar la prueba. Revisa el dispositivo, las mejoras y los permisos. En TIDAL desactiva el modo exclusivo.";studio_ui::message(hwnd,L"Diagnóstico de audio",report.c_str(),L"Entendido");return;}
    report+=L"\n\nReproduce música en modo compartido, a volumen bajo. La prueba añade -18 dB durante 8 segundos y luego restaura tu perfil. Si no oyes cambio, el efecto no está comprobado. No subas el volumen durante la prueba.";
    if(studio_ui::message(hwnd,L"Diagnóstico de audio",report.c_str(),L"Probar -18 dB",L"Cerrar")!=IDYES)return;
    const auto latest=a.monitor.read();
    if(latest.id!=m.id||latest.guid!=m.guid||latest.effect!=m.effect||latest.rate!=m.rate||
       latest.channels!=m.channels||!audition_available(a,latest)){
        SetWindowTextW(a.status,L"La ruta cambió. Vuelve a comprobar la salida antes de probar el audio.");return;
    }
    a.audio_probe=true;a.probe_deadline=GetTickCount64()+8000;if(a.gain_slider)EnableWindow(a.gain_slider,FALSE);sync_console_bank(a);a.system_dirty=true;a.next_profile_retry=0;submit_system_profile(a,true);
    SetWindowTextW(a.status,L"Prueba solicitada: -18 dB durante 8 s | No subas el volumen");
}
void open_cable(HWND hwnd,App& a,const studio_ui::auto_output::Route& route,bool automatic){
    if(!route.input.mix||!route.output.mix)return;
    if(a.domain&&route.output.mix->channels!=2){SetWindowTextW(a.status,L"L/R y M/S requieren una ruta estéreo");return;}
    if(a.live.active()){
        a.live.stop();a.reading={};clear_spectrum_hold(hwnd,a);
    }else if(!pause_default(hwnd,a))return;
    const auto settings=a.model.draft();a.live_rate=route.input.mix->rate;a.curve_valid=false;
    if(!a.model.bind(a.live_rate,settings)||!a.live.start(route.input,route.output,advanced(a),route.master)){
        finish_route(hwnd,a,L"No se pudo iniciar la ruta");return;
    }
    if(automatic){
        a.auto_output_id=route.output.id;a.auto_master_id=route.master;a.auto_capture_id=route.input.id;
    }else a.auto_paused=true;
    const auto& fmt=*route.output.mix;
    a.live_output_id=route.output.id;
    a.live_device=route.output.name;
    a.live_format=std::to_wstring(fmt.rate)+L" Hz / "+std::to_wstring(fmt.valid_bits)+L" bits"+(fmt.type==ljeq::SampleType::ieee_float?L" flotante":L" PCM")+L" / "+std::to_wstring(fmt.channels)+L" canales";
    if(a.live.discrete())a.live_format=L"5.1 → Estéreo · "+a.live_format;
    if(!SetTimer(hwnd,signal_timer,50,nullptr)){finish_route(hwnd,a,L"No se pudo iniciar el monitor");return;}
    SetWindowTextW(a.route,L"Detener audio");EnableWindow(a.domain_button,a.live.supports_split());EnableWindow(a.test,FALSE);InvalidateRect(a.route,nullptr,FALSE);SetWindowTextW(a.status,L"Iniciando WASAPI...");
}
void automatic_output_tick(HWND hwnd,App& a){
    if(!a.background_services||a.native_lab||a.auto_paused||a.session.running()||
       a.dependency_prompt||a.dependency.running()||!IsWindowEnabled(hwnd))return;
    const bool following=!a.auto_output_id.empty();
    if(a.return_starting)return;
    if(!a.return_checked&&!following&&!a.live.active()){
        const auto id=a.monitor.read().id;
        if(id.empty())return;
        a.return_checked=true;
        try{
            auto saved=studio_ui::handoff::previous(a.session_path);
            if(!saved.cable.empty()&&saved.physical==id&&saved.cable!=id)a.return_path=std::move(saved);
            else if(!saved.cable.empty())studio_ui::handoff::forget(a.session_path);
        }catch(...){}
    }
    const bool returning=!a.return_path.cable.empty();
    if(!following&&(a.live.active()||(!returning&&!a.monitor.cable_default())))return;
    if(following&&!a.live.active())return; // signal_tick owns worker failure cleanup
    const auto now=GetTickCount64();
    try{
        if(!a.output_watcher)a.output_watcher=std::make_unique<studio_ui::auto_output::Watcher>();
        auto& recovery=a.output_recovery;
        if(const auto event=a.output_watcher->take()){
            recovery.changed((event&studio_ui::auto_output::Events::arrived)!=0);
            if(a.output_scan.valid())a.stale_output_scan=true;
        }
        if(!a.output_scan.valid()){
            if(!recovery.begin(now,following,a.output_watcher->watching()))return;
            a.stale_output_scan=false;
            a.output_scan=std::async(std::launch::async,studio_ui::auto_output::discover,
                                     a.auto_output_id,recovery.unavailable,a.auto_master_id,a.auto_capture_id,
                                     a.return_path.cable,a.return_path.physical,false);
            return;
        }
        if(a.output_scan.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        const auto route=a.output_scan.get();
        if(a.stale_output_scan){recovery.next=0;return;}
        if(returning){
            const auto saved=a.return_path;
            a.return_path={};
            if(route.master!=saved.cable||route.output.id.empty()||a.monitor.read().id!=saved.physical)return;
            open_cable(hwnd,a,route,true);
            if(a.live.active()){a.return_path=saved;a.return_starting=true;}
            return;
        }
        if(route.unchanged){
            if(!route.blocked_present)recovery.unavailable.clear();
            return;
        }
        if(route.direct){
            if(following)finish_route(hwnd,a,L"Salida directa de Windows");
            return;
        }
        if(route.output.id.empty()){
            recovery.next=now+1200;
            if(!following){
                a.monitor_label=L"Buscando salida física";
                set_text_if_changed(a.status,L"Buscando CABLE Output y una salida física compatible");
            }
            return;
        }
        if(following&&a.auto_output_id==route.output.id&&a.auto_master_id==route.master&&
           a.auto_capture_id==route.input.id)return;
        if(!following&&a.monitor.read().id!=route.master)return;
        if(route.output.id==recovery.unavailable)return;
        open_cable(hwnd,a,route,true);
        InvalidateRect(hwnd,nullptr,FALSE);
    }catch(...){a.output_recovery.next=now+3000;}
}
void toggle_route(HWND hwnd,App& a){
    if(a.native_lab){
#ifdef LJEQ_NATIVE_PREFLIGHT
        // Even a blocked command-line trial needs a way to refresh its
        // read-only scan. The route picker and external writes stay closed.
        native_status_dialog(hwnd,a);
#else
        SetWindowTextW(a.status,L"Prueba APO propio: no se permite cambiar al motor externo. Cierra y reabre Studio.");
#endif
        return;
    }
    using LR=studio_ui::live_detail::LiveRoute;
    if(a.live.active()){a.auto_paused=true;finish_route(hwnd,a,L"Audio detenido · Pulsa Usar salida automática para reanudar");return;}
    cancel_audio_probe(a);
    if(a.session.running())stop_signal(hwnd,a,L"Prueba de señal detenida");
    try{
        studio_ui::RouteDialog route;
        route.default_name=a.monitor.read().name;
        a.apo.discover();route.apo_installed=a.apo.installed();route.apo_linked=a.apo.linked();route.apo_selector=a.apo.selector_path().wstring();
        route.apo_upgrade=a.apo.needs_pre_mix_upgrade();
        const auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_AUDIO_ROUTE),hwnd,studio_ui::route_proc,reinterpret_cast<LPARAM>(&route));
        if(result==IDC_SYSTEM_DIAG){audio_diagnostic(hwnd,a);return;}
#ifdef LJEQ_NATIVE_PREFLIGHT
        if(result==IDC_NATIVE_STATUS){native_status_dialog(hwnd,a);return;}
#endif
        if(result==IDC_SYSTEM_USE){
            a.auto_paused=false;a.output_recovery={};a.stale_output_scan=true;
            if(a.monitor.cable_default()){
                notify_editor(hwnd,a,L"Buscando salida automática");
                automatic_output_tick(hwnd,a);return;
            }
        }
        if(result==IDC_SYSTEM_LINK||result==IDC_SYSTEM_USE){
            if(!ljeq::deployment::allow_external_profile(a.monitor.read().native)){
                studio_ui::message(hwnd,L"Motor de respaldo",
                    L"No se autoriza vincular ni publicar filtros externos: el inventario del APO propio está incompleto o contiene un efecto nativo. "
                    L"Selecciona una salida física activa en Windows, vuelve a abrir Audio y consulta Copiar diagnóstico del motor. No se han modificado los controladores.",L"Entendido");return;
            }
            a.profile_recovery.reset();a.profile_retry_outstanding=false;
            if(!a.apo.installed()){offer_dependency(hwnd,a);return;}
            if(result==IDC_SYSTEM_LINK){
                const auto before=a.monitor.read();
                if(studio_ui::message(hwnd,L"Vincular Equalizer APO",
                    L"Studio añadirá una referencia a LJ-EQ-Studio.txt en el archivo compartido config.txt de Equalizer APO. "
                    L"Esto permite aplicar tus filtros en las salidas configuradas. Baja el volumen antes de continuar.",
                    L"Vincular",L"Cancelar",true)!=IDYES)return;
                const auto current=a.monitor.read();
                if(!current.endpoint_ready||current.cable||current.id.empty()||current.id!=before.id||
                   current.guid.empty()||current.guid!=before.guid||
                   !ljeq::deployment::allow_external_profile(current.native)||
                   !ljeq::deployment::allow_external_profile(studio_ui::native_presence(current.guid))){
                    studio_ui::message(hwnd,L"Equalizer APO",L"No se pudo confirmar la salida física y sus efectos. Revisa la ruta antes de vincular.");
                    return;
                }
                if(!a.apo.connect_existing()){
                    studio_ui::message(hwnd,L"Equalizer APO",L"No se pudo vincular la configuración. Revisa que la carpeta config de Equalizer APO permita escritura y que no exista otro archivo llamado LJ-EQ-Studio.txt.",L"Entendido");
                    return;
                }
            }
#ifdef LJEQ_AUTO_DEVICE_ENROLL
            if(result==IDC_SYSTEM_USE)a.auto_enroll.retry(a.monitor.read().guid);
#endif
            start_default(a);a.system_dirty=true;return;
        }
        if(result!=IDOK){
            if(result!=IDCANCEL)SetWindowTextW(a.status,L"No se pudo abrir la selección de dispositivos");
            return;
        }
        const auto current=a.monitor.read();
        studio_ui::auto_output::Route chosen;
        chosen.input=route.input;chosen.output=route.output;
        if(current.cable)chosen.master=current.id;
        open_cable(hwnd,a,chosen,false);
    }catch(...){finish_route(hwnd,a,L"Error al configurar la ruta de audio");}
}
void signal_tick(HWND hwnd,App& a){
    using LR=studio_ui::live_detail::LiveRoute;
    if(a.live.status()==LR::State::failed){
        // A disconnected or busy headset must not block the other outputs.
        if(!a.auto_output_id.empty()){
            a.output_recovery.failed(a.auto_output_id,GetTickCount64());
            a.stale_output_scan=true;
        }
        wchar_t text[160]{};swprintf_s(text,L"Ruta detenida | HRESULT 0x%08lX | fallo %u",static_cast<unsigned long>(a.live.last_error()),a.live.fault_code());
        finish_route(hwnd,a,text);return;
    }
    if(a.live.active()){
        if(a.return_starting&&a.live.status()==LR::State::playing){
            bool switched=false;
            try{
                studio_ui::handoff::Defaults system;
                const auto& saved=a.return_path;
                switched=system.connect()&&system.move(saved.physical,saved.cable,saved.console,true);
                if(switched)studio_ui::handoff::forget(a.session_path);
            }catch(...){}
            a.return_starting=false;a.return_path={};
            if(!switched){finish_route(hwnd,a,L"Salida directa de Windows");return;}
        }
        // The live worker owns playback and continuity supervision. Keep the
        // timer and failure handling, but skip hidden-window meter snapshots,
        // status formatting and repaint requests. Restore resumes on the next tick.
        if(a.minimized){++a.minimized_live_visual_ticks_skipped;return;}
        publish_reading(a,a.live.read());
        if(a.live.status()==LR::State::playing){
            const auto& meter=a.reading.meter.audio.audio;
            const bool measured=a.reading.meter_status==LJEQ_OK&&meter.frames>0;
            const bool signal=measured&&std::max(meter.peak_l,meter.peak_r)>0.00001f;
            const auto profile=advanced(a);
            std::wstring text=graph_source(a);
            if(!a.live.edit_rejected()&&a.live.processed()==a.live.requested()){
                text+=a.domain==LJEQ_EQ_LR?L" · L/R":a.domain==LJEQ_EQ_MS?L" · M/S":L" · Enlazado";
                if(profile.first.bypass)text+=!a.domain?L" · EQ omitido":a.domain==LJEQ_EQ_LR?L" · L omitido":L" · Mid omitido";
                if(a.domain&&profile.second.bypass)text+=a.domain==LJEQ_EQ_LR?L" · R omitido":L" · Side omitido";
                if(profile.dynamic_enabled())text+=L" · Dinámica";
                if(const auto level=ljeq::adaptive_bass_level(profile.dynamic)){
                    text+=L" · Graves adaptativos · ";text+=ljeq::adaptive_bass_names[level];
                }
                if(a.live.attenuation_db()>.05){
                    wchar_t margin[48]{};
                    swprintf_s(margin,L" · Margen −%.1f dB",a.live.attenuation_db());
                    text+=margin;
                }
            }
            if(measured)text+=signal?L" · Señal":L" · Silencio";
            const float gain=a.reading.meter.audio.limiter_min_gain;
            if(measured&&gain>0&&gain<0.999f){
                wchar_t reduction[48]{};
                swprintf_s(reduction,L" · Limitador %.1f dB",20.0*std::log10(gain));
                text+=reduction;
            }
            if(a.live.missing_frames()||a.live.dropped_frames()||a.live.discontinuities())
                text+=L" · Faltan "+std::to_wstring(a.live.missing_frames())+L" / perdidos "+std::to_wstring(a.live.dropped_frames())+L" / cortes "+std::to_wstring(a.live.discontinuities());
            text+=L" · "+a.live_device+L" · "+a.live_format;
            // Meter reports processed output, not the original streaming codec.
            set_text_if_changed(a.status,text.c_str());
        }
        InvalidateRect(hwnd,nullptr,FALSE);return;
    }
    if(a.live.status()==LR::State::stopped&&!a.session.running()&&IsWindowEnabled(a.test)==FALSE){finish_route(hwnd,a,L"Ruta de audio detenida");return;}

    if(!a.session.running())return;
    if(a.session_pending){
        const auto rc=a.session.submit(advanced(a));
        if(rc==LJEQ_OK)a.session_pending=false;
        else if(rc!=LJEQ_BUSY){stop_signal(hwnd,a,L"Prueba detenida: error de control DSP");return;}
    }
    for(unsigned i=0;i<test_frames;++i){
        const double t=double((a.signal_position+i)%test_rate)/test_rate;
        const float v=static_cast<float>(.03*std::sin(2*std::numbers::pi*80*t)+.06*std::sin(2*std::numbers::pi*997*t)+.02*std::sin(2*std::numbers::pi*6000*t));
        a.signal_in[2*i]=v;a.signal_in[2*i+1]=.8f*v;
    }
    const auto result=a.session.process(a.signal_in,a.signal_out,test_frames);
    if(result.status!=LJEQ_OK&&result.status!=LJEQ_CLIPPED){stop_signal(hwnd,a,L"Prueba detenida: error de procesamiento DSP");return;}
    a.signal_position+=test_frames;publish_reading(a,a.session.read());
    // Timer-driven synthetic PCM only; the processed buffer is discarded.
    const auto& l=a.reading.analysis.loudness;
    if(ljeq::analysis::incomplete(l))SetWindowTextW(a.status,L"Prueba silenciosa | Pérdida de análisis o límite de historial: reinicia");
    else if(result.status==LJEQ_CLIPPED)SetWindowTextW(a.status,L"Prueba silenciosa | Saturación detectada");
    else set_text_if_changed(a.status,L"Prueba PCM interna | 48 kHz estéreo | Sin salida física");
    InvalidateRect(hwnd,nullptr,FALSE);
}
// Sample only the visible full-console footer, at most once every two
// seconds. The existing UI timer remains unchanged; no sampler thread.
void system_usage_tick(HWND hwnd,App& a){
    if(a.minimized||!IsWindowVisible(hwnd)||IsIconic(hwnd))return;
    const auto now=GetTickCount64();
    if(now<a.next_system_usage)return;
    a.next_system_usage=now+2000;
    const auto r=studio(hwnd).console().system_usage();
    if(!r.w){a.system_usage_sampler.reset();a.system_usage={};return;}
    const auto next=a.system_usage_sampler.sample();
    if(next==a.system_usage)return;
    a.system_usage=next;
    const auto d=dpi(hwnd);
    RECT dirty{d.px(r.x-2),d.px(r.y),d.px(r.x+r.w),d.px(r.y+r.h)};
    InvalidateRect(hwnd,&dirty,FALSE);
}
void quit_editor(HWND hwnd,App& a){
    // A failed save or a cancelled exit must always leave an accessible UI.
    if(!IsWindowVisible(hwnd)||IsIconic(hwnd))a.tray.restore(hwnd);
    if(a.dependency.running()||a.dependency_prompt){
        notify_editor(hwnd,a,L"Espera a que termine la instalación",true);
        return;
    }
    if(!a.hifi_workspace.flush()){
        notify_editor(hwnd,a,L"No se pudieron guardar los perfiles Hi-Fi",true);
        return;
    }
    if(!save_session(a)&&studio_ui::message(hwnd,L"No se pudo guardar la sesión",
        L"Si cierras ahora, puedes perder los últimos cambios. Guarda un perfil manualmente o conserva la aplicación abierta.",
        L"Cerrar sin guardar",L"Conservar",true)!=IDYES)return;
    if(a.background_services&&!a.native_lab){
        bool ready=false;
        try{
            ready=studio_ui::handoff::leave(a.session_path,a.live_output_id,
                a.live.active()||a.monitor.cable_default()||!a.auto_output_id.empty());
        }catch(...){}
        if(!ready){
            notify_editor(hwnd,a,L"Windows no confirmó el cambio de salida. LJ-EQ sigue activo para conservar el audio.",true);
            return;
        }
    }
    DestroyWindow(hwnd);
}
// SetMenu, control layout and focus changes dispatch synchronous messages.
// A nested paint/measure callback must not reserve all the profile, meter
// and undo temporaries used only by commands on every level of the stack.
__declspec(noinline) LRESULT editor_command(HWND hwnd,App* a,WPARAM wp,LPARAM lp);
__declspec(noinline) LRESULT editor_size(HWND hwnd,App* a,WPARAM wp){
    if(a->status&&(IsWindowVisible(hwnd)||wp==SIZE_MINIMIZED)){
        const bool minimized=wp==SIZE_MINIMIZED;
        if(a->minimized!=minimized){
            a->minimized=minimized;
            if(!minimized)a->tray.remove(hwnd);
            a->system_usage_sampler.reset();a->system_usage={};a->next_system_usage=0;
            a->monitor.set_analysis_enabled(!minimized);
            a->live.set_visuals_enabled(!minimized);
            if(a->background_services)SetTimer(hwnd,system_timer,minimized?250:50,nullptr);
            if(minimized){
                static const ljeq::StudioSession::Reading empty{};
                a->reading=empty;clear_spectrum_hold(hwnd,*a);
                a->main_canvas.release_surface();a->control_canvas.release_surface();
                a->main_buffer.release();a->control_buffer.release();a->curve_cache.release();
                if(a->session_dirty)save_session(*a);
            }else{a->next_spectrum_sample=0;a->next_idle_visual=0;a->startup_deadline=0;}
        }
    }
    if(wp!=SIZE_MINIMIZED&&a->status&&!a->switching_menu){
        if(a->dragging){a->dragging=false;if(GetCapture()==hwnd)ReleaseCapture();}
        layout(hwnd,*a);
        // Keep geometry current. Let USER32 merge intermediate paints
        // between display frames. WM_EXITSIZEMOVE always flushes the final size.
        InvalidateRect(hwnd,nullptr,FALSE);
        if(IsWindowVisible(hwnd)&&(!a->resizing||drag_frame_due(*a)))
            RedrawWindow(hwnd,nullptr,nullptr,RDW_UPDATENOW|RDW_ALLCHILDREN);
    }
    return 0;
}
LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_NCCREATE){auto c=reinterpret_cast<CREATESTRUCTW*>(lp);SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(c->lpCreateParams));}
    auto* a=reinterpret_cast<App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(!a)return DefWindowProcW(hwnd,msg,wp,lp);
    if(a->tray.handle(hwnd,msg,wp,lp))return 0;
    switch(msg){
    case WM_CREATE:
        if(!create(hwnd,*a))return -1;
        update_display_mode(hwnd,*a,true);
        if(a->background_services){
            start_default(*a);if(!a->minimized)update_tick(*a);
            if(!SetTimer(hwnd,system_timer,a->minimized?250:50,nullptr))return -1;
        }
        return 0;
    case WM_GETMINMAXINFO:{auto* m=reinterpret_cast<MINMAXINFO*>(lp);const auto d=dpi(hwnd);RECT r{0,0,d.px(420),d.px(240)};AdjustWindowRectExForDpi(&r,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,GetMenu(hwnd)!=nullptr,WS_EX_CONTROLPARENT,d.dpi?d.dpi:96);m->ptMinTrackSize={r.right-r.left,r.bottom-r.top};return 0;}
    case WM_DPICHANGED:{
        a->dragging=false;if(GetCapture()==hwnd)ReleaseCapture();
        const auto* r=reinterpret_cast<const RECT*>(lp);sync_fonts(hwnd,*a);
        SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
        // USER32 caches owner-draw measurements. Rebuild at the new DPI,
        // but never destroy a menu while its native tracking loop is active.
        if(a->main_menu(hwnd)){
            if(a->menu_loop_active)a->menu_dpi_dirty=true;
            else a->menu_dpi_dirty=!install_main_menu(hwnd,*a);
        }
        update_display_mode(hwnd,*a,true);
        if(a->status)layout(hwnd,*a);
        RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_NOERASE);
        return 0;
    }
    case WM_DISPLAYCHANGE:
        update_display_mode(hwnd,*a,true);a->curve_valid=false;
        if(a->dragging){a->dragging=false;if(GetCapture()==hwnd)ReleaseCapture();}
        if(a->status)layout(hwnd,*a);InvalidateRect(hwnd,nullptr,FALSE);return 0;
    case WM_MOVE:update_display_mode(hwnd,*a);break;
    case WM_ENTERSIZEMOVE:a->next_drag_visual={};a->resizing=true;a->clear_graph_hover();break;
    case WM_EXITSIZEMOVE:
        a->resizing=false;a->next_drag_visual={};
        if(!IsIconic(hwnd))RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_NOERASE);
        break;
    case WM_SIZE:return editor_size(hwnd,a,wp);
    case WM_ERASEBKGND:return 1;
    case WM_CTLCOLORSTATIC:{auto dc=reinterpret_cast<HDC>(wp);const auto child=reinterpret_cast<HWND>(lp);SetTextColor(dc,muted);SetBkMode(dc,TRANSPARENT);return reinterpret_cast<LRESULT>((child==a->status&&!studio(hwnd).console().enabled())?a->background:a->field_background);}
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:{auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,fg);SetBkColor(dc,panel);return reinterpret_cast<LRESULT>(a->field_background);}
    case WM_MEASUREITEM:{auto* m=reinterpret_cast<MEASUREITEMSTRUCT*>(lp);if(m&&measure_menu(hwnd,*m,a->menu_paint_items,a->pending_menu_paint_items))return TRUE;if(m&&m->CtlType==ODT_COMBOBOX&&(m->CtlID==count_id||m->CtlID==kind_id||m->CtlID==preset_id)){m->itemHeight=dpi(hwnd).px(32);return TRUE;}break;}
    case WM_INITMENUPOPUP:{
        const auto menu=reinterpret_cast<HMENU>(wp),root=a->main_menu(hwnd);
        if(!HIWORD(lp)&&menu&&root&&menu==GetSubMenu(root,2)){
            const auto mark=[&](UINT command,bool on){
                CheckMenuItem(menu,command,MF_BYCOMMAND|(on?MF_CHECKED:MF_UNCHECKED));
            };
            mark(phase_id,a->show_phase);mark(bypass_id,a->model.draft().bypass!=0);
        }else if(!HIWORD(lp)&&menu&&root&&menu==GetSubMenu(root,1)){
            CheckMenuItem(menu,room_cmd,MF_BYCOMMAND|(a->live.active()&&a->live.room_mix()!=ljeq::RoomMix{}?MF_CHECKED:MF_UNCHECKED));
            CheckMenuItem(menu,tone_cmd,MF_BYCOMMAND|(a->tone?MF_CHECKED:MF_UNCHECKED));
        }else if(!HIWORD(lp)&&menu){
            const auto first=GetMenuItemID(menu,0);
            if(first==adaptive_bass_base){
                const auto level=ljeq::adaptive_bass_level(a->dynamic);
                for(unsigned i=0;i<ljeq::adaptive_bass_names.size();++i)
                    CheckMenuItem(menu,first+i,MF_BYCOMMAND|(level==i?MF_CHECKED:MF_UNCHECKED));
            }
            if(first==night_base){
                const auto level=ljeq::night_level(a->dynamic);
                for(unsigned i=0;i<ljeq::night_names.size();++i)
                    CheckMenuItem(menu,night_base+i,MF_BYCOMMAND|(level==i?MF_CHECKED:MF_UNCHECKED));
            }
            if(first>=scene_base&&first<scene_base+scene_count){
                for(unsigned i=0;i<scene_steps;++i){
                    const bool selected=a->active_preset==first_scene+(first-scene_base)+i;
                    CheckMenuItem(menu,first+i,MF_BYCOMMAND|(selected?MF_CHECKED:MF_UNCHECKED));
                }
            }
        }
        break;
    }
    case WM_ENTERMENULOOP:a->menu_loop_active=true;break;
    case WM_EXITMENULOOP:
        a->menu_loop_active=false;
        if(a->menu_dpi_dirty)a->menu_dpi_dirty=!install_main_menu(hwnd,*a);
        if(a->status&&!IsIconic(hwnd)&&studio(hwnd).compact()!=(a->detached_menu!=nullptr))layout(hwnd,*a);
        break;
    case WM_MENUCHAR:
        if(const auto result=menu_mnemonic(reinterpret_cast<HMENU>(lp),static_cast<wchar_t>(LOWORD(wp)),a->menu_paint_items))return *result;
        break;
    case WM_DRAWITEM:if(lp&&draw_menu(hwnd,*reinterpret_cast<DRAWITEMSTRUCT*>(lp),a->background,a->field_background,a->menu_paint_items,a->pending_menu_paint_items))return TRUE;if(lp&&reinterpret_cast<DRAWITEMSTRUCT*>(lp)->CtlType!=ODT_MENU&&draw_control(*reinterpret_cast<DRAWITEMSTRUCT*>(lp),*a))return TRUE;break;
    case WM_SETCURSOR:
        if(LOWORD(lp)==HTCLIENT&&reinterpret_cast<HWND>(wp)==hwnd){
            POINT pt{};if(GetCursorPos(&pt)&&ScreenToClient(hwnd,&pt)){
                const auto d=dpi(hwnd);
                if(frozen_band_at(hwnd,*a,d.dip(pt.x),d.dip(pt.y))<LJEQ_MAX_BANDS||
                   studio(hwnd).console().band_at(d.dip(pt.x),d.dip(pt.y),a->model.draft().count)<a->model.draft().count){
                    SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;
                }
                if(a->dragging||hit_band(hwnd,*a,d.dip(pt.x),d.dip(pt.y))<a->model.draft().count){
                    const bool frequency=a->dragging?a->graph_drag.frequency:
                        (GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_SHIFT)&0x8000);
                    SetCursor(LoadCursorW(nullptr,frequency?IDC_SIZEWE:IDC_SIZENS));return TRUE;
                }
            }
        }break;
    case WM_LBUTTONDBLCLK:reset_node(hwnd,*a,dpi(hwnd).dip(GET_X_LPARAM(lp)),dpi(hwnd).dip(GET_Y_LPARAM(lp)));return 0;
    case WM_LBUTTONDOWN:{
        const auto x=dpi(hwnd).dip(GET_X_LPARAM(lp)),y=dpi(hwnd).dip(GET_Y_LPARAM(lp));
        const auto count=a->model.draft().count;
        const auto peak=frozen_band_at(hwnd,*a,x,y);
        if(peak<count){SendMessageW(hwnd,WM_COMMAND,console_select_base+peak,0);return 0;}
        const auto index=studio(hwnd).console().band_at(x,y,count);
        if(index<count){SendMessageW(hwnd,WM_COMMAND,console_select_base+index,0);return 0;}
        begin_drag(hwnd,*a,x,y,wp);return 0;
    }
    case WM_MOUSEMOVE:{
        const auto d=dpi(hwnd);const auto x=d.dip(GET_X_LPARAM(lp)),y=d.dip(GET_Y_LPARAM(lp));
        if(a->dragging){drag(hwnd,*a,x,y);return 0;}
        const auto l=studio(hwnd);
        const auto& s=a->model.draft();
        const auto hit=ljeq::nearest_band(l.graph(),s.bands,s.count,a->selected,x,y,13.);
        const auto next=hit<s.count?hit:LJEQ_MAX_BANDS;
        std::optional<ljeq::CurveProbe> probe;
        if(next==LJEQ_MAX_BANDS&&a->curve_valid&&!s.bypass&&!a->resizing)
            probe=l.probe(std::span(a->cached_curve).first(a->curve_count),x,y);
        if(a->hovered_band!=next||a->curve_probe!=probe){
            if(a->hovered_band==LJEQ_MAX_BANDS&&!a->curve_probe){
                TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
                if(!TrackMouseEvent(&track))return 0;
            }
            a->hovered_band=next;a->curve_probe=probe;
            InvalidateRect(hwnd,nullptr,FALSE);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if(a->hovered_band!=LJEQ_MAX_BANDS||a->curve_probe){
            a->clear_graph_hover();InvalidateRect(hwnd,nullptr,FALSE);
        }
        return 0;
    case WM_LBUTTONUP:
        if(a->dragging){
            const auto d=dpi(hwnd);
            drag(hwnd,*a,d.dip(GET_X_LPARAM(lp)),d.dip(GET_Y_LPARAM(lp)));
            finish_graph_drag(hwnd,*a);
        }
        return 0;
    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:finish_graph_drag(hwnd,*a);return 0;
    case WM_PAINT:paint(hwnd,*a);return 0;
    case WM_TIMER:
        if(wp==notice_timer){
            KillTimer(hwnd,notice_timer);a->notice[0]=0;InvalidateRect(hwnd,nullptr,FALSE);return 0;
        }
        if(wp==system_timer){automatic_output_tick(hwnd,*a);monitor_tick(hwnd,*a);if(!a->minimized){update_tick(*a);system_usage_tick(hwnd,*a);}return 0;}
        if(wp==signal_timer){signal_tick(hwnd,*a);return 0;}
        if(wp==autosave_timer){KillTimer(hwnd,autosave_timer);if(!save_session(*a)){SetWindowTextW(a->status,L"Falló el guardado automático | Guarda un perfil manualmente");notify_editor(hwnd,*a,L"Error de guardado automático",true);}return 0;}
        break;
    case WM_SYSCOMMAND:if((wp&0xfff0)>=0x1f30&&(wp&0xfff0)<=0x1f60){
        const UINT command=(wp&0xfff0)==0x1f30?undo_cmd:(wp&0xfff0)==0x1f40?redo_cmd:(wp&0xfff0)==0x1f50?store_a_cmd:compare_cmd;
        SendMessageW(hwnd,WM_COMMAND,command,0);return 0;
    }else if((wp&0xfff0)==0x1f20){
        studio_ui::message(hwnd,L"LJ-EQ | Audio de Windows y TIDAL",L"Deja tus audífonos o altavoces como salida predeterminada de Windows. LJ-EQ sigue el dispositivo cuando cambias de salida.\n\nPara oír el ecualizador en esa salida, activa el dispositivo en el Selector de dispositivos de Equalizer APO, sigue sus indicaciones de reinicio y pulsa «Vincular APO externo» en «Ruta de audio». Activa las mejoras de audio de Windows para ese dispositivo.\n\nEn TIDAL usa la salida del sistema y desactiva el modo exclusivo. Con CABLE Input como salida de Windows, Studio inicia la ruta automáticamente y sigue su volumen. Prioridad de salida: Bluetooth, audífonos y altavoces. Desactiva Escuchar este dispositivo en CABLE Output para evitar duplicados.",L"Entendido");return 0;
    }else if((wp&0xfff0)==0x1f10){
        update_clicked(hwnd,*a);return 0;
    }break;
    case WM_NOTIFY:{
        const auto* n=reinterpret_cast<const NMHDR*>(lp);
        if(n&&n->code==NM_CUSTOMDRAW){
            if(n->hwndFrom==a->gain_slider)return studio_ui::draw_gain_fader(*reinterpret_cast<const NMCUSTOMDRAW*>(lp),studio(hwnd).compact()?bg:panel);
            const auto dial=std::find(a->precision_dials.begin(),a->precision_dials.end(),n->hwndFrom);
            if(n->hwndFrom&&dial!=a->precision_dials.end()&&a->selected<a->model.draft().count)
                return studio_ui::draw_precision_dial(*reinterpret_cast<const NMCUSTOMDRAW*>(lp),panel,band_ink(*a,a->selected));
            const auto slider=std::find(a->band_faders.begin(),a->band_faders.end(),n->hwndFrom);
            if(n->hwndFrom&&slider!=a->band_faders.end()){
                const auto index=static_cast<unsigned>(slider-a->band_faders.begin());
                if(index>=a->model.draft().count)return CDRF_DODEFAULT;
                const bool selected=index==a->selected;
                return studio_ui::draw_gain_fader(*reinterpret_cast<const NMCUSTOMDRAW*>(lp),
                    selected?tint(band_ink(*a,index),panel,11):panel,band_ink(*a,index),selected);
            }
        }
        break;
    }
    case WM_VSCROLL:{
        const auto child=reinterpret_cast<HWND>(lp);
        const auto dial=std::find(a->precision_dials.begin(),a->precision_dials.end(),child);
        if(child&&dial!=a->precision_dials.end()){
            const unsigned i=static_cast<unsigned>(dial-a->precision_dials.begin());
            const auto code=LOWORD(wp);
            if(code==TB_ENDTRACK){
                const bool changed=a->dial_tracking>=0;a->dial_tracking=-1;
                if(changed)submit_system_profile(*a,true);
                return 0;
            }
            auto settings=a->model.draft();
            if(a->syncing_fields)return 0;
            if(!a->session_ready||!studio(hwnd).console().inspector_visible()||a->selected>=settings.count||settings.bypass||!settings.bands[a->selected].enabled||a->solo||a->audio_probe||a->dragging){
                a->dial_tracking=-1;fields(*a);return 0;
            }
            if(code>TB_ENDTRACK)return 0;
            auto& b=settings.bands[a->selected];
            const int tick=ljeq::dial_ticks-static_cast<int>(SendMessageW(child,TBM_GETPOS,0,0));
            const auto kind=precision_kind(i,b);
            double* value=i==0?&b.hz:i==1?&b.gain_db:b.kind==LJEQ_BELL?&b.q:&b.slope;
            if(tick!=ljeq::dial_position(kind,*value)){
                *value=ljeq::dial_value(kind,tick);
                const bool grouped=code==TB_THUMBTRACK||code==TB_THUMBPOSITION;
                const bool continuing=grouped&&a->dial_tracking==int(i);
                const bool accepted=continuing?continue_gesture(hwnd,*a,settings,MovingControl::dial):
                    commit_band_edit(hwnd,*a,settings,true);
                if(accepted)a->dial_tracking=grouped?int(i):-1;
                else fields(*a);
            }
            if(code!=TB_THUMBTRACK)a->dial_tracking=-1;
            return 0;
        }
        const auto found=std::find(a->band_faders.begin(),a->band_faders.end(),child);
        if(!child||found==a->band_faders.end())break;
        // The frequency buttons remain visible in the full curve view even
        // when the faders are hidden. Ignore late slider notifications.
        if(!studio(hwnd).graphic||!IsWindowVisible(child)){a->band_tracking=-1;return 0;}
        const unsigned i=static_cast<unsigned>(found-a->band_faders.begin());
        const auto code=LOWORD(wp);
        if(code==TB_ENDTRACK){
            a->band_tracking=-1;
            submit_system_profile(*a,true);
            InvalidateRect(child,nullptr,FALSE);
            InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        auto settings=a->model.draft();
        if(a->syncing_fields||!a->session_ready||i>=settings.count||settings.bypass||!settings.bands[i].enabled||a->solo||a->audio_probe||a->dragging){
            a->band_tracking=-1;fields(*a);return 0;
        }
        if(code>TB_ENDTRACK)return 0;
        const auto db=std::clamp(24.-double(SendMessageW(child,TBM_GETPOS,0,0))/10.,-24.,24.);
        if(db!=settings.bands[i].gain_db){
            const bool grouped=code==TB_THUMBTRACK||code==TB_THUMBPOSITION;
            const bool continuing=grouped&&a->band_tracking==int(i)&&a->selected==i;
            a->selected=i;settings.bands[i].gain_db=db;
            const bool accepted=continuing?continue_gesture(hwnd,*a,settings,MovingControl::fader):commit_band_edit(hwnd,*a,settings,true);
            if(accepted){
                a->band_tracking=grouped?int(i):-1;
                if(!continuing)a->next_drag_visual={};
            }else fields(*a);
            InvalidateRect(child,nullptr,FALSE);
        }
        if(code!=TB_THUMBTRACK){
            a->band_tracking=-1;
            if(code==TB_THUMBPOSITION)InvalidateRect(hwnd,nullptr,FALSE);
        }
        return 0;
    }
    case WM_HSCROLL:{
        if(!a->gain_slider||reinterpret_cast<HWND>(lp)!=a->gain_slider)break;
        if(studio(hwnd).compact()||!IsWindowVisible(a->gain_slider)){
            a->gain_tracking=false;
            SendMessageW(a->gain_slider,TBM_SETPOS,FALSE,ljeq::gain_slider_position(a->model.draft().preamp_db));
            return 0;
        }
        if(a->syncing_fields||!a->session_ready||a->model.draft().bypass||a->dragging||a->solo||a->audio_probe){a->gain_tracking=false;fields(*a);return 0;}
        const auto code=LOWORD(wp);
        if(code==TB_ENDTRACK){a->gain_tracking=false;submit_system_profile(*a,true);return 0;}
        if(code>TB_ENDTRACK)return 0;
        const bool grouped=code==TB_THUMBTRACK||code==TB_THUMBPOSITION;
        auto settings=a->model.draft();
        const auto next=ljeq::gain_slider_db(static_cast<int>(SendMessageW(a->gain_slider,TBM_GETPOS,0,0)));
        if(next!=settings.preamp_db){
            settings.preamp_db=next;
            const bool accepted=grouped&&a->gain_tracking?continue_gesture(hwnd,*a,settings,MovingControl::preamp):
                commit_band_edit(hwnd,*a,settings,true);
            if(accepted)a->gain_tracking=grouped;
            else fields(*a);
        }
        if(code==TB_THUMBPOSITION||!grouped)a->gain_tracking=false;
        return 0;
    }
    case studio_ui::apply_band_count:
        if(!a->band_change_queued)return 0;
        a->band_change_queued=false;
        if(a->band_menu_open||!a->count)return 0;
        // Read the final selection only after USER32 released the popup.
        // A later preset or undo also updates the combo, superseding the old choice.
        return editor_command(hwnd,a,MAKEWPARAM(count_id,CBN_SELCHANGE),reinterpret_cast<LPARAM>(a->count));
    case WM_COMMAND:
        if(LOWORD(wp)==count_id&&a->count&&lp==reinterpret_cast<LPARAM>(a->count)){
            switch(HIWORD(wp)){
            case CBN_DROPDOWN:
                a->band_menu_open=true;a->band_menu_cancelled=false;return 0;
            case CBN_SELENDCANCEL:
                if(a->band_menu_open)a->band_menu_cancelled=true;
                return 0;
            case CBN_CLOSEUP:
                if(!a->band_menu_open)return 0;
                a->band_menu_open=false;
                if(a->band_menu_cancelled){
                    sync_band_count(a->count,a->model.draft().count);
                    return 0;
                }
                [[fallthrough]];
            case CBN_SELCHANGE:
                // CLOSEUP and SELCHANGE can arrive in either order. Never
                // publish audio or reposition children on the combo's stack.
                if(a->band_menu_open||a->band_change_queued)return 0;
                a->band_change_queued=PostMessageW(hwnd,studio_ui::apply_band_count,0,0)!=FALSE;
                if(!a->band_change_queued)sync_band_count(a->count,a->model.draft().count);
                return 0;
            default:return 0;
            }
        }
        return editor_command(hwnd,a,wp,lp);
    case WM_QUERYENDSESSION:
        // Persist accepted edits before Windows terminates the process.
        save_session(*a);a->hifi_workspace.flush();return TRUE;
    case WM_ENDSESSION:if(wp){save_session(*a);a->hifi_workspace.flush();if(!a->native_lab)a->apo.neutral();}return 0;
    case WM_CLOSE:
        if(a->native_lab){quit_editor(hwnd,*a);return 0;}
        // Closing the editor leaves the VB-CABLE bridge and device watcher
        // alive, including while the first automatic route is being resolved.
        if(a->dependency.running()||a->dependency_prompt)return 0;
        if(!a->hifi_workspace.flush()||!save_session(*a)){
            notify_editor(hwnd,*a,L"No se pudieron guardar los cambios",true);
            return 0;
        }
        a->tray.minimize(hwnd);
        return 0;
    case WM_DESTROY:a->tray.remove(hwnd);KillTimer(hwnd,notice_timer);if(a->tooltips){DestroyWindow(a->tooltips);a->tooltips=nullptr;}KillTimer(hwnd,system_timer);a->monitor.stop();if(!a->native_lab)a->apo.neutral();KillTimer(hwnd,signal_timer);KillTimer(hwnd,autosave_timer);a->live.stop();a->session.stop();PostQuitMessage(0);return 0;
    case WM_NCDESTROY:SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);break;
    }
    return DefWindowProcW(hwnd,msg,wp,lp);
}
__declspec(noinline) LRESULT editor_command(HWND hwnd,App* a,WPARAM wp,LPARAM lp){
    {
        const auto captured=GetCapture();
        const auto id=LOWORD(wp);
        const auto event=HIWORD(wp);
        if(id==studio_ui::exit_studio&&!lp){quit_editor(hwnd,*a);return 0;}
        // Mantener el perfil y el canal durante todo el gesto, incluso antes
        // del primer movimiento de una perilla o del control de ganancia.
        const bool control_capture=captured&&(captured==a->gain_slider||
            std::find(a->precision_dials.begin(),a->precision_dials.end(),captured)!=a->precision_dials.end()||
            std::find(a->band_faders.begin(),a->band_faders.end(),captured)!=a->band_faders.end());
        if((a->dragging||control_capture)&&!a->syncing_fields){
            if(id==preset_id&&event==CBN_SELCHANGE)
                set_combo_if_changed(a->preset,a->active_preset);
            if(id==count_id&&event==CBN_SELCHANGE)
                sync_band_count(a->count,a->model.draft().count);
            if(id==kind_id&&event==CBN_SELCHANGE)
                set_combo_if_changed(a->kind,a->model.draft().bands[a->selected].kind);
            return 0;
        }
        if(!a->syncing_fields){a->gain_tracking=false;a->band_tracking=-1;a->dial_tracking=-1;}
        const bool sidebar_action=id==sidebar_cmd&&event==BN_CLICKED&&
            (!lp||reinterpret_cast<HWND>(lp)==a->sidebar_toggle);
        const bool inspector_action=id==inspector_cmd&&event==BN_CLICKED&&
            (!lp||reinterpret_cast<HWND>(lp)==a->inspector_toggle);
        const bool panel_action=sidebar_action||inspector_action;
        if(panel_action&&studio(hwnd).compact())return 0;
        if(panel_action||((id==curve_only_cmd||id==overlay_cmd)&&lp==0)){
            auto& view=a->workspace_view;
            bool& flag=sidebar_action?view.sidebar:inspector_action?view.band_panel:id==curve_only_cmd?view.curve_only:view.reference_overlay;
            flag=!flag;
            // Keep view switches usable even if the profile directory is read-only.
            if(!save_workspace_view(a->session_path,view)){
                SetWindowTextW(a->status,L"Vista temporal · No se guardaron las preferencias");
                notify_editor(hwnd,*a,L"Vista temporal · Error de guardado",true);
            }else if(id==curve_only_cmd&&!studio(hwnd).compact()){
                notify_editor(hwnd,*a,flag?L"Al reducir se mostrará solo la curva":L"Al reducir se mostrarán las pestañas");
            }else if(id==overlay_cmd){
                notify_editor(hwnd,*a,flag?L"Referencia A/B visible al guardar A":L"Referencia A/B oculta");
            }
            if(auto config=GetSubMenu(a->main_menu(hwnd),3))
                CheckMenuItem(config,id,MF_BYCOMMAND|(flag?MF_CHECKED:MF_UNCHECKED));
            if(panel_action||(id==curve_only_cmd&&studio(hwnd).compact()))layout(hwnd,*a);
            InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        if((id==view_curve||id==view_graphic)&&event==BN_CLICKED){
            if(studio(hwnd).minimal())return 0;
            bool& graphic=studio(hwnd).compact()?a->compact_graphic:a->graphic;
            if(graphic==(id==view_graphic))return 0;
            graphic=id==view_graphic;
            layout(hwnd,*a);InvalidateRect(hwnd,nullptr,FALSE);return 0;
        }
        if(id>=console_select_base&&id<console_select_base+LJEQ_MAX_BANDS&&event==BN_CLICKED){
            const unsigned index=id-console_select_base;
            if(index>=a->model.draft().count||!studio(hwnd).console().bank_visible()||a->solo||a->audio_probe)return 0;
            a->selected=index;fields(*a);InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        if(id>=console_nav_base&&id<console_nav_base+console_commands.size()&&event==BN_CLICKED){
            if(!studio(hwnd).console().enabled())return 0;
            const auto command=console_commands[id-console_nav_base];
            if(command==advisor_cmd&&!a->advisor_visible)return 0;
            if(command)SendMessageW(hwnd,WM_COMMAND,command,0);else{SendMessageW(hwnd,WM_COMMAND,view_curve,0);SetFocus(hwnd);}
            return 0;
        }
        if(id==hifi_workspace_cmd&&lp==0){try{a->hifi_workspace.show(hwnd,studio_ui::profiles_directory());}catch(...){}return 0;}
        if(id==shortcut_reset||(id>=shortcut_base&&id<shortcut_base+shortcut_actions.size()*27)){
            if(a->dragging)return 0;
            auto candidate=a->shortcuts;
            if(id==shortcut_reset)candidate=default_shortcuts();
            else{const unsigned index=(id-shortcut_base)/27,key=(id-shortcut_base)%27;candidate[index]=key==26?'-':static_cast<char>('A'+key);}
            if(!valid_shortcuts(candidate)){SetWindowTextW(a->status,L"Atajo ocupado por otro comando");return 0;}
            if(!save_shortcuts(a->session_path,candidate)){SetWindowTextW(a->status,L"No se pudieron guardar los atajos");return 0;}
            a->shortcuts=candidate;install_main_menu(hwnd,*a);
            SetWindowTextW(a->status,L"Atajos de teclado guardados");return 0;
        }
        if(id==mixer_cmd&&!lp){studio_ui::show_app_mixer(hwnd,a->background_services);return 0;}
        if(id>=adaptive_bass_base&&id<adaptive_bass_base+ljeq::adaptive_bass_names.size()&&!lp){
            const unsigned level=id-adaptive_bass_base;
            if(a->dragging||a->solo||a->audio_probe){
                notify_editor(hwnd,*a,L"Termina la edición o la prueba de audio",true);return 0;
            }
            if(level&&(a->model.draft().bypass||(a->domain&&a->other.bypass))){
                notify_editor(hwnd,*a,L"Activa el EQ para usar graves adaptativos",true);return 0;
            }
            auto candidate=a->dynamic;
            if(!ljeq::set_adaptive_bass(candidate,a->live_rate,level)){
                notify_editor(hwnd,*a,L"Revisa las bandas dinámicas 11 y 12. Tus ajustes se conservaron.",true);return 0;
            }
            if(level!=ljeq::adaptive_bass_level(a->dynamic)){
                a->history.record(snapshot(*a));a->dynamic=candidate;
                a->active_preset=0;a->saved_name.clear();refresh(hwnd,*a);
            }
            const bool live=a->live.active();
            if(live&&a->live.edit_rejected()){
                notify_editor(hwnd,*a,L"El DSP rechazó el cambio de graves adaptativos",true);return 0;
            }
            std::wstring message=L"Graves adaptativos · ";
            message+=ljeq::adaptive_bass_names[level];
            if(level)message+=live?L" · Enviado al DSP":a->session.running()?L" · Prueba PCM":
                a->native_lab?L" · Perfil de laboratorio":L" · Solo perfil, requiere VB-CABLE";
            SetWindowTextW(a->status,message.c_str());
            notify_editor(hwnd,*a,message.c_str(),level&&!live&&!a->session.running()&&!a->native_lab);
            return 0;
        }
        if(id>=night_base&&id<night_base+ljeq::night_names.size()&&!lp){
            const unsigned level=id-night_base;
            if(a->dragging||a->solo||a->audio_probe||a->session.running()){
                notify_editor(hwnd,*a,L"Termina la edición, Solo o la prueba de audio antes de cambiar el modo nocturno",true);return 0;
            }
            if(level&&(a->model.draft().bypass||(a->domain&&a->other.bypass))){
                notify_editor(hwnd,*a,L"Activa el EQ para usar el modo nocturno",true);return 0;
            }
            auto candidate=a->dynamic;
            if(!ljeq::set_night(candidate,a->live_rate,level)){
                notify_editor(hwnd,*a,L"Comprueba el formato y las bandas dinámicas 13 a 16. Se conservaron tus ajustes.",true);return 0;
            }
            if(level!=ljeq::night_level(a->dynamic)){
                a->history.record(snapshot(*a));a->dynamic=candidate;
                a->active_preset=0;a->saved_name.clear();refresh(hwnd,*a);
            }
            if(a->live.active()&&a->live.edit_rejected()){
                notify_editor(hwnd,*a,L"El DSP rechazó el cambio de modo nocturno",true);return 0;
            }
            std::wstring message=L"Modo nocturno · ";
            message+=ljeq::night_names[level];
            if(level)message+=a->live.active()?L" · Enviado al DSP":a->native_lab?
                L" · Perfil nativo sin verificación audible":L" · Solo perfil. Equalizer APO externo no aplica dinámica";
            SetWindowTextW(a->status,message.c_str());notify_editor(hwnd,*a,message.c_str());return 0;
        }
        if(id==room_cmd&&!lp){
            if(!a->live.active()||!a->live.supports_split()){
                notify_editor(hwnd,*a,L"Activa la ruta estéreo de CABLE en Audio > Ruta de audio",true);return 0;
            }
            if(a->dragging||a->solo||a->audio_probe||a->model.draft().bypass||(a->domain&&a->other.bypass)){
                notify_editor(hwnd,*a,L"Activa el EQ y termina Solo o la prueba para ajustar el espacio",true);return 0;
            }
            studio_ui::room_dialog::edit(hwnd,a->live);return 0;
        }
        if(id==tone_cmd&&!lp){
            const auto current=a->model.draft();
            if(a->domain||current.bypass||a->audio_probe||a->solo||a->native_lab||a->session.running()){
                notify_editor(hwnd,*a,L"Activa el EQ estéreo enlazado sin Solo ni pruebas para usar estos efectos",true);return 0;
            }
            const auto rate=a->live_rate;
            const auto old=a->tone;
            const auto original=old?old->knobs:ljeq::ToneControls{};
            auto base=old?old->base:current;
            base.mode=current.mode;base.balance=current.balance;base.width=current.width;base.bypass=current.bypass;
            studio_ui::tone_dialog::State dialog{{base,current,original},rate};
            const bool cable=a->live.active();
            const auto output_id=cable?a->live_output_id:a->output_id;
            const auto unchanged=[&]{
                const auto& now=a->model.draft();
                return !a->domain&&!a->solo&&!a->audio_probe&&!a->native_lab&&!a->session.running()&&
                    a->tone==old&&!now.bypass&&a->live_rate==rate&&ljeq::same_curve(current,now)&&
                    current.mode==now.mode&&current.balance==now.balance&&current.width==now.width&&
                    a->live.active()==cable&&output_id==(cable?a->live_output_id:a->output_id);
            };
            // The session, device profiles and undo stack only see committed
            // edits. The dialog's timer is the sole producer of preview audio.
            bool sent=false;
            if(cable||(a->monitor.running()&&a->apo.linked()&&!a->output_guid.empty())){
                dialog.preview=[&](const ljeq_settings_v1& curve){
                    if(!IsWindow(hwnd)||!unchanged())return false;
                    if(cable){
                        auto output=advanced(*a);output.first=curve;
                        a->live.update(output);
                        if(a->live.edit_rejected())return false;
                    }else{
                        a->system_dirty=true;
                        submit_system_profile(*a,false,&curve);
                        if(a->system_dirty)return false;
                    }
                    sent=true;return true;
                };
            }
            const auto rollback=[&]{
                if(!sent||!IsWindow(hwnd))return;
                // Never restore a stale snapshot over an automatic route change.
                if(cable){
                    if(a->live.active()&&output_id==a->live_output_id)a->live.update(advanced(*a));
                }else if(a->monitor.running()){
                    a->system_dirty=true;submit_system_profile(*a,true);
                }
            };
            const auto outcome=dialog.background?DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_TONE),
                hwnd,studio_ui::tone_dialog::proc,reinterpret_cast<LPARAM>(&dialog)):-1;
            const auto knobs=dialog.draft.knobs;
            if(outcome!=IDOK||knobs==original||!IsWindow(hwnd)){
                rollback();
                if(outcome==-1&&IsWindow(hwnd))notify_editor(hwnd,*a,L"No se pudieron abrir los efectos",true);
                return 0;
            }
            if(!unchanged()){
                rollback();notify_editor(hwnd,*a,L"Cambió el perfil de audio. Se conservan los ajustes actuales.",true);return 0;
            }
            auto layer=knobs.active()?std::make_shared<const ljeq::ToneLayer>(dialog.draft):nullptr;
            if(!edit_recorded(*a,dialog.draft.rendered)){rollback();return 0;}
            a->tone=layer;a->active_preset=0;a->saved_name.clear();
            refresh(hwnd,*a);
            wchar_t message[128]{};
            swprintf_s(message,L"Graves %u %% · Fidelidad %u %% · Preamp %+.1f dB",knobs.bass,knobs.fidelity,dialog.draft.rendered.preamp_db);
            notify_editor(hwnd,*a,knobs.active()?message:L"Curva original recuperada");
            return 0;
        }
        if(id>=scene_base&&id<scene_base+scene_count&&!lp){
            choose_listening_scene(hwnd,*a,id-scene_base);return 0;
        }
        if(id>=crossfeed_base&&id<crossfeed_base+3&&lp==0){
            // Never interrupt tests, auditions or the running native lab.
            if(a->dragging||a->native_lab||(a->live.active()&&!a->live.supports_split())||a->session.running()||a->solo||a->audio_probe||
               (a->monitor.running()&&a->output_channels!=2)){
                SetWindowTextW(a->status,L"Crossfeed no disponible en esta ruta · EQ sin cambios");return 0;
            }
            ljeq::AdvancedProfile p{};
            if(!ljeq::crossfeed_profile(advanced(*a),a->live_rate,a->selected,id-crossfeed_base+1,p)){
                SetWindowTextW(a->status,L"Crossfeed requiere EQ estéreo enlazado activo, sin dinámica y una banda libre o neutra · EQ sin cambios");return 0;
            }
            const auto before=snapshot(*a);
            EditSnapshot next{p.second,p.second_selected,p.first,p.first_selected,p.domain,p.active,p.dynamic};
            if(!restore(*a,next))return 0;
            a->history.record(before);a->active_preset=0;a->saved_name.clear();
            refresh(hwnd,*a);
            SetWindowTextW(a->status,L"Crossfeed · Perfil M/S preparado · EQ conservado · Deshacer antes de cambiar intensidad");
            return 0;
        }
        if(id==ab_level_cmd&&lp==0){
            if(a->dragging)return 0;
            if(!a->compare_slot){SetWindowTextW(a->status,L"Guarda primero la referencia A");return 0;}
            const auto& saved=*a->compare_slot;
            ljeq::AdvancedProfile reference{};
            reference.domain=saved.domain;reference.active=saved.active;
            reference.first=saved.active?saved.other:saved.settings;
            reference.second=saved.active?saved.settings:saved.other;
            reference.dynamic=saved.dynamic;
            ljeq::ABLevel report{};
            if(!ljeq::estimate_ab_profiles(reference,advanced(*a),a->live_rate,report,a->editing_a)){
                studio_ui::message(hwnd,L"A/B · Nivel estimado",L"Requiere dos perfiles estéreo enlazados, EQ activo, controles estéreo neutros y sin dinámica activa. No se cambió ningún ajuste.");return 0;
            }
            wchar_t line[320]{};
            const double delta=report.b_db-report.a_db;
            swprintf_s(line,L"Diferencia B − A con protección   %+.2f dB\r\n"
                           L"Sin protección   %+.2f dB\r\n"
                           L"Atenuación automática   A %.2f dB   ·   B %.2f dB\r\n\r\n",
                       delta,delta+report.b_trim-report.a_trim,report.a_trim,report.b_trim);
            std::wstring body=line;
            if(std::abs(delta)<.01)body+=L"Los niveles estimados ya coinciden.";
            else if(report.feasible){
                swprintf_s(line,L"Para igualar con protección, baja el preamp de %ls a %.2f dB.",
                           delta>0?L"B":L"A",delta>0?report.b_preamp:report.a_preamp);
                body+=line;
            }else body+=L"El rango del preamp no permite igualar bajando solo el perfil más fuerte.";
            body+=L"\r\n\r\nModelo de ruido rosa de 20 Hz a 20 kHz para cable o perfil APO externo. "
                  L"El cálculo excluye el limitador y la sonoridad de la canción. No se cambió ningún perfil.";
            studio_ui::message(hwnd,L"A/B · Nivel estimado",body.c_str());return 0;
        }
        if(id==advisor_visibility_cmd&&lp==0){
            if(a->dragging)return 0;
            const bool visible=!a->advisor_visible;
            if(!save_advisor_visibility(a->session_path,visible)){SetWindowTextW(a->status,L"No se pudo guardar la preferencia");return 0;}
            a->advisor_visible=visible;
            sync_console_bank(*a);
            install_main_menu(hwnd,*a);
            return 0;
        }
        if(id==spectrum_advisor_cmd&&lp==0){if(a->advisor_visible&&!a->dragging)show_spectrum_advice(hwnd,*a);return 0;}
        if(id==advisor_cmd&&lp==0){if(a->advisor_visible&&!a->dragging)show_audio_advice(hwnd,*a);return 0;}
        if(id==auto_device_profile_cmd&&lp==0){
            if(!a->background_services||a->native_lab)return 0;
            const bool enable=!a->auto_device_profiles;
            if(enable&&studio_ui::message(hwnd,L"Perfiles automáticos por dispositivo",
                L"Al cambiar a una salida compatible se cargará su perfil guardado. La curva puede cambiar el volumen: baja el volumen físico antes de conectar otro equipo. Si no hay perfil válido, se conserva la curva actual. No se sobrescriben perfiles de dispositivo. La salida actual no cambia al activar esta opción.",
                L"Activar",L"Cancelar",true)!=IDYES)return 0;
            if(!studio_ui::save_automatic_device_preference(a->session_path,enable)){
                studio_ui::message(hwnd,L"Perfiles automáticos",L"No se pudo guardar la preferencia; no se cambió la configuración.",L"Entendido");return 0;
            }
            a->auto_device_profiles=enable;a->auto_device_gate.reset();
            if(enable)keep_current_device_curve(*a);
            a->auto_device_result=enable?L"Enabled for subsequent verified device changes":L"Disabled by user";
            a->system_dirty=true;install_main_menu(hwnd,*a);
            return 0;
        }
        if(id==status_details_cmd&&lp==0){
            wchar_t status[1024]{},hint[256]{};
            GetWindowTextW(a->status,status,1024);GetWindowTextW(a->edit_hint,hint,256);
            std::wstring details=output_label(*a);
            if(a->live.active()){
                const auto level=a->live.cable_level();
                if(level==-2)details+=L"\nCABLE Input en silencio";
                else if(level>=0)details+=L"\nVolumen de CABLE Input al "+std::to_wstring(level)+L"%";
            }
            details+=L"\n\n";details+=status;
            if(*hint){details+=L"\n\nEdición: ";details+=hint;}
            if(a->curve_valid&&a->curve_readout.valid&&a->curve_readout.peak_db>0.5)
                details+=L"\n\nRiesgo de saturación: baja Preamp o reduce los realces.";
            studio_ui::message(hwnd,L"Estado del audio y edición",details.c_str(),L"Entendido");return 0;
        }
        if(id==copy_diagnostics_cmd&&lp==0){
            SetWindowTextW(a->status,copy_engine_diagnostic(hwnd,*a)?L"Diagnóstico técnico copiado · sin datos personales":L"No se pudo copiar el diagnóstico");return 0;
        }
        if(id==startup_cmd&&a->background_services&&!a->native_lab){
            const bool enable=!studio_ui::startup::enabled();
            const bool ok=studio_ui::startup::set_enabled(enable);
            install_main_menu(hwnd,*a);
            SetWindowTextW(a->status,ok?(enable?L"Inicio automático activado · minimizado":L"Inicio automático desactivado"):L"No se pudo cambiar el inicio automático");
            return 0;
        }
        if((id==band_multicolor_cmd||id==band_uniform_cmd)&&lp==0){
            if(a->dragging)return 0;
            const bool uniform=id==band_uniform_cmd;
            if(uniform==a->uniform_bands)return 0;
            if(!save_uniform_bands(a->session_path,uniform)){SetWindowTextW(a->status,L"No se pudo guardar la apariencia");return 0;}
            a->uniform_bands=uniform;
            a->hifi_workspace.set_uniform_bands(uniform);
            sync_console_bank(*a);
            install_main_menu(hwnd,*a);
            InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        if(id>=view_minimal_cmd&&id<=view_restore_cmd&&lp==0){
            if(a->dragging)return 0;
            if(id==view_save_cmd){
                const bool ok=write_saved_workspace(a->session_path,a->workspace_view);
                const auto message=ok?L"Mi espacio guardado":L"No se pudo guardar mi espacio";
                SetWindowTextW(a->status,message);notify_editor(hwnd,*a,message,!ok);
                return 0;
            }
            auto candidate=a->workspace_view;
            if(id==view_restore_cmd){
                if(!read_saved_workspace(a->session_path,candidate)){
                    SetWindowTextW(a->status,L"No hay un espacio guardado válido");
                    notify_editor(hwnd,*a,L"No hay un espacio guardado válido",true);return 0;
                }
            }else{
                const auto mask=id==view_minimal_cmd?ljeq::workspace_minimal:id==view_balanced_cmd?ljeq::workspace_balanced:ljeq::workspace_professional;
                candidate=ljeq::workspace_from_mask(mask,a->workspace_view);
            }
            if(!save_workspace_view(a->session_path,candidate)){
                SetWindowTextW(a->status,L"No se pudo guardar la apariencia");
                notify_editor(hwnd,*a,L"No se pudo guardar la apariencia",true);return 0;
            }
            if(a->workspace_view.spectrum!=candidate.spectrum)clear_spectrum_hold(hwnd,*a);
            a->workspace_view=candidate;
            if(id==view_restore_cmd)notify_editor(hwnd,*a,L"Mi espacio restaurado");
            layout(hwnd,*a);
            install_main_menu(hwnd,*a);
            InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        if((id==view_spectrum_cmd||id==view_meters_cmd||id==view_frequencies_cmd||id==view_gain_labels_cmd)&&lp==0){
            if(a->dragging)return 0;
            auto candidate=a->workspace_view;
            if(id==view_spectrum_cmd)candidate.spectrum=!candidate.spectrum;
            else if(id==view_meters_cmd)candidate.meters=!candidate.meters;
            else if(id==view_frequencies_cmd)candidate.frequencies=!candidate.frequencies;
            else candidate.gain_labels=!candidate.gain_labels;
            if(!save_workspace_view(a->session_path,candidate)){
                SetWindowTextW(a->status,L"No se pudo guardar la apariencia");
                notify_editor(hwnd,*a,L"No se pudo guardar la apariencia",true);return 0;
            }
            if(a->workspace_view.spectrum!=candidate.spectrum)clear_spectrum_hold(hwnd,*a);
            a->workspace_view=candidate;
            layout(hwnd,*a);
            install_main_menu(hwnd,*a);
            InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        if(id==auto_updates_cmd||(id>=spectrum_speed_base&&id<spectrum_speed_base+3)){
            if(a->dragging)return 0;
            auto candidate=a->preferences;
            if(id==auto_updates_cmd)candidate.auto_updates=!candidate.auto_updates;
            else{const unsigned periods[]={50,100,200};candidate.spectrum_ms=periods[id-spectrum_speed_base];}
            if(!save_preferences(a->session_path,candidate)){SetWindowTextW(a->status,L"No se pudieron guardar las preferencias");return 0;}
            a->preferences=candidate;a->next_spectrum_sample=0;
            if(id==auto_updates_cmd&&candidate.auto_updates)a->next_update_check=0;
            install_main_menu(hwnd,*a);
            SetWindowTextW(a->status,L"Preferencias guardadas · Audio sin cambios");return 0;
        }
        if(id==spectrum_peak_cmd&&lp==0){
            if(!a->workspace_view.spectrum)return 0;
            a->peak_hold=!a->peak_hold;
            a->peaks.clear();
            const auto& display=a->frozen_spectrum?a->frozen_spectrum:a->spectrum_display;
            if(a->peak_hold&&display&&!a->show_phase)a->peaks.observe(display->analysis.spectrum);
            if(auto config=GetSubMenu(a->main_menu(hwnd),3))
                CheckMenuItem(config,spectrum_peak_cmd,MF_BYCOMMAND|(a->peak_hold?MF_CHECKED:MF_UNCHECKED));
            InvalidateRect(hwnd,nullptr,FALSE);
            return 0;
        }
        if(id==spectrum_hold_cmd){
            if(!a->workspace_view.spectrum)return 0;
            if(a->frozen_spectrum){
                clear_spectrum_hold(hwnd,*a);
                // Resume from the newest measurement instead of leaving a blank graph until the next tick.
                const auto latest=a->reading;publish_reading(*a,latest);
                SetWindowTextW(a->status,L"Espectro en directo");
            }else{
                if(!spectrum_projection(*a,[](unsigned,double,double){})){
                    SetWindowTextW(a->status,L"No hay espectro disponible; reproduce audio y desactiva la vista de fase");return 0;
                }
                a->frozen_spectrum=*a->spectrum_display;
                a->frozen_peak=ljeq::analysis::frozen_peak(a->frozen_spectrum->analysis.spectrum);
                if(auto config=GetSubMenu(a->main_menu(hwnd),3))CheckMenuItem(config,spectrum_hold_cmd,MF_BYCOMMAND|MF_CHECKED);
                InvalidateRect(hwnd,nullptr,FALSE);
            }
            return 0;
        }
#ifdef LJEQ_NATIVE_PREFLIGHT
        if(id==native_advanced_cmd){
            if(a->dragging)return 0;
            const auto m=a->monitor.read();
            if(m.id.empty()||m.cable||m.status!=S_OK||m.rate<44100||m.rate>192000||(m.channels!=1&&m.channels!=2)){
                studio_ui::message(hwnd,L"Motor APO avanzado",L"Necesitamos una salida física compatible y su formato de mezcla confirmado. Reproduce audio en la salida automática y vuelve a abrir este panel. No se ha cambiado el audio.",L"Entendido");return 0;
            }
            const auto result=studio_ui::prepare_native_advanced(hwnd,a->session_path,m.id,m.rate,a->dynamic,[&](){
                const auto current=a->monitor.read();
                return current.status==S_OK&&!current.cable&&current.id==m.id&&current.rate==m.rate&&current.channels==m.channels;
            });
            if(result==studio_ui::NativeDraftResult::saved)SetWindowTextW(a->status,L"Borrador APO guardado para el dispositivo | Pendiente de activación verificada");
            else if(result==studio_ui::NativeDraftResult::changed)studio_ui::message(hwnd,L"Motor APO avanzado",L"La salida, el formato o el borrador cambiaron durante la edición. Abre el panel nuevamente. No se guardaron cambios ni se modificó el audio.",L"Entendido");
            else if(result==studio_ui::NativeDraftResult::failed)studio_ui::message(hwnd,L"Motor APO avanzado",L"No se pudo validar o guardar el borrador. Se conserva la configuración anterior. No se han cambiado los efectos de Windows.",L"Entendido");
            return 0;
        }
#endif
        if(id==help_cmd){SendMessageW(hwnd,WM_SYSCOMMAND,0x1f20,0);return 0;}
        // A menu or shortcut must respect the same disabled-state gate as
        // the corresponding button, notably while the audio route is changing.
        if(!lp&&event==0){const auto button=GetDlgItem(hwnd,id);if(button&&!IsWindowEnabled(button))return 0;}
        if(id==update_id&&event==BN_CLICKED){update_clicked(hwnd,*a);return 0;}
        if(id==solo_id&&event==BN_CLICKED){
            cancel_audio_probe(*a);
            if(a->solo){cancel_solo(*a);SetWindowTextW(a->status,L"Escucha normal restaurada");return 0;}
            if(a->domain||!audition_available(*a,a->monitor.read())){SetWindowTextW(a->status,L"Solo requiere salida compatible y vinculada. Revisa Audio y usa EQ Stereo.");return 0;}
            a->solo=true;a->solo_deadline=GetTickCount64()+30000;if(a->gain_slider)EnableWindow(a->gain_slider,FALSE);sync_console_bank(*a);set_text_if_changed(a->solo_button,L"Salir Solo");a->system_dirty=true;submit_system_profile(*a,true);
            SetWindowTextW(a->status,L"Solo solicitado | -12 dB | 30 s | Audición física no verificada");return 0;
        }
        if(id==dynamic_id&&event==BN_CLICKED){
            if(a->dragging)return 0;
            auto candidate=a->dynamic;
            if(studio_ui::edit_dynamic(hwnd,candidate,a->model.draft(),a->live_rate,a->selected)){
                bool changed=false;for(unsigned i=0;i<candidate.size();++i)changed|=!ljeq::same_dynamic_band(candidate[i],a->dynamic[i]);
                if(changed){a->history.record(snapshot(*a));a->dynamic=candidate;a->active_preset=0;a->saved_name.clear();refresh(hwnd,*a);}
                SetWindowTextW(a->status,a->live.active()?L"EQ dinámica · Cambio enviado al DSP":a->session.running()?L"EQ dinámica · Prueba PCM":
                    a->native_lab?L"EQ dinámica · Perfil de prueba nativo · Audición sin verificar":
                    L"EQ dinámica guardada · Sin efecto en Equalizer APO externo");
            }return 0;
        }
        if(id==domain_id&&event==BN_CLICKED){
            cancel_solo(*a);
            if((a->live.active()&&!a->live.supports_split())||a->dragging)return 0;
            const auto before=snapshot(*a);
            if(a->session_dirty&&!save_session(*a)){SetWindowTextW(a->status,L"No se pudo guardar la sesión actual; modo conservado");return 0;}
            const auto p=advanced(*a);
            const auto next=(a->domain+1)%3;
            auto first=p.first,second=p.second;
            if(!a->domain){first.mode=LJEQ_STEREO;first.width=100;first.balance=0;second=first;}
            if(!a->model.edit(first))return 0;
            a->other=second;a->selected=p.first_selected;a->other_selected=a->domain?p.second_selected:p.first_selected;
            a->domain=next;a->active=0;a->history.record(before);a->active_preset=0;a->saved_name.clear();refresh(hwnd,*a);
            SetWindowTextW(a->status,next?L"Modo independiente | Selecciona canal | Deshacer en Herramientas":L"EQ estéreo enlazado | Deshacer en Herramientas");return 0;
        }
        if(id==channel_id&&event==BN_CLICKED){
            if(!a->domain||a->dragging)return 0;
            const auto previous=a->model.draft();if(!a->model.edit(a->other))return 0;
            a->other=previous;std::swap(a->selected,a->other_selected);a->active=1-a->active;
            a->active_preset=0;a->saved_name.clear();refresh(hwnd,*a);return 0;
        }
        if(id==phase_id&&event==BN_CLICKED){clear_spectrum_hold(hwnd,*a);a->show_phase=!a->show_phase;if(a->console_nav[3])InvalidateRect(a->console_nav[3],nullptr,FALSE);SetWindowTextW(a->phase,a->show_phase?L"Fase: Sí":L"Fase");InvalidateRect(a->phase,nullptr,FALSE);InvalidateRect(hwnd,nullptr,FALSE);return 0;}
        if(id==headroom_id&&event==BN_CLICKED){
            auto settings=a->model.draft();ljeq::Headroom result{};
            if(!ljeq::estimate_headroom(settings,a->live_rate,result)){
                SetWindowTextW(a->status,L"Activa el EQ para calcular Auto Preamp");return 0;
            }
            if(settings.preamp_db!=result.preamp_db){
                settings.preamp_db=result.preamp_db;
                if(!commit_band_edit(hwnd,*a,settings,true))return 0;
                a->system_dirty=true;submit_system_profile(*a,true);
            }
            wchar_t message[160]{};
            swprintf_s(message,L"Auto Preamp: %+.1f dB | Pico EQ estimado: %+.1f dB",result.preamp_db,result.peak_db);
            SetWindowTextW(a->status,message);
            if(result.limited)SetWindowTextW(a->status,L"Margen insuficiente | Reduce los realces y el volumen");
            return 0;
        }
        if(id>=undo_cmd&&id<=store_a_cmd&&(lp==0||event==BN_CLICKED)){
            if(a->dragging)return 0;
            const auto before=snapshot(*a);
            if(id==store_a_cmd){
                a->compare_slot=before;a->editing_a=false;a->reference_rate=0;
                update_history_buttons(*a);SetWindowTextW(a->status,L"Referencia A guardada | Edita el EQ y compara A/B");
                notify_editor(hwnd,*a,L"Referencia A guardada");return 0;
            }
            const auto apply=[&](const EditSnapshot& next){
                if(a->live.active()&&next.domain&&!a->live.supports_split()){
                    SetWindowTextW(a->status,L"L/R y M/S requieren una ruta estéreo · historial conservado");
                    return false;
                }
                cancel_solo(*a);
                if(restore(*a,next))return true;
                SetWindowTextW(a->status,L"No se pudo restaurar el perfil · historial conservado");
                return false;
            };
            if((id==undo_cmd&&!a->history.can_undo())||(id==redo_cmd&&!a->history.can_redo())||
               (id==compare_cmd&&!a->compare_slot)){
                SetWindowTextW(a->status,id==compare_cmd?L"Guarda primero la referencia A":L"No hay más cambios");return 0;
            }
            const bool changed=id==undo_cmd?a->history.undo_if(before,apply):
                id==redo_cmd?a->history.redo_if(before,apply):apply(*a->compare_slot);
            if(changed){
                if(id==compare_cmd){a->history.record(before);a->compare_slot=before;
                    a->editing_a=!a->editing_a;a->reference_rate=0;}
                a->active_preset=0;a->saved_name.clear();refresh(hwnd,*a);
                SetWindowTextW(a->status,id==undo_cmd?L"Cambio deshecho":id==redo_cmd?L"Cambio rehecho":L"A/B alternado | Niveles originales, sin igualar volumen");
            }return 0;
        }
        if(!a->syncing_fields&&a->session_ready&&((id>=hz_id&&id<=slope_id)||id==preamp_id)){
            const auto field=reinterpret_cast<HWND>(lp);
            if(event==EN_SETFOCUS||event==EN_KILLFOCUS)InvalidateRect(hwnd,nullptr,FALSE);
            if(event==EN_CHANGE)edit_field(hwnd,*a,field);
            if(event==EN_KILLFOCUS){a->typing_group=nullptr;fields(*a);a->system_dirty=true;submit_system_profile(*a,true);}
            return 0;
        }
        if(id==kind_id&&event==CBN_SELCHANGE&&!a->syncing_fields){
            const auto kind=SendMessageW(a->kind,CB_GETCURSEL,0,0);
            auto settings=a->model.draft();
            if(kind>=0&&kind<=LJEQ_HIGH&&settings.bands[a->selected].kind!=static_cast<uint32_t>(kind)){
                settings.bands[a->selected].kind=static_cast<uint32_t>(kind);
                commit_band_edit(hwnd,*a,settings,true);
            }
        }else if((id==enable_id||id==bypass_id)&&event==BN_CLICKED){
            auto settings=a->model.draft();
            if(id==enable_id)settings.bands[a->selected].enabled=!settings.bands[a->selected].enabled;
            else settings.bypass=!settings.bypass;
            if(edit_recorded(*a,settings)){
                if(id==enable_id){a->active_preset=0;a->saved_name.clear();}
                refresh(hwnd,*a);
                SetWindowTextW(a->status,id==enable_id?L"Estado de banda actualizado":settings.bypass?L"Filtros y preamp del canal omitidos · Dinámica y protección independientes":L"EQ activo");
            }
        }else if(id==preset_id&&event==CBN_SELCHANGE){
            if(studio(hwnd).compact()||!IsWindowVisible(a->preset)){
                set_combo_if_changed(a->preset,a->active_preset);return 0;
            }
            const auto index=SendMessageW(a->preset,CB_GETCURSEL,0,0);
            if(index>=first_scene&&index<first_scene+scene_count){
                choose_listening_scene(hwnd,*a,static_cast<unsigned>(index)-first_scene);return 0;
            }
            if(index>=normal_presets+3&&index<=total_presets){
                // Never switch a running native laboratory or unsupported live route.
                ljeq::AdvancedProfile p{};
                const auto offset=static_cast<unsigned>(index)-normal_presets;
                const auto mode=offset%2?ljeq::VocalFocus::reduce_natural:ljeq::VocalFocus::focus_natural;
                const unsigned intensity=offset<=4?100:25*((offset-5)/2+1);
                if(a->dragging||a->native_lab||(a->live.active()&&!a->live.supports_split())||(a->monitor.running()&&a->output_channels!=2)||
                    !ljeq::vocal_preset(a->model.draft(),a->live_rate,a->selected,mode,p,intensity)){
                    set_combo_if_changed(a->preset,a->active_preset);SetWindowTextW(a->status,L"Perfil vocal natural no disponible en esta ruta · EQ sin cambios");return 0;
                }
                const auto before=snapshot(*a);
                EditSnapshot next{p.active?p.second:p.first,p.active?p.second_selected:p.first_selected,p.active?p.first:p.second,p.active?p.first_selected:p.second_selected,p.domain,p.active,p.dynamic};
                if(!restore(*a,next)){set_combo_if_changed(a->preset,a->active_preset);return 0;}
                cancel_solo(*a);a->history.record(before);a->active_preset=static_cast<unsigned>(index);a->saved_name.clear();refresh(hwnd,*a);
                wchar_t message[192]{};
                swprintf_s(message,L"Voz natural · %u %% de intensidad · M/S aproximado · Deshacer recupera el perfil",intensity);
                SetWindowTextW(a->status,message);return 0;
            }
            cancel_solo(*a);
            const auto before=snapshot(*a);
            if(index==0){a->active_preset=0;SetWindowTextW(a->status,L"Perfil personalizado | EQ conservado");}
            else if(index==normal_presets+1||index==normal_presets+2){
                ljeq::AdvancedProfile p{};
                const auto mode=index==normal_presets+1?ljeq::VocalFocus::reduce_center:ljeq::VocalFocus::focus_center;
                if((a->live.active()&&!a->live.supports_split())||!ljeq::vocal_preset(a->model.draft(),a->live_rate,a->selected,mode,p)){
                    set_combo_if_changed(a->preset,a->active_preset);SetWindowTextW(a->status,L"Perfil vocal no disponible en esta ruta");return 0;
                }
                EditSnapshot next{p.active?p.second:p.first,p.active?p.second_selected:p.first_selected,p.active?p.first:p.second,p.active?p.first_selected:p.second_selected,p.domain,p.active,p.dynamic};
                if(!restore(*a,next)){set_combo_if_changed(a->preset,a->active_preset);return 0;}
                a->history.record(before);a->active_preset=static_cast<unsigned>(index);a->saved_name.clear();refresh(hwnd,*a);
                SetWindowTextW(a->status,L"Perfil vocal aproximado M/S | Centro o laterales -24 dB | EQ libre | No separa instrumentos | Deshacer en Herramientas");return 0;
            }
            else if(index>0&&static_cast<unsigned>(index)<=normal_presets){
                // A named music/equipment preset is a complete linked stereo
                // curve, not an edit to whichever M/S or L/R channel is visible.
                auto candidate=a->model;
                if(!apply_named_preset(candidate,static_cast<unsigned>(index))){
                    set_combo_if_changed(a->preset,a->active_preset);return 0;
                }
                auto settings=candidate.draft();
                if(a->domain){
                    if(a->background_services&&studio_ui::message(hwnd,L"Aplicar perfil estéreo",
                        L"Este perfil reemplaza el modo L/R o M/S por EQ estéreo enlazado. "
                        L"El volumen puede aumentar; bájalo antes de confirmar. Puedes recuperar el perfil anterior con Deshacer.",
                        L"Aplicar",L"Cancelar",true)!=IDYES){
                        set_combo_if_changed(a->preset,a->active_preset);return 0;
                    }
                    settings.mode=LJEQ_STEREO;settings.width=100;settings.balance=0;
                }
                if(!a->model.edit(settings)){set_combo_if_changed(a->preset,a->active_preset);return 0;}
                a->domain=0;a->active=0;a->other=settings;a->other_selected=a->selected;
                a->history.record(before);a->active_preset=static_cast<unsigned>(index);a->saved_name.clear();refresh(hwnd,*a);
                std::wstring message=preset_name(a->active_preset);
                message+=L" | EQ estéreo enlazado | Preamp ajustado";
                if(a->model.draft().bypass)message+=L" | EQ omitido";
                message+=a->live.active()?L" | Actualización de audio solicitada":a->monitor.running()?L" | Salida de Windows":a->session.running()?L" | Prueba de señal":L" | Sin audio";
                SetWindowTextW(a->status,message.c_str());
            }else{
                SendMessageW(a->preset,CB_SETCURSEL,a->active_preset,0);
                SetWindowTextW(a->status,L"Perfil no disponible | EQ sin cambios");
            }
        }else if(id==stereo_id&&event==BN_CLICKED){
            auto s=a->model.draft();
            if(!a->domain&&studio_ui::edit_stereo(hwnd,s)&&edit_recorded(*a,s)){
                a->active_preset=0;a->saved_name.clear();refresh(hwnd,*a);
                SetWindowTextW(a->status,L"Configuración estéreo actualizada");
            }
        }else if(id==test_id&&event==BN_CLICKED)toggle_signal(hwnd,*a);
        else if(id==route_id&&event==BN_CLICKED){
            // Generic Audio navigation is informational during playback.
            // Only the visible, explicitly labelled stop button may interrupt it.
            if(a->live.active()&&reinterpret_cast<HWND>(lp)!=a->route)
                SendMessageW(hwnd,WM_COMMAND,status_details_cmd,0);
            else toggle_route(hwnd,*a);
        }
        else if((id==save_id||id==load_id)&&event==BN_CLICKED)profile_file(hwnd,*a,id==save_id);
        else if((id==device_save_cmd||id==device_load_cmd)&&lp==0)device_profile_command(hwnd,*a,id==device_save_cmd);
        else if(id==retry_recovery_cmd&&lp==0){
            const auto m=a->monitor.read();
            using E=studio_ui::EndpointEffect;
            // Explicit retry of the current owned profile only. Do not restart
            // WASAPI, register effects, link an unknown configuration or change EQ.
            const auto stage=m.effect==E::pre_mix?ljeq::ApoStage::pre_mix:ljeq::ApoStage::post_mix;
            if(!device_profile_available(*a,m)||
               (m.effect!=E::post_mix&&m.effect!=E::pre_mix)||
               (m.effect==E::pre_mix&&!a->apo.supports_pre_mix())||
               stage!=a->output_stage||!ljeq::deployment::allow_external_profile(a->output_native)||
               (a->domain&&m.channels!=2)){
                SetWindowTextW(a->status,L"No se autoriza reparar esta ruta. Revisa Audio y el diagnóstico.");return 0;
            }
            if(a->apo.state()==studio_ui::ApoLink::WriteState::pending){
                SetWindowTextW(a->status,L"Ya hay una actualización de EQ en curso");return 0;
            }
            observe_external_recovery(*a,GetTickCount64());
            ++a->recovery_manual_requests;
            a->profile_recovery.reset();a->profile_retry_outstanding=false;
            a->system_dirty=true;a->next_profile_retry=0;
            submit_system_profile(*a,true);
            SetWindowTextW(a->status,L"Reparación del perfil solicitada · Sin reiniciar audio");return 0;
        }
        else if(id==count_id&&event==CBN_SELCHANGE){
            const auto index=SendMessageW(a->count,CB_GETCURSEL,0,0);
            const auto before=snapshot(*a);
            if(index>=0&&index<static_cast<LRESULT>(band_choices.size())){
                const auto count=band_choices[static_cast<unsigned>(index)];
                if(count==before.settings.count)return 0;
                const auto& s=before.settings;
                const bool flat=std::all_of(s.bands,s.bands+s.count,[](const auto& b){return b.enabled&&b.gain_db==0;});
                if(flat?a->model.new_flat_layout(count):a->model.resize_bands(count)){
                    a->history.record(before);a->selected=std::min(a->selected,count-1);
                    a->active_preset=0;a->saved_name.clear();refresh(hwnd,*a);
                    const auto message=std::to_wstring(count)+L" bandas activas | Deshacer en Herramientas";
                    SetWindowTextW(a->status,message.c_str());return 0;
                }
            }
            sync_band_count(a->count,before.settings.count);
        }else if(id==flat_id&&event==BN_CLICKED){
            auto settings=a->model.draft();
            // Reset the complete static EQ, not just the visible split channel.
            // Leave independent dynamic effects unchanged; their state is shown
            // separately. Preserve band layout and the full undo snapshot.
            const auto old_profile=advanced(*a);
            if(a->background_services&&(a->domain||old_profile.first.preamp_db<0)&&
               studio_ui::message(hwnd,L"Restablecer ecualización",
                   L"Se restablecerá el EQ estático a estéreo enlazado, con todas las ganancias y preamp a 0 dB. "
                   L"El volumen puede subir: bájalo antes de continuar. La EQ dinámica se conserva.",
                   L"Restablecer",L"Cancelar",true)!=IDYES)return 0;
            for(unsigned i=0;i<settings.count;++i)settings.bands[i].gain_db=0;
            settings.preamp_db=0;settings.bypass=0;settings.mode=LJEQ_STEREO;settings.width=100;settings.balance=0;
            const auto before=snapshot(*a);
            if(a->model.edit(settings)){
                a->domain=0;a->active=0;a->other=settings;a->other_selected=a->selected;
                a->history.record(before);
                a->active_preset=0;a->saved_name.clear();refresh(hwnd,*a);
                SetWindowTextW(a->status,L"EQ estéreo plano | Preamp 0 dB | Deshacer en Herramientas");
            }
        }
        return 0;
    }
}
}
int studio_ui::run_editor(HINSTANCE instance,int show,const std::filesystem::path& session_path,bool background_services,bool native_lab,bool login_start){
    const ljeq::DpiGeometry initial_dpi{GetDpiForSystem()};RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    const int ww=work.right-work.left,wh=work.bottom-work.top;
    const int width=ww>0?std::min(initial_dpi.px(1280),ww):initial_dpi.px(1280),height=wh>0?std::min(initial_dpi.px(820),wh):initial_dpi.px(820);
    // Keep the 128 undo/redo snapshots, meters and curve caches off the
    // Windows message stack. Nested paint and dialog callbacks need it too.
    auto storage=std::unique_ptr<App>(new(std::nothrow) App{});
    if(!storage)return 1;
    auto& app=*storage;
    app.native_lab=native_lab&&background_services;
    app.minimized=login_start;
    app.startup_deadline=0;
    app.monitor.set_analysis_enabled(!login_start);
    app.live.set_visuals_enabled(!login_start);
    app.session_path=session_path;app.background_services=background_services;app.shortcuts=load_shortcuts(session_path);app.preferences=load_preferences(session_path);
    app.auto_device_profiles=background_services&&!app.native_lab&&studio_ui::automatic_device_preference(session_path);
    app.uniform_bands=load_uniform_bands(session_path);app.hifi_workspace.set_uniform_bands(app.uniform_bands);
    app.workspace_view=load_workspace_view(session_path);
    app.advisor_visible=load_advisor_visibility(session_path);
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.style=CS_DBLCLKS;wc.lpfnWndProc=proc;wc.hInstance=instance;wc.lpszClassName=L"LJEQEditorPreview";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hIcon=reinterpret_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(IDI_STUDIO_LOGO),IMAGE_ICON,64,64,LR_SHARED));
    wc.hIconSm=reinterpret_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(IDI_STUDIO_LOGO),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
    if(!RegisterClassExW(&wc))return 1;
    HWND hwnd=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"LJ-EQ Studio",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,width,height,nullptr,nullptr,instance,&app);
    if(!hwnd)return 2;
    BOOL dark=TRUE;DwmSetWindowAttribute(hwnd,20,&dark,sizeof(dark));
    const COLORREF caption=bg,caption_text=fg,border=0xFFFFFFFEu;
    DwmSetWindowAttribute(hwnd,35,&caption,sizeof(caption));
    DwmSetWindowAttribute(hwnd,36,&caption_text,sizeof(caption_text));
    DwmSetWindowAttribute(hwnd,34,&border,sizeof(border));
    if(auto menu=GetSystemMenu(hwnd,FALSE)){AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,0x1f30,L"Deshacer cambio");AppendMenuW(menu,MF_STRING,0x1f40,L"Rehacer cambio");AppendMenuW(menu,MF_STRING,0x1f50,L"Guardar referencia A");AppendMenuW(menu,MF_STRING,0x1f60,L"Comparar A/B");AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,0x1f20,L"Configurar audio Windows / TIDAL...");AppendMenuW(menu,MF_STRING,0x1f10,L"Buscar actualizaciones...");}
    install_main_menu(hwnd,app);
    layout(hwnd,app);
    studio_ui::install_studio_chrome(hwnd);
    ShowWindow(hwnd,login_start?SW_SHOWMINNOACTIVE:show);if(!login_start)UpdateWindow(hwnd);MSG msg{};BOOL result;
    while((result=GetMessageW(&msg,nullptr,0,0))>0){
        const bool main_message=msg.hwnd==hwnd||IsChild(hwnd,msg.hwnd);
        if(!main_message){if(!studio_ui::mixer_message(msg)&&!app.hifi_workspace.dialog_message(msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}continue;}
        if(msg.message==WM_KEYDOWN&&(msg.wParam==VK_F11||msg.wParam==VK_F8||msg.wParam==VK_F9)&&!(GetKeyState(VK_CONTROL)&0x8000)){
            if(!(msg.lParam&(1LL<<30)))SendMessageW(hwnd,WM_COMMAND,msg.wParam==VK_F9?sidebar_cmd:msg.wParam==VK_F8?inspector_cmd:curve_only_cmd,0);
            continue;
        }
        if(msg.message==WM_KEYDOWN&&GetFocus()==hwnd&&!(GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)&&graph_key(hwnd,app,msg.wParam))continue;
        if(msg.message==WM_KEYDOWN&&(GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)&&!(GetKeyState(VK_SHIFT)&0x8000)){
            wchar_t cls[32]{};GetClassNameW(GetFocus(),cls,32);
            // Preserve native edit shortcuts while typing numeric values.
            if(std::wcscmp(cls,L"Edit")!=0&&msg.wParam>='A'&&msg.wParam<='Z'){
                const auto match=std::find(app.shortcuts.begin(),app.shortcuts.end(),static_cast<char>(msg.wParam));
                if(match!=app.shortcuts.end()){
                    if(!(msg.lParam&(1LL<<30))&&!app.dragging)
                        SendMessageW(hwnd,WM_COMMAND,shortcut_actions[match-app.shortcuts.begin()].command,0);
                    continue;
                }
            }
        }
        if(!IsDialogMessageW(hwnd,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
    return result<0?3:static_cast<int>(msg.wParam);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR command,int show){
    if(!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)&&!AreDpiAwarenessContextsEqual(GetThreadDpiAwarenessContext(),DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)){
        if(!SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)){studio_ui::message(nullptr,L"LJ-EQ Studio",L"No está disponible la escala DPI por monitor.",L"Entendido");return 4;}
    }
    const bool login_start=command&&std::wstring_view(command)==L"--startup-minimized";
    // One Studio per interactive Windows session avoids conflicting autosave and audio routes.
    struct InstanceHandle {HANDLE value;~InstanceHandle(){if(value)CloseHandle(value);}};
    InstanceHandle instance_guard{CreateMutexW(nullptr,FALSE,L"Local\\LJ-EQ-Studio-Native-Session")};
    const DWORD instance_error=GetLastError();
    if(!instance_guard.value||instance_error==ERROR_ALREADY_EXISTS){
        if(instance_error==ERROR_ALREADY_EXISTS){
            if(login_start)return 0;
            if(auto existing=FindWindowW(L"LJEQEditorPreview",nullptr)){
                DWORD process=0;GetWindowThreadProcessId(existing,&process);
                if(process)AllowSetForegroundWindow(process);
                if(!PostMessageW(existing,studio_ui::show_studio,0,0))ShowWindowAsync(existing,SW_RESTORE);
                return 0;
            }
        }
        studio_ui::message(nullptr,L"LJ-EQ Studio",L"No se pudo abrir la instancia de Studio.",L"Entendido");return 5;
    }
    std::filesystem::path session_path;
    try{
        const auto dir=studio_ui::profiles_directory();
        if(!dir.empty())session_path=dir.parent_path()/L"LastSession.ljeq";
    }catch(const std::exception&){}
    const bool native_lab=command&&std::wstring_view(command)==L"--native-apo-lab";
    if(native_lab){
#ifdef LJEQ_NATIVE_PREFLIGHT
        if(studio_ui::message(nullptr,L"Prueba directa del APO propio",
            L"Solo para un APO ya registrado en una salida compatible, sin otros efectos detectados. "
            L"La curva y la EQ dinámica se guardan en CAPX y pueden persistir al cerrar. "
            L"Si existe un vínculo con Equalizer APO, se dejará neutro el perfil de Studio. No se instalarán controladores. Usa volumen bajo. "
            L"Antes de cerrar, desactiva la dinámica y activa Bypass en cada canal.",
            L"Probar",L"Cancelar",true)!=IDYES)return 0;
#else
        return 6;
#endif
    }
    // Only the explicit Settings command may change the Windows Run value.
    return studio_ui::run_editor(instance,show,session_path,true,native_lab,login_start);
}
