#pragma once
#include <ljeq/api.h>
#include <algorithm>
namespace ljeq {
struct ConsoleRect {int x,y,w,h;};
inline constexpr int studio_margin=0,studio_panel_gap=1,studio_workspace_top=68,studio_header_inset=10,studio_footer_height=100;

// All control geometry is in DIPs. Both views share the same band selection,
// parametric model and channel strip. Switching views only changes geometry.
struct ConsoleLayout {
    int width,height;
    bool show_meters=true,graphic=false;
    int hidden_menu_height=0;
    bool sidebar=true,band_panel=true;
    static constexpr int min_width=900,min_height=610;
    constexpr bool enabled()const noexcept{return width>=min_width&&height-hidden_menu_height>=min_height;}
    constexpr bool bank_visible()const noexcept{return enabled()||graphic;}
    // The tool column expands only when the analyzer has room. Switching
    // the labels to the right of the icons does not move the toggle.
    constexpr int rail()const noexcept{return sidebar?std::clamp(78+(width-1116)/2,78,166):0;}
    static constexpr int inline_tools=120;
    constexpr bool expanded_rail()const noexcept{return rail()-12>=inline_tools;}
    constexpr ConsoleRect sidebar_toggle()const noexcept{
        return enabled()?ConsoleRect{19,16,40,36}:ConsoleRect{};
    }
    constexpr ConsoleRect inspector_toggle()const noexcept{
        return enabled()?ConsoleRect{width-52,16,40,36}:ConsoleRect{};
    }
    constexpr bool inspector_visible()const noexcept{return enabled()&&band_panel;}
    constexpr int header_origin()const noexcept{return sidebar?rail():sidebar_toggle().x+sidebar_toggle().w;}
    static constexpr unsigned navigation_count=10;
    constexpr int navigation_pitch()const noexcept{return expanded_rail()?std::min(56,(height-content_top()-80)/10):std::min(68,(height-content_top()-34)/10);}
    constexpr bool meter_column()const noexcept{return inspector_visible()&&show_meters&&width>=1200;}
    constexpr int meter_width()const noexcept{return meter_column()?82:0;}
    constexpr int strip()const noexcept{
        return band_panel?std::clamp(218+(width-900)*3/20,218,300)+meter_width():0;
    }
    constexpr int content_top()const noexcept{return studio_workspace_top;}
    constexpr int panel_height()const noexcept{return height-studio_footer_height-content_top();}
    constexpr ConsoleRect navigation()const noexcept{return {0,0,rail(),height};}
    constexpr ConsoleRect navigation_item(unsigned index)const noexcept{
        if(!sidebar||index>=navigation_count)return {};
        // Preserve command IDs while placing effects and apps next to the EQ.
        constexpr int order[navigation_count]={0,6,2,3,8,7,5,9,1,4};
        const int slot=order[index],pitch=navigation_pitch();
        const int group=slot<4?0:slot<7?1:2;
        const int offset=expanded_rail()?24*(group+1):6+group*12;
        return {6,content_top()+offset+slot*pitch,rail()-12,pitch-4};
    }
    constexpr ConsoleRect header()const noexcept{return {rail(),0,width-rail(),content_top()};}
    constexpr ConsoleRect panel()const noexcept{
        if(!enabled())return {0,0,width,height};
        return {rail()+1,content_top(),width-rail()-strip()-2,panel_height()};
    }
    constexpr ConsoleRect inspector()const noexcept{return inspector_visible()?ConsoleRect{width-strip()+meter_width(),content_top(),strip()-meter_width(),panel_height()}:ConsoleRect{};}
    constexpr ConsoleRect footer()const noexcept{return {rail(),height-studio_footer_height,width-rail(),studio_footer_height};}
    // Presets, channel setup and transport stay aligned along one baseline.
    constexpr ConsoleRect bypass()const noexcept{return {width-164,23,104,32};}
    constexpr ConsoleRect stereo()const noexcept{return {width-252,23,80,32};}
    constexpr ConsoleRect count()const noexcept{return {stereo().x-124,23,116,32};}
    constexpr ConsoleRect profile()const noexcept{
        const int x=header_origin()+16;
        const int free=count().x-x-(width<1000?104:204);
        return {x,23,std::min(free,342),32};
    }
    constexpr ConsoleRect save()const noexcept{return {profile().x+profile().w+8,23,80,32};}
    constexpr ConsoleRect history(unsigned i)const noexcept{
        if(i==3&&enabled()&&width>=1000)return {save().x+88,23,92,32};
        if(i>1)return {};
        const auto p=panel();
        return {p.x+p.w-179+int(i)*84,p.y+12,80,30};
    }
    constexpr ConsoleRect view(unsigned i)const noexcept{
        return i<2?ConsoleRect{panel().x+16+int(i)*86,panel().y+10,86,34}:ConsoleRect{};
    }
    constexpr int metric_height()const noexcept{return show_meters&&!meter_column()?54:0;}
    constexpr ConsoleRect bank()const noexcept{
        if(!enabled())return graphic?ConsoleRect{0,54,width,height-54}:ConsoleRect{};
        const auto p=panel();
        const int h=graphic?std::min(480,(p.h-metric_height()-112)*52/100):70;
        return {p.x,p.y+p.h-metric_height()-h,p.w,h};
    }
    constexpr ConsoleRect lane(unsigned index,unsigned count)const noexcept{
        if(!bank_visible()||count<5||count>LJEQ_MAX_BANDS||index>=count)return {};
        const auto b=bank();
        const int inset=b.w<760?4:43,span=b.w-inset-(b.w<760?4:13);
        // Split the bank when a single row would clip the
        // frequency, gain or thumb. Each row keeps the same band ordering.
        if(span<(enabled()?36:40)*int(count)){
            const unsigned split=(count+1)/2;
            const bool second=index>=split;
            const int n=int(second?count-split:split),i=int(second?index-split:index);
            const int y=second?b.h/2:0;
            return {b.x+inset+span*i/n,b.y+y+2,span*(i+1)/n-span*i/n,(second?b.h-y:b.h/2)-4};
        }
        const int x=b.x+inset+span*int(index)/int(count);
        return {x,b.y+5,b.x+inset+span*int(index+1)/int(count)-x,b.h-10};
    }
    constexpr unsigned band_at(double x,double y,unsigned count)const noexcept{
        if(bank_visible()&&y>=bank().y&&y<bank().y+bank().h&&count>=5&&count<=LJEQ_MAX_BANDS){
            for(unsigned i=0;i<count;++i){
                const auto r=lane(i,count);
                if(x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h)return i;
            }
        }
        return count;
    }
    constexpr ConsoleRect frequency(unsigned index,unsigned count)const noexcept{
        const auto r=lane(index,count);
        if(r.w&&!graphic&&r.h<60)return {r.x+1,r.y+2,r.w-2,r.h-8};
        if(r.w&&graphic&&r.h<140)return {r.x+1,r.y,r.w-2,19};
        return r.w?ConsoleRect{r.x+1,r.y+3,r.w-2,graphic?24:25}:ConsoleRect{};
    }
    constexpr ConsoleRect fader(unsigned index,unsigned count)const noexcept{
        const auto r=lane(index,count);
        if(r.w&&graphic&&r.h<140)return {r.x+1,r.y+20,r.w-2,r.h-39};
        return r.w&&graphic?ConsoleRect{r.x+1,r.y+28,r.w-2,r.h-52}:ConsoleRect{};
    }
    constexpr ConsoleRect value(unsigned index,unsigned count)const noexcept{
        const auto r=lane(index,count);
        if(r.w&&!graphic&&r.h<60)return {};
        if(r.w&&graphic&&r.h<140)return {r.x+1,r.y+r.h-18,r.w-2,18};
        return r.w?ConsoleRect{r.x+1,r.y+r.h-(graphic?24:31),r.w-2,22}:ConsoleRect{};
    }
    constexpr ConsoleRect band_heading()const noexcept{
        const auto r=inspector();
        return inspector_visible()?ConsoleRect{r.x,r.y,r.w,r.h>=530?74:48}:ConsoleRect{};
    }
    constexpr ConsoleRect filter()const noexcept{
        if(!inspector_visible())return {};
        const auto r=band_heading();return {r.x+16,r.y+r.h,r.w-32,32};
    }
    // The dial, editor and scale share a row. The response preview sits
    // below the three parameters so extra height never moves the first dial.
    constexpr int action_gap()const noexcept{return std::clamp((panel_height()-442)/23,0,10);}
    constexpr int actions_top()const noexcept{
        const auto r=inspector();
        return std::min(r.y+r.h-118-action_gap()*2,filter().y+40+180+3*108+24);
    }
    constexpr int parameters_top()const noexcept{return filter().y+40;}
    constexpr ConsoleRect band_detail()const noexcept{
        if(!inspector_visible())return {};
        const auto r=inspector();
        const int available=actions_top()-parameters_top()-3*78-18;
        const int h=std::min(available,158);
        return h>=96?ConsoleRect{r.x+16,actions_top()-h-9,r.w-32,h}:ConsoleRect{};
    }
    constexpr ConsoleRect parameter(unsigned i)const noexcept{
        if(!inspector_visible()||i>2)return {};
        const auto r=inspector(),d=band_detail();const int start=parameters_top();
        const int h=std::min(126,((d.w?d.y:actions_top())-8-start)/3);
        return {r.x+16,start+int(i)*h,r.w-32,h};
    }
    constexpr ConsoleRect dial(unsigned i)const noexcept{
        const auto p=parameter(i);
        const int d=std::min({p.h-6,82,p.w-110});
        return p.w?ConsoleRect{p.x,p.y+(p.h-d)/2,d,d}:ConsoleRect{};
    }
    constexpr ConsoleRect field(unsigned i)const noexcept{
        const auto p=parameter(i);
        const int start=dial(i).w+14;
        return p.w?ConsoleRect{p.x+start,p.y+(p.h>=94?(p.h-26)/2:p.h/2-3),p.w-start,26}:ConsoleRect{};
    }
    constexpr ConsoleRect parameter_range(unsigned i)const noexcept{
        const auto r=field(i);
        if(!r.w||parameter(i).h<94)return {};
        return {r.x,r.y+r.h+4,r.w,18};
    }
    constexpr ConsoleRect command(unsigned i)const noexcept{
        if(!inspector_visible()||i>=6)return {};
        const auto r=inspector();const int w=(r.w-40)/2;
        return {r.x+16+int(i%2)*(w+8),actions_top()+int(i/2)*(37+action_gap()),w,31};
    }
    // Keep a full device name on wider screens while preserving room for both
    // meters and the numeric preamp editor at the minimum console size.
    constexpr int output_width()const noexcept{return meter_column()?std::clamp(width/4-14,290,388):std::clamp((width-rail()-54)/3,252,408);}
    constexpr ConsoleRect output()const noexcept{
        return enabled()?ConsoleRect{rail()+14,footer().y+6,output_width(),24}:ConsoleRect{};
    }
    constexpr ConsoleRect route()const noexcept{
        return {rail()+14,footer().y+35,(output_width()-8)/2,29};
    }
    constexpr ConsoleRect test()const noexcept{
        const auto r=route();
        return {r.x+r.w+8,r.y,output_width()-r.w-8,r.h};
    }
    constexpr bool meters()const noexcept{return enabled()&&show_meters;}
    constexpr ConsoleRect meter()const noexcept{
        if(meter_column())return {width-strip(),content_top(),meter_width(),panel_height()};
        const int x=output().x+output_width()+22;
        return meters()?ConsoleRect{x,footer().y+6,width-x-std::clamp(width/4,276,430),60}:ConsoleRect{};
    }
    constexpr ConsoleRect preamp()const noexcept{return {width-105,footer().y+33,68,26};}
    constexpr ConsoleRect gain()const noexcept{
        const int x=meter_column()?inspector().x+14:meters()?meter().x+meter().w+22:output().x+output_width()+24;
        return {x,footer().y+32,preamp().x-x-12,28};
    }
    constexpr ConsoleRect gain_title()const noexcept{
        const auto g=gain();
        return {g.x+2,footer().y+7,g.w-2,20};
    }
    constexpr ConsoleRect telemetry()const noexcept{
        if(!meters())return {};
        if(!meter_column())return {panel().x,footer().y-50,panel().w,46};
        const int start=output().x+output_width()+16;
        return {start,footer().y+6,gain().x-14-start,58};
    }
    // The last row keeps system usage, signal source and EQ margin separate.
    constexpr ConsoleRect feedback()const noexcept{
        const auto u=system_usage();
        return enabled()?ConsoleRect{u.x+u.w+12,u.y,width-u.x-u.w-12-16-158,u.h}:ConsoleRect{};
    }
    constexpr ConsoleRect margin_readout()const noexcept{
        return enabled()?ConsoleRect{width-164,height-25,148,22}:ConsoleRect{};
    }
    constexpr ConsoleRect system_usage()const noexcept{
        return enabled()?ConsoleRect{rail()+16,height-25,310,22}:ConsoleRect{};
    }
    constexpr ConsoleRect status()const noexcept{return {rail()+16,height-25,width-rail()-228,22};}
};
}
