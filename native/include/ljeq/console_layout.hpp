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
    // Widen gradually so the response graph never jumps across the pointer.
    constexpr int rail()const noexcept{return sidebar?std::clamp(78+(width-1020)*2/5,78,158):0;}
    // The toggle stays in the same spot even after removing the entire rail.
    constexpr ConsoleRect sidebar_toggle()const noexcept{
        return enabled()?ConsoleRect{12,16,40,36}:ConsoleRect{};
    }
    constexpr ConsoleRect inspector_toggle()const noexcept{
        return enabled()?ConsoleRect{width-52,16,40,36}:ConsoleRect{};
    }
    constexpr bool inspector_visible()const noexcept{return enabled()&&band_panel;}
    constexpr int header_origin()const noexcept{return sidebar?rail():sidebar_toggle().x+sidebar_toggle().w;}
    static constexpr int horizontal_nav_width=132;
    constexpr bool expanded_nav()const noexcept{return enabled()&&rail()-12>=horizontal_nav_width;}
    static constexpr unsigned navigation_count=10;
    constexpr int navigation_pitch()const noexcept{
        return expanded_nav()?std::min(56,(height-content_top()-70)/10):
                              std::min(73,(height-content_top()-34)/10);
    }
    constexpr int strip()const noexcept{return band_panel?std::clamp(218+(width-900)/2,218,336):0;}
    // At 336 DIPs each parameter has a full 96 DIP numeric editor.
    constexpr bool dial_row()const noexcept{return enabled()&&strip()>=336;}
    constexpr int content_top()const noexcept{return studio_workspace_top;}
    constexpr int panel_height()const noexcept{return height-studio_footer_height-content_top();}
    constexpr ConsoleRect navigation()const noexcept{return {0,0,rail(),height};}
    constexpr ConsoleRect navigation_item(unsigned index)const noexcept{
        if(!sidebar||index>=navigation_count)return {};
        // Preserve command IDs while placing effects and apps next to the EQ.
        constexpr int order[navigation_count]={0,6,2,3,8,7,5,9,1,4};
        const int slot=order[index],pitch=navigation_pitch();
        const int group=slot<4?0:slot<7?1:2;
        const int offset=expanded_nav()?23+group*22:6+group*12;
        return {6,content_top()+offset+slot*pitch,rail()-12,pitch-(expanded_nav()?2:4)};
    }
    constexpr ConsoleRect navigation_heading(unsigned group)const noexcept{
        if(!expanded_nav()||group>2)return {};
        const auto first=navigation_item(group==0?0:group==1?9:5);
        return {19,first.y-21,rail()-32,18};
    }
    constexpr ConsoleRect header()const noexcept{return {rail(),0,width-rail(),content_top()};}
    constexpr ConsoleRect panel()const noexcept{
        if(!enabled())return {0,0,width,height};
        return {rail()+1,content_top(),width-rail()-strip()-2,panel_height()};
    }
    constexpr ConsoleRect inspector()const noexcept{return inspector_visible()?ConsoleRect{width-strip(),content_top(),strip(),panel_height()}:ConsoleRect{};}
    constexpr ConsoleRect footer()const noexcept{return {rail(),height-studio_footer_height,width-rail(),studio_footer_height};}
    constexpr ConsoleRect bypass()const noexcept{return {width-160,17,100,34};}
    constexpr ConsoleRect stereo()const noexcept{return {width-248,17,80,34};}
    // Keep profile actions together, then the band count and stereo controls.
    constexpr ConsoleRect count()const noexcept{return {stereo().x-124,17,114,34};}
    constexpr ConsoleRect save()const noexcept{return {count().x-(width<1000?88:188),17,80,34};}
    constexpr ConsoleRect profile()const noexcept{
        const int x=std::max(header_origin()+197,save().x-330);
        return {x,17,save().x-10-x,34};
    }
    constexpr ConsoleRect history(unsigned i)const noexcept{
        if(i==3&&enabled()&&width>=1000)return {save().x+88,17,92,34};
        if(i>1)return {};
        const auto p=panel();
        return {p.x+p.w-179+int(i)*84,p.y+12,80,30};
    }
    constexpr ConsoleRect view(unsigned i)const noexcept{
        return i<2?ConsoleRect{panel().x+16+int(i)*86,panel().y+10,86,34}:ConsoleRect{};
    }
    constexpr int metric_height()const noexcept{return show_meters?54:0;}
    constexpr ConsoleRect bank()const noexcept{
        if(!enabled())return graphic?ConsoleRect{0,54,width,height-54}:ConsoleRect{};
        const auto p=panel();
        const int h=graphic?std::min(480,(p.h-metric_height()-112)*52/100):74;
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
        return r.w?ConsoleRect{r.x+1,r.y+3,r.w-2,graphic?24:29}:ConsoleRect{};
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
    // Retain the existing minimum spacing on short panels. Keep the
    // action block near its dials as the available height increases.
    static constexpr int row_limit=128,action_gap_limit=64;
    constexpr int parameters_top()const noexcept{return filter().y+40;}
    constexpr ConsoleRect parameter(unsigned i)const noexcept{
        if(!inspector_visible()||i>2)return {};
        const auto r=inspector();const int start=parameters_top();
        if(dial_row()){
            const int w=(r.w-24)/3;
            return {r.x+12+int(i)*w,start,w,std::clamp(r.h/3,150,174)};
        }
        const int h=std::min(row_limit,(command(0).y-6-start)/3);
        return {r.x+12,start+int(i)*h,r.w-24,h};
    }
    constexpr ConsoleRect dial(unsigned i)const noexcept{
        const auto p=parameter(i);
        if(dial_row()&&p.w){
            const int size=p.h-82;
            return {p.x+(p.w-size)/2,p.y+1,size,size};
        }
        const int d=std::min({p.h-6,strip()/3,94});
        return p.w?ConsoleRect{p.x+1,p.y+(p.h-d)/2,d,d}:ConsoleRect{};
    }
    constexpr ConsoleRect field(unsigned i)const noexcept{
        const auto p=parameter(i);
        if(dial_row()&&p.w)return {p.x+4,p.y+p.h-52,p.w-8,26};
        const int x=dial(i).x+dial(i).w+11;
        return p.w?ConsoleRect{x,p.y+p.h/2-3,p.x+p.w-x-9,26}:ConsoleRect{};
    }
    // Give the range its own row only when the value editor has enough space.
    constexpr ConsoleRect parameter_range(unsigned i)const noexcept{
        const auto r=field(i);
        if(!enabled()||!r.w||parameter(i).h<106)return {};
        return {r.x,r.y+r.h+5,r.w,18};
    }
    constexpr ConsoleRect command(unsigned i)const noexcept{
        if(!inspector_visible()||i>=6)return {};
        const auto r=inspector();const int w=(r.w-36)/2;
        const int gap=std::clamp((r.h-438)/12,0,14);
        const int top=dial_row()?parameters_top()+parameter(0).h+12:
            std::min(r.y+r.h-120-gap*2,parameters_top()+3*row_limit+action_gap_limit);
        return {r.x+14+int(i%2)*(w+8),top+int(i/2)*(37+gap),w,31};
    }
    // Keep a full device name on wider screens while preserving room for both
    // meters and the numeric preamp editor at the minimum console size.
    constexpr int output_width()const noexcept{return std::clamp((width-rail()-54)/3,252,408);}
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
        const int x=output().x+output_width()+22;
        return meters()?ConsoleRect{x,footer().y+6,width-x-std::clamp(width/4,276,430),60}:ConsoleRect{};
    }
    constexpr ConsoleRect preamp()const noexcept{return {width-105,footer().y+33,68,26};}
    constexpr ConsoleRect gain()const noexcept{
        const int x=meters()?meter().x+meter().w+22:output().x+output_width()+24;
        return {x,footer().y+32,preamp().x-x-12,28};
    }
    constexpr ConsoleRect gain_title()const noexcept{
        const auto g=gain();
        return {g.x+2,footer().y+7,g.w-2,20};
    }
    constexpr ConsoleRect band_detail()const noexcept{
        if(!dial_row())return {};
        const auto r=inspector();
        const int y=command(5).y+command(5).h+20;
        const int room=r.y+r.h-y-12;
        return room>=112?ConsoleRect{r.x+16,y,r.w-32,std::min(room,174)}:ConsoleRect{};
    }
    constexpr ConsoleRect tips()const noexcept{
        const auto detail=band_detail();
        const auto bottom=detail.w?detail.y+detail.h:command(5).y+command(5).h;
        const auto r=inspector();
        if(!inspector_visible()||r.y+r.h-bottom<132)return {};
        return {r.x+16,bottom+25,r.w-32,92};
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
