#pragma once
#include <ljeq/api.h>
#include <algorithm>
namespace ljeq {
struct ConsoleRect {int x,y,w,h;};
inline constexpr int studio_margin=12,studio_status_height=24,studio_workspace_top=68;

// All control geometry is in DIPs. The console has a header, a tool dock on
// the left, the response graph with its band chips, a band editor deck below
// and an output column on the right. Smaller windows keep only the graph or
// the faders. Both views share one band selection and parametric model.
struct ConsoleLayout {
    int width,height;
    bool show_meters=true,graphic=false;
    int hidden_menu_height=0;
    bool sidebar=true,band_panel=true,waterfall=false;
    static constexpr int min_width=900,min_height=610;
    constexpr bool enabled()const noexcept{return width>=min_width&&height-hidden_menu_height>=min_height;}
    constexpr bool bank_visible()const noexcept{return enabled()||graphic;}

    // Header: brand and menus, then profile and transport. Wide windows fit
    // both groups on one line.
    constexpr bool two_rows()const noexcept{return width<1264;}
    constexpr int content_top()const noexcept{return two_rows()?92:60;}
    constexpr int content_bottom()const noexcept{return height-studio_status_height;}
    constexpr int row1()const noexcept{return two_rows()?10:14;}
    constexpr int row2()const noexcept{return two_rows()?52:14;}
    constexpr ConsoleRect header()const noexcept{return {0,0,width,content_top()};}
    constexpr ConsoleRect logo()const noexcept{return enabled()?ConsoleRect{12,row1(),112,32}:ConsoleRect{};}
    static constexpr unsigned menu_count=5;
    constexpr ConsoleRect menu_item(unsigned i)const noexcept{
        if(!enabled()||i>=menu_count)return {};
        constexpr int w[menu_count]={70,56,102,106,60};
        int x=128;for(unsigned k=0;k<i;++k)x+=w[k];
        return {x,row1(),w[i],32};
    }
    constexpr ConsoleRect bypass()const noexcept{return {width-studio_margin-112,row1(),112,32};}
    constexpr ConsoleRect test()const noexcept{return {bypass().x-140,row1(),132,32};}
    constexpr int header_right()const noexcept{return two_rows()?width-studio_margin:test().x-10;}
    constexpr ConsoleRect save()const noexcept{return {header_right()-226,row2(),76,32};}
    constexpr int preset_left()const noexcept{return two_rows()?studio_margin:530;}
    constexpr int preset_width()const noexcept{return std::min(380,save().x-10-preset_left());}
    constexpr int preset_origin()const noexcept{
        const int space=save().x-10-preset_left();
        return two_rows()?preset_left():preset_left()+(space-preset_width())/2;
    }
    constexpr ConsoleRect profile()const noexcept{return {preset_origin()+32,row2(),preset_width()-64,32};}
    constexpr ConsoleRect history(unsigned i)const noexcept{
        if(!enabled()){
            if(i>1)return {};
            const auto p=panel();
            return {p.x+p.w-179+int(i)*84,p.y+12,80,30};
        }
        if(i==0)return {preset_origin()+2,row2()+2,28,28};
        if(i==1)return {preset_origin()+preset_width()-30,row2()+2,28,28};
        if(i==2)return {save().x+84,row2(),54,32};
        if(i==3)return {save().x+142,row2(),84,32};
        return {};
    }

    // Left dock.
    constexpr int rail()const noexcept{return sidebar&&enabled()?68:0;}
    static constexpr int inline_tools=120;
    constexpr bool expanded_rail()const noexcept{return false;}
    static constexpr unsigned navigation_count=10;
    constexpr ConsoleRect navigation()const noexcept{return rail()?ConsoleRect{studio_margin,content_top()+40,52,content_bottom()-content_top()-40}:ConsoleRect{};}
    constexpr int navigation_pitch()const noexcept{return std::clamp((content_bottom()-content_top()-132)/10,30,46);}
    constexpr ConsoleRect dock_pill()const noexcept{
        const auto n=navigation();return n.w?ConsoleRect{n.x,n.y,n.w,navigation_pitch()*10+10}:ConsoleRect{};
    }
    constexpr ConsoleRect navigation_item(unsigned index)const noexcept{
        if(!rail()||index>=navigation_count)return {};
        // Preserve command IDs while placing effects and apps next to the EQ.
        constexpr int order[navigation_count]={0,6,2,3,8,7,5,9,1,4};
        const auto d=dock_pill();const int pitch=navigation_pitch();
        return {d.x+4,d.y+6+order[index]*pitch,d.w-8,pitch-2};
    }
    constexpr ConsoleRect theme_swatch(unsigned i)const noexcept{
        const auto d=dock_pill();
        return d.w&&i<2?ConsoleRect{d.x+11,d.y+d.h+14+int(i)*36,30,30}:ConsoleRect{};
    }

    // Output column.
    constexpr int side_width()const noexcept{return std::clamp(150+(width-900)/12,150,180);}
    constexpr ConsoleRect side()const noexcept{
        return enabled()?ConsoleRect{width-studio_margin-side_width(),content_top()+4,side_width(),content_bottom()-content_top()-4}:ConsoleRect{};
    }
    constexpr ConsoleRect route()const noexcept{
        const auto s=side();return enabled()?ConsoleRect{s.x+10,s.y+s.h-38,s.w-20,28}:ConsoleRect{};
    }
    constexpr ConsoleRect output()const noexcept{
        const auto r=route();return enabled()?ConsoleRect{r.x,r.y-40,r.w,34}:ConsoleRect{};
    }
    constexpr ConsoleRect margin_readout()const noexcept{
        const auto r=output();return enabled()?ConsoleRect{r.x,r.y-22,r.w,18}:ConsoleRect{};
    }
    constexpr ConsoleRect gain()const noexcept{
        const auto r=margin_readout();return enabled()?ConsoleRect{r.x-4,r.y-30,r.w+8,26}:ConsoleRect{};
    }
    constexpr ConsoleRect preamp()const noexcept{
        const auto r=gain();return enabled()?ConsoleRect{r.x+4,r.y-32,r.w-8,26}:ConsoleRect{};
    }
    constexpr ConsoleRect headroom_button()const noexcept{
        const auto r=preamp();return enabled()?ConsoleRect{r.x+r.w-50,r.y-28,50,22}:ConsoleRect{};
    }
    constexpr ConsoleRect gain_title()const noexcept{
        const auto r=headroom_button();return enabled()?ConsoleRect{preamp().x,r.y,preamp().w-56,r.h}:ConsoleRect{};
    }
    constexpr unsigned readout_rows()const noexcept{return height>=780?6u:height>=680?4u:2u;}
    constexpr bool meters()const noexcept{return enabled()&&show_meters;}
    constexpr ConsoleRect telemetry()const noexcept{
        if(!meters())return {};
        const int h=int(readout_rows())*17;
        return {preamp().x,gain_title().y-10-h,preamp().w,h};
    }
    constexpr bool meter_column()const noexcept{return meters();}
    constexpr ConsoleRect meter()const noexcept{
        if(!meters())return {};
        const auto s=side();const int top=s.y+32;
        return {s.x+8,top,s.w-16,telemetry().y-8-top};
    }

    // Band editor deck.
    constexpr bool inspector_visible()const noexcept{return enabled()&&band_panel;}
    constexpr int content_left()const noexcept{return rail()?rail()+8:studio_margin;}
    constexpr int content_right()const noexcept{return side().x-10;}
    constexpr int deck_height()const noexcept{return height>=840?184:height>=740?172:154;}
    constexpr ConsoleRect inspector()const noexcept{
        return inspector_visible()?ConsoleRect{content_left(),content_bottom()-deck_height(),content_right()-content_left(),deck_height()}:ConsoleRect{};
    }
    constexpr int strip()const noexcept{return enabled()?width-content_right():0;}
    constexpr int bank_floor()const noexcept{return inspector_visible()?inspector().y-8:content_bottom();}
    constexpr int panel_height()const noexcept{return bank_floor()-content_top();}
    constexpr ConsoleRect panel()const noexcept{
        if(!enabled())return {0,0,width,height};
        return {content_left(),content_top(),content_right()-content_left(),panel_height()};
    }
    constexpr int deck_identity()const noexcept{return std::clamp(inspector().w*15/100,104,184);}
    constexpr int deck_filters()const noexcept{return inspector().w>=880?196:84;}
    constexpr int deck_channels()const noexcept{return std::clamp(inspector().w*21/100,160,236);}
    constexpr ConsoleRect band_heading()const noexcept{
        const auto r=inspector();return r.w?ConsoleRect{r.x,r.y,deck_identity(),r.h}:ConsoleRect{};
    }
    constexpr ConsoleRect filter()const noexcept{
        const auto r=inspector();return r.w?ConsoleRect{r.x+deck_identity(),r.y,deck_filters(),r.h}:ConsoleRect{};
    }
    constexpr ConsoleRect channels()const noexcept{
        const auto r=inspector();return r.w?ConsoleRect{r.x+r.w-deck_channels(),r.y,deck_channels(),r.h}:ConsoleRect{};
    }
    constexpr ConsoleRect band_step(unsigned i)const noexcept{
        const auto r=band_heading();
        return r.w&&i<2?ConsoleRect{i?r.x+r.w-32:r.x+6,r.y+18,26,26}:ConsoleRect{};
    }
    constexpr ConsoleRect kind(unsigned i)const noexcept{
        const auto r=filter();
        if(!r.w||i>2)return {};
        if(r.w>=180){const int w=(r.w-24)/3;return {r.x+8+int(i)*(w+4),r.y+36,w,50};}
        return {r.x+6,r.y+28+int(i)*36,r.w-12,32};
    }
    constexpr ConsoleRect channel(unsigned i)const noexcept{
        const auto r=channels();
        if(!r.w||i>4)return {};
        if(r.w>=200){const int w=(r.w-32)/5;return {r.x+8+int(i)*(w+4),r.y+34,w,30};}
        const int w=(r.w-24)/3;
        return {r.x+8+int(i%3)*(w+4),r.y+26+int(i/3)*30,w,27};
    }
    // 0 band on, 1 solo, 2 dynamic EQ, 3 stereo setup, 4 reset.
    constexpr ConsoleRect command(unsigned i)const noexcept{
        const auto id=band_heading(),ch=channels();
        if(!id.w||i>4)return {};
        if(i<2){const int w=(id.w-18)/2;return {id.x+6+int(i)*(w+6),id.y+id.h-38,w,28};}
        const int top=ch.y+(ch.w>=200?74:90);
        if(i==2)return {ch.x+8,top,ch.w-16,28};
        const int w=(ch.w-22)/2;
        return {ch.x+8+int(i-3)*(w+6),top+(ch.w>=200?36:31),w,ch.w>=200?28:27};
    }
    constexpr ConsoleRect parameter(unsigned i)const noexcept{
        const auto r=inspector();
        if(!r.w||i>2)return {};
        const int x=r.x+deck_identity()+deck_filters(),w=r.w-deck_identity()-deck_filters()-deck_channels();
        return {x+w*int(i)/3,r.y+4,w*int(i+1)/3-w*int(i)/3,r.h-8};
    }
    // The knob keeps the 76:71 frame of its drawing: arc, ticks and cap.
    constexpr ConsoleRect dial(unsigned i)const noexcept{
        const auto p=parameter(i);
        if(!p.w)return {};
        const int space=p.h-18-34;
        const int h=std::min({space,104,(p.w-6)*71/76}),w=h*76/71;
        return {p.x+(p.w-w)/2,p.y+19+(space-h)/2,w,h};
    }
    constexpr ConsoleRect field(unsigned i)const noexcept{
        const auto p=parameter(i);
        if(!p.w)return {};
        const int w=std::min(96,p.w-10);
        return {p.x+(p.w-w)/2,p.y+p.h-30,w,22};
    }
    constexpr ConsoleRect parameter_range(unsigned)const noexcept{return {};}
    constexpr ConsoleRect band_detail()const noexcept{return {};}

    // Toolbar above the graph. The dock button sits over the dock column and
    // never moves, so a hidden dock can be restored from the same place.
    constexpr ConsoleRect sidebar_toggle()const noexcept{
        return enabled()?ConsoleRect{studio_margin+11,content_top()+6,30,28}:ConsoleRect{};
    }
    constexpr ConsoleRect inspector_toggle()const noexcept{
        const auto p=panel();return enabled()?ConsoleRect{p.x+p.w-30,content_top()+6,30,28}:ConsoleRect{};
    }
    constexpr ConsoleRect view(unsigned i)const noexcept{
        if(i>=2)return {};
        if(!enabled())return {panel().x+16+int(i)*86,panel().y+10,86,34};
        return {std::max(panel().x,sidebar_toggle().x+38)+int(i)*66,content_top()+6,66,28};
    }
    constexpr ConsoleRect count()const noexcept{
        return enabled()?ConsoleRect{inspector_toggle().x-116,content_top()+4,108,32}:ConsoleRect{};
    }
    constexpr ConsoleRect advice()const noexcept{
        return enabled()?ConsoleRect{count().x-96,content_top()+6,90,28}:ConsoleRect{};
    }
    // 0 analyzer, 1 phase, 2 freeze, 3 waterfall. Hidden when they do not fit.
    constexpr ConsoleRect tool(unsigned i)const noexcept{
        if(!enabled()||i>3)return {};
        constexpr int w[4]={100,68,96,90};
        int x=view(1).x+view(1).w+10;
        for(unsigned k=0;k<i;++k)x+=w[k]+4;
        return x+w[i]<=advice().x-6?ConsoleRect{x,content_top()+6,w[i],28}:ConsoleRect{};
    }

    // Band chips, or the faders, along the bottom of the graph column.
    constexpr int metric_height()const noexcept{return 0;}
    constexpr ConsoleRect bank()const noexcept{
        if(!enabled())return graphic?ConsoleRect{0,54,width,height-54}:ConsoleRect{};
        const auto p=panel();
        const int h=graphic?std::clamp(p.h*48/100,170,440):height>=700?54:46;
        return {p.x,p.y+p.h-h,p.w,h};
    }
    constexpr ConsoleRect fall()const noexcept{
        if(!enabled()||!waterfall||graphic||height<760)return {};
        const auto b=bank();const int h=std::clamp(56+(height-760)/3,56,92);
        return {b.x,b.y-h-6,b.w,h};
    }
    constexpr ConsoleRect lane(unsigned index,unsigned count)const noexcept{
        if(!bank_visible()||count<5||count>LJEQ_MAX_BANDS||index>=count)return {};
        const auto b=bank();
        const bool full=enabled();
        const int inset=b.w<760?(full?0:4):(full&&!graphic?0:43),span=b.w-inset-(b.w<760?(full?0:4):(full&&!graphic?0:13));
        // Split the bank when a single row would clip the
        // frequency, gain or thumb. Each row keeps the same band ordering.
        if(span<(full?(graphic?36:34):40)*int(count)){
            const unsigned split=(count+1)/2;
            const bool second=index>=split;
            const int n=int(second?count-split:split),i=int(second?index-split:index);
            const int y=second?b.h/2:0;
            return {b.x+inset+span*i/n,b.y+y+1,span*(i+1)/n-span*i/n,(second?b.h-y:b.h/2)-2};
        }
        const int x=b.x+inset+span*int(index)/int(count),edge=full&&!graphic?0:5;
        return {x,b.y+edge,b.x+inset+span*int(index+1)/int(count)-x,b.h-2*edge};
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
        if(!r.w)return {};
        // Without faders the whole chip selects its band and shows its values.
        if(!graphic)return {r.x+2,r.y,r.w-4,r.h};
        if(r.h<140)return {r.x+1,r.y,r.w-2,19};
        return {r.x+1,r.y+3,r.w-2,24};
    }
    constexpr ConsoleRect fader(unsigned index,unsigned count)const noexcept{
        const auto r=lane(index,count);
        if(r.w&&graphic&&r.h<140)return {r.x+1,r.y+20,r.w-2,r.h-39};
        return r.w&&graphic?ConsoleRect{r.x+1,r.y+28,r.w-2,r.h-52}:ConsoleRect{};
    }
    constexpr ConsoleRect value(unsigned index,unsigned count)const noexcept{
        const auto r=lane(index,count);
        if(!r.w||!graphic)return {};
        if(r.h<140)return {r.x+1,r.y+r.h-18,r.w-2,18};
        return {r.x+1,r.y+r.h-24,r.w-2,22};
    }

    // Status line.
    constexpr ConsoleRect footer()const noexcept{return {0,content_bottom(),width,studio_status_height};}
    constexpr ConsoleRect system_usage()const noexcept{
        return enabled()?ConsoleRect{width-studio_margin-310,height-22,310,20}:ConsoleRect{};
    }
    constexpr ConsoleRect feedback()const noexcept{
        const auto u=system_usage();
        return enabled()?ConsoleRect{studio_margin+4,u.y,u.x-studio_margin-16,u.h}:ConsoleRect{};
    }
    constexpr ConsoleRect status()const noexcept{return {studio_margin+4,height-22,width-rail()-228,20};}
};
}
