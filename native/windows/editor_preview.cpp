// Windows Studio. The loopback meter never replays the system mix.
#include "studio_chrome.hpp"
#include "studio_tray.hpp"
#include "gain_fader_paint.hpp"
#include "precision_dial_control.hpp"
#include "startup_preferences.hpp"
#include <windows.h>
#include <psapi.h>
#include <commctrl.h>
#include <commdlg.h>
#include <uxtheme.h>
#include <iterator>
#include <shellapi.h>
#include <windowsx.h>
#include <dwmapi.h>
#include "studio_render.hpp"
#include "child_layout.hpp"
#include "system_usage.hpp"
#include "default_output.hpp"
#include "linked_output.hpp"
#include "autoeq.hpp"
#include "room_measurement.hpp"
#include "input_monitor.hpp"
#include "frame_clock.hpp"
#include <ljeq/eq_verification.hpp>
#include <ljeq/playback_headroom.hpp>
#include <ljeq/spatial_room.hpp>
#include "update_check.hpp"
#include "studio_resources.h"
#include "studio_message.hpp"
#include "editor_window.hpp"
#include "design_gfx.hpp"
#include "design_popup.hpp"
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
#include <ljeq/listening_mode.hpp>
#include <ljeq/night_mode.hpp>
#include <ljeq/adaptive_bass.hpp>
#include <ljeq/ab_profile_level.hpp>
#include "stereo_dialog.hpp"
#include "tone_dialog.hpp"
#include <ljeq/tone_session.hpp>
#include "app_mixer.hpp"
#include "dynamic_dialog.hpp"
#include <ljeq/studio_session.hpp>
#include <numbers>
#include <ljeq/headroom.hpp>
#include <ljeq/curve_readout.hpp>
#include <ljeq/audio_advisor.hpp>
#include <ljeq/spectrum_advisor.hpp>
#include <ljeq/band_layout.hpp>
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
constexpr UINT_PTR signal_timer=41,autosave_timer=42,system_timer=43,notice_timer=44,checkpoint_timer=45;
constexpr UINT curve_only_cmd=6342,overlay_cmd=6343;
constexpr UINT mixer_cmd=6345,tone_cmd=6346,fx_bypass_cmd=6347;
static_assert(studio_ui::exit_studio!=tone_cmd&&studio_ui::exit_studio!=mixer_cmd&&tone_cmd!=mixer_cmd);
constexpr UINT scene_base=6350,scene_steps=static_cast<UINT>(ljeq::scene_levels.size());
constexpr UINT scene_count=scene_steps*static_cast<UINT>(ljeq::listening_scenes.size());
constexpr UINT adaptive_bass_base=6370,room_cmd=6392,night_base=6396;
constexpr std::array<ljeq::RoomMix,4> room_levels{{{},{35,0,0},{42,28,12},{55,45,40}}};
constexpr std::array<const wchar_t*,room_levels.size()> room_names{L"Apagado",L"Estudio",L"Amplio",L"Sala"};
static_assert(room_cmd>studio_ui::exit_studio&&room_cmd+room_levels.size()<=night_base);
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
constexpr UINT shortcut_base=6000,shortcut_reset=6300,help_cmd=6301,spectrum_hold_cmd=6302,spectrum_speed_base=6310,auto_updates_cmd=6313,native_advanced_cmd=6314,hifi_workspace_cmd=6315,startup_cmd=6316,copy_diagnostics_cmd=6317,band_multicolor_cmd=6318,band_uniform_cmd=6319,view_spectrum_cmd=6320,view_meters_cmd=6321,view_frequencies_cmd=6322,view_gain_labels_cmd=6323,view_minimal_cmd=6324,view_balanced_cmd=6325,view_professional_cmd=6326,view_save_cmd=6327,view_restore_cmd=6328,advisor_cmd=6329,advisor_visibility_cmd=6330,crossfeed_base=6331,ab_level_cmd=6334,spectrum_advisor_cmd=6335,device_save_cmd=6336,device_load_cmd=6337,status_details_cmd=6339,auto_device_profile_cmd=6340,spectrum_peak_cmd=6341;
constexpr UINT theme_aurora_cmd=6650,theme_consola_cmd=6651,kind_base=6610,channel_base=6620,prev_band_cmd=6630,next_band_cmd=6631,
    tool_spectrum_cmd=6640,tool_freeze_cmd=6641,tool_fall_cmd=6642,tool_advice_cmd=6643,menu_base=6660;
// Controls and menu entries of the designed interface.
constexpr UINT theme_porcelana_cmd=6652,theme_ultra_cmd=6653,ab_a_cmd=6670,ab_b_cmd=6671,ab_copy_cmd=6672,level_cmd=6673,
    delta_cmd=6674,band_curves_cmd=6675,target_cmd=6676,smooth_cmd=6677,capture_cmd=6678,range_base=6680,hpf_cmd=6684,lpf_cmd=6685,
    latency_cmd=6686,clip_reset_cmd=6687,export_cmd=6688,revert_cmd=6689,zero_band_cmd=6690,fix_all_cmd=6691,shortcut_help_cmd=6692,
    fix_one_base=6693,panel_close_cmd=6696,unit_q_cmd=6697,spread_cmd=6698,band_count_base=6700;
constexpr unsigned header_count=6;
constexpr UINT listening_picker_cmd=6750,listening_base=6751,reset_listening_cmd=6755;
constexpr UINT pro_meter_cmd=6760,input_trace_cmd=6761,lock_band_cmd=6762;
constexpr UINT autoeq_cmd=6763,room_measure_cmd=6764,eq_check_cmd=6765,app_assign_cmd=6766,app_remove_base=6800;
static_assert(listening_base+ljeq::listening_modes.size()<=reset_listening_cmd);
// Filter buttons read Bell, low shelf, high shelf.
constexpr unsigned kind_order[]={LJEQ_BELL,LJEQ_LOW,LJEQ_HIGH};
constexpr UINT notch_cmd=6614,pass_base=6615;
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
std::filesystem::path theme_path(std::filesystem::path session){
    if(!session.empty())session+=L".theme";
    return session;
}
// Aurora unless the person chose another palette.
constexpr std::pair<studio_ui::Theme,const char*> theme_names[]={{studio_ui::Theme::aurora,"aurora"},
    {studio_ui::Theme::consola,"consola"},{studio_ui::Theme::porcelana,"porcelana"},{studio_ui::Theme::ultravioleta,"ultravioleta"}};
studio_ui::Theme load_theme(const std::filesystem::path& session){
    try{
        std::string raw;const auto path=theme_path(session);
        if(!path.empty()&&studio_ui::read_profile_bytes(path,raw))
            for(const auto& [theme,name]:theme_names)if(raw==std::string("LJEQ-THEME-1\n")+name+"\n")return theme;
    }catch(...){}
    return studio_ui::Theme::aurora;
}
bool save_theme(const std::filesystem::path& session,studio_ui::Theme theme){
    try{
        const auto path=theme_path(session);
        if(path.empty())return false;
        for(const auto& [value,name]:theme_names)
            if(value==theme)return studio_ui::save_profile(path,std::string("LJEQ-THEME-1\n")+name+"\n");
        return false;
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
struct EditSnapshot {ljeq_settings_v1 settings{};unsigned selected=0;ljeq_settings_v1 other{};unsigned other_selected=0,domain=0,active=0;ljeq::DynamicBands dynamic{};std::shared_ptr<const ljeq::ToneLayer> tone{};std::array<uint32_t,2> locks{};};
constexpr unsigned test_rate=48000,test_frames=2400;
namespace scope=studio_ui::scope;
// Theme colors are live references: switching theme changes what they read.
const COLORREF &bg=palette::canvas,&panel=palette::panel,&grid=palette::rule,&fg=palette::ink,&muted=palette::muted,&accent=palette::primary;
constexpr std::array<COLORREF,LJEQ_MAX_BANDS> colors={RGB(242,151,112),RGB(235,184,104),RGB(190,209,112),RGB(111,209,155),RGB(68,222,194),RGB(83,196,230),RGB(110,162,247),RGB(157,145,248),RGB(204,145,240),RGB(241,144,191),RGB(239,139,143),RGB(219,192,131),RGB(255,127,181),RGB(139,218,243),RGB(160,225,113),RGB(184,163,255),
    RGB(245,157,101),RGB(247,184,112),RGB(226,200,117),RGB(192,212,130),RGB(139,219,154),
    RGB(91,216,188),RGB(81,205,218),RGB(91,183,239),RGB(129,162,252),RGB(160,151,246),
    RGB(191,143,239),RGB(223,143,216),RGB(245,142,182),RGB(244,146,152),RGB(245,180,132)};
HFONT font(int size,int weight=FW_NORMAL){return studio_ui::fonts::ui_font(size,weight);}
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
    bool bar=false,submenu=false,separator=false;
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
        if(mi.fType&MFT_SEPARATOR){
            // Native separators are painted for light menus; draw a hairline.
            auto rule=std::make_unique<MenuPaintItem>();rule->separator=true;
            MENUITEMINFOW style{};style.cbSize=sizeof(style);style.fMask=MIIM_FTYPE|MIIM_DATA;
            style.fType=MFT_SEPARATOR|MFT_OWNERDRAW;style.dwItemData=reinterpret_cast<ULONG_PTR>(rule.get());
            items.push_back(std::move(rule));
            if(!SetMenuItemInfoW(menu,i,TRUE,&style))return false;
            continue;
        }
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
    return studio_ui::fonts::ui_font(menu_px(hwnd,14),FW_NORMAL,ANTIALIASED_QUALITY);
}
bool measure_menu(HWND hwnd,MEASUREITEMSTRUCT& m,const MenuPaintItems& owned,const MenuPaintItems* pending){
    if(m.CtlType!=ODT_MENU)return false;
    const auto* data=owned_menu_item(m.itemData,owned,pending);if(!data)return false;
    const auto& item=*data;
    if(item.separator){m.itemWidth=1;m.itemHeight=static_cast<UINT>(menu_px(hwnd,9));return true;}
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
    const COLORREF text_color=disabled?palette::disabled:highlighted?palette::strong:palette::ink;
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
            key_x-1.f,0,shortcut_width+1.f,height,disabled?palette::disabled:highlighted?palette::strong:muted,true);
    }
    if(!item.bar&&(d.itemState&ODS_CHECKED)){
        const float mid=height*.5f;
        const std::array<D2D1_POINT_2F,3> check{{{9.f,mid},{12.f,mid+3.f},{18.f,mid-3.f}}};
        canvas.menu_fill(5.f,mid-8.f,17.f,16.f,disabled?palette::raised:palette::active,4.f);
        canvas.menu_path(check,disabled?palette::disabled:accent,1.6f);
    }
    if(item.submenu&&!item.bar){
        const float x=width-14.f,mid=height*.5f;
        const std::array<D2D1_POINT_2F,3> chevron{{{x-2.f,mid-4.f},{x+2.f,mid},{x-2.f,mid+4.f}}};
        canvas.menu_path(chevron,disabled?palette::disabled:highlighted?palette::strong:muted,1.5f);
    }
    // USER32 owns the menu window boundary. Keep native input, focus and
    // accessibility; fall back to GDI if the D2D target fails.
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
    // Excluding the row afterwards keeps the light system arrow off it.
    const auto finish=[&]{if(item.submenu&&!item.bar)ExcludeClipRect(d.hDC,d.rcItem.left,d.rcItem.top,d.rcItem.right,d.rcItem.bottom);return true;};
    if(item.separator){
        FillRect(d.hDC,&d.rcItem,popup_background);
        const LONG y=(d.rcItem.top+d.rcItem.bottom)/2;
        const RECT line{d.rcItem.left+menu_px(hwnd,12),y,d.rcItem.right-menu_px(hwnd,12),y+std::max(1,menu_px(hwnd,1))};
        if(auto brush=CreateSolidBrush(palette::outline)){FillRect(d.hDC,&line,brush);DeleteObject(brush);}
        return true;
    }
    if(paint_menu_d2d(hwnd,d,item))return finish();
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
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,disabled?palette::disabled:highlighted?palette::strong:palette::ink);
    RECT r=d.rcItem;
    if(item.bar){
        const int available=static_cast<int>(r.bottom-r.top)-2*std::max(1,menu_px(hwnd,2));
        const int size=std::min(menu_px(hwnd,MenuStyle::icon_size),available);
        if(item.measured_width)r.left+=static_cast<int>(MenuStyle::offset(float(r.right-r.left),float(item.measured_width)));
        const int left=r.left+menu_px(hwnd,MenuStyle::inset)+(menu_px(hwnd,MenuStyle::icon_size)-size)/2,top=(r.top+r.bottom-size)/2;
        const RECT glyph_rect{left,top,left+size,top+size};
        if(size>=menu_px(hwnd,8)&&glyph_rect.right<=r.right&&glyph_rect.bottom<=r.bottom){
            draw_menu_vector(hwnd,dc,glyph_rect,item.glyph,
                disabled?palette::disabled:highlighted?palette::strong:palette::muted,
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
        SetTextColor(dc,disabled?palette::disabled:highlighted?palette::strong:muted);
        DrawTextW(dc,item.label.c_str()+tab+1,-1,&key,DT_SINGLELINE|DT_VCENTER|DT_RIGHT|DT_NOPREFIX);
    }
    if(!item.bar&&(d.itemState&ODS_CHECKED)){
        RECT mark=d.rcItem;mark.right=mark.left+menu_px(hwnd,MenuStyle::popup_left);
        SetTextColor(dc,accent);DrawTextW(dc,L"✓",-1,&mark,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
    }
    if(item.submenu&&!item.bar){RECT arrow=d.rcItem;arrow.right-=menu_px(hwnd,10);DrawTextW(dc,L"›",-1,&arrow,DT_SINGLELINE|DT_VCENTER|DT_RIGHT);}
    RestoreDC(dc,saved);if(f)DeleteObject(f);
    return finish();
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
// These edits belong to one listening mode. Keep suspended histories off
// the Windows message stack and allocate them only for modes actually used.
struct ModeEdits {
    ljeq::EditHistory<EditSnapshot> history;
    std::optional<EditSnapshot> compare_slot;
    bool editing_a=false;
    std::wstring saved_name;
    unsigned active_preset=0,last_preset=0;
};
struct App : ModeEdits {
    unsigned listening_mode=0;
    unsigned manual_mode=0;
    ljeq::AppModeGate app_mode_gate;
    std::shared_ptr<const ljeq::AppModes> app_modes;
    std::array<std::unique_ptr<ModeEdits>,ljeq::listening_modes.size()> suspended;
    HWND listening_picker{};
    ljeq::EditorModel model;
    studio_ui::HiFiWorkspaceWindow hifi_workspace;
    ljeq_settings_v1 other{};
    unsigned other_selected=0,domain=0,active=0;
    ljeq::DynamicBands dynamic{};
    std::array<uint32_t,2> locks{};
    std::shared_ptr<const ljeq::ToneLayer> tone;
    HWND invalid_field=nullptr;
    const wchar_t* allowed_range=nullptr;
    unsigned reference_rate=0;
    std::array<double,1025> reference_curve{};
    bool reference_valid=false;
    wchar_t notice[192]{};
    bool notice_warning=false,resizing=false;
    bool drag_recorded=false,session_dirty=false,session_ready=false,checkpoint_due=false;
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
    studio_ui::StudioTray tray;
    studio_ui::DefaultOutput monitor;
    // The profile writer must drain before its read-only monitor is destroyed.
    studio_ui::LinkedOutput linked;
    // Sound before the system effects, for the IN meter and the audio check.
    studio_ui::InputMonitor input;
    ljeq::StudioSession::Reading input_reading{};
    ljeq::LiveEqCheck eq_check;
    ULONGLONG input_ready_at=0;
    bool route_applies=false,eq_warned=false;
    // Temporary listening aids. Never saved with a profile.
    bool delta=false,auto_gain=true;
    bool linear_requested=false,linear_active=false;
    ljeq::MonitorOptions sent_options{};
    std::shared_ptr<ljeq::LiveAB> comparison;
    bool measured=false,match_confirmed=false;
    ULONGLONG measure_after=0,native_listen_due=0;
    uint64_t native_listen_revision=0;
    studio_ui::UpdateCheck updates;
#ifdef LJEQ_NATIVE_PREFLIGHT
    std::future<ljeq::windows::NativePreflightReport> native_scan;
    std::optional<ljeq::windows::NativePreflightReport> native_report;
    studio_ui::NativeScanBinding native_requested;
    ULONGLONG native_retry=0;
    std::unique_ptr<ljeq::windows::StudioNativeRoute> native_route;
    studio_ui::NativeFallback native_fallback;
    bool native_lab_failed=false;
#endif
    std::optional<ljeq::RoomMix> room_mix;
    std::optional<bool> effects_bypass;
    bool background_services=true,system_dirty=true,native_lab=false;
    const wchar_t* monitor_label=L"Buscando salida";
    bool minimized=false;
    studio_ui::SystemUsageSampler system_usage_sampler;
    studio_ui::SystemUsage system_usage;
    ULONGLONG next_system_usage=0;
    uint64_t next_idle_visual=0;
    ULONGLONG startup_deadline=0;
    std::string output_guid;
    std::wstring output_id;
    unsigned output_channels=0;
    ljeq::deployment::NativePresence output_native=ljeq::deployment::NativePresence::unknown;
    ULONGLONG next_update_check=0,next_monitor_retry=0;
    unsigned live_rate=48000;
    std::wstring display_output;
    bool output_signal=false,output_phones=false;
    unsigned display_rate=0;
    ljeq::StudioSession::Reading reading{};
    std::array<float,test_frames*2> signal_in{},signal_out{};
    uint64_t signal_position=0;
    bool session_pending=false;
    bool solo=false;ULONGLONG solo_deadline=0;uint64_t solo_revision=0;unsigned solo_slot=0;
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
    // The drawn analyzer glides towards the last measured one on every frame.
    studio_ui::FrameClock frames;
    std::array<double,241> spectrum_goal{},spectrum_shown{};
    bool spectrum_goal_valid=false,spectrum_shown_valid=false;
    std::chrono::steady_clock::time_point last_frame{};
    ljeq::damage::Key graph_layer_key=0; // still part of the graph, kept by painter
    ULONGLONG painted_sample=0;     // last sample given to the waterfall and meters
    unsigned live_parts=0,live_last=2; // 1: waterfall, 2: meters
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
    std::wstring custom_label=L"Personalizado";
    bool preset_open=false;
    std::array<HWND,6> labels{};
    std::array<HWND,4> history_buttons{};
    std::array<HWND,3> kind_buttons{};
    HWND notch_button{};
    std::array<HWND,5> channel_buttons{};
    std::array<HWND,2> step_buttons{};
    std::array<HWND,4> theme_buttons{},range_buttons{};
    std::array<HWND,3> ab_buttons{};
    HWND level_button{},delta_button{},band_curves_button{},target_button{},smooth_button{},capture_button{},
        hpf_button{},lpf_button{},latency_button{},clip_button{};
    // Rendering of the designed window.
    studio_ui::gfx::Gfx& painter=studio_ui::gfx::shared();
    studio_ui::gfx::Dib scene,backdrop;
    std::uint64_t backdrop_key=0;
    ljeq::damage::Grid damage;      // what the scene and the window already show
    bool view_dirty=false;          // see refresh_view
    HWND ring_shown=nullptr;        // control that had the keyboard ring
    HFONT value_font=nullptr,preamp_font=nullptr;
    int value_font_px=0;
    HWND slider_drag=nullptr;
    // View options of the graph.
    double view_hi=12,view_lo=-12;
    unsigned graph_range=0,smoothing=2,target=0;
    bool band_curves=false,show_observations=false,envelope_valid=false,capture_valid=false,cursor_in_graph=false,
        clip_latched=false,level_matched=true,band_cache_valid=false,level_dirty=true;
    double cursor_x=0,cursor_y=0;
    std::array<double,241> envelope{},captured{},input_levels{};
    bool pro_meter=false,input_trace=false,input_trace_valid=false;
    std::array<double,3> hold_db{-200,-200,-200};
    std::array<ULONGLONG,3> hold_at{};
    std::uint64_t clip_blocks_seen=0,clip_reset_frame=0;
    std::vector<ljeq::BandTrace> band_cache;
    std::wstring level_text,target_label,smooth_label,observations_label,status_text,device_name,device_info;
    double target_w=113.8,smooth_w=112.8,capture_w=118,observations_w=130.3;
    std::array<HWND,4> tool_buttons{};  // analyzer, phase, freeze, waterfall
    std::array<HWND,header_count> menu_buttons{};
    HWND advice_button{};
    std::vector<unsigned> fall;
    unsigned fall_filled=0,fall_revision=0;
    bool show_fall=true;
    std::array<double,LJEQ_MAX_BANDS> chip_gain{};
    std::array<int,LJEQ_MAX_BANDS> chip_state{};
    int menu_open=-1,menu_next=-1;
    HMENU menu_popup=nullptr;
    bool menu_on_submenu=false,menu_in_child=false;
    HFONT body=font(14),title=font(25,FW_SEMIBOLD),value=font(19,FW_SEMIBOLD),caption_font=font(12);
    HFONT native_body=nullptr,native_caption=nullptr,native_mono=nullptr;
    bool graphic=false,compact_graphic=false;
    HWND view_buttons[2]{},sidebar_toggle=nullptr,inspector_toggle=nullptr;
    unsigned focus_band=LJEQ_MAX_BANDS;
    ljeq::BandTrace focus_curve{};
    bool focus_valid=false;
    ljeq::FilterSpan focus_span{};
    bool edit_enabled=true,edit_bypass=false,syncing_fields=false;
    bool band_menu_open=false,band_menu_cancelled=false,band_change_queued=false;
    HWND typing_group=nullptr;
    HBRUSH background=CreateSolidBrush(bg);
    HBRUSH field_background=CreateSolidBrush(panel);
    HBRUSH well_background=CreateSolidBrush(palette::inset);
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
    ~App(){if(detached_menu)DestroyMenu(detached_menu);if(background)DeleteObject(background);if(field_background)DeleteObject(field_background);if(well_background)DeleteObject(well_background);for(auto f:{body,title,value,caption_font,native_body,native_caption,native_mono,value_font,preamp_font})if(f)DeleteObject(f);}
    App()=default;
    App(const App&)=delete;
    App& operator=(const App&)=delete;
};
void refresh_view(HWND hwnd);
void update_view(HWND hwnd,App& a);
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
        item(audio,hifi_workspace_cmd,L"Hi-Fi multicanal · Perfiles")&&item(audio,route_id,L"Ruta de audio")&&item(audio,status_details_cmd,L"Estado del audio y edición")&&
        item(audio,fx_bypass_cmd,L"Bypass de efectos · Conservar protección")&&
        separate(audio)&&item(audio,mixer_cmd,L"Volumen por aplicación…")&&item(audio,tone_cmd,L"Bass Boost y fidelidad…")&&item(audio,stereo_id,L"Estéreo")&&item(audio,test_id,L"Prueba de señal")&&
        item(tools,undo_cmd,L"Deshacer")&&item(tools,redo_cmd,L"Rehacer")&&item(tools,bypass_id,L"Bypass")&&
        separate(tools)&&item(tools,compare_cmd,L"Comparar A/B")&&item(tools,ab_level_cmd,L"A/B · Estimar compensación de nivel")&&item(tools,store_a_cmd,L"Guardar referencia A")&&item(tools,phase_id,L"Mostrar fase")&&
        item(config,dynamic_id,L"EQ dinámica")&&item(config,route_id,L"Configurar audio")&&
        AppendMenuW(config,MF_STRING|(frozen?MF_CHECKED:0)|(a.workspace_view.spectrum?0:MF_GRAYED),spectrum_hold_cmd,L"Congelar espectro")&&
        (!a.advisor_visible||(separate(tools)&&item(tools,advisor_cmd,L"LJ Intelligence · Analizar perfil")&&item(tools,spectrum_advisor_cmd,L"LJ Intelligence · Analizar espectro")))&&
        item(help,help_cmd,L"Audio Windows / TIDAL")&&item(help,copy_diagnostics_cmd,L"Copiar diagnóstico del motor")&&item(help,update_id,L"Buscar actualizaciones");
    if(ok)ok=AppendMenuW(file,MF_SEPARATOR,0,nullptr)&&item(file,studio_ui::exit_studio,L"Salir de LJ-EQ");
    if(ok){
        auto room=group(audio,L"Espacio para audífonos");ok=room!=nullptr;
        for(unsigned i=0;ok&&i<room_names.size();++i)ok=item(room,room_cmd+i,room_names[i]);
    }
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
        (a.background_services?0:MF_GRAYED),auto_device_profile_cmd,L"Cargar perfil por dispositivo automáticamente")!=FALSE;
    if(ok){
        auto crossfeed=group(audio,L"Crossfeed · Audífonos");ok=crossfeed!=nullptr;
        const wchar_t* names[]={L"Suave",L"Moderado",L"Intenso"};
        for(unsigned i=0;ok&&i<3;++i)ok=item(crossfeed,crossfeed_base+i,names[i]);
    }
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(ok)ok=item(audio,native_advanced_cmd,L"APO propio · Limitador True Peak 4×");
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
        auto theme=group(config,L"Tema de la interfaz");ok=theme!=nullptr;
        const std::pair<UINT,std::pair<studio_ui::Theme,const wchar_t*>> choices[]={
            {theme_aurora_cmd,{studio_ui::Theme::aurora,L"Aurora"}},{theme_porcelana_cmd,{studio_ui::Theme::porcelana,L"Porcelana"}},
            {theme_ultra_cmd,{studio_ui::Theme::ultravioleta,L"Ultravioleta"}},{theme_consola_cmd,{studio_ui::Theme::consola,L"Consola de precisión"}}};
        for(const auto& [command,choice]:choices)
            if(ok)ok=AppendMenuW(theme,MF_STRING|(studio_ui::current_theme==choice.first?MF_CHECKED:0),command,choice.second)!=FALSE;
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
    // The menu is never attached as a bar: the header buttons open its popups.
    a.detached_menu=root;SetPropW(hwnd,L"LJEQ.Menu",root);
    a.pending_menu_paint_items=nullptr;
    if(previous)DestroyMenu(previous);
    a.menu_paint_items=std::move(painted);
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
            // The profile selector sits inside the header pill.
            const bool pill=GetDlgCtrlID(h)==static_cast<int>(preset_id);
            const COLORREF face=opened&&enabled?palette::active:panel;
            if(pill){
                face_canvas.clear(face);
                if(focused&&!opened)face_canvas.outline(0,0,w,height,accent,8.f);
            }else{
                face_canvas.clear(scope::canvas);
                face_canvas.round(0,0,w,height,face,8.f);
                face_canvas.outline(0,0,w,height,focused?accent:palette::rule,8.f);
            }
            face_canvas.label(vector_label,10.f,0,w-36.f,height,IsWindowEnabled(h)?fg:muted,studio_ui::Canvas::body,pill);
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
    const auto native_font=[&](int size){return studio_ui::fonts::ui_font(d.px(size),FW_NORMAL,ANTIALIASED_QUALITY);};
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
    for(auto h:{a.hz,a.gain,a.q,a.slope,a.preamp})if(h)SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(d.px(2),d.px(2)));
    a.value_font_px=0; // the value fields take the design monospace again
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
        SendMessageW(tip,TTM_SETTIPTEXTCOLOR,palette::ink,0);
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
    add(a.bypass,L"Omitir la ecualización. \"Solo mide\" indica que Windows no está recibiendo la curva.");
    add(a.hpf_button,L"Pasa altos. Pulsa otra vez para cambiar entre 12 y 24 dB por octava.");
    add(a.lpf_button,L"Pasa bajos. Pulsa otra vez para cambiar entre 12 y 24 dB por octava.");
    add(a.notch_button,L"Notch: elimina una frecuencia estrecha. El Q ajusta el ancho.");
    add(a.delta_button,L"Delta: escucha lo que cambia el EQ en una salida estéreo vinculada o en el APO propio compatible.");
    add(a.level_button,L"Auto Gain A/B. Estimación inicial y ajuste en LUFS tras medir el mismo audio con las dos curvas.");
    add(a.solo_button,L"Escucha esta banda durante 5 s en el APO propio. Pulsa otra vez para volver.");
    add(a.phase,L"Mostrar u ocultar la respuesta de fase.");
    add(a.dynamic_button,L"Abrir los controles de ecualización dinámica.");
    add(a.inspector_toggle,L"Mostrar u ocultar el panel de banda (F8).");
    add(a.sidebar_toggle,L"Mostrar u ocultar la barra lateral (F9).");
    add(a.view_buttons[0],L"Mostrar la curva paramétrica.");
    add(a.view_buttons[1],L"Mostrar los faders de las bandas.");
    add(a.route,L"Comprueba si la salida física permite usar LJ-EQ Native.");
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
    add(a.theme_buttons[0],L"Tema Aurora.");
    add(a.listening_picker,L"Modo de escucha. Cada modo guarda sus propios ajustes.");
    add(a.theme_buttons[1],L"Paleta Porcelana.");
    add(a.theme_buttons[2],L"Paleta Ultravioleta.");
    add(a.theme_buttons[3],L"Tema Consola de precisión.");
    for(unsigned i=0;i<a.history_buttons.size();++i){
        constexpr const wchar_t* help[]={L"Deshacer",L"Rehacer",L"Alternar con la referencia A",L"Guardar la referencia A"};
        add(a.history_buttons[i],help[i]);
    }
    add(a.tool_buttons[0],L"Mostrar u ocultar el analizador de espectro.");
    add(a.tool_buttons[2],L"Congelar el espectro actual.");
    add(a.tool_buttons[3],L"Mostrar u ocultar la cascada del espectro.");
    add(a.advice_button,L"LJ Intelligence: analizar el perfil.");
    add(a.stereo,L"Balance y anchura estéreo.");
    add(a.flat,L"Restablecer la ecualización.");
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
            const bool absent=h==a.gain&&ljeq::fixed_gain(b.kind);
            wchar_t text[64]{};
            swprintf_s(text,h==a.gain&&value>=.005?L"%+.2f":L"%.2f",std::abs(value)<.005?0.:value);
            if(absent)wcscpy_s(text,L"\u2014");
            ControlPaint paint(h,msg,wp,lp);auto dc=paint.dc;
            RECT r{};if(!dc||!GetClientRect(h,&r))return 0;
            auto font=reinterpret_cast<HFONT>(SendMessageW(h,WM_GETFONT,0,0));
            auto old=font?SelectObject(dc,font):nullptr;
            const bool enabled=IsWindowEnabled(h)!=FALSE;
            SetBkColor(dc,palette::inset);SetTextColor(dc,enabled?fg:palette::disabled);
            if(h==a.hz)wcscat_s(text,L" Hz");else if((h==a.gain&&!absent)||h==a.preamp)wcscat_s(text,L" dB");
            SIZE size{};const auto count=static_cast<int>(std::wcslen(text));
            GetTextExtentPoint32W(dc,text,count,&size);
            ExtTextOutW(dc,std::max<LONG>(0,(r.right-size.cx)/2),(r.bottom-size.cy)/2,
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
const wchar_t* kind_name(unsigned k){
    constexpr const wchar_t* names[]={L"Estante grave",L"Campana",L"Estante agudo",L"Pasa altos 12 dB/oct",
        L"Pasa bajos 12 dB/oct",L"Notch",L"Pasa altos 24 dB/oct",L"Pasa bajos 24 dB/oct"};
    static_assert(std::size(names)==LJEQ_LAST_FILTER+1);
    return names[k<=LJEQ_LAST_FILTER?k:LJEQ_BELL];
}
// Short caption of a filter without gain, for chips and faders.
const wchar_t* cut_caption(unsigned k){return ljeq::high_pass(k)?L"HPF":ljeq::low_pass(k)?L"LPF":L"Notch";}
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
    return i==0?ljeq::DialKind::frequency:i==1?ljeq::DialKind::gain:ljeq::uses_q(b.kind)?ljeq::DialKind::quality:ljeq::DialKind::slope;
}
const wchar_t* precision_name(unsigned i,const ljeq_band_v1& b) noexcept {
    return i==0?L"Frecuencia":i==1?L"Ganancia":ljeq::uses_q(b.kind)?L"Q":L"Pendiente";
}
ljeq::StudioLayout studio(HWND hwnd);
// Text of a band chip, read by narrators; the chip itself is painted.
void sync_frequency_label(App& a,unsigned i){
    const auto& b=a.model.draft().bands[i];
    wchar_t value[32]{};
    if(!a.workspace_view.frequencies)swprintf_s(value,L"%02u",i+1);
    else ljeq::band_frequency_text(value,b.hz,80);
    if(a.band_values[i])set_text_if_changed(a.band_values[i],value);
}
bool locked_band(const App& a,unsigned index){
    return index<LJEQ_MAX_BANDS&&(a.locks[a.active]&(1u<<index));
}
bool respects_locks(const App& a,const ljeq_settings_v1& candidate){
    if(!a.locks[a.active])return true;
    const auto& s=a.model.draft();
    for(unsigned i=0;i<s.count;++i)
        if(locked_band(a,i)&&(i>=candidate.count||!ljeq::identical_band(s.bands[i],candidate.bands[i])))return false;
    return true;
}
void place_bank(HWND hwnd,App& a);
// State of the band controls. Geometry is decided by place_design.
void sync_console_bank(App& a,studio_ui::ChildLayoutBatch* moves=nullptr){
    if(!a.status)return;
    const auto& s=a.model.draft();
    const bool reflow=s.count!=a.bank_count||a.bank_frequencies!=a.workspace_view.frequencies;
    const bool palette_changed=a.bank_uniform!=a.uniform_bands;
    const bool selection_changed=a.bank_selection!=a.selected;
    const unsigned previous=a.bank_selection;
    a.bank_uniform=a.uniform_bands;a.bank_frequencies=a.workspace_view.frequencies;
    a.bank_count=s.count;a.bank_selection=a.selected;
    // Count changes outside layout() also move up to 62 sibling windows.
    if(reflow&&!moves)place_bank(GetParent(a.status),a);
    const auto visible=[&](HWND h,bool show){
        if(moves)moves->visible(h,show);
        else studio_ui::show_child_if_changed(h,show);
    };
    for(unsigned i=0;i<a.band_faders.size();++i){
        const auto h=a.band_faders[i],label=a.band_values[i];
        if(!h||!label||i>=s.count)continue;
        const auto& b=s.bands[i];
        const auto pos=static_cast<int>(std::lround((24.-ljeq::node_db(b))*10.));
        if(SendMessageW(h,TBM_GETPOS,0,0)!=pos)SendMessageW(h,TBM_SETPOS,TRUE,pos);
        const bool enabled=!locked_band(a,i)&&b.enabled&&!s.bypass&&!a.solo&&!a.audio_probe&&!ljeq::fixed_gain(b.kind);
        const bool changed=(IsWindowEnabled(h)!=FALSE)!=enabled;
        if(changed)EnableWindow(h,enabled);
        if((IsWindowEnabled(label)!=FALSE)!=(!a.solo&&!a.audio_probe))EnableWindow(label,!a.solo&&!a.audio_probe);
        sync_frequency_label(a,i);
        const int state=(b.enabled?1:0)|(s.bypass?2:0)|int(b.kind)<<2;
        const bool chip_changed=a.chip_gain[i]!=b.gain_db||a.chip_state[i]!=state;
        a.chip_gain[i]=b.gain_db;a.chip_state[i]=state;
        if(chip_changed)InvalidateRect(label,nullptr,FALSE);
        if(reflow||changed||palette_changed||(selection_changed&&(i==a.selected||i==previous))){
            InvalidateRect(h,nullptr,FALSE);InvalidateRect(label,nullptr,FALSE);
        }
    }
    if(!moves&&a.hz&&(GetWindowLongPtrW(a.hz,GWL_STYLE)&WS_VISIBLE)&&a.selected<s.count){
        // The third dial and its edit always expose the same parameter.
        const bool quality=ljeq::uses_q(s.bands[a.selected].kind);
        visible(a.q,quality);visible(a.slope,!quality);
    }
    if(has_precision_dials(a)&&a.selected<s.count){
        const auto& b=s.bands[a.selected];
        const double values[]={b.hz,ljeq::node_db(b),ljeq::uses_q(b.kind)?b.q:b.slope};
        for(unsigned i=0;i<a.precision_dials.size();++i){
            const auto h=a.precision_dials[i];
            const int tick=ljeq::dial_ticks-ljeq::dial_position(precision_kind(i,b),values[i]);
            const bool position_changed=SendMessageW(h,TBM_GETPOS,0,0)!=tick;
            if(position_changed)SendMessageW(h,TBM_SETPOS,TRUE,tick);
            const auto* name=precision_name(i,b);
            wchar_t text[64]{};GetWindowTextW(h,text,64);
            const bool name_changed=std::wcscmp(text,name)!=0;
            if(name_changed)set_text_if_changed(h,name);
            const bool enabled=!locked_band(a,a.selected)&&b.enabled&&!s.bypass&&!a.solo&&!a.audio_probe&&!(i==1&&ljeq::fixed_gain(b.kind));
            const bool enable_changed=(IsWindowEnabled(h)!=FALSE)!=enabled;
            if(enable_changed)EnableWindow(h,enabled);
            if(reflow||selection_changed||palette_changed||position_changed||name_changed||enable_changed)InvalidateRect(h,nullptr,FALSE);
        }
    }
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
    const bool editable=!locked_band(a,a.selected);
    EnableWindow(a.hz,editable);EnableWindow(a.kind,editable);EnableWindow(a.enabled,editable);
    EnableWindow(a.q,editable&&ljeq::uses_q(b.kind));
    EnableWindow(a.slope,editable&&!ljeq::uses_q(b.kind));
    EnableWindow(a.gain,editable&&!ljeq::fixed_gain(b.kind));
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
    for(auto h:{a.kind_buttons[0],a.kind_buttons[1],a.kind_buttons[2],a.hpf_button,a.lpf_button,a.notch_button})if(h){
        if((IsWindowEnabled(h)!=FALSE)!=(editable&&!a.solo&&!a.audio_probe))EnableWindow(h,editable&&!a.solo&&!a.audio_probe);
        InvalidateRect(h,nullptr,FALSE);
    }
    for(auto h:a.channel_buttons)if(h)InvalidateRect(h,nullptr,FALSE);
    a.syncing_fields=false;
}
EditSnapshot snapshot(const App& a){return {a.model.draft(),a.selected,a.other,a.other_selected,a.domain,a.active,a.dynamic,a.tone,a.locks};}
ljeq::AdvancedProfile advanced(const App& a){
    ljeq::AdvancedProfile p{};p.domain=a.domain;p.active=a.active;
    p.first=a.active?a.other:a.model.draft();p.second=a.active?a.model.draft():a.other;
    p.first_selected=a.active?a.other_selected:a.selected;p.second_selected=a.active?a.selected:a.other_selected;p.dynamic=a.dynamic;p.locks=a.locks;
    return p;
}
void restore_fields(App& a,const EditSnapshot& s){
    a.selected=s.selected;a.other=s.other;a.other_selected=s.other_selected;a.domain=s.domain;a.active=s.active;a.dynamic=s.dynamic;a.tone=s.tone;a.locks=s.locks;
}
bool restore(App& a,const EditSnapshot& s){
    if(!a.model.edit(s.settings))return false;
    restore_fields(a,s);return true;
}
bool edit_recorded(App& a,const ljeq_settings_v1& settings){
    const auto before=snapshot(a);
    if(!respects_locks(a,settings)||!a.model.edit(settings))return false;
    a.history.record(before);return true;
}
// The original session path remains the music profile and the base for
// global settings (theme, shortcuts, devices) regardless of listening mode.
std::filesystem::path mode_path(const App& a,unsigned mode){
    auto path=a.session_path;
    if(mode&&!path.empty()){path+=L".";path+=ljeq::listening_modes[mode].key;}
    return path;
}
std::filesystem::path app_modes_path(const App& a){
    auto path=a.session_path;
    if(!path.empty())path+=L".app-modes";
    return path;
}
std::filesystem::path mode_preference(const App& a){
    auto path=a.session_path;
    if(!path.empty())path+=L".listening-mode";
    return path;
}
unsigned saved_listening_mode(const App& a){
    std::string key;
    if(studio_ui::read_profile_bytes(mode_preference(a),key))
        for(unsigned i=1;i<ljeq::listening_modes.size();++i)
            if(key==ljeq::listening_modes[i].key)return i;
    return 0;
}
EditSnapshot profile_snapshot(const ljeq::AdvancedProfile& p){
    return {p.active?p.second:p.first,p.active?p.second_selected:p.first_selected,
        p.active?p.first:p.second,p.active?p.first_selected:p.second_selected,p.domain,p.active,p.dynamic,{},p.locks};
}
std::filesystem::path tone_path(std::filesystem::path session){
    session+=L".tone";
    return session;
}
void restore_tone(App& a,const ljeq::AdvancedProfile& profile) noexcept {
    try{
        std::string data;
        ljeq::ToneLayer layer{};
        if(studio_ui::read_profile_bytes(tone_path(mode_path(a,a.listening_mode)),data)&&
           ljeq::ToneSession::decode(data,profile,layer))a.tone=std::make_shared<const ljeq::ToneLayer>(layer);
    }catch(...){a.tone.reset();}
}
void save_tone(const App& a) noexcept {
    // A metadata failure must never prevent closing or restoring the audio.
    try{
        const auto path=tone_path(mode_path(a,a.listening_mode));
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
        if(!studio_ui::save_profile_protected(mode_path(a,a.listening_mode),ljeq::AdvancedProfileCodec::encode_for_storage(advanced(a),a.live_rate),a.live_rate,true))return false;
        studio_ui::discard_checkpoint(mode_path(a,a.listening_mode));
        save_tone(a);a.session_dirty=false;return true;
    }catch(...){return false;}
}
void queue_session(HWND hwnd,App& a){
    if(!a.session_ready)return;
    a.session_dirty=true;
    // Throttle the draft independently. A continuous drag keeps postponing
    // the full autosave, but cannot postpone the recovery point indefinitely.
    if(!a.checkpoint_due)a.checkpoint_due=SetTimer(hwnd,checkpoint_timer,250,nullptr)!=0;
    if(!SetTimer(hwnd,autosave_timer,900,nullptr))save_session(a);
}
void update_history_buttons(App& a){
    const bool enabled[]={a.history.can_undo(),a.history.can_redo(),a.compare_slot.has_value(),true};
    for(unsigned i=0;i<a.history_buttons.size();++i){
        const auto h=a.history_buttons[i];
        if(h&&(IsWindowEnabled(h)!=FALSE)!=enabled[i]){EnableWindow(h,enabled[i]);InvalidateRect(h,nullptr,FALSE);}
    }
    a.level_dirty=true;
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
bool automatic_device_eligible(App& a,const studio_ui::DefaultReading& m){
    return a.auto_device_profiles&&a.background_services&&!a.session.running()&&
        a.monitor.running()&&m.endpoint_ready&&!m.cable&&m.matches_render_guid()&&!m.name.empty()&&
        ljeq::endpoint_guid(m.guid)&&ljeq::deployment::output_format(m.rate,m.channels).supported()&&
        m.id==a.output_id&&m.guid==a.output_guid&&m.rate==a.live_rate&&m.channels==a.output_channels;
}
void keep_current_device_curve(App& a){
    if(!a.auto_device_profiles||!a.session_ready||!a.monitor.running())return;
    const auto current=a.monitor.read();
    if(current.id==a.output_id&&current.guid==a.output_guid&&!current.cable&&ljeq::endpoint_guid(current.guid)){
        a.auto_device_gate.keep_current(studio_ui::device_profile_path(a.session_path,current.guid,a.listening_mode));
        a.auto_device_result=L"Current curve retained after explicit action";
    }
}
// Is the curve really going to Windows, or is Studio only measuring?
bool curve_reaches_audio(const App& a){
    if(a.session.running())return true;
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(a.native_lab)return a.native_route&&!a.native_lab_failed&&a.native_route->snapshot().stored!=0;
#endif
    return a.background_services&&a.route_applies;
}
const wchar_t* eq_check_label(const App& a){
    if(!curve_reaches_audio(a))return L"Solo medición";
    if(a.delta)return L"Sin verificar (Delta)";
    switch(a.eq_check.evidence()){
    case ljeq::EqEvidence::verified:return L"EQ verificado en la salida";
    case ljeq::EqEvidence::no_effect:return L"La salida no muestra el EQ";
    case ljeq::EqEvidence::flat_curve:return L"Sin verificar: curva casi plana";
    case ljeq::EqEvidence::unclear:return L"Sin verificar: medida no concluyente";
    default:return L"Sin verificar: reproduce música";
    }
}
std::wstring eq_details(const App& a){
    const auto m=a.eq_check.details();
    std::wstring text=eq_check_label(a);
    if(!m.observations)return text;
    text+=L"\r\n"+std::to_wstring(m.observations)+L" pares de espectros";
    if(m.observations>=ljeq::EqCheck::required&&m.bands>=8){
        wchar_t error[96]{};
        swprintf_s(error,L" · %u de %u bandas · Error RMS de forma %.2f dB",m.bands,ljeq::EqCheck::bands,m.rms_error_db);
        text+=error;
    }
    return text;
}
bool can_use_linear(const App& a,const studio_ui::DefaultReading& m){
    return !a.native_lab&&a.linked.ready(m)&&m.external==studio_ui::LinkedStage::post_mix&&
        m.id==a.output_id&&m.guid==a.output_guid&&m.rate==a.live_rate&&m.channels==a.output_channels&&
        ljeq::linear_phase_compatible(advanced(a),m.rate,m.channels);
}
bool comparable_banks(const App& a){
    if(!a.compare_slot||a.domain||a.compare_slot->domain)return false;
    const auto& reference=*a.compare_slot;
    return ljeq::LiveEqCheck::comparable(advanced(a))&&!reference.settings.bypass&&
        ljeq::AdvancedProfileCodec::neutral(reference.settings)&&
        std::none_of(reference.dynamic.begin(),reference.dynamic.end(),[](const auto& b){
            return b.struct_size&&b.enabled&&b.range_db<0;});
}
bool same_comparison(const App& a){
    if(!a.comparison||!comparable_banks(a))return false;
    const auto& saved=a.compare_slot->settings;
    const auto& shown=a.model.draft();
    return a.comparison->matches(a.live_rate,a.editing_a?shown:saved,a.editing_a?saved:shown);
}
void clear_comparison(App& a){
    if(a.comparison)a.input.compare({});
    a.comparison.reset();a.measured=false;a.level_dirty=true;
}
// Fall back to the existing estimate while measuring or without isolated PCM.
bool ab_levels(const App& a,ljeq::ABLevel& report){
    if(!a.compare_slot)return false;
    if(a.measured&&same_comparison(a)&&a.comparison->read(report))return true;
    const auto& saved=*a.compare_slot;
    ljeq::AdvancedProfile reference{};
    reference.domain=saved.domain;reference.active=saved.active;
    reference.first=saved.active?saved.other:saved.settings;
    reference.second=saved.active?saved.settings:saved.other;
    reference.dynamic=saved.dynamic;
    return ljeq::estimate_ab_profiles(reference,advanced(a),a.live_rate,report,a.editing_a);
}
// Auto Gain: lower the louder side of A/B while it is heard. It never boosts.
double match_cut(const App& a,const ljeq::ABLevel& report){
    if(!a.auto_gain)return 0;
    const double excess=(a.editing_a?report.a_db:report.b_db)-(a.editing_a?report.b_db:report.a_db);
    return std::isfinite(excess)&&excess>.05?std::min(excess,24.):0;
}
double ab_match_db(const App& a){
    ljeq::ABLevel report{};
    return a.auto_gain&&ab_levels(a,report)?match_cut(a,report):0;
}
ljeq::MonitorOptions listening_options(const App& a){return {a.delta,ab_match_db(a)};}
#ifdef LJEQ_NATIVE_PREFLIGHT
uint64_t preview_revision(const App&,const studio_ui::DefaultReading&,bool split=false);
#endif
// Why Delta cannot be heard right now, or nullptr.
const wchar_t* delta_blocker(App& a){
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(a.native_lab){
        const auto m=a.monitor.read();
        if(a.solo||m.channels!=2||!preview_revision(a,m,true))
            return L"Delta necesita el APO propio compatible, estéreo y la curva confirmada";
        return nullptr;
    }
#endif
    if(a.session.running())return L"Detén la señal de prueba para escuchar \u0394 Delta";
    if(a.model.draft().bypass&&(!a.domain||a.other.bypass))return L"Con Bypass el ecualizador no cambia nada";
    if(!a.background_services||!a.monitor.running())return L"\u0394 Delta necesita la ruta de Equalizer APO";
    const auto current=a.monitor.read();
    if(!a.linked.ready(current))return L"\u0394 Delta necesita Equalizer APO vinculado en esta salida";
    if(current.channels!=2)return L"\u0394 Delta necesita una salida estéreo";
    return nullptr;
}
void submit_system_profile(App& a,bool plain=false){
    if(!a.system_dirty)return;
    a.eq_check.reset();
    if(!a.native_lab){
        if(!a.background_services||!a.session_ready||a.session.running()||!a.monitor.running())return;
        const auto current=a.monitor.read();
        if(!a.linked.ready(current)||current.id!=a.output_id||current.guid!=a.output_guid||
           current.rate!=a.live_rate||current.channels!=a.output_channels||
           !ljeq::deployment::allow_external_profile(a.output_native))return;
        if(automatic_device_eligible(a,current)){
            const auto path=studio_ui::device_profile_path(a.session_path,current.guid,a.listening_mode);
            if(!path.empty()&&!a.auto_device_gate.resolved(path))return;
        }
        const auto options=plain?ljeq::MonitorOptions{}:listening_options(a);
        if(a.linked.submit(current,advanced(a),GetTickCount64(),
           [monitor=&a.monitor](const studio_ui::LinkedBinding& binding){return binding.recheck(*monitor);},options,!plain&&a.linear_requested&&can_use_linear(a,current))){
            a.system_dirty=false;
            a.match_confirmed=false;a.level_dirty=true;
            if(!(a.sent_options==options)){a.sent_options=options;a.level_dirty=true;}
        }
        return;
    }
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(!a.native_route||a.native_lab_failed)return;
    const auto current=a.monitor.read();
    if(!current.native_trial_possible()||current.id!=a.output_id||current.guid!=a.output_guid||
       current.rate!=a.live_rate||current.channels!=a.output_channels){
        a.native_route->stop();
        a.native_lab_failed=true;
        return;
    }
    if(a.domain&&current.channels!=2)return;
    if(automatic_device_eligible(a,current)){
        const auto path=studio_ui::device_profile_path(a.session_path,current.guid,a.listening_mode);
        if(!path.empty()&&!a.auto_device_gate.resolved(path))return;
    }
    const auto profile=advanced(a);
    if(!a.room_mix&&a.native_report&&a.native_requested.matches(current))
        a.room_mix=a.native_report->stored_room;
    if(!a.effects_bypass&&a.native_report&&a.native_requested.matches(current))
        a.effects_bypass=a.native_report->stored_bypass;
    const auto room=ljeq::room_supported(current.channels,profile.domain,profile.first,profile.second)?
        a.room_mix.value_or(ljeq::RoomMix{}):ljeq::RoomMix{};
    if(a.native_route->submit(current.id,current.rate,current.channels,profile,room,a.effects_bypass.value_or(false))){
        a.system_dirty=false;a.native_listen_due=0;a.match_confirmed=false;a.level_dirty=true;
    }
#else
    (void)a;
#endif
}
#ifdef LJEQ_NATIVE_PREFLIGHT
uint64_t preview_revision(const App& a,const studio_ui::DefaultReading& current,bool split){
    if(!a.native_lab||!a.native_route||a.native_lab_failed||a.system_dirty||a.effects_bypass.value_or(false)||(a.domain&&(!split||a.other.bypass))||
       a.model.draft().bypass||a.audio_probe||a.session.running()||!a.native_report||
       a.native_report->preview!=S_OK||!a.native_requested.matches(current)||
       !current.native_trial_possible()||current.id!=a.output_id||
       current.rate!=a.live_rate||current.channels!=a.output_channels)return 0;
    const auto state=a.native_route->snapshot();
    return state.running&&state.requested==state.stored&&state.advanced_requested==state.advanced_stored?
        state.revision:0;
}
void native_listening_tick(App& a,const studio_ui::DefaultReading& m,ULONGLONG now){
    if(!a.native_route||a.native_lab_failed||!m.native_trial_possible()){
        a.native_listen_revision=0;a.delta=false;a.match_confirmed=false;return;
    }
    if(a.solo||a.audio_probe){a.native_listen_due=0;a.native_listen_revision=0;return;}
    const auto base=preview_revision(a,m,true);
    if(!base||m.channels!=2){
        if(!a.system_dirty&&a.native_route->snapshot().requested==a.native_route->snapshot().stored)a.delta=false;
        a.match_confirmed=false;return;
    }
    const auto state=a.native_route->snapshot();
    if(a.native_listen_revision&&state.preview_status!=E_PENDING&&FAILED(state.preview_status)){
        a.delta=false;a.match_confirmed=false;a.native_listen_revision=0;
        a.native_listen_due=now+5000;a.level_dirty=true;return;
    }
    const bool confirmed=state.preview_status==S_OK&&a.native_listen_revision==base;
    if(confirmed!=a.match_confirmed){a.match_confirmed=confirmed;a.level_dirty=true;}
    if(now<a.native_listen_due)return;
    const auto options=listening_options(a);
    if(!options.delta&&!options.match_db&&!a.native_listen_revision){
        a.sent_options={};a.native_listen_due=now+2000;return;
    }
    if(!a.native_route->listen(m.id,m.rate,m.channels,base,options.delta,options.match_db)){
        a.delta=false;a.match_confirmed=false;a.native_listen_due=now+1000;return;
    }
    a.sent_options=options;a.level_dirty=true;
    a.native_listen_revision=options.delta||options.match_db?base:0;
    a.native_listen_due=now+2000; // Shorter than the five-second PCM lease.
}
#endif
void request_listening(App& a){
    a.level_dirty=true;a.match_confirmed=false;a.eq_check.reset();
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(a.native_lab){
        a.native_listen_due=0;
        native_listening_tick(a,a.monitor.read(),GetTickCount64());
        return;
    }
#endif
    a.system_dirty=true;submit_system_profile(a);
}
void update_ab_measurement(App& a,const studio_ui::DefaultReading& m,ULONGLONG now){
    const bool eligible=a.auto_gain&&a.compare_slot&&m.channels==2&&
        (a.native_lab||(a.route_applies&&m.external==studio_ui::LinkedStage::post_mix))&&
        comparable_banks(a);
    if(a.comparison&&(!eligible||!same_comparison(a)||(!a.measured&&!a.input_reading.running))){
        const bool applied=a.measured;
        clear_comparison(a);
        if(applied)request_listening(a);
    }
    if(!eligible||a.measured||a.dragging||a.delta||a.solo||a.audio_probe||!a.input_reading.running||
       now<a.measure_after||a.system_dirty)return;
    if(!a.comparison){
        const auto& saved=a.compare_slot->settings;
        const auto& shown=a.model.draft();
        a.measure_after=now+500;
        try{
            a.comparison=ljeq::LiveAB::start(a.live_rate,a.editing_a?shown:saved,a.editing_a?saved:shown);
            a.input.compare(a.comparison);
        }catch(const std::bad_alloc&){return;}
    }
    ljeq::ABLevel result{};
    if(a.comparison&&a.comparison->read(result)){
        a.input.compare({});a.measured=true;request_listening(a);
    }
}
void cancel_solo(App& a){
    if(!a.solo)return;a.solo=false;a.solo_deadline=0;
    if(a.gain_slider)EnableWindow(a.gain_slider,!a.model.draft().bypass&&!a.audio_probe);
    sync_console_bank(a);
    set_text_if_changed(a.solo_button,L"Solo");
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(a.native_route&&!a.native_lab_failed&&a.solo_revision){
        const auto m=a.monitor.read();
        if(m.native_trial_possible())a.native_route->preview(m.id,m.rate,m.channels,a.solo_revision,nullptr);
    }
#endif
    a.solo_revision=0;
}
void cancel_audio_probe(App& a){
    if(!a.audio_probe)return;a.audio_probe=false;a.probe_deadline=0;
    if(a.gain_slider)EnableWindow(a.gain_slider,!a.model.draft().bypass&&!a.solo);
    sync_console_bank(a);
    a.system_dirty=true;submit_system_profile(a);
}
// Delta and the level match are listening aids. Leave the plain curve behind.
bool restore_monitoring(App& a){
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(a.native_lab&&a.native_listen_revision&&a.native_route){
        const auto m=a.monitor.read();
        if(m.native_trial_possible())a.native_route->listen(m.id,m.rate,m.channels,a.native_listen_revision,false,0);
        a.native_listen_revision=0;
    }
#endif
    if(!a.native_lab&&a.linked.needs_restore()){
        // Keep the live binding available to the writer through its final
        // guard and readback. Preserve the user's Auto Gain preference.
        a.system_dirty=true;
        submit_system_profile(a,true);
        if(a.system_dirty||!a.linked.confirm_plain()){
            a.system_dirty=true;
            return false;
        }
    }
    a.delta=false;
    a.linear_requested=a.linear_active=false;
    return true;
}
void publish_editor_change(App& a,HWND typing,bool mode_change=false){
    if(a.comparison&&!same_comparison(a))clear_comparison(a);
    a.measure_after=GetTickCount64()+350;
    // A manual filter edit commits the visible curve. Never undo a user's
    // subsequent changes by applying an obsolete tone snapshot.
    if(a.tone&&(a.domain||!ljeq::same_curve(a.tone->rendered,a.model.draft())))a.tone.reset();
    if(a.console_nav[8])InvalidateRect(a.console_nav[8],nullptr,FALSE);
    if(mode_change)a.auto_device_gate.reset();
    else keep_current_device_curve(a);
    cancel_solo(a);cancel_audio_probe(a);
    if(a.delta&&a.model.draft().bypass&&(!a.domain||a.other.bypass))a.delta=false;
    a.system_dirty=true;
    submit_system_profile(a);
    a.typing_group=typing;
    a.clear_graph_hover();
    a.curve_valid=false;
    if(a.session.running())a.session_pending=true;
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
void refresh(HWND hwnd,App& a,HWND typing=nullptr,bool mode_change=false){
    publish_editor_change(a,typing,mode_change);
    set_text_if_changed(a.listening_picker,ljeq::listening_modes[a.listening_mode].name);
    set_text_if_changed(a.dynamic_button,advanced(a).dynamic_enabled()?L"Dinámica activa":L"EQ dinámica");
    set_text_if_changed(a.domain_button,a.domain==LJEQ_EQ_LR?L"EQ L/R":a.domain==LJEQ_EQ_MS?L"EQ M/S":L"EQ estéreo");
    set_text_if_changed(a.channel_button,a.domain==LJEQ_EQ_MS?(a.active?L"Side":L"Mid"):a.domain==LJEQ_EQ_LR?(a.active?L"Derecha":L"Izquierda"):L"Enlazados");
    EnableWindow(a.channel_button,a.domain!=0);EnableWindow(a.stereo,a.domain==0);EnableWindow(a.domain_button,TRUE);
    const auto& s=a.model.draft();a.selected=std::min(a.selected,s.count-1);
    if(!a.band_menu_open)sync_band_count(a.count,s.count);
    const std::wstring label=a.saved_name.empty()?L"Personalizado":a.saved_name.substr(0,48);
    if(label!=a.custom_label){
        SendMessageW(a.preset,CB_DELETESTRING,0,0);
        SendMessageW(a.preset,CB_INSERTSTRING,0,reinterpret_cast<LPARAM>(label.c_str()));a.custom_label=label;
    }
    set_combo_if_changed(a.preset,a.active_preset);
    fields(a,typing);update_history_buttons(a);refresh_view(hwnd);queue_session(hwnd,a);
}
void notify_editor(HWND hwnd,App& a,const wchar_t* message,bool warning=false);
LRESULT CALLBACK scene_face(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data);
LRESULT CALLBACK scene_slider(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data);
LRESULT CALLBACK preset_picker(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data);
bool create(HWND hwnd,App& a){
    if(!a.background||!a.field_background)return false;
    ljeq_settings_v1 initial{};
    if(ljeq_defaults(&initial,sizeof(initial))!=LJEQ_OK||!a.model.bind(48000,initial)||
       !a.model.new_flat_layout(ljeq::studio_min_bands))return false;
    try{
        if(!a.session_path.empty()){
            ljeq::AdvancedProfile restored{};
            a.listening_mode=saved_listening_mode(a);
            a.session_recovery=studio_ui::recover_session(mode_path(a,a.listening_mode),48000,restored);
            if(a.listening_mode&&a.session_recovery!=studio_ui::Recovery::primary&&a.session_recovery!=studio_ui::Recovery::backup){
                a.listening_mode=0;
                a.session_recovery=studio_ui::recover_session(a.session_path,48000,restored);
            }
            if(a.session_recovery==studio_ui::Recovery::primary||a.session_recovery==studio_ui::Recovery::backup){
                if(!restore(a,profile_snapshot(restored))){a.session_recovery=studio_ui::Recovery::unavailable;a.session_path.clear();}
                else if(a.session_recovery==studio_ui::Recovery::primary)restore_tone(a,restored);
            }else if(a.session_recovery==studio_ui::Recovery::unavailable)a.session_path.clear();
        }
    }catch(...){a.session_path.clear();}
    a.manual_mode=a.listening_mode;
    if(a.background_services&&!a.session_path.empty()){
        try{
            std::string raw;
            auto modes=std::make_shared<ljeq::AppModes>();
            if(studio_ui::read_profile_bytes(app_modes_path(a),raw)&&modes->decode(raw)&&!modes->rules.empty()){
                a.app_modes=std::move(modes);
                a.monitor.watch_apps(a.app_modes);
            }
        }catch(...){a.app_modes.reset();}
    }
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
    auto edit=[&](UINT id){return control(hwnd,L"EDIT",L"",ES_AUTOHSCROLL|ES_CENTER|WS_TABSTOP,id);};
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
    a.tool_buttons[1]=nullptr;
    a.domain_button=control(hwnd,L"BUTTON",L"EQ estéreo",BS_OWNERDRAW|WS_TABSTOP,domain_id);
    a.channel_button=control(hwnd,L"BUTTON",L"Izquierda",BS_OWNERDRAW|WS_TABSTOP,channel_id);
    a.dynamic_button=control(hwnd,L"BUTTON",L"EQ dinámica",BS_OWNERDRAW|WS_TABSTOP,dynamic_id);
    a.solo_button=control(hwnd,L"BUTTON",L"Solo",BS_OWNERDRAW|WS_DISABLED,solo_id);
    a.flat=control(hwnd,L"BUTTON",L"Restablecer",BS_OWNERDRAW|WS_TABSTOP,flat_id);
    a.update=control(hwnd,L"BUTTON",L"Buscar actualizaciones",BS_OWNERDRAW|WS_TABSTOP,update_id);
    a.status=control(hwnd,L"STATIC",L"Sin audio | Ningún dispositivo activo",SS_LEFT|SS_CENTERIMAGE|SS_ENDELLIPSIS);
    a.view_buttons[0]=control(hwnd,L"BUTTON",L"Curva",BS_OWNERDRAW|WS_TABSTOP,view_curve);
    a.view_buttons[1]=control(hwnd,L"BUTTON",L"Faders",BS_OWNERDRAW|WS_TABSTOP,view_graphic);
    const auto button=[&](const wchar_t* name,UINT id){
        auto h=control(hwnd,L"BUTTON",name,BS_OWNERDRAW|WS_TABSTOP,id);
        if(h)ShowWindow(h,SW_HIDE);
        return h;
    };
    constexpr const wchar_t* kinds[]={L"Bell",L"L.Sh",L"H.Sh"};  // order of kind_order
    constexpr const wchar_t* channel_names[]={L"ST",L"L",L"R",L"Mid",L"Side"};
    constexpr const wchar_t* tools[]={L"Analizador",nullptr,L"Congelar",L"Cascada"};
    constexpr UINT tool_ids[]={tool_spectrum_cmd,0,tool_freeze_cmd,tool_fall_cmd};
    constexpr const wchar_t* menus[]={L"&Archivo",L"&Edición",L"&Ver",L"A&udio",L"&Herramientas",L"A&yuda"};
    for(unsigned i=0;i<a.kind_buttons.size();++i)if(!(a.kind_buttons[i]=button(kinds[i],kind_base+i)))return false;
    for(unsigned i=0;i<a.channel_buttons.size();++i)if(!(a.channel_buttons[i]=button(channel_names[i],channel_base+i)))return false;
    a.step_buttons={button(L"Banda anterior",prev_band_cmd),button(L"Banda siguiente",next_band_cmd)};
    for(unsigned i=0;i<a.tool_buttons.size();++i)if(i!=1&&!(a.tool_buttons[i]=button(tools[i],tool_ids[i])))return false;
    a.advice_button=button(L"Análisis",tool_advice_cmd);
    a.theme_buttons={button(L"Paleta Aurora",theme_aurora_cmd),button(L"Paleta Porcelana",theme_porcelana_cmd),
        button(L"Paleta Ultravioleta",theme_ultra_cmd),button(L"Tema Consola de precisión",theme_consola_cmd)};
    for(unsigned i=0;i<a.menu_buttons.size();++i)if(!(a.menu_buttons[i]=button(menus[i],menu_base+i)))return false;
    if(!(a.listening_picker=button(L"Música",listening_picker_cmd)))return false;
    a.ab_buttons={button(L"Curva A",ab_a_cmd),button(L"Curva B",ab_b_cmd),button(L"Copiar a la otra curva",ab_copy_cmd)};
    a.level_button=button(L"Igualar nivel A/B",level_cmd);a.delta_button=button(L"Delta",delta_cmd);
    a.band_curves_button=button(L"Curvas por banda",band_curves_cmd);a.target_button=button(L"Curva objetivo",target_cmd);
    a.smooth_button=button(L"Suavizado del espectro",smooth_cmd);a.capture_button=button(L"Capturar espectro",capture_cmd);
    constexpr const wchar_t* ranges[]={L"Rango automático",L"Rango ±6 dB",L"Rango ±12 dB",L"Rango ±36 dB"};
    for(unsigned i=0;i<a.range_buttons.size();++i)if(!(a.range_buttons[i]=button(ranges[i],range_base+i)))return false;
    a.hpf_button=button(L"Pasa altos 12 o 24 dB por octava",hpf_cmd);a.lpf_button=button(L"Pasa bajos 12 o 24 dB por octava",lpf_cmd);
    a.notch_button=button(L"Notch",notch_cmd);
    a.latency_button=button(L"Fase mínima",latency_cmd);a.clip_button=button(L"Reiniciar aviso de saturación",clip_reset_cmd);
    for(auto h:a.theme_buttons)if(!h)return false;
    for(auto h:a.ab_buttons)if(!h)return false;
    for(auto h:{a.level_button,a.delta_button,a.band_curves_button,a.target_button,a.smooth_button,a.capture_button,
                a.hpf_button,a.lpf_button,a.notch_button,a.latency_button,a.clip_button,a.step_buttons[0],a.step_buttons[1],a.advice_button})
        if(!h)return false;
    a.sidebar_toggle=control(hwnd,L"BUTTON",L"",BS_OWNERDRAW|WS_TABSTOP,sidebar_cmd);
    a.inspector_toggle=control(hwnd,L"BUTTON",L"",BS_OWNERDRAW|WS_TABSTOP,inspector_cmd);
    if(!a.view_buttons[0]||!a.view_buttons[1]||!a.sidebar_toggle||!a.inspector_toggle)return false;
    const wchar_t* nav_names[]={L"EQ",L"Hi-Fi",L"Dinámica",L"Fase",L"A/B",L"Perfiles",L"Audio",L"Análisis",L"Efectos",L"Mezclador"};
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
        SetWindowSubclass(h,scene_slider,2,reinterpret_cast<DWORD_PTR>(&a));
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
    for(unsigned n=0;n<=LJEQ_LAST_FILTER;++n)SendMessageW(a.kind,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(kind_name(n)));
    HIGHCONTRASTW contrast{};contrast.cbSize=sizeof(contrast);
    if(!(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(contrast),&contrast,0)&&(contrast.dwFlags&HCF_HIGHCONTRASTON)))
        for(auto h:{a.hz,a.gain,a.q,a.slope,a.preamp})
            SetWindowSubclass(h,numeric_face,1,reinterpret_cast<DWORD_PTR>(&a));
    for(auto h:{a.count,a.kind})if(!SetWindowSubclass(h,combo_face,1,0))return false;
    for(auto h:{a.count,a.kind,a.preset})studio_ui::install_combo_scroll(h);
    if(!SetWindowSubclass(a.preset,scene_face,2,reinterpret_cast<DWORD_PTR>(&a))||
       !SetWindowSubclass(a.preset,preset_picker,3,reinterpret_cast<DWORD_PTR>(&a)))return false;
    if(a.gain_slider)SetWindowSubclass(a.gain_slider,scene_slider,2,reinterpret_cast<DWORD_PTR>(&a));
    sync_fonts(hwnd,a);layout(hwnd,a);refresh(hwnd,a);install_tooltips(hwnd,a);a.session_ready=true;
    if(a.session_recovery==studio_ui::Recovery::backup){notify_editor(hwnd,a,L"Sesión recuperada desde copia");SetWindowTextW(a.status,L"Sesión recuperada desde copia de seguridad");queue_session(hwnd,a);}
    if(a.session_recovery==studio_ui::Recovery::unavailable)SetWindowTextW(a.status,L"Sesión no recuperable | Archivos conservados; guarda un perfil manual");

    return true;
}
// ---- Designed interface --------------------------------------------------
constexpr unsigned spectrum_points=ljeq::analysis::plot_points;
const wchar_t* output_label(const App& a);
bool ensure_curve(HWND hwnd,App& a,const ljeq::StudioLayout& layout);
#include "design_paint.inl"
#include "design_controls.inl"
void observe_reading(App& a){
    a.spectrum_goal_valid=analyzer_target(a,a.spectrum_goal);
    if(!a.spectrum_goal_valid)a.spectrum_shown_valid=false;
    else if(!a.frozen_spectrum&&a.workspace_view.spectrum&&!a.minimized)a.frames.resume();
    if(!a.frames.active())update_envelope(a,.5);
    update_meters(a);
}
ljeq::StudioLayout studio(HWND hwnd){
    RECT r{};GetClientRect(hwnd,&r);const auto d=dpi(hwnd);
    const auto* app=reinterpret_cast<const App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    constexpr int reserve=0;
    ljeq::StudioLayout result{d.extent(r.right),d.extent(r.bottom),!app||app->workspace_view.meters,app&&app->graphic,reserve};
    result.band_panel=!app||app->workspace_view.band_panel;
    result.sidebar=!app||app->workspace_view.sidebar;
    result.waterfall=app&&studio_ui::current_theme!=studio_ui::Theme::consola&&app->show_fall&&app->workspace_view.spectrum;
    if(app&&result.compact()){
        result.curve_only=app->workspace_view.curve_only;
        result.graphic=!result.curve_only&&app->compact_graphic;
    }
    return result;
}
void layout(HWND hwnd,App& a){
    if(a.switching_menu)return;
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
            SetFocus(hwnd); // the design has no restore button on screen
    }
    if(compact&&a.tooltips)SendMessageW(a.tooltips,TTM_POP,0,0);
    studio_ui::ChildLayoutBatch moves;
    // Both sizes use the same native tabs and history commands. Enter the
    // compact panel on Curva and restore the full console's own tab on exit.
    if(!compact)a.compact_graphic=false;
    sync_value_fonts(hwnd,a);
    place_design(hwnd,a,moves);
    moves.apply();
    sync_console_bank(a);
}
// A bounded one-shot message leaves diagnostics and device state untouched.
void notify_editor(HWND hwnd,App& a,const wchar_t* message,bool warning){
    if(!SetTimer(hwnd,notice_timer,3500,nullptr))return;
    wcsncpy_s(a.notice,message,_TRUNCATE);
    a.notice_warning=warning;
    refresh_view(hwnd);
}
void text(HDC dc,int x,int y,const wchar_t* s,COLORREF c){
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,c);TextOutW(dc,x,y,s,static_cast<int>(std::wcslen(s)));
}
void line(HDC dc,int x,int y,int x2,int y2,COLORREF c,int width=1){
    HPEN pen=CreatePen(PS_SOLID,width,c);if(!pen)return;
    auto old=SelectObject(dc,pen);MoveToEx(dc,x,y,nullptr);LineTo(dc,x2,y2);SelectObject(dc,old);DeleteObject(pen);
}
// Graph in design units, with the visible gain range.
ljeq::GraphGeometry geometry(HWND hwnd){
    const auto* a=reinterpret_cast<const App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(!a)return {0,0,0,0};
    const auto r=scene_frame(hwnd,*a).layout.graph();
    ljeq::GraphGeometry g{r.x,r.y,r.right(),r.bottom()};
    g.hi=a->view_hi;g.lo=a->view_lo;
    return g;
}
bool ensure_curve(HWND hwnd,App& a,const ljeq::StudioLayout& layout){
    const auto g=layout.graph();
    const auto n=ljeq::curve_samples_for_frame((g.right-g.left)*scene_frame(hwnd,a).scale,a.resizing,a.curve_valid,a.curve_count);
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
        a.focus_span=a.focus_valid?ljeq::filter_span(a.focus_curve,a.model.draft().bands[a.selected].gain_db):ljeq::FilterSpan{};
    }
    const bool phase=a.show_phase&&!minimal;
    if(resize_curve||!a.curve_valid)a.curve_probe.reset();
    if(resize_curve||!a.curve_valid||(phase&&!a.curve_has_phase)){
        a.curve_valid=a.model.curve(std::span(a.cached_curve).first(n),
            std::span(a.cached_phase).first(phase?n:0),&a.curve_cache);
        a.curve_has_phase=phase&&a.curve_valid;
        a.band_cache_valid=false;a.level_dirty=true;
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
            if(!b.enabled)wcscpy_s(gain,L"inactiva");
            else if(ljeq::fixed_gain(b.kind))wcscpy_s(gain,cut_caption(b.kind));
            else swprintf_s(gain,L"%+.1f dB",std::abs(b.gain_db)<.05?0.:b.gain_db);
            swprintf_s(out,L"%.1f Hz   ·   Banda %ls   ·   EQ %+.1f dB",b.hz,gain,std::abs(*db)<.05?0.:*db);
            return;
        }
    }
    const double db=ljeq::node_db(b);
    swprintf_s(out,L"%.2f Hz   ·   %+.2f dB",b.hz,std::abs(db)<.005?0.:db);
}
void node(HDC dc,const ljeq::GraphGeometry& g,const ljeq_band_v1& b,unsigned index,bool selected,bool numbered,bool uniform,bool hovered=false){
    const int x=static_cast<int>(std::lround(g.x(b.hz))),y=static_cast<int>(std::lround(g.y(ljeq::node_db(b)))),radius=numbered?(selected?11:9):(selected?7:5);
    const auto c=b.enabled?(uniform?(selected?scope::selection:scope::signal):colors[index]):scope::muted;
    const auto circle=[&](int r,COLORREF fill,COLORREF edge,int width){
        auto p=CreatePen(PS_SOLID,width,edge);auto brush=CreateSolidBrush(fill);
        if(p&&brush){auto op=SelectObject(dc,p),ob=SelectObject(dc,brush);Ellipse(dc,x-r,y-r,x+r+1,y+r+1);SelectObject(dc,ob);SelectObject(dc,op);}
        if(p)DeleteObject(p);if(brush)DeleteObject(brush);
    };
    if(selected)circle(radius+4,tint(c,scope::panel,12),tint(c,scope::panel,48),1);
    else if(hovered)circle(radius+3,tint(c,scope::panel,12),tint(c,scope::panel,55),1);
    circle(radius,selected?c:scope::inset,c,selected?2:1);
    if(numbered){
        wchar_t text[8]{};swprintf_s(text,L"%u",index+1);
        RECT r{x-11,y-10,x+11,y+10};
        SetTextColor(dc,selected?scope::inset:scope::ink);SetBkMode(dc,TRANSPARENT);
        DrawTextW(dc,text,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    }else if(selected&&b.enabled)circle(2,scope::canvas,scope::canvas,1);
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
    if(s.bypass||!s.count){draw(0u,samples-1,scope::muted);return;}
    if(uniform&&std::all_of(s.bands,s.bands+s.count,[](const auto& b){return b.enabled!=0;})){
        draw(0u,samples-1,scope::signal);
        return;
    }
    ljeq::response_band_runs(g,s,samples,[&](unsigned first,unsigned last,unsigned band){
        draw(first,last,s.bands[band].enabled?(uniform?scope::signal:colors[band]):scope::muted);
    });
}
// Use the same spectrum projection for Direct2D and the GDI fallback.
// Keep peak/loudness measurements live; independently decimate only the
// published FFT view, never the audio callback or analysis worker.
void push_waterfall(App& a,const ljeq_spectrum_v1& spectrum);
void observe_reading(App& a);
void publish_reading(App& a,const ljeq::StudioSession::Reading& next){
    if(a.minimized)return;
    a.reading=next;
    const auto now=GetTickCount64();
    if(!next.running||next.analysis.spectrum_status!=LJEQ_OK||!ljeq::analysis::valid(next.analysis.spectrum)){
        if(!a.frozen_spectrum)a.peaks.clear();
        a.spectrum_display.reset();a.next_spectrum_sample=0;
        if(!a.frozen_spectrum)a.input_trace_valid=false;
        a.spectrum_goal_valid=a.spectrum_shown_valid=false;return;
    }
    if(!a.spectrum_display||now>=a.next_spectrum_sample){
        a.spectrum_display=next;
        if(!a.frozen_spectrum)a.input_trace_valid=a.input_trace&&a.workspace_view.spectrum&&a.input_reading.running&&
            a.input_reading.analysis.spectrum.rate==next.analysis.spectrum.rate&&
            project_analyzer(a,a.input_reading,a.input_levels);
        if(a.peak_hold&&a.workspace_view.spectrum&&!a.show_phase&&!a.frozen_spectrum)
            a.peaks.observe(next.analysis.spectrum);
        // Keep the average pace: a tick that arrives a little late or early
        // must not postpone the next sample by a whole period.
        const ULONGLONG period=a.preferences.spectrum_ms;
        a.next_spectrum_sample=a.next_spectrum_sample&&now<a.next_spectrum_sample+period?
            a.next_spectrum_sample+period:now+period;
        observe_reading(a);
        if(a.show_fall&&studio_ui::current_theme!=studio_ui::Theme::consola&&a.workspace_view.spectrum&&!a.frozen_spectrum)
            push_waterfall(a,next.analysis.spectrum);
    }
}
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
    a.peaks.clear();a.input_trace_valid=false;
    a.spectrum_display.reset();a.next_spectrum_sample=0;
    a.spectrum_goal_valid=a.spectrum_shown_valid=false;
    if(!a.frozen_spectrum)return;
    a.frozen_spectrum.reset();a.frozen_peak={};
    if(auto config=GetSubMenu(a.main_menu(hwnd),3))CheckMenuItem(config,spectrum_hold_cmd,MF_BYCOMMAND|MF_UNCHECKED);
    refresh_view(hwnd);
}
// The graph must identify the actual signal source rather than imply that
// Windows loopback alone proves the native system effect is executing.
const wchar_t* graph_source(const App& a){
    if(a.session.running())return L"Señal de prueba";
    if(a.monitor.running())return a.monitor_label;
    return L"Sin señal";
}
COLORREF graph_source_color(const App& a){return a.session.running()?scope::phase:scope::muted;}
// Resumen de la curva visible. Las mediciones de la señal se muestran aparte.
const wchar_t* response_mode(const App& a,wchar_t (&label)[64]){
    const wchar_t* channel=a.domain==LJEQ_EQ_LR?(a.active?L"Derecha":L"Izquierda"):
        a.domain==LJEQ_EQ_MS?(a.active?L"Side":L"Mid"):L"Estéreo";
    const auto rate=a.session.running()?test_rate:a.monitor.running()?a.display_rate:0u;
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
    return L"Arrastrar  ·  dB       Ctrl + arrastrar  ·  Hz";
}
COLORREF response_summary(const App& a,wchar_t (&label)[96]){
    const auto& r=a.curve_readout;
    if(a.model.draft().bypass){wcscpy_s(label,L"BYPASS · EQ omitido");return scope::muted;}
    if(!a.curve_valid||!r.valid){wcscpy_s(label,L"Curva no disponible");return scope::muted;}
    if(r.limited)swprintf_s(label,L"Máx. EQ %+.1f dB · Reduce realces",r.peak_db);
    else if(r.hz>0){
        wchar_t hz[32]{};frequency_label(hz,r.hz);
        swprintf_s(label,L"Máx. EQ %+.1f dB · %ls",r.peak_db,hz);
    }else swprintf_s(label,L"Curva plana · %+.1f dB",r.peak_db);
    return r.limited?scope::overload:r.boost?scope::warning:scope::signal;
}
const wchar_t* output_label(const App& a){
    if(a.session.running())return L"PCM interno · sin salida física";
    if(!a.monitor.running()||a.display_output.empty())return L"Salida de Windows";
    return a.display_output.c_str();
}
COLORREF control_ink(const App& a,unsigned i){
    const auto& s=a.model.draft();
    if(!s.bands[i].enabled||s.bypass)return palette::disabled;
    if(a.uniform_bands)return studio_ui::frequency_color(s.bands[i].hz);
    return tint(colors[i],fg,70);
}
// Something on screen may have changed: compare and repaint only that. Cheap
// to call; several calls before the next paint count as one.
void refresh_view(HWND hwnd){
    if(auto* a=reinterpret_cast<App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA)))a->view_dirty=true;
    RedrawWindow(hwnd,nullptr,nullptr,RDW_INTERNALPAINT);
}
void paint(HWND hwnd,App& a){
    // A synchronous resize can request another frame before EndPaint.
    // Finish the active canvas before touching its bitmap or geometry again.
    if(a.painting){a.paint_again=true;ValidateRect(hwnd,nullptr);return;}
    a.painting=true;
    const bool asked=std::exchange(a.view_dirty,false);
    RECT exposed{};GetUpdateRect(hwnd,&exposed,FALSE);
    const bool needed=(asked||!IsRectEmpty(&exposed))&&!IsIconic(hwnd);
    const bool drawn=needed&&update_scene(hwnd,a,nullptr);
    std::vector<Area> changed;
    if(drawn){
        changed=a.damage.changed(a.damage.window,{0,0,a.scene.width(),a.scene.height()},rectangle_overhead);
        for(const auto& r:changed){const RECT q=to_rect(r);InvalidateRect(hwnd,&q,FALSE);}
    }
    PAINTSTRUCT ps{};auto dc=BeginPaint(hwnd,&ps);
    if(dc&&drawn){
        const auto show=[&](const RECT& r){
            BitBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,a.scene.dc(),r.left,r.top,SRCCOPY);
        };
        if(!IsRectEmpty(&exposed))show(exposed);
        for(const auto& r:changed){show(to_rect(r));a.damage.accept(a.damage.window,r);}
        push_children(hwnd,a,changed);
    }else if(dc&&needed)FillRect(dc,&ps.rcPaint,a.background);
    EndPaint(hwnd,&ps);
    a.painting=false;
    if(a.paint_again){a.paint_again=false;refresh_view(hwnd);}
}
// Paint now what is pending, as UpdateWindow does.
void update_view(HWND hwnd,App& a){
    if(a.painting)return;
    if(GetUpdateRect(hwnd,nullptr,FALSE))UpdateWindow(hwnd);
    if(a.view_dirty)paint(hwnd,a);
}
void choose_listening_mode(HWND hwnd,App& a,unsigned mode,bool reset,bool automatic=false){
    if(mode>=ljeq::listening_modes.size())return;
    if(reset&&(!mode||mode!=a.listening_mode))return;
    const auto reject=[&](const wchar_t* reason){notify_editor(hwnd,a,reason,true);};
    if(a.dragging||a.solo||a.audio_probe||a.session.running()){
        reject(L"Finaliza la edición, Solo o la prueba de audio antes de cambiar de modo");return;
    }
    if(!a.session_ready||a.session_path.empty()){
        reject(L"No hay una sesión disponible para guardar los modos");return;
    }
    const auto accept_manual=[&]{
        a.manual_mode=mode;
        const auto current=a.monitor.playing();
        a.app_mode_gate.manual(current&&current->rules==a.app_modes?current->mode:ljeq::AppModes::idle);
    };
    if(!reset&&mode==a.listening_mode){
        if(!automatic){
            if(mode!=a.manual_mode&&!studio_ui::save_profile(mode_preference(a),ljeq::listening_modes[mode].key)){
                reject(L"No se pudo guardar la selección del modo");return;
            }
            accept_manual();
        }
        return;
    }
    try{
        using studio_ui::Recovery;
        const auto path=mode_path(a,mode);
        ljeq::AdvancedProfile next{};
        const auto recovery=reset?Recovery::missing:studio_ui::recover_session(path,a.live_rate,next);
        if(recovery==Recovery::missing){
            if(!ljeq::initial_listening_mode(mode,a.live_rate,a.model.draft().count,next)){
                reject(L"No se pudo preparar la curva del modo");return;
            }
        }else if(recovery!=Recovery::primary&&recovery!=Recovery::backup){
            reject(L"No se pudo leer el modo ni su copia. Se conservan los ajustes");return;
        }
        if(next.domain&&a.monitor.running()&&a.output_channels!=2){
            reject(L"El modo guardado requiere una salida estéreo");return;
        }
        const auto target=profile_snapshot(next);
        if(reset){
            const auto before=snapshot(a);
            if(!restore(a,target)){reject(L"Curva incompatible con la salida");return;}
            a.history.record(before);
            a.active_preset=a.last_preset=0;a.saved_name.clear();
        }else{
            // Save even a pristine first session and the current band selection.
            // Never replace an unreadable destination with the factory curve.
            a.session_dirty=true;
            if(!save_session(a)){reject(L"No se pudo guardar el modo actual");return;}
            if(recovery==Recovery::missing&&!studio_ui::save_profile_protected(path,
                    ljeq::AdvancedProfileCodec::encode_for_storage(next,a.live_rate),a.live_rate)){
                reject(L"No se pudo guardar el nuevo modo");return;
            }
            auto candidate=a.model;
            if(!candidate.edit(target.settings)){reject(L"Modo incompatible con la salida");return;}
            auto& outgoing=a.suspended[a.listening_mode];
            auto& incoming=a.suspended[mode];
            if(!outgoing)outgoing=std::make_unique<ModeEdits>();
            if(!incoming||recovery!=Recovery::primary)incoming=std::make_unique<ModeEdits>();
            // Commit the preference only once the model and both histories
            // are ready. No file or allocation failures may split the switch.
            if(!automatic&&!studio_ui::save_profile(mode_preference(a),ljeq::listening_modes[mode].key)){
                reject(L"No se pudo guardar la selección del modo");return;
            }
            ModeEdits& edits=a;
            *outgoing=std::move(edits);edits=std::move(*incoming);
            a.reference_rate=0;a.reference_valid=false;
            a.listening_mode=mode;
            if(!automatic)accept_manual();
            a.model=candidate;restore_fields(a,target);
            if(recovery==Recovery::primary)restore_tone(a,next);
        }
        refresh(hwnd,a,nullptr,!reset);
        wchar_t message[128]{};
        swprintf_s(message,L"%ls · %ls · Preamp %+.1f dB",ljeq::listening_modes[mode].name,
            reset?L"Curva restaurada":recovery==Recovery::backup?L"Copia recuperada":L"Modo activo",target.settings.preamp_db);
        SetWindowTextW(a.status,message);notify_editor(hwnd,a,message);
    }catch(...){reject(L"No se pudo cambiar el modo de escucha");}
}
#include "studio_app_modes.inl"
void choose_listening_scene(HWND hwnd,App& a,unsigned offset){
    const auto reject=[&](const wchar_t* reason){
        set_combo_if_changed(a.preset,a.active_preset);
        notify_editor(hwnd,a,reason,true);
    };
    if(offset>=scene_count)return;
    if(a.session.running()||a.solo||a.audio_probe||
       (a.monitor.running()&&a.output_channels!=2)){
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
    if(!restore(a,profile_snapshot(next))){reject(L"Escena incompatible con el formato actual");return;}
    a.history.record(before);a.active_preset=first_scene+offset;a.saved_name.clear();
    refresh(hwnd,a);
    wchar_t message[128]{};
    swprintf_s(message,L"%ls · %ls · M/S · Preamp %+.1f dB",ljeq::listening_scenes[scene].name,
               ljeq::scene_levels[level],next.first.preamp_db);
    SetWindowTextW(a.status,message);notify_editor(hwnd,a,message);
}
bool commit_band_edit(HWND hwnd,App& a,const ljeq_settings_v1& settings,bool record,HWND typing=nullptr){
    const auto before=snapshot(a);
    if(!respects_locks(a,settings)||!a.model.edit(settings))return false;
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
                a.invalid_field=nullptr;a.allowed_range=nullptr;refresh_view(hwnd);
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
        refresh_view(hwnd);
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
    if(a.solo){a.system_dirty=true;submit_system_profile(a);}
    fields(a);
    if(locked_band(a,hit)){refresh_view(hwnd);SetWindowTextW(a.status,L"Banda bloqueada · Desbloquéala con el botón derecho");return;}
    const bool gainless=ljeq::fixed_gain(s.bands[hit].kind);
    const bool frequency=gainless||((modifiers&MK_CONTROL)&&!(modifiers&MK_SHIFT));
    a.graph_drag=ljeq::GraphDrag::begin(g,s,hit,x,y,frequency);
    SetCapture(hwnd);a.dragging=GetCapture()==hwnd;a.drag_recorded=false;a.next_drag_visual={};a.next_drag_meter=0;
    if(a.dragging)SetCursor(LoadCursorW(nullptr,frequency?IDC_SIZEWE:IDC_SIZENS));
    refresh_view(hwnd);
    SetWindowTextW(a.status,gainless?L"Filtro sin ganancia · Arrastra para la frecuencia, rueda para Q":
        frequency?L"Ajuste de frecuencia · Hasta un semitono por arrastre":
        L"Solo ganancia · Ctrl al iniciar para ajustar la frecuencia");
}
void finish_graph_drag(HWND hwnd,App& a){
    if(!a.dragging)return;
    a.dragging=false;
    if(GetCapture()==hwnd)ReleaseCapture();
    // The final pointer position is already in the model. Promote the
    // Retry a pending edit without duplicating a confirmed CAPX write.
    if(a.drag_recorded)submit_system_profile(a);
    refresh_view(hwnd);
}
void reset_node(HWND hwnd,App& a,double x,double y){
    const unsigned hit=hit_band(hwnd,a,x,y);
    auto s=a.model.draft();if(hit>=s.count)return;
    SetFocus(hwnd);a.selected=hit;if(a.solo){a.system_dirty=true;submit_system_profile(a);}
    if(ljeq::fixed_gain(s.bands[hit].kind))return;
    if(s.bands[hit].gain_db!=0){s.bands[hit].gain_db=0;commit_band_edit(hwnd,a,s,true);}
    fields(a);
    refresh_view(hwnd);
    set_text_if_changed(a.status,L"Ganancia de la banda restablecida a 0 dB");
}
bool graph_key(HWND hwnd,App& a,WPARAM key){
    if(a.dragging)return false;
    if(key==VK_PRIOR||key==VK_NEXT){
        const auto count=a.model.draft().count;
        if(!count)return false;
        a.selected=(a.selected+count+(key==VK_NEXT?1:count-1))%count;
        if(a.solo){a.system_dirty=true;submit_system_profile(a);}
        fields(a);refresh_view(hwnd);return true;
    }
    auto s=a.model.draft();auto& b=s.bands[a.selected];const bool fine=(GetKeyState(VK_SHIFT)&0x8000)!=0;
    if((key==VK_UP||key==VK_DOWN)&&ljeq::fixed_gain(b.kind))return true;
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
void pull_reading(App& a){
    if(!a.monitor.running()||a.session.running())return;
    const auto current=a.monitor.read();
    // Do not show old-device samples against a different endpoint curve.
    publish_reading(a,current.status==S_OK&&current.id==a.output_id&&current.rate==a.live_rate&&current.channels==a.output_channels?
        current.audio:ljeq::StudioSession::Reading{});
}
void advance_spectrum(App& a,double seconds){
    if(!a.spectrum_goal_valid)return;
    if(!a.spectrum_shown_valid){a.spectrum_shown=a.spectrum_goal;a.spectrum_shown_valid=true;}
    // Rise fast and fall gently, in proportion to the chosen update speed.
    const double period=a.preferences.spectrum_ms/1000.;
    const double rise=1.-std::exp(-seconds/std::max(.018,period*.4)),
                 fall=1.-std::exp(-seconds/std::max(.07,period*.9));
    for(std::size_t i=0;i<a.spectrum_shown.size();++i){
        const double gap=a.spectrum_goal[i]-a.spectrum_shown[i];
        a.spectrum_shown[i]+=gap*(gap>0?rise:fall);
    }
    update_envelope(a,seconds*10.);
}
// One animation frame: take the newest measurement, move the analyzer and
// repaint the graph now. The waterfall and meters only change with new data.
void spectrum_frame(HWND hwnd,App& a){
    using Clock=std::chrono::steady_clock;
    const double interval=std::max(1000./60.,ljeq::display_paint_interval_ms(a.display_hz));
    const auto start=Clock::now();
    if(a.painting){a.frames.finished(interval,0);return;}
    const bool visible=!a.minimized&&IsWindowVisible(hwnd)&&!IsIconic(hwnd);
    if(visible)pull_reading(a);
    if(!visible||!a.spectrum_goal_valid||a.frozen_spectrum||!a.workspace_view.spectrum){
        a.frames.pause();a.last_frame={};a.spectrum_shown_valid=false;
        if(visible)refresh_view(hwnd);
        a.frames.finished(interval,0);return;
    }
    const double elapsed=a.last_frame==Clock::time_point{}?interval/1000.:
        std::clamp(std::chrono::duration<double>(start-a.last_frame).count(),0.,.25);
    a.last_frame=start;
    advance_spectrum(a,elapsed);
    const auto live=live_rects(hwnd,a);
    if(a.next_spectrum_sample!=a.painted_sample){a.painted_sample=a.next_spectrum_sample;a.live_parts=3;}
    // With a pending change, or if the quick way fails, paint as usual.
    if(a.view_dirty||GetUpdateRect(hwnd,nullptr,FALSE)||IsRectEmpty(&live[0])||!render_live_graph(hwnd,a,live[0])){
        refresh_view(hwnd);update_view(hwnd,a);a.live_parts=0;
    }
    // One of them per frame: no frame carries all the work.
    else if(a.live_parts){
        // With both pending, the one that waited longer: neither starves.
        const unsigned part=a.live_parts==3?3-a.live_last:a.live_parts;
        a.live_parts&=~part;a.live_last=part;
        if(part==1)show_exactly(hwnd,a,live[1]);else show_part(hwnd,a,live[2]);
    }
    a.frames.finished(interval,std::chrono::duration<double,std::milli>(Clock::now()-start).count());
}
void drag_visual_tick(HWND hwnd,App& a){
    const auto meter_now=GetTickCount64();
    if(meter_now>=a.next_drag_meter){
        a.next_drag_meter=meter_now+50;
        pull_reading(a);
    }
    if(!drag_frame_due(a))return;
    refresh_view(hwnd);
    update_view(hwnd,a);
}
// The first accepted edit already recorded undo, selected the custom
// preset and refreshed the controls. Subsequent samples publish immediately.
// Only mirror the fields that changed, never write back to the captured thumb.
enum class MovingControl { node, dial, fader, preamp };
bool continue_gesture(HWND hwnd,App& a,const ljeq_settings_v1& settings,MovingControl source){
    const auto index=a.selected;
    const auto before=a.model.draft().bands[index];
    if(!respects_locks(a,settings)||!a.model.edit(settings))return false;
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
        sync_frequency_label(a,index);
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
    if(source!=MovingControl::fader||drag_frame_due(a))refresh_view(hwnd);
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
            if(recovered&&studio_ui::message(hwnd,L"Recuperar perfil",L"El original no se puede leer. ¿Cargar la última copia válida?",L"Cargar copia",L"Cancelar",true)!=IDYES)return;
            if(a.session_dirty&&!save_session(a)){SetWindowTextW(a.status,L"No se pudo guardar la sesión actual");return;}
            const auto before=snapshot(a);
            const auto next=profile_snapshot(p);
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
    return a.background_services&&!a.session.running()&&
        a.monitor.running()&&m.endpoint_ready&&!m.cable&&!m.id.empty()&&!m.name.empty()&&
        ljeq::endpoint_guid(m.guid)&&ljeq::deployment::output_format(m.rate,m.channels).supported()&&
        m.id==a.output_id&&m.guid==a.output_guid&&m.rate==a.live_rate&&m.channels==a.output_channels&&
        m.matches_render_guid()&&!a.solo&&!a.audio_probe;
}
void device_profile_command(HWND hwnd,App& a,bool save){
    try{
        const auto m=a.monitor.read();
        if(!device_profile_available(a,m)){
            SetWindowTextW(a.status,L"Selecciona una salida física compatible antes de gestionar su perfil");return;
        }
        const auto path=studio_ui::device_profile_path(a.session_path,m.guid,a.listening_mode);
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
                (L"¿Reemplazar el perfil guardado de "+m.name+L" · "+ljeq::listening_modes[a.listening_mode].name+L"? Se conservará una copia de seguridad.").c_str(),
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
        const auto next=profile_snapshot(p);
        if(!restore(a,next)){SetWindowTextW(a.status,L"Perfil incompatible; EQ conservado");return;}
        a.history.record(before);a.active_preset=0;a.saved_name=L"Perfil de dispositivo";
        refresh(hwnd,a);
        SetWindowTextW(a.status,recovery==studio_ui::Recovery::backup?L"Copia de dispositivo recuperada":L"Perfil de esta salida cargado");
    }catch(...){SetWindowTextW(a.status,L"No se pudo gestionar el perfil de dispositivo");}
}
void start_default(App& a){
    if(!a.background_services||a.session.running()||GetTickCount64()<a.startup_deadline)return;
    a.monitor.set_analysis_enabled(!a.minimized);
    a.monitor.pin_default(a.native_lab);
    if(a.monitor.running())return;
    a.output_signal=a.output_phones=false;
    a.output_native=ljeq::deployment::NativePresence::unknown;
    a.output_id.clear();a.output_guid.clear();a.output_channels=0;a.system_dirty=true;
    a.monitor_label=L"Buscando salida";a.display_output.clear();a.display_rate=0;
    a.monitor.start();
}
bool pause_default(HWND hwnd,App& a){
    if(a.native_lab){
        SetWindowTextW(a.status,L"Prueba APO propio: cierra Studio antes de cambiar de ruta.");
        return false;
    }
    cancel_audio_probe(a);cancel_solo(a);
    if(!restore_monitoring(a)){
        notify_editor(hwnd,a,L"No se pudo restaurar la curva en Equalizer APO. Prueba cancelada",true);
        return false;
    }
    a.eq_check.reset();a.input.stop();a.input_reading={};
    clear_spectrum_hold(hwnd,a);a.monitor.stop();a.reading={};a.output_guid.clear();a.output_id.clear();return true;
}
std::wstring output_summary(const App& a,std::wstring_view monitored){
    const auto list=a.monitor.outputs();
    return list?ljeq::outputs::summary(*list,monitored):L"Buscando salidas de Windows…";
}
// Use the same two route labels in the output dialog and the copied report.
// Only a successful store can be reported here, never audible processing.
std::wstring engine_summary(App& a,const studio_ui::DefaultReading& m){
    using ljeq::deployment::NativePresence;
    std::wstring text=L"LJ-EQ Native · ";
    if(m.alternate||m.id.empty())text+=L"Sin control en esta salida";
#ifdef LJEQ_NATIVE_PREFLIGHT
    else if(a.native_lab&&a.native_lab_failed)text+=L"Prueba detenida";
    else if(a.native_lab&&a.native_route&&m.native_trial_possible()&&
            m.id==a.output_id&&m.rate==a.live_rate&&m.channels==a.output_channels){
        const auto state=a.native_route->snapshot();
        if(!state.running)text+=L"Prueba detenida";
        else if(!a.system_dirty&&state.stored&&state.stored==state.requested)
            text+=a.effects_bypass.value_or(false)?L"Bypass guardado":L"Perfil CAPX guardado";
        else text+=L"Prueba en curso · Perfil pendiente";
    }
#endif
    else if(m.native==NativePresence::unknown)text+=L"Detección pendiente";
    else if(m.native==NativePresence::absent_in_inspected_slots)text+=L"No detectado en esta salida";
    else text+=L"Detectado · Sin control confirmado";
    text+=L"\r\nEqualizer APO · ";
    if(a.native_lab){
#ifdef LJEQ_NATIVE_PREFLIGHT
        if(a.native_lab_failed&&a.native_route&&m.linked_output())return text+L"Verificando respaldo";
#endif
        return text+L"Respaldo en pausa\r\nComprobación de audio · "+eq_details(a);
    }
    if(!m.linked_output())text+=L"Respaldo no disponible en esta salida";
    else{
        text+=a.linked.status(m,a.system_dirty);
        text+=m.external==studio_ui::LinkedStage::post_mix?L" · Mezcla final":L" · Antes de mezclar";
    }
    return text+L"\r\nComprobación de audio · "+eq_details(a);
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
        if(current.empty()||reading.alternate)return;
        const auto now=GetTickCount64();
        if(!refresh&&a.native_requested.matches(reading)&&
           (a.native_report&&a.native_report->endpoint==current||now<a.native_retry))return;
        a.native_requested=studio_ui::NativeScanBinding(reading);a.native_report.reset();a.native_retry=now+10000;
        std::packaged_task<ljeq::windows::NativePreflightReport()> task([]{return ljeq::windows::inspect_native_audio(true);});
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
// A stopped trial can be retried with fresh confirmation. A change back
// to the old endpoint alone must never restart its native writer.
bool can_request_trial(const App& a){
    return !a.native_lab||(a.native_lab_failed&&(!a.native_route||!a.native_route->snapshot().running));
}
void native_status_dialog(HWND hwnd,App& a){
    const auto shown=a.monitor.read();
    const auto& current=shown.id;
    native_scan_tick(a,shown);
    const auto outputs=engine_summary(a,shown)+L"\r\n\r\n"+output_summary(a,current);
    if(a.native_lab_failed&&a.native_route&&shown.linked_output()){
        const auto text=outputs+L"\r\n\r\nStudio espera a que termine el envío nativo y vuelve a comprobar "
            L"la salida antes de usar el respaldo. Si falta el vínculo, abre de nuevo Ruta de audio y elige Vincular.";
        studio_ui::message(hwnd,L"Ruta de audio",text.c_str(),L"Cerrar");return;
    }
    if(shown.alternate){
        const auto text=outputs+L"\n\nStudio sigue esta salida para medir la señal. El control del APO solo se verifica en la salida predeterminada de Windows.";
        studio_ui::message(hwnd,L"Ruta de audio",text.c_str(),L"Cerrar");return;
    }
    if(a.native_report&&a.native_report->code!=5&&a.native_report->endpoint==current&&!current.empty()){
        const bool candidate=native_trial_ready(a,shown);
        auto detail=outputs+L"\r\n\r\n";
        const auto guidance=ljeq::windows::setup_guidance(*a.native_report);
        detail+=guidance.empty()?native_trial_status(a,shown):guidance;
        detail+=L"\r\n";
        if(!candidate)detail+=L"Puedes medir la señal y editar la curva. Studio no está enviando el perfil a esta salida.\r\n";
        detail+=L"\r\n";
        const auto stages=ljeq::windows::preflight_stage_summary(*a.native_report,current);
        if(!stages.empty())detail+=L"Última comprobación: "+stages+L"\r\n\r\n";
        for(wchar_t c:a.native_report->detail){if(c==L'\n')detail+=L'\r';detail+=c;}
        if(candidate&&can_request_trial(a)){
            detail+=L"\r\n\r\nSalida candidata para prueba aislada CAPX. No demuestra firma, instalación correcta ni audición. La prueba no instala el APO.";
            const auto choice=studio_ui::message(hwnd,L"Ruta de audio",detail.c_str(),L"Probar nativo",L"Cerrar");
            if(choice!=IDYES)return;
            if(studio_ui::message(hwnd,L"Prueba aislada del APO propio",
                L"Se guardarán la curva y la EQ dinámica en el perfil CAPX de la salida actual si sigue siendo compatible y no tiene otros APO detectados. "
                L"Los cambios pueden persistir después de cerrar. Usa volumen bajo. Antes de terminar, activa Audio → Bypass de efectos y comprueba que se guardó. "
                L"Si cambia la salida o falla el control, la prueba terminará. Studio podrá retomar Equalizer APO "
                L"si ya está vinculado y la salida es compatible. No se instalan controladores.",
                L"Probar",L"Cancelar",true)!=IDYES)return;
            const auto m=a.monitor.read();
            if(!can_request_trial(a)||a.session.running()||
               !studio_ui::NativeScanBinding(shown).matches(m)||!native_trial_ready(a,m)){
                studio_ui::message(hwnd,L"Motor nativo",L"La salida cambió o hay otra operación de audio activa. No se inició la prueba.",L"Entendido");
                return;
            }
            if(!a.linked.prepare_native()){
                studio_ui::message(hwnd,L"Motor nativo",L"No se pudo retirar el perfil de respaldo. Prueba cancelada.",L"Entendido");
                return;
            }
            a.linear_requested=a.linear_active=false;
            // The existing worker independently revalidates the exact endpoint
            // and isolated native effect inventory before every CAPX write.
            // Keep endpoint verification independent of the dialog snapshot.
            cancel_audio_probe(a);cancel_solo(a);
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
                a.monitor.pin_default(true);a.native_fallback={};
                a.native_route=std::move(route);a.native_lab=true;a.native_lab_failed=false;
                a.auto_device_gate.reset();a.system_dirty=true;
                a.menu_dpi_dirty=!install_main_menu(hwnd,a);
                set_text_if_changed(a.status,L"APO propio · prueba aislada · verificando perfil CAPX");
                refresh_view(hwnd);
            }catch(...){
                a.system_dirty=true;
                studio_ui::message(hwnd,L"Motor nativo",L"No se pudo preparar la prueba aislada.",L"Entendido");
            }
            return;
        }
        const auto choice=studio_ui::message(hwnd,L"Ruta de audio",detail.c_str(),L"Actualizar",L"Cerrar");
        if(choice==IDYES)native_scan_tick(a,a.monitor.read(),true);
    }else studio_ui::message(hwnd,L"Ruta de audio",
        (outputs+L"\n\nStudio comprueba automáticamente los cambios de salida en segundo plano.").c_str(),L"Entendido");
}
#endif
void automatic_device_tick(HWND hwnd,App& a,const studio_ui::DefaultReading& m,ULONGLONG now){
    if(!a.auto_device_profiles)return;
    if(!automatic_device_eligible(a,m)){a.auto_device_gate.suspend();return;}
    try{
        const auto identity=studio_ui::device_profile_path(a.session_path,m.guid,a.listening_mode);
        if(identity.empty()||a.auto_device_gate.resolved(identity))return;
        if(a.dragging||GetCapture()||a.typing_group||a.gain_tracking||a.band_tracking>=0||
           a.dial_tracking>=0||a.menu_loop_active||!IsWindowEnabled(hwnd)||a.solo||a.audio_probe){
            a.auto_device_gate.keep_current(identity);
            a.auto_device_result=L"Current curve retained during interaction or recovery";
            a.system_dirty=true;return;
        }
        if(!a.auto_device_gate.observe(true,true,identity,now))return;
        a.system_dirty=true;
        ljeq::AdvancedProfile p{};
        const auto recovery=studio_ui::read_automatic_device_profile(a.session_path,m.guid,m.rate,m.channels,p,a.listening_mode);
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
        const auto next=profile_snapshot(p);
        if(!restore(a,next)){a.auto_device_result=L"Profile rejected; current curve retained";return;}
        a.history.record(before);a.active_preset=0;a.saved_name=L"Perfil de dispositivo";
        refresh(hwnd,a);
        a.auto_device_result=recovery==studio_ui::Recovery::backup?L"Saved backup selected":L"Saved device profile selected";
    }catch(...){a.auto_device_result=L"Automatic lookup failed; current curve retained";}
}
// Compare the sound before and after Windows with the curve on screen.
#ifdef LJEQ_NATIVE_PREFLIGHT
// A confirmed CAPX revision permits measurement. It is not evidence of sound.
uint64_t stored_native_revision(const App& a,const studio_ui::DefaultReading& m){
    if(!a.native_lab||!a.native_route||a.native_lab_failed||!m.native_trial_possible()||
       m.id!=a.output_id||m.guid!=a.output_guid||m.rate!=a.live_rate||m.channels!=a.output_channels||
       a.system_dirty||a.session.running()||a.effects_bypass.value_or(false))return 0;
    const auto s=a.native_route->snapshot();
    return s.running&&s.stored&&s.requested==s.stored&&s.advanced_requested==s.advanced_stored?s.revision:0;
}
#endif
void update_eq_check(HWND hwnd,App& a,const studio_ui::DefaultReading& m,ULONGLONG now){
    const auto previous=a.eq_check.evidence();
    bool applied=a.route_applies&&a.linked.applied();
#ifdef LJEQ_NATIVE_PREFLIGHT
    if(a.native_lab)applied=stored_native_revision(a,m)&&a.room_mix.value_or(ljeq::RoomMix{})==ljeq::RoomMix{};
#endif
    const bool comparable=applied&&!a.system_dirty&&
        !a.delta&&!a.solo&&!a.audio_probe&&!a.dragging&&a.curve_valid&&m.channels==2&&
        ljeq::LiveEqCheck::comparable(advanced(a))&&a.input_reading.running&&m.audio.running&&
        a.input_reading.analysis.spectrum_status==LJEQ_OK&&m.audio.analysis.spectrum_status==LJEQ_OK;
    if(!comparable)a.eq_check.reset();
    else a.eq_check.update(now,m.rate,a.native_lab||m.external==studio_ui::LinkedStage::post_mix,
            a.input_reading.analysis.spectrum,m.audio.analysis.spectrum,
            std::span<const double>(a.cached_curve).first(a.curve_count));
    const auto evidence=a.eq_check.evidence();
    if(evidence==previous)return;
    if(evidence==ljeq::EqEvidence::verified)a.eq_warned=false;
    // Warn once per output or route, not after every edit.
    if(evidence==ljeq::EqEvidence::no_effect&&!a.eq_warned){
        a.eq_warned=true;
        notify_editor(hwnd,a,L"La salida de Windows no muestra la curva. Revisa la ruta de audio y los efectos de la salida",true);
    }
    refresh_view(hwnd);
}
void monitor_tick(HWND hwnd,App& a){
    if(!a.background_services){a.auto_device_gate.suspend();return;}
    const bool audio_busy=a.session.running()||!IsWindowEnabled(a.test);
    const auto now=GetTickCount64();
    if(now<a.startup_deadline)return;
    if(audio_busy){a.auto_device_gate.suspend();a.input.stop();a.input_reading={};a.eq_check.reset();return;}
    if(a.solo&&(now>=a.solo_deadline||a.solo_slot!=a.selected))cancel_solo(a);
    if(a.audio_probe&&now>=a.probe_deadline)cancel_audio_probe(a);
    if(!a.monitor.running()){
        a.auto_device_gate.suspend();
        a.linked.suspend();
        a.input.stop();a.input_reading={};a.eq_check.reset();a.route_applies=false;a.delta=false;
        a.linear_requested=a.linear_active=false;
        // Drop stale meter and spectrum readings during a monitor retry, even without a GUID.
        if(a.reading.running||a.spectrum_display||a.frozen_spectrum||a.display_rate||!a.display_output.empty()){
            clear_spectrum_hold(hwnd,a);a.reading={};a.display_rate=0;a.display_output.clear();
            a.output_signal=a.output_phones=false;
            a.monitor_label=L"Sin señal";refresh_view(hwnd);
        }
#ifdef LJEQ_NATIVE_PREFLIGHT
        a.native_fallback={};
        if(a.native_lab&&a.native_route){a.native_route->stop();a.native_lab_failed=true;}
        if(IsWindowEnabled(a.solo_button))EnableWindow(a.solo_button,FALSE);
#endif
        cancel_audio_probe(a);cancel_solo(a);
        if(!a.output_guid.empty()){
            a.output_guid.clear();a.output_id.clear();a.output_channels=0;
            a.system_dirty=true;
        }
        if(now<a.next_monitor_retry)return;
        a.next_monitor_retry=now+2000;start_default(a);
        if(!a.monitor.running()){set_text_if_changed(a.status,L"No se pudo iniciar el monitor de Windows; reintentando");return;}
    }
    const auto m=a.monitor.read();
#ifdef LJEQ_NATIVE_PREFLIGHT
    // request_stop() is asynchronous. The worker clears running only after
    // releasing its CAPX writer and COM apartment. Never join an active writer.
    if(a.native_route&&a.native_lab_failed&&
       a.native_fallback.observe(m,a.native_lab,a.native_lab_failed,!a.native_route->snapshot().running)){
        cancel_audio_probe(a);cancel_solo(a);
        a.native_route.reset();a.native_lab=false;a.native_lab_failed=false;
        a.room_mix.reset();a.effects_bypass.reset();
        a.monitor.pin_default(false);a.auto_device_gate.suspend();a.system_dirty=true;
        if(a.menu_loop_active)a.menu_dpi_dirty=true;
        else a.menu_dpi_dirty=!install_main_menu(hwnd,a);
    }
#endif
    // Update admission before any profile submission, including cancellation of
    // temporary audition on a changed endpoint. A stale device must not authorize writes.
    if(!a.native_lab&&a.linked.observe(m,now))a.system_dirty=true;
    {
        const bool applies=!a.native_lab&&a.linked.ready(m)&&!a.linked.failed();
        if(applies!=a.route_applies){a.route_applies=applies;a.eq_check.reset();
            a.eq_warned=false;a.level_dirty=true;refresh_view(hwnd);}
        if(!a.native_lab&&a.delta&&delta_blocker(a)){
            a.delta=false;a.system_dirty=true;
            notify_editor(hwnd,a,L"\u0394 Delta desactivado: cambió la salida o la ruta",true);
        }
    }
    const auto presence=m.id.empty()?ljeq::deployment::NativePresence::unknown:m.native;
    if(presence!=a.output_native){a.output_native=presence;a.system_dirty=true;}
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
    const bool visual_active=a.reading.running||m.audio.running||a.spectrum_display.has_value();
    const auto outputs=a.monitor.outputs();
    const auto* device=outputs?outputs->find(m.id):nullptr;
    const auto display=identified?(device?ljeq::outputs::compact_name(*device):m.name):std::wstring{};
    const bool signal=device&&device->activity==ljeq::outputs::Activity::signal;
    const bool phones=device&&(device->kind==ljeq::outputs::Kind::phones||device->kind==ljeq::outputs::Kind::headset);
    bool visual_changed=a.display_output!=display||a.output_signal!=signal||a.output_phones!=phones||
        a.display_rate!=(identified?m.rate:0u);
    const auto previous_monitor_label=a.monitor_label;
    a.output_signal=signal;a.output_phones=phones;
    if(a.display_output!=display)a.display_output=display;
    a.display_rate=identified?m.rate:0;
    if(!identified)a.monitor_label=L"Sin salida identificada";
    else if(!format_known)a.monitor_label=L"EQ suspendido · formato";
    else if(!a.native_lab&&a.linked.matches(m))a.monitor_label=a.linked.status(m,a.system_dirty);
    else if(!ready)a.monitor_label=L"Medidor no disponible";
#ifdef LJEQ_NATIVE_PREFLIGHT
    else if(a.native_lab)a.monitor_label=a.native_lab_failed?L"APO propio · detenido":
        a.native_route?L"APO propio · prueba":L"APO propio · pendiente";
#endif
    else if(m.cable)a.monitor_label=L"Salida virtual · Sin EQ";
    else if(m.native==ljeq::deployment::NativePresence::present)a.monitor_label=L"APO detectado · Sin control";
    else a.monitor_label=L"Solo medición · Sin EQ";
    visual_changed|=std::wcscmp(previous_monitor_label,a.monitor_label)!=0;
    if(m.id!=a.output_id||rate!=a.live_rate||guid!=a.output_guid||channels!=a.output_channels){
        a.app_mode_gate.suspend();
        visual_changed=true;
        a.eq_check.reset();a.eq_warned=false;a.input_ready_at=now+300;
        clear_comparison(a);a.native_listen_revision=0;a.native_listen_due=0;
        a.delta=false;a.clip_reset_frame=a.clip_blocks_seen=0;
        a.linear_requested=a.linear_active=false;
        // Do not carry drag coordinates or a selected-band edit across a
        // device/format rebind. Any already accepted settings remain intact.
        if(a.dragging){a.dragging=false;if(GetCapture()==hwnd)ReleaseCapture();}
        cancel_audio_probe(a);cancel_solo(a);
        clear_spectrum_hold(hwnd,a);
        if(m.id!=a.output_id&&identified)notify_editor(hwnd,a,a.display_output.c_str());
        a.room_mix.reset();a.effects_bypass.reset();
        a.output_id=m.id;a.output_guid=guid;a.live_rate=rate;a.output_channels=channels;
        auto settings=a.model.draft();a.model.bind(rate,settings);a.curve_valid=false;
        a.system_dirty=true;
    }
    // The input capture only runs while its meter and check can be seen.
    const bool had_input=a.input_reading.running;
    const bool live_trace=a.input_trace&&a.workspace_view.spectrum&&!a.frozen_spectrum&&
        !studio(hwnd).graphic&&!studio(hwnd).minimal();
    const bool need_spectrum=live_trace||
        ((a.route_applies||a.native_lab)&&m.channels==2&&!a.delta&&!a.solo&&!a.audio_probe);
    const bool need_input=a.workspace_view.meters||need_spectrum||
        (a.auto_gain&&a.compare_slot&&!a.measured&&(a.route_applies||a.native_lab));
    if(need_input&&!a.minimized&&!m.cable&&m.status==S_OK&&!m.id.empty()){
        a.input.keep(m.rate,now,need_spectrum);
        // Discard global loopback while other endpoints may be contributing.
        // Let old packets and the preceding FFT drain before showing IN again.
        if(!outputs||!a.monitor.fresh_inventory(now)||!outputs->isolates_input(m.id))
            a.input_ready_at=now+300;
        if(now>=a.input_ready_at)a.input_reading=a.input.read();
        else a.input_reading={};
    }else{a.input.stop();a.input_reading={};a.eq_check.reset();}
    visual_changed|=had_input!=a.input_reading.running;
    if(!a.input_reading.running&&!a.frozen_spectrum)a.input_trace_valid=false;
    automatic_app_tick(hwnd,a,m,now);
    automatic_device_tick(hwnd,a,m,now);
    const bool prior_level_dirty=a.level_dirty;
    update_ab_measurement(a,m,now);
    visual_changed|=!prior_level_dirty&&a.level_dirty;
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
                if(!a.linked.prepare_native()){
                    a.native_lab_failed=true;return;
                }
                a.linear_requested=a.linear_active=false;
                const auto after=a.monitor.read();
                if(!studio_ui::NativeScanBinding(m).matches(after)||!native_trial_ready(a,after)){
                    a.native_lab_failed=true;
                }else{
                    a.native_route=std::make_unique<ljeq::windows::StudioNativeRoute>(after.id,after.rate,after.channels);
                    if(!a.native_route->start_lab_default(true,ljeq::windows::verify_native_lab_endpoint))
                        a.native_lab_failed=true;
                }
                a.system_dirty=true;
            }catch(...){a.native_lab_failed=true;}
        }
        submit_system_profile(a);
        native_listening_tick(a,m,now);
        const auto base=preview_revision(a,m);
        if(a.solo){
            const auto result=a.native_route?a.native_route->snapshot().preview_status:E_FAIL;
            if(base!=a.solo_revision||(FAILED(result)&&result!=E_PENDING)){
                cancel_solo(a);
                notify_editor(hwnd,a,L"Solo interrumpido. Revisa la salida y el acceso temporal.",true);
            }
        }
        const auto& curve=a.model.draft();
        const bool can_solo=a.solo||(base&&a.selected<curve.count&&curve.bands[a.selected].enabled);
        if((IsWindowEnabled(a.solo_button)!=FALSE)!=can_solo)EnableWindow(a.solo_button,can_solo);
        if(a.minimized)return; // CAPX control stays active without loopback or repaint.
        update_eq_check(hwnd,a,m,now);
        publish_reading(a,m.audio);
        std::wstring status=L"APO propio · "+m.name;
        if(a.native_route){
            const auto state=a.native_route->snapshot();
            if(a.native_lab_failed||!state.running){
                status+=m.linked_output()?L" · Prueba detenida · Verificando Equalizer APO":
                    L" · Prueba detenida · Revisa Audio → Ruta de audio";
                if(FAILED(state.status)&&state.status!=E_PENDING)
                    status+=L" · HRESULT "+std::to_wstring(static_cast<unsigned long>(state.status));
            }else if(a.domain&&channels!=2)status+=L" · EQ de dos canales suspendido. Selecciona estéreo enlazado.";
            else if(!a.system_dirty&&state.stored&&state.stored==state.requested)
                status+=a.effects_bypass.value_or(false)?L" · Bypass de efectos guardado · Protección de picos independiente":
                    L" · Perfil CAPX guardado · Audición sin verificar";
            else status+=L" · Enviando perfil CAPX";
            if(state.advanced_requested&&state.running)
                status+=state.advanced_requested==state.advanced_stored?
                    L" · Protección guardada para el próximo inicio del flujo":L" · Guardando protección";
        }else if(a.native_lab_failed)status+=L" · Ruta no disponible";
        else{status+=L" · ";status+=native_trial_status(a,m);}
        const bool status_changed=set_text_if_changed(a.status,status.c_str());
        if(ljeq::analysis::monitor_repaint_due(now,a.next_idle_visual,visual_active,visual_changed||status_changed))
            refresh_view(hwnd);
        return;
    }
#endif
    if(a.linear_requested&&(!can_use_linear(a,m)||a.linked.failed())){
        a.linear_requested=false;a.system_dirty=true;
        notify_editor(hwnd,a,a.linked.failed()?L"No se pudo publicar el FIR. Se intentará restaurar la fase mínima":
            L"Fase lineal desactivada al cambiar la ruta o el tipo de EQ",true);
    }
    submit_system_profile(a);
    const bool linear=a.linked.linear_active()&&a.route_applies;
    if(a.linear_active!=linear){a.linear_active=linear;visual_changed=true;a.graph_layer_key=0;}
    const bool confirmed=a.linked.applied()&&a.route_applies&&!a.system_dirty;
    if(confirmed!=a.match_confirmed){a.match_confirmed=confirmed;a.level_dirty=true;visual_changed=true;}
    if(a.minimized)return; // No visual analysis or repaint while minimized.
    update_eq_check(hwnd,a,m,now);
    publish_reading(a,m.audio);
    const bool fallback=a.linked.matches(m);
    std::wstring status=fallback?L"Equalizer APO · ":L"Solo medición";
    if(fallback)status+=a.linked.status(m,a.system_dirty);
    if(device){status+=L" · ";status+=ljeq::outputs::activity_name(device->activity);}
    if(!m.name.empty())status+=L" · "+a.display_output;
    if(!identified)status+=L" · Esperando salida de Windows";
    else if(m.alternate)status+=L" · Otra salida de reproducción · Monitor sin control del APO";
    else if(fallback){
        if(!a.linked.ready(m))status+=L" · Audio → Ruta de audio → Vincular";
        else status+=m.external==studio_ui::LinkedStage::post_mix?L" · Mezcla final":L" · Antes de mezclar";
        if(advanced(a).has_dynamic())status+=L" · Solo EQ estática";
    }
    else if(m.cable)status+=L" · Salida virtual de Windows";
    else if(m.native==ljeq::deployment::NativePresence::present)status+=L" · APO detectado. Comprueba la salida en Audio";
    else status+=L" · APO propio sin confirmar. No se está enviando la curva";
    if(identified&&guid.empty())status+=L" · Falta el identificador del dispositivo";
    else if(!format_known)status+=L" · EQ suspendido · Se requiere formato mono o estéreo de 44,1 a 192 kHz";
    else if(a.domain&&channels!=2)status+=L" · EQ avanzado suspendido · Se requiere estéreo";
    if(identified&&!ready)status+=L" · Medidor no disponible";
    if(format_known&&(!a.domain||channels==2)&&!guid.empty()&&a.curve_valid&&a.curve_readout.valid&&a.curve_readout.peak_db>0.5)
        status+=a.curve_readout.limited?L" · Reduce los realces":L" · Riesgo de saturación: baja Preamp";
    if(a.domain){
        status+=a.domain==LJEQ_EQ_LR?L" · L/R":L" · M/S";
        const auto p=advanced(a);
        if(a.domain==LJEQ_EQ_MS&&std::abs((p.first.bypass?0.:p.first.preamp_db)-(p.second.bypass?0.:p.second.preamp_db))>=6.)
            status+=L" · M/S: diferencia de preamp >= 6 dB";
    }
    if(a.model.draft().bypass)status+=a.domain?L" · BYPASS canal editado":L" · BYPASS";
    const bool status_changed=set_text_if_changed(a.status,status.c_str());
    if(a.frames.active()&&!visual_changed&&!status_changed)return; // spectrum_frame repaints.
    if(ljeq::analysis::monitor_repaint_due(now,a.next_idle_visual,visual_active,visual_changed||status_changed))
        refresh_view(hwnd);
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
    SetWindowTextW(a.test,L"Probar señal");InvalidateRect(a.test,nullptr,FALSE);refresh_view(hwnd);
    SetWindowTextW(a.status,message);start_default(a);
}
void toggle_signal(HWND hwnd,App& a){
    if(a.session.running()){stop_signal(hwnd,a,L"Prueba detenida | Sin audio activo");return;}
    if(!pause_default(hwnd,a))return;
    if(a.session.start(test_rate,2,test_frames,advanced(a))!=LJEQ_OK){
        SetWindowTextW(a.status,L"No se pudo iniciar la prueba DSP");start_default(a);return;
    }
    a.signal_position=0;a.session_pending=false;
    if(!SetTimer(hwnd,signal_timer,50,nullptr)){stop_signal(hwnd,a,L"No se pudo iniciar el temporizador de prueba");return;}
    SetWindowTextW(a.test,L"Detener prueba");InvalidateRect(a.test,nullptr,FALSE);refresh_view(hwnd);
    SetWindowTextW(a.status,L"Prueba interna | Sin reproducción ni captura");
}
// Manual, read-only diagnostic. No GUIDs, device names, paths, account
// names, profile values or captured samples are included in the clipboard.
bool copy_engine_diagnostic(HWND hwnd,App& a){
    try{
        const auto m=a.monitor.read();
        const auto presence=m.native==ljeq::deployment::NativePresence::present?L"present":m.native==ljeq::deployment::NativePresence::absent_in_inspected_slots?L"absent in inspected slots":L"unknown";
        std::wstring report=L"LJ-EQ Studio " LJEQ_VERSION_W L" | Windows\r\n";
        report+=engine_summary(a,m)+L"\r\n";
        report+=L"Native APO: ";report+=presence;
        report+=L"\r\nExisting Equalizer APO: ";
        report+=m.external==studio_ui::LinkedStage::post_mix?L"post-mix":
            m.external==studio_ui::LinkedStage::pre_mix?L"pre-mix":L"not verified";
        report+=L"\r\nExternal profile: ";report+=a.linked.status(m,a.system_dirty);
        report+=L"\r\nPCM rate / channels: "+std::to_wstring(m.rate)+L" / "+std::to_wstring(m.channels);
        report+=L"\r\nEndpoint metadata verified: ";report+=m.endpoint_ready?L"yes":L"no";
        report+=L"\r\nMonitor HRESULT: "+std::to_wstring(static_cast<unsigned long>(m.status));
        const auto diagnostic_eq=advanced(a);
        report+=L"\r\nAdaptive bass profile (0-3): "+std::to_wstring(ljeq::adaptive_bass_level(diagnostic_eq.dynamic));
        report+=L"\r\nEQ mode: ";report+=diagnostic_eq.domain==LJEQ_EQ_MS?L"M/S":diagnostic_eq.domain==LJEQ_EQ_LR?L"L/R":L"Stereo linked";
        report+=L"\r\nEQ first preamp dB: "+std::to_wstring(diagnostic_eq.first.preamp_db);
        if(diagnostic_eq.domain)report+=L"\r\nEQ second preamp dB: "+std::to_wstring(diagnostic_eq.second.preamp_db);
        report+=L"\r\nEffects bypass requested: ";report+=a.effects_bypass.value_or(false)?L"yes":L"no";
        report+=L"\r\nEditor bypass: ";report+=a.model.draft().bypass?L"yes":L"no";
        report+=L"\r\nAutomatic device profiles: ";report+=a.auto_device_profiles?L"enabled":L"disabled";
        report+=L"\r\nAutomatic profile selection: ";report+=a.auto_device_result;
        if(const auto list=a.monitor.outputs()){
            report+=L"\r\nAvailable render outputs: "+std::to_wstring(list->devices.size());
            if(const auto* d=list->find(m.id)){
                report+=L"\r\nMonitored output: "+ljeq::outputs::category(*d)+L" | "+ljeq::outputs::activity_name(d->activity);
                report+=m.alternate?L" | alternate":L" | default";
            }
        }
        report+=L"\r\nEQ · "+eq_details(a);
        report+=L"\r\nNative lab: ";report+=a.native_lab?L"yes":L"no";
        report+=L"\r\nVisual analysis: ";report+=a.minimized?L"suspended":L"visible";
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
        report+=L"\r\nResource counters exclude the Windows audio engine.";
#ifdef LJEQ_NATIVE_PREFLIGHT
        if(a.native_report&&a.native_requested.matches(m)&&!a.session.running()){
            report+=L"\r\nÚltima revisión para prueba nativa: ";report+=native_trial_status(a,m);
            const auto stages=ljeq::windows::preflight_stage_summary(*a.native_report,m.id);
            if(!stages.empty())report+=L"\r\nLast native preflight (historical read-only evidence): "+stages;
        }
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
        if(a.monitor.running()){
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
    swprintf_s(line,L"\r\nCon protección automática de LJ-EQ Native\r\n"
                   L"Atenuación adicional %.1f dB   ·   Preamp efectivo %+.1f dB\r\n",
                   trim,settings.preamp_db-trim);
    body+=line;
    if(report.margin_limited)body+=L"El preamp manual por sí solo no cubre el realce.\r\n";
    body+=L"El preamp sugerido contempla varias tasas de muestreo. Estimación estática, sin medir la música ni cambiar el perfil.";
    studio_ui::message(hwnd,L"LJ Intelligence",body.c_str());
}
void audio_diagnostic(HWND hwnd,App& a){
    if(a.session.running()){notify_editor(hwnd,a,L"Detén la prueba PCM para revisar la salida",true);return;}
    const auto shown=a.monitor.read();
    if(!a.native_lab&&a.background_services&&shown.linked_output()){
        if(a.linked.observe(shown,GetTickCount64()))a.system_dirty=true;
        const bool linked=a.linked.ready(shown);
        auto text=engine_summary(a,shown)+L"\r\n\r\n"+output_summary(a,shown.id);
        text+=L"\r\n\r\nStudio envía la curva a un solo motor. Equalizer APO admite las bandas estáticas y el "
            L"preamplificador. La dinámica y los efectos espaciales requieren LJ-EQ Native.\r\n\r\n";
        if(!linked)text+=L"Vincular agrega la referencia de LJ-EQ a config.txt con copia de seguridad. "
            L"Conserva tus filtros actuales. Baja el volumen antes de conectar.";
        else text+=L"Para comprobarlo con música, baja el preamplificador 12 dB y luego restáuralo. "
            L"Usa audio compartido. Si no se oye el cambio, revisa las mejoras de audio de la salida en Windows.";
        if(studio_ui::message(hwnd,L"Ruta de audio",text.c_str(),linked?L"Reenviar":L"Vincular",L"Cerrar")!=IDYES)return;
        const studio_ui::LinkedBinding bound(shown);
        if(a.native_lab||a.session.running()||!bound.recheck(a.monitor)||!a.linked.connect(shown)){
            studio_ui::message(hwnd,L"Conexión detenida",L"Revisa que la salida siga seleccionada y que el archivo config.txt de Equalizer APO permita escritura. Se conservan los perfiles ajenos.",L"Cerrar");
            return;
        }
        a.system_dirty=true;submit_system_profile(a);
        return;
    }
#ifdef LJEQ_NATIVE_PREFLIGHT
    native_status_dialog(hwnd,a);
#else
    const auto text=engine_summary(a,shown)+L"\r\n\r\n"+output_summary(a,shown.id)+
        L"\n\nPara controlar LJ-EQ Native se requiere la compilación de Windows x64 con el SDK de Microsoft.";
    studio_ui::message(hwnd,L"Ruta de audio",text.c_str(),L"Entendido");
#endif
}
void signal_tick(HWND hwnd,App& a){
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
    if(!a.frames.active())refresh_view(hwnd);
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
    if(!a.hifi_workspace.flush()){
        notify_editor(hwnd,a,L"No se pudieron guardar los perfiles Hi-Fi",true);
        return;
    }
    if(!save_session(a)&&studio_ui::message(hwnd,L"No se pudo guardar la sesión",
        L"Si cierras ahora, puedes perder los últimos cambios. Guarda un perfil manualmente o conserva la aplicación abierta.",
        L"Cerrar sin guardar",L"Conservar",true)!=IDYES)return;
    if(!restore_monitoring(a)&&studio_ui::message(hwnd,L"No se pudo restaurar la curva",
        L"El perfil temporal puede seguir activo en Windows hasta que Studio lo recupere. Comprueba la salida y el vínculo.",
        L"Salir igualmente",L"Cancelar",true)!=IDYES)return;
    DestroyWindow(hwnd);
}
// SetMenu, control layout and focus changes dispatch synchronous messages.
// A nested paint/measure callback must not reserve all the profile, meter
// and undo temporaries used only by commands on every level of the stack.
__declspec(noinline) LRESULT editor_command(HWND hwnd,App* a,WPARAM wp,LPARAM lp);
// Title bar colors follow the active theme on Windows 11.
void apply_window_colors(HWND hwnd){
    BOOL dark=TRUE;DwmSetWindowAttribute(hwnd,20,&dark,sizeof(dark));
    const COLORREF caption=bg,caption_text=fg,border=0xFFFFFFFEu;
    DwmSetWindowAttribute(hwnd,35,&caption,sizeof(caption));
    DwmSetWindowAttribute(hwnd,36,&caption_text,sizeof(caption_text));
    DwmSetWindowAttribute(hwnd,34,&border,sizeof(border));
}
void apply_theme(HWND hwnd,App& a,studio_ui::Theme theme){
    if(theme==studio_ui::current_theme||a.dragging)return;
    studio_ui::set_theme(theme);
    const bool saved=save_theme(a.session_path,theme);
    const auto replace=[](HBRUSH& brush,COLORREF color){
        if(const auto next=CreateSolidBrush(color)){if(brush)DeleteObject(brush);brush=next;}
    };
    replace(a.background,bg);replace(a.field_background,panel);replace(a.well_background,palette::inset);
    a.main_canvas.release_surface();a.control_canvas.release_surface();menu_canvas().release_surface();
    a.fall_filled=0;
    apply_window_colors(hwnd);
    a.hifi_workspace.theme_changed();studio_ui::mixer_theme_changed();
    install_main_menu(hwnd,a);
    layout(hwnd,a);
    RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_FRAME);
    const wchar_t* const names[]={L"Tema Aurora",L"Tema Consola de precisión",L"Tema Porcelana",L"Tema Ultravioleta"};
    notify_editor(hwnd,a,!saved?L"Tema aplicado · No se pudo guardar la preferencia":names[static_cast<unsigned>(theme)&3],!saved);
}
#include "studio_audio_tools.inl"
#include "design_commands.inl"
// Domain 0 keeps one linked curve; L/R and Mid/Side keep two.
bool set_domain(HWND hwnd,App& a,unsigned next){
    cancel_solo(a);
    if(a.dragging)return false;
    if(next==a.domain)return true;
    const auto before=snapshot(a);
    if(a.session_dirty&&!save_session(a)){SetWindowTextW(a.status,L"No se pudo guardar la sesión actual; modo conservado");return false;}
    const auto p=advanced(a);
    auto first=p.first,second=p.second;
    if(!a.domain){first.mode=LJEQ_STEREO;first.width=100;first.balance=0;second=first;}
    if(!a.model.edit(first))return false;
    a.other=second;a.selected=p.first_selected;a.other_selected=a.domain?p.second_selected:p.first_selected;
    if(!a.domain)a.locks[1]=a.locks[0];
    if(!next)a.locks[1]=0;
    a.domain=next;a.active=0;a.history.record(before);a.active_preset=0;a.saved_name.clear();refresh(hwnd,a);
    SetWindowTextW(a.status,next?L"Modo independiente | Selecciona canal | Deshacer en Herramientas":L"EQ estéreo enlazado | Deshacer en Herramientas");
    return true;
}
bool swap_channel(HWND hwnd,App& a){
    if(!a.domain||a.dragging)return false;
    const auto previous=a.model.draft();if(!a.model.edit(a.other))return false;
    a.other=previous;std::swap(a.selected,a.other_selected);a.active=1-a.active;
    a.active_preset=0;a.saved_name.clear();refresh(hwnd,a);return true;
}
__declspec(noinline) LRESULT editor_size(HWND hwnd,App* a,WPARAM wp){
    if(a->status&&(IsWindowVisible(hwnd)||wp==SIZE_MINIMIZED)){
        const bool minimized=wp==SIZE_MINIMIZED;
        if(a->minimized!=minimized){
            a->minimized=minimized;
            if(!minimized)a->tray.remove(hwnd);
            a->system_usage_sampler.reset();a->system_usage={};a->next_system_usage=0;
            a->monitor.set_analysis_enabled(!minimized);
            if(a->background_services)SetTimer(hwnd,system_timer,minimized?250:50,nullptr);
            if(minimized){
                a->eq_check.reset();a->input_reading={};
                static const ljeq::StudioSession::Reading empty{};
                a->reading=empty;clear_spectrum_hold(hwnd,*a);
                a->main_canvas.release_surface();a->control_canvas.release_surface();
                a->main_buffer.release();a->control_buffer.release();a->curve_cache.release();
                // The redesigned window owns two full-size DIBs and D2D layers.
                a->painter.release_device();a->scene.reset();a->backdrop.reset();
                a->graph_layer_key=a->backdrop_key=0;a->damage.forget_all();
                if(a->session_dirty)save_session(*a);
            }else{a->next_spectrum_sample=0;a->next_idle_visual=0;a->startup_deadline=0;}
        }
    }
    if(wp!=SIZE_MINIMIZED&&a->status&&!a->switching_menu){
        if(a->dragging){a->dragging=false;if(GetCapture()==hwnd)ReleaseCapture();}
        layout(hwnd,*a);
        // Keep geometry current. Let USER32 merge intermediate paints
        // between display frames. WM_EXITSIZEMOVE always flushes the final size.
        refresh_view(hwnd);
        if(IsWindowVisible(hwnd)&&(!a->resizing||drag_frame_due(*a))){
            update_view(hwnd,*a);
            RedrawWindow(hwnd,nullptr,nullptr,RDW_UPDATENOW|RDW_ALLCHILDREN);
        }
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
        a->frames.attach(hwnd);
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
        if(a->status)layout(hwnd,*a);refresh_view(hwnd);return 0;
    case WM_MOVE:update_display_mode(hwnd,*a);break;
    case WM_ENTERSIZEMOVE:a->next_drag_visual={};a->resizing=true;a->clear_graph_hover();break;
    case WM_EXITSIZEMOVE:
        a->resizing=false;a->next_drag_visual={};
        if(!IsIconic(hwnd))RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_NOERASE);
        break;
    case WM_SIZE:return editor_size(hwnd,a,wp);
    case WM_ERASEBKGND:return 1;
    case WM_CTLCOLORSTATIC:{auto dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,muted);SetBkMode(dc,TRANSPARENT);return reinterpret_cast<LRESULT>(a->field_background);}
    case WM_CTLCOLOREDIT:{
        // Value fields sit on painted boxes; take the colour under them.
        const auto dc=reinterpret_cast<HDC>(wp);
        const RECT r=child_area(hwnd,reinterpret_cast<HWND>(lp));
        COLORREF under=a->scene.dc()?GetPixel(a->scene.dc(),r.left+1,r.top+1):CLR_INVALID;
        if(under==CLR_INVALID)under=palette::inset;
        SetTextColor(dc,studio_ui::colorref(studio_ui::design.text));SetBkColor(dc,under);SetDCBrushColor(dc,under);
        return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
    }
    case WM_CTLCOLORBTN:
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
            CheckMenuItem(menu,fx_bypass_cmd,MF_BYCOMMAND|(a->effects_bypass.value_or(false)?MF_CHECKED:MF_UNCHECKED));
            CheckMenuItem(menu,tone_cmd,MF_BYCOMMAND|(a->tone?MF_CHECKED:MF_UNCHECKED));
        }else if(!HIWORD(lp)&&menu){
            const auto first=GetMenuItemID(menu,0);
            if(first==adaptive_bass_base){
                const auto level=ljeq::adaptive_bass_level(a->dynamic);
                for(unsigned i=0;i<ljeq::adaptive_bass_names.size();++i)
                    CheckMenuItem(menu,first+i,MF_BYCOMMAND|(level==i?MF_CHECKED:MF_UNCHECKED));
            }
            if(first==room_cmd){
                const auto mix=a->room_mix.value_or(ljeq::RoomMix{});
                for(unsigned i=0;i<room_levels.size();++i)
                    CheckMenuItem(menu,first+i,MF_BYCOMMAND|(mix==room_levels[i]?MF_CHECKED:MF_UNCHECKED));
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
        break;
    case WM_MENUCHAR:
        if(const auto result=menu_mnemonic(reinterpret_cast<HMENU>(lp),static_cast<wchar_t>(LOWORD(wp)),a->menu_paint_items))return *result;
        break;
    case WM_DRAWITEM:{
        const auto* d=reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
        if(!d)break;
        if(draw_menu(hwnd,*reinterpret_cast<DRAWITEMSTRUCT*>(lp),a->background,a->field_background,a->menu_paint_items,a->pending_menu_paint_items))return TRUE;
        if(d->CtlType==ODT_BUTTON){paint_from_scene(d->hwndItem,*a,d->hDC);return TRUE;}
        if(d->CtlType==ODT_COMBOBOX)return TRUE;
        break;
    }
    case WM_SETCURSOR:
        if(LOWORD(lp)==HTCLIENT&&reinterpret_cast<HWND>(wp)==hwnd){
            POINT pt{};if(GetCursorPos(&pt)&&ScreenToClient(hwnd,&pt)){
                const double k=scene_frame(hwnd,*a).scale,x=pt.x/k,y=pt.y/k;
                if(a->dragging||hit_band(hwnd,*a,x,y)<a->model.draft().count){
                    const bool frequency=a->dragging?a->graph_drag.frequency:
                        (GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_SHIFT)&0x8000);
                    SetCursor(LoadCursorW(nullptr,frequency?IDC_SIZEWE:IDC_SIZENS));return TRUE;
                }
                if(a->cursor_in_graph){SetCursor(LoadCursorW(nullptr,IDC_CROSS));return TRUE;}
            }
        }break;
    case WM_LBUTTONDBLCLK:{
        const double k=scene_frame(hwnd,*a).scale,x=GET_X_LPARAM(lp)/k,y=GET_Y_LPARAM(lp)/k;
        if(!panel_click(hwnd,*a,x,y))reset_node(hwnd,*a,x,y);
        return 0;
    }
    case WM_LBUTTONDOWN:{
        const double k=scene_frame(hwnd,*a).scale,x=GET_X_LPARAM(lp)/k,y=GET_Y_LPARAM(lp)/k;
        if(!panel_click(hwnd,*a,x,y))begin_drag(hwnd,*a,x,y,wp);
        return 0;
    }
    case WM_RBUTTONUP:{
        const double k=scene_frame(hwnd,*a).scale,x=GET_X_LPARAM(lp)/k,y=GET_Y_LPARAM(lp)/k;
        const unsigned hit=hit_band(hwnd,*a,x,y);
        if(!a->dragging&&hit<a->model.draft().count){
            POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&p);
            open_node_menu(hwnd,*a,hit,p);return 0;
        }
        break;
    }
    case WM_CONTEXTMENU:
        // Menu key or Shift+F10 on the graph: menu of the selected node.
        if(reinterpret_cast<HWND>(wp)==hwnd&&lp==-1&&!a->dragging&&a->selected<a->model.draft().count){
            const auto g=geometry(hwnd);const auto& b=a->model.draft().bands[a->selected];
            open_node_menu(hwnd,*a,a->selected,screen_point(hwnd,g.node_x(b.hz),g.node_y(ljeq::node_db(b))));return 0;
        }
        break;
    case WM_MOUSEWHEEL:{
        POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(hwnd,&p);
        const double k=scene_frame(hwnd,*a).scale;
        if(wheel_band(hwnd,*a,p.x/k,p.y/k,GET_WHEEL_DELTA_WPARAM(wp)))return 0;
        break;
    }
    case WM_MOUSEMOVE:{
        const double k=scene_frame(hwnd,*a).scale,x=GET_X_LPARAM(lp)/k,y=GET_Y_LPARAM(lp)/k;
        if(a->dragging){a->cursor_x=x;a->cursor_y=y;drag(hwnd,*a,x,y);return 0;}
        const auto hit=hit_band(hwnd,*a,x,y);
        const auto next=hit<a->model.draft().count?hit:LJEQ_MAX_BANDS;
        if(a->hovered_band!=next){
            if(a->hovered_band==LJEQ_MAX_BANDS){
                TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
                TrackMouseEvent(&track);
            }
            a->hovered_band=next;refresh_view(hwnd);
        }
        track_cursor(hwnd,*a,x,y,true);
        return 0;
    }
    case WM_MOUSELEAVE:
        if(a->hovered_band!=LJEQ_MAX_BANDS||a->cursor_in_graph){
            a->clear_graph_hover();a->cursor_in_graph=false;refresh_view(hwnd);
        }
        return 0;
    case WM_LBUTTONUP:
        if(a->dragging){
            const double k=scene_frame(hwnd,*a).scale;
            drag(hwnd,*a,GET_X_LPARAM(lp)/k,GET_Y_LPARAM(lp)/k);
            finish_graph_drag(hwnd,*a);
        }
        return 0;
    case WM_CAPTURECHANGED:
    case WM_CANCELMODE:finish_graph_drag(hwnd,*a);return 0;
    case WM_PAINT:paint(hwnd,*a);return 0;
    case studio_ui::frame_message:spectrum_frame(hwnd,*a);return 0;
    case WM_TIMER:
        if(wp==notice_timer){
            KillTimer(hwnd,notice_timer);a->notice[0]=0;refresh_view(hwnd);return 0;
        }
        if(wp==system_timer){monitor_tick(hwnd,*a);if(!a->minimized){update_tick(*a);system_usage_tick(hwnd,*a);}return 0;}
        if(wp==signal_timer){signal_tick(hwnd,*a);return 0;}
        if(wp==checkpoint_timer){
            KillTimer(hwnd,checkpoint_timer);a->checkpoint_due=false;
            if(a->session_dirty&&!a->session_path.empty()){
                try{studio_ui::checkpoint_session(mode_path(*a,a->listening_mode),advanced(*a),a->live_rate);}
                catch(...){ /* Full autosave remains armed. */ }
            }
            return 0;
        }
        if(wp==autosave_timer){KillTimer(hwnd,autosave_timer);if(!save_session(*a)){SetWindowTextW(a->status,L"Falló el guardado automático | Guarda un perfil manualmente");notify_editor(hwnd,*a,L"Error de guardado automático",true);}return 0;}
        break;
    case WM_SYSCOMMAND:if((wp&0xfff0)==SC_KEYMENU&&!GetMenu(hwnd)){
        const auto key=std::towupper(static_cast<wchar_t>(lp));
        constexpr wchar_t keys[]={L'A',L'E',L'V',L'U',L'H',L'Y'};
        for(unsigned i=0;i<std::size(keys);++i)if(key==keys[i]){open_header_menu(hwnd,*a,i);return 0;}
        if(!key&&a->menu_buttons[0]&&IsWindowVisible(a->menu_buttons[0])){SetFocus(a->menu_buttons[0]);return 0;}
        break;
    }else if((wp&0xfff0)>=0x1f30&&(wp&0xfff0)<=0x1f60){
        const UINT command=(wp&0xfff0)==0x1f30?undo_cmd:(wp&0xfff0)==0x1f40?redo_cmd:(wp&0xfff0)==0x1f50?store_a_cmd:compare_cmd;
        SendMessageW(hwnd,WM_COMMAND,command,0);return 0;
    }else if((wp&0xfff0)==0x1f20){
        studio_ui::message(hwnd,L"LJ-EQ | Audio de Windows",L"Elige tus audífonos o altavoces en Windows y usa la salida compartida. En Audio > Ruta de audio revisa el APO propio o vincula Equalizer APO si ya está instalado en la salida. La prueba interna procesa una señal silenciosa.",L"Entendido");return 0;
    }else if((wp&0xfff0)==0x1f10){
        update_clicked(hwnd,*a);return 0;
    }break;
    case WM_NOTIFY:{
        const auto* n=reinterpret_cast<const NMHDR*>(lp);
        if(n&&n->code==NM_CUSTOMDRAW&&n->hwndFrom&&
           (n->hwndFrom==a->gain_slider||
            std::find(a->precision_dials.begin(),a->precision_dials.end(),n->hwndFrom)!=a->precision_dials.end()||
            std::find(a->band_faders.begin(),a->band_faders.end(),n->hwndFrom)!=a->band_faders.end())){
            // Sliders and knobs are part of the painted scene.
            const auto* draw=reinterpret_cast<const NMCUSTOMDRAW*>(lp);
            if(draw->dwDrawStage==CDDS_PREPAINT&&paint_from_scene(n->hwndFrom,*a,draw->hdc))return CDRF_SKIPDEFAULT;
            return CDRF_DODEFAULT;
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
                if(changed)submit_system_profile(*a);
                return 0;
            }
            auto settings=a->model.draft();
            if(a->syncing_fields)return 0;
            if(!a->session_ready||!(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)||a->selected>=settings.count||locked_band(*a,a->selected)||settings.bypass||!settings.bands[a->selected].enabled||a->solo||a->audio_probe||a->dragging){
                a->dial_tracking=-1;fields(*a);return 0;
            }
            if(code>TB_ENDTRACK)return 0;
            auto& b=settings.bands[a->selected];
            const int tick=ljeq::dial_ticks-static_cast<int>(SendMessageW(child,TBM_GETPOS,0,0));
            const auto kind=precision_kind(i,b);
            if(i==1&&ljeq::fixed_gain(b.kind)){fields(*a);return 0;}
            double* value=i==0?&b.hz:i==1?&b.gain_db:ljeq::uses_q(b.kind)?&b.q:&b.slope;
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
            submit_system_profile(*a);
            InvalidateRect(child,nullptr,FALSE);
            refresh_view(hwnd);
            return 0;
        }
        auto settings=a->model.draft();
        if(a->syncing_fields||!a->session_ready||i>=settings.count||locked_band(*a,i)||settings.bypass||!settings.bands[i].enabled||a->solo||a->audio_probe||a->dragging||ljeq::fixed_gain(settings.bands[i].kind)){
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
            if(code==TB_THUMBPOSITION)refresh_view(hwnd);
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
        if(code==TB_ENDTRACK){a->gain_tracking=false;submit_system_profile(*a);return 0;}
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
    case WM_ENDSESSION:if(wp){save_session(*a);a->hifi_workspace.flush();restore_monitoring(*a);}return 0;
    case WM_CLOSE:
        cancel_solo(*a);studio_ui::close_app_mixer();
        // Keep the monitor and native session alive in the tray.
        if(!a->hifi_workspace.flush()||!save_session(*a)){
            notify_editor(hwnd,*a,L"No se pudieron guardar los cambios",true);
            return 0;
        }
        a->tray.minimize(hwnd);
        return 0;
    case WM_DESTROY:a->frames.stop();restore_monitoring(*a);a->input.stop();a->tray.remove(hwnd);KillTimer(hwnd,notice_timer);if(a->tooltips){DestroyWindow(a->tooltips);a->tooltips=nullptr;}KillTimer(hwnd,system_timer);a->monitor.stop();KillTimer(hwnd,signal_timer);KillTimer(hwnd,checkpoint_timer);KillTimer(hwnd,autosave_timer);a->session.stop();PostQuitMessage(0);return 0;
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
            refresh_view(hwnd);
            return 0;
        }
        if((id==view_curve||id==view_graphic)&&event==BN_CLICKED){
            if(studio(hwnd).minimal())return 0;
            bool& graphic=studio(hwnd).compact()?a->compact_graphic:a->graphic;
            if(graphic==(id==view_graphic))return 0;
            graphic=id==view_graphic;
            layout(hwnd,*a);refresh_view(hwnd);return 0;
        }
        if(id>=theme_aurora_cmd&&id<=theme_ultra_cmd&&event==BN_CLICKED){
            apply_theme(hwnd,*a,static_cast<studio_ui::Theme>(id-theme_aurora_cmd));return 0;
        }
        if(design_command(hwnd,*a,id,event,lp))return 0;
        if(id>=menu_base&&id<menu_base+header_count&&event==BN_CLICKED){
            open_header_menu(hwnd,*a,id-menu_base);return 0;
        }
        if(id>=kind_base&&id<kind_base+3&&event==BN_CLICKED){
            if(a->selected>=a->model.draft().count||a->solo||a->audio_probe)return 0;
            auto settings=a->model.draft();
            const auto kind=kind_order[id-kind_base];
            if(settings.bands[a->selected].kind!=kind){
                settings.bands[a->selected].kind=kind;
                commit_band_edit(hwnd,*a,settings,true);
            }
            return 0;
        }
        if(id>=channel_base&&id<channel_base+5&&event==BN_CLICKED){
            if(a->solo||a->audio_probe)return 0;
            const unsigned index=id-channel_base;
            const unsigned domain=index==0?0u:index<3?unsigned(LJEQ_EQ_LR):unsigned(LJEQ_EQ_MS);
            if(set_domain(hwnd,*a,domain)&&domain&&a->active!=(index-1)%2)swap_channel(hwnd,*a);
            return 0;
        }
        if((id==prev_band_cmd||id==next_band_cmd)&&event==BN_CLICKED){
            const unsigned count=a->model.draft().count;
            if(!count||a->solo||a->audio_probe)return 0;
            a->selected=(a->selected+(id==next_band_cmd?1u:count-1u))%count;
            fields(*a);refresh_view(hwnd);return 0;
        }
        if(id==tool_spectrum_cmd&&event==BN_CLICKED){SendMessageW(hwnd,WM_COMMAND,view_spectrum_cmd,0);return 0;}
        if(id==tool_freeze_cmd&&event==BN_CLICKED){
            SendMessageW(hwnd,WM_COMMAND,spectrum_hold_cmd,0);
            if(a->tool_buttons[2])InvalidateRect(a->tool_buttons[2],nullptr,FALSE);
            return 0;
        }
        if(id==tool_fall_cmd&&event==BN_CLICKED){
            a->show_fall=!a->show_fall;a->fall_filled=0;std::fill(a->fall.begin(),a->fall.end(),0);
            layout(hwnd,*a);refresh_view(hwnd);return 0;
        }
        if(id==tool_advice_cmd&&event==BN_CLICKED){a->show_observations=!a->show_observations;refresh_view(hwnd);return 0;}
        if(id>=console_select_base&&id<console_select_base+LJEQ_MAX_BANDS&&event==BN_CLICKED){
            const unsigned index=id-console_select_base;
            const bool shown=a->band_values[index]&&(GetWindowLongPtrW(a->band_values[index],GWL_STYLE)&WS_VISIBLE);
            if(index>=a->model.draft().count||!shown||a->solo||a->audio_probe)return 0;
            a->selected=index;fields(*a);refresh_view(hwnd);
            return 0;
        }
        if(id>=console_nav_base&&id<console_nav_base+console_commands.size()&&event==BN_CLICKED){
            if(studio(hwnd).compact())return 0;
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
        if(id==mixer_cmd&&!lp){open_mixer(hwnd,*a);return 0;}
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
            std::wstring message=L"Graves adaptativos · ";
            message+=ljeq::adaptive_bass_names[level];
            if(level)message+=a->session.running()?L" · Prueba PCM":
                a->native_lab?L" · Perfil de laboratorio":L" · Solo perfil, APO propio pendiente";
            SetWindowTextW(a->status,message.c_str());
            notify_editor(hwnd,*a,message.c_str(),level&&!a->session.running()&&!a->native_lab);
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
            std::wstring message=L"Modo nocturno · ";
            message+=ljeq::night_names[level];
            if(level)message+=a->native_lab?
                L" · Perfil nativo sin verificación audible":L" · Solo perfil, APO propio pendiente";
            SetWindowTextW(a->status,message.c_str());notify_editor(hwnd,*a,message.c_str());return 0;
        }
        if(id==fx_bypass_cmd&&!lp){
#ifdef LJEQ_NATIVE_PREFLIGHT
            if(a->native_lab&&a->native_route&&!a->native_lab_failed&&a->native_route->snapshot().running&&
               a->effects_bypass.has_value()&&!a->audio_probe&&!a->session.running()){
                cancel_solo(*a);
                const bool previous=*a->effects_bypass;
                a->effects_bypass=!previous;a->system_dirty=true;submit_system_profile(*a);
                if(a->system_dirty){
                    a->effects_bypass=previous;
                    notify_editor(hwnd,*a,L"No se pudo enviar el cambio. Revisa la salida de audio.",true);
                }else{
                    notify_editor(hwnd,*a,previous?L"Se solicitó restaurar los efectos de la curva":
                        L"Bypass solicitado para ambos canales. La protección de picos se conserva.");
                }
                return 0;
            }
#endif
            notify_editor(hwnd,*a,L"Comprueba la ruta nativa y finaliza la prueba de señal antes de usar el bypass",true);
            return 0;
        }
        if(id>=room_cmd&&id<room_cmd+room_levels.size()&&!lp){
#ifdef LJEQ_NATIVE_PREFLIGHT
            const auto level=id-room_cmd;
            const auto profile=advanced(*a);
            if(a->solo||a->audio_probe||a->session.running()||
               (level&&!ljeq::room_supported(a->output_channels,profile.domain,profile.first,profile.second))){
                notify_editor(hwnd,*a,L"Activa la EQ estéreo y termina Solo o la prueba de señal",true);return 0;
            }
            if(a->native_lab&&a->native_route&&!a->native_lab_failed&&a->native_route->snapshot().running){
                const auto previous=a->room_mix;
                a->room_mix=room_levels[level];a->system_dirty=true;submit_system_profile(*a);
                if(a->system_dirty){
                    a->room_mix=previous;
                    notify_editor(hwnd,*a,L"No se pudo enviar el espacio. Revisa la salida de audio.",true);
                }else{
                    std::wstring message=L"Espacio para audífonos · ";
                    message+=room_names[level];message+=L" · Enviado al control nativo";
                    notify_editor(hwnd,*a,message.c_str());
                }
                return 0;
            }
#endif
            notify_editor(hwnd,*a,L"Abre Audio → Ruta de audio para comprobar el APO propio de esta salida",true);return 0;
        }
        if(id==tone_cmd&&!lp){
            const auto current=a->model.draft();
            if(a->domain||current.bypass||a->audio_probe||a->solo||a->session.running()){
                notify_editor(hwnd,*a,L"Activa el EQ estéreo enlazado sin Solo ni pruebas para usar estos efectos",true);return 0;
            }
            const auto rate=a->live_rate;
            const auto old=a->tone;
            const auto original=old?old->knobs:ljeq::ToneControls{};
            auto base=old?old->base:current;
            base.mode=current.mode;base.balance=current.balance;base.width=current.width;base.bypass=current.bypass;
            studio_ui::tone_dialog::State dialog{{base,current,original},rate};
            const auto output_id=a->output_id;
            const auto unchanged=[&]{
                const auto& now=a->model.draft();
                return !a->domain&&!a->solo&&!a->audio_probe&&!a->session.running()&&
                    a->tone==old&&!now.bypass&&a->live_rate==rate&&ljeq::same_curve(current,now)&&
                    current.mode==now.mode&&current.balance==now.balance&&current.width==now.width&&
                    output_id==a->output_id;
            };
#ifdef LJEQ_NATIVE_PREFLIGHT
            bool auditioned=false;
            const auto route=a->native_route.get();
            const auto dialog_revision=preview_revision(*a,a->monitor.read());
            if(dialog_revision){
                dialog.preview=[&](const ljeq_settings_v1& curve){
                    if(!IsWindow(hwnd)||!unchanged()||a->native_route.get()!=route)return false;
                    const auto m=a->monitor.read();
                    const bool accepted=preview_revision(*a,m)==dialog_revision&&
                        route->preview(m.id,m.rate,m.channels,dialog_revision,&curve);
                    auditioned|=accepted;
                    return accepted;
                };
            }
#endif
            const auto outcome=dialog.background?DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_TONE),
                hwnd,studio_ui::tone_dialog::proc,reinterpret_cast<LPARAM>(&dialog)):-1;
#ifdef LJEQ_NATIVE_PREFLIGHT
            if(auditioned&&IsWindow(hwnd)&&a->native_route.get()==route&&!a->native_lab_failed){
                const auto m=a->monitor.read();
                if(m.native_trial_possible())route->preview(m.id,m.rate,m.channels,dialog_revision,nullptr);
            }
#endif
            const auto knobs=dialog.draft.knobs;
            if(outcome!=IDOK||knobs==original||!IsWindow(hwnd)){
                if(outcome==-1&&IsWindow(hwnd))notify_editor(hwnd,*a,L"No se pudieron abrir los efectos",true);
                return 0;
            }
            if(!unchanged()){
                notify_editor(hwnd,*a,L"Cambió el perfil de audio. Se conservan los ajustes actuales.",true);return 0;
            }
            auto layer=knobs.active()?std::make_shared<const ljeq::ToneLayer>(dialog.draft):nullptr;
            if(!edit_recorded(*a,dialog.draft.rendered)){return 0;}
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
            // Keep tests and temporary auditions isolated.
            if(a->dragging||a->session.running()||a->solo||a->audio_probe||
               (a->monitor.running()&&a->output_channels!=2)){
                SetWindowTextW(a->status,L"Crossfeed no disponible en esta ruta · EQ sin cambios");return 0;
            }
            if(advanced(*a).has_locks()){notify_editor(hwnd,*a,L"Desbloquea las bandas antes de aplicar Crossfeed",true);return 0;}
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
            body+=L"\r\n\r\nModelo de ruido rosa de 20 Hz a 20 kHz para el motor nativo. "
                  L"El cálculo excluye el limitador y la sonoridad de la canción. No se cambió ningún perfil.";
            studio_ui::message(hwnd,L"A/B · Nivel estimado",body.c_str());return 0;
        }
        if(id==advisor_visibility_cmd&&lp==0){
            if(a->dragging)return 0;
            const bool visible=!a->advisor_visible;
            if(!save_advisor_visibility(a->session_path,visible)){SetWindowTextW(a->status,L"No se pudo guardar la preferencia");return 0;}
            a->advisor_visible=visible;
            if(!visible)a->show_observations=false;
            layout(hwnd,*a);
            install_main_menu(hwnd,*a);
            refresh_view(hwnd);
            return 0;
        }
        if(id==spectrum_advisor_cmd&&lp==0){if(a->advisor_visible&&!a->dragging)show_spectrum_advice(hwnd,*a);return 0;}
        if(id==advisor_cmd&&lp==0){if(a->advisor_visible&&!a->dragging)show_audio_advice(hwnd,*a);return 0;}
        if(id==auto_device_profile_cmd&&lp==0){
            if(!a->background_services)return 0;
            const bool enable=!a->auto_device_profiles;
            if(enable&&studio_ui::message(hwnd,L"Perfiles automáticos por dispositivo",
                L"Al cambiar de salida o de modo se cargará el perfil guardado para esa combinación. La curva puede cambiar el volumen: baja el volumen físico antes de conectar otro equipo. Si no hay perfil válido, se conserva la curva actual. No se sobrescriben perfiles de dispositivo. La salida actual no cambia al activar esta opción.",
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
        if(!lp&&(id==autoeq_cmd||id==room_measure_cmd)){
            propose_correction(hwnd,*a,id==room_measure_cmd);return 0;
        }
        if(id==eq_check_cmd&&!lp){
            const auto details=eq_details(*a)+L"\n\nReproduce música con una sola salida activa y una curva estéreo estática. "
                L"Se comparan al menos 40 pares de espectros de entrada y salida, descontando el cambio global de volumen. "
                L"Una curva plana o una señal con pocas frecuencias no permiten confirmar el efecto.";
            studio_ui::message(hwnd,L"Verificar curva de Windows",details.c_str(),L"Entendido");return 0;
        }
        if(id==status_details_cmd&&lp==0){
            wchar_t status[1024]{},hint[256]{};
            GetWindowTextW(a->status,status,1024);GetWindowTextW(a->edit_hint,hint,256);
            std::wstring details=a->session.running()?output_label(*a):output_summary(*a,a->output_id);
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
            refresh_view(hwnd);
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
            refresh_view(hwnd);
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
            refresh_view(hwnd);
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
            refresh_view(hwnd);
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
                refresh_view(hwnd);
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
            if(result==studio_ui::NativeDraftResult::saved)offer_native_guard(hwnd,*a,m);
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
            if(a->solo){cancel_solo(*a);return 0;}
#ifdef LJEQ_NATIVE_PREFLIGHT
            const auto current=a->monitor.read();
            if(a->delta){notify_editor(hwnd,*a,L"Desactiva Delta para escuchar una banda",true);return 0;}
            const auto revision=preview_revision(*a,current);
            const auto& curve=a->model.draft();
            if(revision&&a->selected<curve.count&&curve.bands[a->selected].enabled&&
               a->native_route->solo(current.id,current.rate,current.channels,revision,a->selected)){
                a->solo=true;a->solo_slot=a->selected;a->solo_revision=revision;
                a->solo_deadline=GetTickCount64()+5000;
                EnableWindow(a->gain_slider,FALSE);sync_console_bank(*a);
                set_text_if_changed(a->solo_button,L"Volver");
                notify_editor(hwnd,*a,L"Solo solicitado · 5 s · Pulsa Volver para terminar");
                return 0;
            }
#endif
            notify_editor(hwnd,*a,L"Solo requiere EQ enlazado y acceso temporal al APO propio",true);return 0;
        }
        if(id==dynamic_id&&event==BN_CLICKED){
            if(a->dragging)return 0;
            auto candidate=a->dynamic;
            if(studio_ui::edit_dynamic(hwnd,candidate,a->model.draft(),a->live_rate,a->selected)){
                bool changed=false;for(unsigned i=0;i<candidate.size();++i)changed|=!ljeq::same_dynamic_band(candidate[i],a->dynamic[i]);
                if(changed){a->history.record(snapshot(*a));a->dynamic=candidate;a->active_preset=0;a->saved_name.clear();refresh(hwnd,*a);}
                SetWindowTextW(a->status,a->session.running()?L"EQ dinámica · Prueba PCM":
                    a->native_lab?L"EQ dinámica · Perfil de prueba nativo · Audición sin verificar":
                    L"EQ dinámica guardada · APO propio pendiente");
            }return 0;
        }
        if(id==domain_id&&event==BN_CLICKED){set_domain(hwnd,*a,(a->domain+1)%3);return 0;}
        if(id==channel_id&&event==BN_CLICKED){swap_channel(hwnd,*a);return 0;}
        if(id==phase_id&&event==BN_CLICKED){clear_spectrum_hold(hwnd,*a);a->show_phase=!a->show_phase;if(a->console_nav[3])InvalidateRect(a->console_nav[3],nullptr,FALSE);SetWindowTextW(a->phase,a->show_phase?L"Fase: Sí":L"Fase");InvalidateRect(a->phase,nullptr,FALSE);refresh_view(hwnd);return 0;}
        if(id==headroom_id&&event==BN_CLICKED){
            auto settings=a->model.draft();ljeq::Headroom result{};
            if(!ljeq::estimate_headroom(settings,a->live_rate,result)){
                SetWindowTextW(a->status,L"Activa el EQ para calcular Auto Preamp");return 0;
            }
            if(settings.preamp_db!=result.preamp_db){
                settings.preamp_db=result.preamp_db;
                if(!commit_band_edit(hwnd,*a,settings,true))return 0;
                a->system_dirty=true;submit_system_profile(*a);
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
                a->level_dirty=true;a->system_dirty=true;submit_system_profile(*a);
                update_history_buttons(*a);SetWindowTextW(a->status,L"Referencia A guardada | Edita el EQ y compara A/B");
                notify_editor(hwnd,*a,L"Referencia A guardada");return 0;
            }
            const auto apply=[&](const EditSnapshot& next){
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
                SetWindowTextW(a->status,id==undo_cmd?L"Cambio deshecho":id==redo_cmd?L"Cambio rehecho":
                    a->auto_gain?L"A/B alternado | Auto Gain":L"A/B alternado | Niveles originales, sin igualar volumen");
            }return 0;
        }
        if(!a->syncing_fields&&a->session_ready&&((id>=hz_id&&id<=slope_id)||id==preamp_id)){
            const auto field=reinterpret_cast<HWND>(lp);
            if(event==EN_SETFOCUS||event==EN_KILLFOCUS)refresh_view(hwnd);
            if(event==EN_CHANGE)edit_field(hwnd,*a,field);
            if(event==EN_KILLFOCUS){a->typing_group=nullptr;fields(*a);a->system_dirty=true;submit_system_profile(*a);}
            return 0;
        }
        if(id==kind_id&&event==CBN_SELCHANGE&&!a->syncing_fields){
            const auto kind=SendMessageW(a->kind,CB_GETCURSEL,0,0);
            auto settings=a->model.draft();
            if(kind>=0&&kind<=static_cast<LRESULT>(LJEQ_LAST_FILTER)&&settings.bands[a->selected].kind!=static_cast<uint32_t>(kind)){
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
            if(advanced(*a).has_locks()){
                set_combo_if_changed(a->preset,a->active_preset);
                notify_editor(hwnd,*a,L"Desbloquea las bandas antes de aplicar un preset",true);return 0;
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
                if(a->dragging||(a->monitor.running()&&a->output_channels!=2)||
                    !ljeq::vocal_preset(a->model.draft(),a->live_rate,a->selected,mode,p,intensity)){
                    set_combo_if_changed(a->preset,a->active_preset);SetWindowTextW(a->status,L"Perfil vocal natural no disponible en esta ruta · EQ sin cambios");return 0;
                }
                const auto before=snapshot(*a);
                const auto next=profile_snapshot(p);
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
                if(!ljeq::vocal_preset(a->model.draft(),a->live_rate,a->selected,mode,p)){
                    set_combo_if_changed(a->preset,a->active_preset);SetWindowTextW(a->status,L"Perfil vocal no disponible en esta ruta");return 0;
                }
                const auto next=profile_snapshot(p);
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
                message+=a->monitor.running()?L" | Salida de Windows":a->session.running()?L" | Prueba de señal":L" | Sin audio";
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
            audio_diagnostic(hwnd,*a);
        }
        else if((id==save_id||id==load_id)&&event==BN_CLICKED)profile_file(hwnd,*a,id==save_id);
        else if((id==device_save_cmd||id==device_load_cmd)&&lp==0)device_profile_command(hwnd,*a,id==device_save_cmd);
        else if(id==count_id&&event==CBN_SELCHANGE){
            const auto index=SendMessageW(a->count,CB_GETCURSEL,0,0);
            const auto before=snapshot(*a);
            if(index>=0&&index<static_cast<LRESULT>(band_choices.size())){
                const auto count=band_choices[static_cast<unsigned>(index)];
                if(count==before.settings.count)return 0;
                if(arrange_bands(hwnd,*a,count)){
                    const auto message=std::to_wstring(count)+L" bandas activas | Deshacer en Herramientas";
                    SetWindowTextW(a->status,message.c_str());return 0;
                }
            }
            sync_band_count(a->count,before.settings.count);
        }else if(id==flat_id&&event==BN_CLICKED){
            if(advanced(*a).has_locks()){notify_editor(hwnd,*a,L"Desbloquea las bandas antes de aplanar el EQ",true);return 0;}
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
            ljeq::flatten_static_eq(settings);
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
    studio_ui::fonts::register_gdi(); // before any dialog or native control asks for them
    // The palette must be chosen before the window creates its brushes.
    studio_ui::set_theme(load_theme(session_path));
    const ljeq::DpiGeometry initial_dpi{GetDpiForSystem()};RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    const int ww=work.right-work.left,wh=work.bottom-work.top;
    const int width=ww>0?std::min(initial_dpi.px(1440),ww):initial_dpi.px(1440),height=wh>0?std::min(initial_dpi.px(900),wh):initial_dpi.px(900);
    // Keep the 128 undo/redo snapshots, meters and curve caches off the
    // Windows message stack. Nested paint and dialog callbacks need it too.
    auto storage=std::unique_ptr<App>(new(std::nothrow) App{});
    if(!storage)return 1;
    auto& app=*storage;
    app.native_lab=native_lab&&background_services;
    app.minimized=login_start;
    app.startup_deadline=0;
    app.monitor.set_analysis_enabled(!login_start);
    app.session_path=session_path;app.background_services=background_services;app.shortcuts=load_shortcuts(session_path);app.preferences=load_preferences(session_path);
    // Both routes use the same validated device and listening-mode identity.
    app.auto_device_profiles=background_services&&studio_ui::automatic_device_preference(session_path);
    app.uniform_bands=load_uniform_bands(session_path);app.hifi_workspace.set_uniform_bands(app.uniform_bands);
    app.workspace_view=load_workspace_view(session_path);
    app.advisor_visible=load_advisor_visibility(session_path);
    WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.style=CS_DBLCLKS;wc.lpfnWndProc=proc;wc.hInstance=instance;wc.lpszClassName=L"LJEQEditorPreview";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hIcon=reinterpret_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(IDI_STUDIO_LOGO),IMAGE_ICON,64,64,LR_SHARED));
    wc.hIconSm=reinterpret_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(IDI_STUDIO_LOGO),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
    if(!RegisterClassExW(&wc))return 1;
    HWND hwnd=CreateWindowExW(WS_EX_CONTROLPARENT,wc.lpszClassName,L"LJ-EQ Studio",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,width,height,nullptr,nullptr,instance,&app);
    if(!hwnd)return 2;
    apply_window_colors(hwnd);
    if(auto menu=GetSystemMenu(hwnd,FALSE)){AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,0x1f30,L"Deshacer cambio");AppendMenuW(menu,MF_STRING,0x1f40,L"Rehacer cambio");AppendMenuW(menu,MF_STRING,0x1f50,L"Guardar referencia A");AppendMenuW(menu,MF_STRING,0x1f60,L"Comparar A/B");AppendMenuW(menu,MF_SEPARATOR,0,nullptr);AppendMenuW(menu,MF_STRING,0x1f20,L"Configurar audio Windows / TIDAL...");AppendMenuW(menu,MF_STRING,0x1f10,L"Buscar actualizaciones...");}
    install_main_menu(hwnd,app);
    layout(hwnd,app);
    studio_ui::install_studio_chrome(hwnd);
    ShowWindow(hwnd,login_start?SW_SHOWMINNOACTIVE:show);if(!login_start)UpdateWindow(hwnd);MSG msg{};BOOL result;
    while((result=GetMessageW(&msg,nullptr,0,0))>0){
        const bool main_message=msg.hwnd==hwnd||IsChild(hwnd,msg.hwnd);
        if(!main_message){if(!app.hifi_workspace.dialog_message(msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}continue;}
        if(msg.message==WM_KEYDOWN&&(msg.wParam==VK_F11||msg.wParam==VK_F8||msg.wParam==VK_F9)&&!(GetKeyState(VK_CONTROL)&0x8000)){
            if(!(msg.lParam&(1LL<<30)))SendMessageW(hwnd,WM_COMMAND,msg.wParam==VK_F9?sidebar_cmd:msg.wParam==VK_F8?inspector_cmd:curve_only_cmd,0);
            continue;
        }
        if(msg.message==WM_KEYDOWN&&GetFocus()==hwnd&&!(GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)&&graph_key(hwnd,app,msg.wParam))continue;
        if(msg.message==WM_KEYDOWN&&!(GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)&&
           (msg.hwnd==hwnd||IsChild(hwnd,msg.hwnd))&&design_key(hwnd,app,msg))continue;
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
                if(msg.wParam=='E'){SendMessageW(hwnd,WM_COMMAND,export_cmd,0);continue;}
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
            L"Al terminar la prueba, Studio podrá retomar Equalizer APO si ya está vinculado y la salida es compatible. "
            L"No se instalarán controladores. Usa volumen bajo. "
            L"Antes de cerrar, activa Audio → Bypass de efectos y comprueba que se guardó.",
            L"Probar",L"Cancelar",true)!=IDYES)return 0;
#else
        return 6;
#endif
    }
    // Only the explicit Settings command may change the Windows Run value.
    return studio_ui::run_editor(instance,show,session_path,true,native_lab,login_start);
}
