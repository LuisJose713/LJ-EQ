#pragma once
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace studio_ui {
// Selectable themes, taken from the two approved designs. Aurora is the
// default. The values of aurora and consola are kept from earlier versions
// because they are stored in the user's preferences.
enum class Theme:unsigned{aurora=0,consola=1,porcelana=2,ultravioleta=3};

// A color of the design with its own opacity (0..1).
struct Rgba {
    float r=0,g=0,b=0,a=1;
    constexpr Rgba alpha(float next)const noexcept{return {r,g,b,next};}
    constexpr Rgba fade(float k)const noexcept{return {r,g,b,a*k};}
};
constexpr Rgba hex(unsigned rgb,float a=1.f)noexcept{
    return {float((rgb>>16)&255)/255.f,float((rgb>>8)&255)/255.f,float(rgb&255)/255.f,a};
}
constexpr Rgba lerp(const Rgba& x,const Rgba& y,float t)noexcept{
    return {x.r+(y.r-x.r)*t,x.g+(y.g-x.g)*t,x.b+(y.b-x.b)*t,x.a+(y.a-x.a)*t};
}
// Source-over of a translucent color on an opaque one.
constexpr Rgba over(const Rgba& top,const Rgba& base)noexcept{
    return {base.r+(top.r-base.r)*top.a,base.g+(top.g-base.g)*top.a,base.b+(top.b-base.b)*top.a,1.f};
}
inline COLORREF colorref(const Rgba& c)noexcept{
    const auto v=[](float f){return static_cast<int>(std::lround(std::clamp(f,0.f,1.f)*255.f));};
    return RGB(v(c.r),v(c.g),v(c.b));
}

// The design tokens (CSS variables of the approved files).
struct DesignTheme {
    Rgba bg0,bg1,bg2;           // radial background
    float bg_x,bg_y;            // centre of the radial background
    Rgba panel_top,panel_bottom,aside_top,aside_bottom,pop,well,well2;
    Rgba text,mut,menu_mut,off,ink,shadow;
    float shadow_alpha;
    Rgba acc,acc_hi,on_acc,on_text,c1,c2,c3,spec,spec_line,warm,phase,good,bad,warn;
    Rgba line;                  // response curve when it is not a gradient
    bool solid_curve;           // consola draws one gold curve
    bool light;
    std::array<Rgba,5> heat;    // waterfall ramp
};

inline constexpr DesignTheme design_aurora{
    hex(0x10262f),hex(0x09151c),hex(0x050b0f),.40f,.20f,
    hex(0x162a34,.94f),hex(0x09151c,.96f),hex(0x162a34,.94f),hex(0x09151c,.96f),
    hex(0x11242d),hex(0x000000,.34f),hex(0x04090c),
    hex(0xe6f3f4),hex(0x92abb4),hex(0x92abb4),hex(0x4d646d),hex(0xffffff),hex(0x000000),.55f,
    hex(0x46e0c4),hex(0xc9fff2),hex(0x03201a),hex(0x061318),hex(0x9d87ff),hex(0x3fd0ff),hex(0x57f0b0),
    hex(0x2b7d9b),hex(0x7cc3da),hex(0xff8f70),hex(0xe59be8),hex(0x62e6a8),hex(0xff7b7b),hex(0xf6c567),
    hex(0x46e0c4),false,false,
    {hex(0x04090c),hex(0x283278),hex(0x2896c8),hex(0x57f0b0),hex(0xebfff5)}};

inline constexpr DesignTheme design_porcelana{
    hex(0xffffff),hex(0xeef1f5),hex(0xe2e6ed),.40f,.20f,
    hex(0xffffff),hex(0xf3f5f9),hex(0xffffff),hex(0xf3f5f9),
    hex(0xffffff),hex(0xe9ecf2),hex(0xdde1e9),
    hex(0x141a27),hex(0x4f5a72),hex(0x4f5a72),hex(0xa3acbd),hex(0x18223e),hex(0x1e2a48),.18f,
    hex(0x1f57e7),hex(0x0c2f8f),hex(0xffffff),hex(0xffffff),hex(0x6a3fd6),hex(0x1f57e7),hex(0x047a6a),
    hex(0x6f8fd0),hex(0x48609b),hex(0xc2410c),hex(0xa21caf),hex(0x067647),hex(0xc11f2a),hex(0x96610a),
    hex(0x1f57e7),false,true,
    {hex(0xffffff),hex(0xd6e0f6),hex(0x7896e2),hex(0x1f57e7),hex(0x0c1850)}};

inline constexpr DesignTheme design_ultravioleta{
    hex(0x22183f),hex(0x140f29),hex(0x0a0716),.40f,.20f,
    hex(0x281d48,.94f),hex(0x120d24,.96f),hex(0x281d48,.94f),hex(0x120d24,.96f),
    hex(0x1f1739),hex(0x000000,.34f),hex(0x08050f),
    hex(0xf0ecfb),hex(0xaaa0c8),hex(0xaaa0c8),hex(0x5f5580),hex(0xffffff),hex(0x000000),.60f,
    hex(0xb79cff),hex(0xece3ff),hex(0x180d38),hex(0x140f29),hex(0xff6fae),hex(0xb79cff),hex(0x55d6ff),
    hex(0x6a4bb8),hex(0xa995e6),hex(0xff9d6c),hex(0xffd166),hex(0x6ee7b7),hex(0xff7b8a),hex(0xf6c567),
    hex(0xb79cff),false,false,
    {hex(0x08050f),hex(0x462378),hex(0xaa5ac8),hex(0xff6fae),hex(0xffecf5)}};

// Consola de precisión: dark navy with warm gold.
inline constexpr DesignTheme design_consola{
    hex(0x141a28),hex(0x0b0e15),hex(0x07090d),.46f,.30f,
    hex(0x222836,.92f),hex(0x11151e,.94f),hex(0x222836,.90f),hex(0x0f131b,.94f),
    hex(0x191e29),hex(0x000000,.35f),hex(0x07090d),
    hex(0xedeae3),hex(0x9aa3b2),hex(0xaab2c0),hex(0x565d6b),hex(0xffffff),hex(0x000000),.50f,
    hex(0xe9c583),hex(0xfbe8c0),hex(0x17120a),hex(0x17120a),hex(0xe9c583),hex(0xe9c583),hex(0xe9c583),
    hex(0x5d7fc4),hex(0x8fabe0),hex(0xff9e7d),hex(0xc79bf2),hex(0x7fe0b0),hex(0xff6b6b),hex(0xf0c36a),
    hex(0xfbe8c0),true,false,
    {hex(0x07090d),hex(0x1d2848),hex(0x3d5f9c),hex(0x8fabe0),hex(0xfbe8c0)}};

constexpr const DesignTheme& design_of(Theme t)noexcept{
    return t==Theme::consola?design_consola:t==Theme::porcelana?design_porcelana:
        t==Theme::ultravioleta?design_ultravioleta:design_aurora;
}

// Flat GDI colors used by the dialogs, the profile windows and the mixer.
// They are the design tokens composed on the background of each theme.
struct ThemeColors{
    struct Palette{
        COLORREF canvas,panel,inset,rail,raised,rule,outline,steel,ink,muted,disabled,
            primary,strong,pressed,active,hover,selection,selected,pressed_surface,
            warning,overload,level,on_primary;
    } palette;
    struct Scope{
        COLORREF canvas,inset,panel,raised,rule,outline,steel,muted,ink,disabled,active,hover,
            signal,selection,spectrum,reference,phase,warning,overload,level;
    } scope;
    struct Art{
        COLORREF curve_low,curve_mid,curve_high,spectrum_fill,spectrum_line,needle;
        COLORREF waterfall0,waterfall1,waterfall2,waterfall3,waterfall4;
    } art;
};

inline ThemeColors colors_of(const DesignTheme& d)noexcept{
    const Rgba canvas=d.bg1,panel=over(d.panel_top,d.bg1);
    const auto ink=[&](float a){return colorref(over(d.ink.alpha(a),panel));};
    const auto soft=[&](float a){return colorref(over(d.acc.alpha(a),panel));};
    const COLORREF field=colorref(over(d.well,panel));
    ThemeColors t{};
    t.palette={colorref(canvas),colorref(panel),field,colorref(canvas),colorref(d.pop),ink(.08f),ink(.14f),
        ink(.30f),colorref(d.text),colorref(d.mut),colorref(d.off),colorref(d.acc),colorref(d.acc_hi),
        colorref(lerp(d.acc,d.bg2,.22f)),soft(.16f),ink(.06f),colorref(d.acc),soft(.24f),soft(.20f),
        colorref(d.warn),colorref(d.bad),colorref(d.good),colorref(d.on_acc)};
    t.scope={colorref(canvas),field,colorref(panel),colorref(d.pop),ink(.07f),ink(.12f),ink(.24f),
        colorref(d.mut),colorref(d.text),colorref(d.off),soft(.16f),ink(.06f),colorref(d.acc),colorref(d.acc_hi),
        colorref(d.spec_line),colorref(d.warm),colorref(d.phase),colorref(d.warn),colorref(d.bad),colorref(d.good)};
    const Rgba low=d.solid_curve?d.line:d.c1,mid=d.solid_curve?d.line:d.c2,high=d.solid_curve?d.line:d.c3;
    t.art={colorref(low),colorref(mid),colorref(high),colorref(d.spec),colorref(d.spec_line),colorref(d.acc_hi),
        colorref(d.heat[0]),colorref(d.heat[1]),colorref(d.heat[2]),colorref(d.heat[3]),colorref(d.heat[4])};
    return t;
}

inline Theme current_theme=Theme::aurora;
inline ThemeColors theme_colors=colors_of(design_aurora);
inline DesignTheme design=design_aurora;
// Bumped on every change so cached brushes and bitmaps can be rebuilt.
inline unsigned theme_revision=1;

inline void set_theme(Theme next) noexcept {
    current_theme=static_cast<unsigned>(next)<=3u?next:Theme::aurora;
    design=design_of(current_theme);
    theme_colors=colors_of(design);
    ++theme_revision;
}

namespace palette {
#define LJEQ_COLOR(name) inline COLORREF& name=theme_colors.palette.name
LJEQ_COLOR(canvas);LJEQ_COLOR(panel);LJEQ_COLOR(inset);LJEQ_COLOR(rail);LJEQ_COLOR(raised);LJEQ_COLOR(rule);
LJEQ_COLOR(outline);LJEQ_COLOR(steel);LJEQ_COLOR(ink);LJEQ_COLOR(muted);LJEQ_COLOR(disabled);LJEQ_COLOR(primary);
LJEQ_COLOR(strong);LJEQ_COLOR(pressed);LJEQ_COLOR(active);LJEQ_COLOR(hover);LJEQ_COLOR(selection);
LJEQ_COLOR(selected);LJEQ_COLOR(pressed_surface);LJEQ_COLOR(warning);LJEQ_COLOR(overload);LJEQ_COLOR(level);
LJEQ_COLOR(on_primary);
#undef LJEQ_COLOR
}
namespace scope {
#define LJEQ_COLOR(name) inline COLORREF& name=theme_colors.scope.name
LJEQ_COLOR(canvas);LJEQ_COLOR(inset);LJEQ_COLOR(panel);LJEQ_COLOR(raised);LJEQ_COLOR(rule);LJEQ_COLOR(outline);
LJEQ_COLOR(steel);LJEQ_COLOR(muted);LJEQ_COLOR(ink);LJEQ_COLOR(disabled);LJEQ_COLOR(active);LJEQ_COLOR(hover);
LJEQ_COLOR(signal);LJEQ_COLOR(selection);LJEQ_COLOR(spectrum);LJEQ_COLOR(reference);LJEQ_COLOR(phase);
LJEQ_COLOR(warning);LJEQ_COLOR(overload);LJEQ_COLOR(level);
#undef LJEQ_COLOR
}

inline COLORREF blend(COLORREF a,COLORREF b,double t) noexcept {
    t=std::clamp(t,0.,1.);
    const auto mix=[&](int x,int y){return static_cast<int>(std::lround(x+(y-x)*t));};
    return RGB(mix(GetRValue(a),GetRValue(b)),mix(GetGValue(a),GetGValue(b)),mix(GetBValue(a),GetBValue(b)));
}
// Position on the logarithmic axis selects the color along the response.
inline COLORREF frequency_color(double hz) noexcept {
    const auto& art=theme_colors.art;
    const double t=std::clamp(std::log10(std::max(hz,20.)/20.)/3.,0.,1.);
    return t<.5?blend(art.curve_low,art.curve_mid,t*2.):blend(art.curve_mid,art.curve_high,t*2.-1.);
}
// Same position in the design colors (opaque).
inline Rgba design_frequency_color(double hz) noexcept {
    if(design.solid_curve)return design.acc;
    const float t=static_cast<float>(std::clamp(std::log10(std::max(hz,20.)/20.)/3.,0.,1.));
    return t<.5f?lerp(design.c1,design.c2,t*2.f):lerp(design.c2,design.c3,t*2.f-1.f);
}
}
