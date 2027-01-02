#pragma once
#include <algorithm>
#include <cmath>

// Geometry of the two approved designs, in design units. The reference canvas
// is 1440 x 900. The window is painted with one uniform scale, so the canvas
// is always at least that large: the spare width or height goes to the graph.
namespace ljeq::design {
struct Rect {
    double x=0,y=0,w=0,h=0;
    constexpr bool empty()const noexcept{return w<=0||h<=0;}
    constexpr double right()const noexcept{return x+w;}
    constexpr double bottom()const noexcept{return y+h;}
    constexpr double cx()const noexcept{return x+w/2;}
    constexpr double cy()const noexcept{return y+h/2;}
    constexpr bool contains(double px,double py)const noexcept{return !empty()&&px>=x&&px<x+w&&py>=y&&py<y+h;}
    constexpr Rect inset(double d)const noexcept{return {x+d,y+d,w-2*d,h-2*d};}
    constexpr Rect offset(double dx,double dy)const noexcept{return {x+dx,y+dy,w,h};}
    constexpr bool intersects(const Rect& o)const noexcept{
        return !empty()&&!o.empty()&&x<o.right()&&o.x<right()&&y<o.bottom()&&o.y<bottom();
    }
};
// Very narrow graphs keep the original hit targets, even when the painted
// markers must be smaller to leave their neighbours visible.
constexpr double marker_radius(double width,unsigned count)noexcept{
    const double step=width/std::max(1u,count);
    return std::clamp(step*.42,4.5,11.);
}
inline constexpr double base_width=1440,base_height=900;
// One factor for the whole interface: it fits the design in the client area.
inline double scale_for(double client_width,double client_height) noexcept {
    if(client_width<=0||client_height<=0)return 1.;
    return std::max(.25,std::min(client_width/base_width,client_height/base_height));
}
struct Layout {
    double W=base_width,H=base_height;
    bool sidebar=true,band_panel=true,meters=true,waterfall=true,graphic=false;
    // Small windows keep only the equalizer panel (compact); curve_only is the
    // compact view that shows nothing but the response.
    bool compact=false,curve_only=false;
    // Widths of the toolbar captions that change at run time.
    double target_w=113.8,smooth_w=112.8,capture_w=118,observations_w=130.3;

    static constexpr unsigned menu_count=6,nav_count=5;
    bool advisor=true;
    constexpr bool bare()const noexcept{return compact||curve_only;}
    constexpr double extra()const noexcept{return W-base_width;}
    // ---- Header -----------------------------------------------------------
    constexpr Rect header()const noexcept{return {0,0,W,61};}
    constexpr Rect logo()const noexcept{return bare()?Rect{}:Rect{16,16,28,28};}
    constexpr Rect brand()const noexcept{return bare()?Rect{}:Rect{54,15,60,30};}
    constexpr Rect menu(unsigned i)const noexcept{
        if(bare()||i>=menu_count)return {};
        constexpr double x[menu_count]={128.8,194.1,258.4,300.3,356,455},w[menu_count]={55.3,54.3,31.9,45.8,89,48.3};
        return {x[i],16,w[i],28};
    }
    constexpr Rect listening_picker()const noexcept{
        return bare()?Rect{}:Rect{513.9+std::max(0.,extra()-36.)/2,12,95,36};
    }
    constexpr Rect preset_pill()const noexcept{
        return bare()?Rect{}:Rect{listening_picker().right()+8,11,210+std::min(36.,extra()),38};
    }
    constexpr Rect undo()const noexcept{
        if(compact&&!curve_only)return {W-80,8,34,34};
        const auto p=preset_pill();return p.empty()?Rect{}:Rect{p.x+1,13,34,34};
    }
    constexpr Rect preset_name()const noexcept{const auto p=preset_pill();return p.empty()?Rect{}:Rect{p.x+35,13,p.w-70,34};}
    constexpr Rect redo()const noexcept{
        if(compact&&!curve_only)return {W-44,8,34,34};
        const auto p=preset_pill();return p.empty()?Rect{}:Rect{p.right()-35,13,34,34};
    }
    constexpr Rect header_right(double x,double w,double y=12,double h=36)const noexcept{
        return bare()?Rect{}:Rect{x+extra(),y,w,h};
    }
    constexpr Rect ab_group()const noexcept{return header_right(836.9,119.2);}
    // 0 slot A, 1 slot B, 2 copy the current curve to the other slot.
    constexpr Rect ab(unsigned i)const noexcept{
        constexpr double x[3]={840.9,872.9,904.9},w[3]={32,32,47.2};
        return i<3?header_right(x[i],w[i],16,28):Rect{};
    }
    constexpr Rect matched()const noexcept{return header_right(966.1,121);}
    constexpr Rect delta()const noexcept{return header_right(1097.1,65.4);}
    constexpr Rect test()const noexcept{return header_right(1172.5,136.3);}
    constexpr Rect power()const noexcept{return header_right(1318.8,105.3);}
    // ---- Dock ---------------------------------------------------------------
    constexpr bool dock_visible()const noexcept{return sidebar&&!bare();}
    constexpr unsigned visible_nav_count()const noexcept{return advisor?nav_count:nav_count-1;}
    constexpr Rect dock()const noexcept{
        return dock_visible()?Rect{12,76,56,10+46.*visible_nav_count()}:Rect{};
    }
    constexpr Rect nav(unsigned i)const noexcept{
        return dock_visible()&&i<visible_nav_count()?Rect{19,83+46.*i,42,42}:Rect{};
    }
    // ---- Columns --------------------------------------------------------------
    constexpr double left()const noexcept{return dock_visible()?80:12;}
    constexpr double right()const noexcept{return bare()?W-12:W-196;}
    // ---- Toolbar ----------------------------------------------------------
    constexpr Rect view_group()const noexcept{return curve_only?Rect{}:compact?Rect{12,10,123.8,30}:Rect{left(),72,123.8,30};}
    constexpr Rect compact_status()const noexcept{
        if(!compact||curve_only)return {};
        const double x=view_group().right()+5;
        return {x,10,undo().x-x-5,30};
    }
    constexpr Rect view(unsigned i)const noexcept{
        const auto g=view_group();
        if(g.empty()||i>1)return {};
        return i==0?Rect{g.x+2,g.y+2,57.7,26}:Rect{g.x+59.7,g.y+2,62.1,26};
    }
    constexpr double toggle_width(unsigned i)const noexcept{
        constexpr double w[4]={89.2,127.7,56.8,79.6};
        return w[i];
    }
    // 0 analyzer, 1 curve per band, 2 phase, 3 waterfall.
    constexpr Rect toggle(unsigned i)const noexcept{
        if(bare()||i>3||(i==3&&!waterfall_available))return {};
        double x=left()+129.8;
        for(unsigned k=0;k<i;++k)x+=toggle_width(k)+6;
        return {x,73,toggle_width(i),28};
    }
    bool waterfall_available=true;
    // 0 target curve, 1 smoothing, 2 capture spectrum.
    constexpr Rect tool_text(unsigned i)const noexcept{
        if(bare()||i>2)return {};
        const unsigned last=waterfall_available?3:2;
        const auto t=toggle(last);
        double x=t.right()+6;
        const double w[3]={target_w,smooth_w,capture_w};
        for(unsigned k=0;k<i;++k)x+=w[k]+6;
        const double limit=advisor?observations().x:range_group().x;
        return x+w[i]<=limit-4?Rect{x,73,w[i],28}:Rect{};
    }
    constexpr Rect range_group()const noexcept{return bare()?Rect{}:Rect{right()-148.2,72,148.2,30};}
    constexpr Rect range(unsigned i)const noexcept{
        const auto g=range_group();
        if(g.empty()||i>3)return {};
        return {g.x+2+(i?36.2+36.*(i-1):0.),74,i?36.:36.2,26};
    }
    constexpr Rect observations()const noexcept{
        return bare()||!advisor?Rect{}:Rect{range_group().x-6-observations_w,73,observations_w,28};
    }
    // ---- Graph column -------------------------------------------------------
    constexpr double panel_shift()const noexcept{return band_panel?0.:188.;}
    constexpr bool waterfall_visible()const noexcept{return waterfall&&waterfall_available&&!graphic&&!bare();}
    constexpr Rect graph()const noexcept{
        if(curve_only)return {12,12,W-24,H-24};
        if(graphic)return {};
        if(compact)return {12,60,W-24,H-72};
        const double bottom=waterfall_visible()?H-360+panel_shift():H-264+panel_shift();
        return {left(),108,right()-left(),bottom-108};
    }
    constexpr Rect fall()const noexcept{
        return waterfall_visible()?Rect{left(),H-352+panel_shift(),right()-left(),88}:Rect{};
    }
    constexpr Rect strip()const noexcept{
        if(compact)return graphic&&!curve_only?Rect{12,H-62,W-24,50}:Rect{};
        return curve_only?Rect{}:Rect{left(),H-256+panel_shift(),right()-left(),54};
    }
    // A narrow bank needs two rows to keep every thumb and selector usable.
    constexpr bool split_bank(unsigned count)const noexcept{
        return compact&&graphic&&!curve_only&&W-20<34.*count;
    }
    constexpr Rect compact_cell(unsigned i,unsigned count)const noexcept{
        if(i>=count||!split_bank(count))return {};
        const unsigned columns=(count+1)/2;
        const double step=(W-20)/columns,height=(H-68)/2;
        return {12+(i%columns)*step,48+(i/columns)*(height+8),step-4,height};
    }
    constexpr Rect chip(unsigned i,unsigned count)const noexcept{
        if(split_bank(count)){
            const auto c=compact_cell(i,count);
            return c.empty()?Rect{}:Rect{c.x,c.bottom()-24,c.w,24};
        }
        const auto s=strip();
        if(s.empty()||i>=count||!count)return {};
        const double w=(s.w-4.*(count-1))/count;
        return {s.x+i*(w+4),s.y,w,s.h};
    }
    constexpr Rect fader_area(unsigned count=0)const noexcept{
        if(!graphic||curve_only)return {};
        if(split_bank(count))return {12,48,W-24,H-88};
        if(compact)return {12,48,W-24,H-116};
        return {left(),112,right()-left(),H-376+panel_shift()};
    }
    constexpr Rect fader_column(unsigned i,unsigned count)const noexcept{
        if(split_bank(count)){
            const auto c=compact_cell(i,count);
            return c.empty()?Rect{}:Rect{c.x,c.y,c.w,c.h-28};
        }
        const auto a=fader_area();
        if(a.empty()||i>=count||!count)return {};
        const double w=(a.w-4.*(count-1))/count;
        return {a.x+i*(w+4),a.y,w,a.h};
    }
    constexpr Rect fader(unsigned i,unsigned count)const noexcept{
        const auto c=fader_column(i,count);
        if(c.empty())return {};
        const double w=std::min(28.,c.w);
        if(split_bank(count)){
            const double top=c.h>=92&&c.w>=30?24.:6.;
            return {c.cx()-w/2,c.y+top,w,c.h-top-6};
        }
        return {c.cx()-w/2,c.y+34,w,c.h-68};
    }
    // ---- Band editor ----------------------------------------------------------
    constexpr bool editor_visible()const noexcept{return band_panel&&!bare();}
    constexpr Rect editor()const noexcept{return editor_visible()?Rect{12,H-194,W-208,182}:Rect{};}
    constexpr Rect in_editor(double dx,double dy,double w,double h)const noexcept{
        const auto e=editor();return e.empty()?Rect{}:Rect{e.x+dx,e.y+dy,w,h};
    }
    constexpr Rect prev_band()const noexcept{return in_editor(19,25,28,28);}
    constexpr Rect next_band()const noexcept{return in_editor(161,25,28,28);}
    constexpr Rect band_number()const noexcept{return in_editor(55,9,98,60);}
    constexpr Rect band_zone()const noexcept{return in_editor(19,80,170,19.5);}
    constexpr Rect band_note()const noexcept{return in_editor(19,99.5,170,16.5);}
    constexpr Rect band_enable()const noexcept{return in_editor(19,135,82,30);}
    constexpr Rect band_solo()const noexcept{return in_editor(107,135,82,30);}
    constexpr Rect divider(unsigned i)const noexcept{
        const auto e=editor();
        if(e.empty()||i>2)return {};
        const double x=i==0?207:i==1?426:e.w-234;
        return {e.x+x,e.y+19,1,144};
    }
    constexpr Rect filter_title()const noexcept{return in_editor(224,17,186,15);}
    // Bell, low shelf, high shelf, high pass, low pass, notch.
    constexpr Rect filter(unsigned i)const noexcept{
        return i<6?in_editor(224+64.*(i%3),42.5+52.*(i/3),58,46):Rect{};
    }
    constexpr Rect filter_info()const noexcept{return in_editor(224,151,186,14);}
    constexpr double knob_center(unsigned i)const noexcept{
        const auto e=editor();
        const double from=e.x+427,to=e.right()-234;
        const double step=(to-from-348)/4+116;
        return (from+to)/2+(double(i)-1)*step;
    }
    constexpr Rect knob_label(unsigned i)const noexcept{
        const auto e=editor();return e.empty()||i>2?Rect{}:Rect{knob_center(i)-58,e.y+15.5,116,15};
    }
    constexpr Rect knob(unsigned i)const noexcept{
        const auto e=editor();return e.empty()||i>2?Rect{}:Rect{knob_center(i)-56,e.y+32.5,112,104};
    }
    constexpr Rect value_box(unsigned i)const noexcept{
        const auto e=editor();return e.empty()||i>2?Rect{}:Rect{knob_center(i)-52,e.y+138.5,104,28};
    }
    constexpr double channel_left()const noexcept{return editor().right()-217;}
    constexpr Rect channel_title()const noexcept{const auto e=editor();return e.empty()?Rect{}:Rect{channel_left(),e.y+17,200,15};}
    constexpr Rect channel(unsigned i)const noexcept{
        const auto e=editor();return e.empty()||i>4?Rect{}:Rect{channel_left()+40.8*i,e.y+44.3,36.8,32};
    }
    constexpr Rect dynamic_button()const noexcept{const auto e=editor();return e.empty()?Rect{}:Rect{channel_left(),e.y+88.7,200,32};}
    constexpr Rect latency()const noexcept{const auto e=editor();return e.empty()?Rect{}:Rect{channel_left(),e.y+133,200,32};}
    // ---- Output column ------------------------------------------------------
    constexpr Rect output()const noexcept{return bare()?Rect{}:Rect{W-184,72,172,H-84};}
    constexpr Rect in_output(double dx,double y,double w,double h)const noexcept{
        const auto o=output();return o.empty()?Rect{}:Rect{o.x+dx,y,w,h};
    }
    constexpr Rect output_title()const noexcept{return in_output(13,90.5,60,15);}
    constexpr Rect clip()const noexcept{return in_output(116.9,87,42.1,22);}
    // Meter column i: 0 input, 1 left, 2 right.
    constexpr Rect meter_hold(unsigned i)const noexcept{
        constexpr double x[3]={46.5,89.5,126.5};
        return meters&&i<3?in_output(x[i],118,32,16):Rect{};
    }
    constexpr Rect meter_bar(unsigned i)const noexcept{
        constexpr double x[3]={56,99,136};
        return meters&&i<3?in_output(x[i],140,13,H-466.2):Rect{};
    }
    constexpr Rect meter_name(unsigned i)const noexcept{
        constexpr double x[3]={46.5,89.5,126.5};
        return meters&&i<3?in_output(x[i],H-321.2,32,15):Rect{};
    }
    constexpr Rect meter_scale()const noexcept{return meters?in_output(10,141,27.5,H-468.2):Rect{};}
    constexpr Rect stats()const noexcept{return in_output(13,H-297.2,146,94);}
    constexpr Rect preamp_title()const noexcept{return in_output(13,H-188.7,80,15);}
    constexpr Rect auto_preamp()const noexcept{return in_output(110.6,H-193.2,48.4,24);}
    constexpr Rect preamp_box()const noexcept{return in_output(13,H-159.2,146,34);}
    constexpr Rect preamp_slider()const noexcept{return in_output(13,H-115.2,146,16);}
    constexpr Rect margin_readout()const noexcept{return in_output(13,H-89.2,146,17);}
    constexpr Rect device()const noexcept{return in_output(13,H-62.2,146,36);}
    constexpr unsigned chip_at(double x,double y,unsigned count)const noexcept{
        const auto s=strip();
        if(!split_bank(count)&&!s.contains(x,y))return count;
        for(unsigned i=0;i<count;++i)if(chip(i,count).contains(x,y))return i;
        return count;
    }
};
}
