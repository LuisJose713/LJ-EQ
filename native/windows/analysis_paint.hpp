#pragma once
#include <ljeq/studio_analysis.hpp>
#include <ljeq/studio_layout.hpp>
#include <cwchar>
#include <span>

namespace studio_ui::analysis_view {
using namespace palette;
namespace signal=ljeq::analysis;
inline constexpr COLORREF channel_ink[]{aqua,RGB(143,171,255)};
inline double db(double x){return x>0?20.*std::log10(x):-INFINITY;}

template<class C>
void button(C& c,unsigned index,const wchar_t* label,float w,float h,bool on,bool hot,bool enabled){
    const auto ink=index<2?channel_ink[index]:index==6?warning:aqua;
    c.box(0,0,w,h,canvas);
    c.surface(0,0,w,h,hot?hover:on?(index==6?selected:active):rail,on?ink:hot?steel:rule,5);
    c.label(label,2,0,w-4,h,!enabled?disabled:on?ink:silver,w<82?C::caption:C::body,true);
}

// RMS-derived needle response. The peak bar and LUFS strip stay live in
// the shared console, including while the spectrum is held.
template<class C>
void gauges(C& c,const ljeq::StudioRect& plot,const signal::Levels& levels,double correlation){
    const int x=plot.x+plot.w+23,y=plot.y-5,w=211;
    const int h=(plot.h+24)/2;
    wchar_t s[48]{};
    for(int i=0;i<2;++i){
        const auto& m=levels.channel[i];
        const int row=y+h*i;
        c.surface(x,row,w,h-7,panel,rule,7);
        c.label(i?L"R":L"L",x+10,row+3,22,24,channel_ink[i],C::body,true);
        c.label(L"VU",x+w-38,row+4,32,22,muted,C::caption,true);
        const float ox=x+w*.5f,oy=row+(h-7)*.54f+25;
        const auto scale=[](double vu){return std::pow(10.,(vu-3.)/20.);};
        const auto polar=[&](double ratio,float radius){
            const double angle=2.*std::clamp(ratio,0.,1.)-1.;
            return D2D1_POINT_2F{ox+radius*float(std::sin(angle)),oy-radius*float(std::cos(angle))};
        };
        for(int t=0;t<48;++t){
            const auto a=polar(t/48.,68),b=polar((t+1)/48.,68);
            c.line(a.x,a.y,b.x,b.y,t/48.<scale(0)?steel:overload,2);
        }
        for(int vu:{-20,-10,-7,-5,-3,-2,-1,0,1,2,3}){
            const bool major=vu==-20||vu==-10||vu==-5||vu==0||vu==3;
            auto a=polar(scale(vu),68),b=polar(scale(vu),major?60.f:64.f),t=polar(scale(vu),81);
            const auto ink=vu>0?overload:muted;
            c.line(a.x,a.y,b.x,b.y,ink,major?1.5f:1.f);
            if(major){
                swprintf_s(s,vu>0?L"+%d":L"%d",vu);
                c.label(s,t.x-14,t.y-9,28,17,ink,C::caption,true);
            }
        }
        if(m.valid){
            const auto tip=polar(scale(db(m.smooth)+18),67);
            c.line(ox,oy,tip.x,tip.y,channel_ink[i],2);
        }
        c.circle(ox,oy,4,raised,m.valid?channel_ink[i]:steel,1.5f);
        if(h>=141){
            if(!m.valid)wcscpy_s(s,L"Sin lectura");
            else if(!std::isfinite(m.held))wcscpy_s(s,L"Ret. 2 s   −∞ dBFS");
            else swprintf_s(s,L"Ret. 2 s   %.1f dBFS",m.held);
            c.label(s,x,row+h-36,w,23,m.valid&&m.held>=0?overload:muted,C::caption,true);
        }
    }
    const auto& lr=levels.channel;
    const bool valid=lr[0].valid&&lr[1].valid&&lr[0].rms>0&&lr[1].rms>0&&std::isfinite(correlation);
    if(valid)swprintf_s(s,L"Correlación L/R   %+.2f",std::clamp(correlation,-1.,1.));
    else wcscpy_s(s,L"Correlación L/R   —");
    c.label(s,x,y+2*h-4,w,21,valid&&correlation<0?warning:silver,C::body,true);
    c.label(L"0 VU ≈ −18 dBFS RMS",x,y+2*h+18,w,20,muted,C::caption,true);
}

template<class C>
void paint(C& c,const ljeq::StudioLayout& layout,const signal::SpectrumView& view,
           const signal::Levels& levels,double correlation){
    const auto p=layout.analysis_plot();
    if(p.w<120||p.h<36)return;
    const int left=p.x,right=p.x+p.w,top=p.y,bottom=p.y+p.h;
    const auto range=signal::bands[view.range];
    const bool narrow=p.w<520;
    if(layout.analysis_gauges())gauges(c,p,levels,correlation);
    wchar_t text[96]{};
    c.box(left,top,p.w,p.h,inset);
    const auto x=[&](double hz){return left+float(std::log(hz/range.low)/std::log(range.high/range.low))*p.w;};
    const auto y=[&](double mag){return top-float(std::clamp(db(mag),-100.,0.))*p.h/100.f;};
    for(int tick=0;tick<=10;++tick){
        const float row=top+float(p.h)*tick/10;
        c.line(left,row,right,row,tick%2?rail:rule);
        if(tick%(p.h>=134?2:5)==0){
            swprintf_s(text,L"%d",-tick*10);
            c.label(text,left-41,row-9,38,18,muted,C::caption,true);
        }
    }
    float last=-100;
    for(int hz:{20,25,30,40,50,60,80,100,125,160,200,250,300,400,500,600,800,1000,
                1250,1500,2000,2500,3000,4000,5000,6000,7000,8000,9000,10000,12000,14000,16000,18000,20000}){
        if(hz<range.low||hz>range.high)continue;
        const float col=x(hz);
        const bool standard=hz==20||hz==50||hz==100||hz==200||hz==500||hz==1000||
                            hz==2000||hz==5000||hz==10000||hz==20000;
        const bool major=(view.range||standard)&&col-last>41&&(right-col>41||hz==range.high);
        c.line(col,top,col,bottom,major?rule:rail);
        if(major){
            if(hz>=1000)swprintf_s(text,L"%gk",hz/1000.);
            else swprintf_s(text,L"%d",hz);
            c.label(text,col-23,bottom+3,46,20,muted,C::caption,true);
            last=col;
        }
    }
    if(!view.frame){
        c.label(L"Esperando señal",left,top+p.h*.5f-21,p.w,28,silver,C::value,true);
        if(p.h>95)c.label(L"Usa la salida de Windows o la prueba interna.",left,top+p.h*.5f+10,p.w,22,muted,C::body,true);
        c.label(L"Esc   ·   Volver al EQ",left,bottom+25,p.w,20,muted,C::caption);
        return;
    }
    const auto& f=*view.frame;
    const signal::Axis axis(f,range);
    if(!axis.step||axis.first>axis.last)return;
    std::array<D2D1_POINT_2F,LJEQ_SPECTRUM_MAX_BINS+2> points{};
    for(int ch=1;ch>=0;--ch){
        if(!(view.channels&(1u<<ch)))continue;
        const auto* values=ch?f.right:f.left;
        unsigned n=0;
        // Preserve narrow peaks when several FFT bins share a display column.
        int column=-1;
        for(unsigned i=axis.first;i<=axis.last;++i){
            const D2D1_POINT_2F pt{x(i*axis.step),y(signal::magnitude(values[i]))};
            const int next=int(pt.x*.5f);
            if(next!=column){points[n++]=pt;column=next;}
            else if(pt.y<points[n-1].y)points[n-1]=pt;
        }
        points[n]={points[n-1].x,float(bottom)};points[n+1]={points[0].x,float(bottom)};
        c.path({points.data(),n+2},channel_ink[ch],true,1,.105f);
        c.path({points.data(),n},channel_ink[ch],false,1.65f);
        if(n==1)c.circle(points[0].x,points[0].y,3,channel_ink[ch],inset,1);
    }
    const unsigned bin=view.cursor<0?axis.strongest(f,view.channels):axis.nearest(view.cursor);
    const float row=bottom+(layout.compact()?23.f:30.f);
    if(bin){
        const float col=x(bin*axis.step);
        c.line(col,top,col,bottom,selection,1);
        swprintf_s(text,L"%ls%.1f Hz",narrow?L"":view.cursor<0?L"Máx.   ":L"Cursor   ",bin*axis.step);
        c.label(text,left,row,narrow?95:166,22,selection,narrow?C::caption:C::body);
        for(int ch=0;ch<2;++ch){
            if(!(view.channels&(1u<<ch)))continue;
            const double mag=signal::magnitude(ch?f.right[bin]:f.left[bin]);
            if(db(mag)>=-100)c.circle(col,y(mag),4,channel_ink[ch],inset,1.5f);
            if(mag>0)swprintf_s(text,L"%ls   %.1f dBFS",ch?L"R":L"L",db(mag));
            else swprintf_s(text,L"%ls   −∞ dBFS",ch?L"R":L"L");
            c.label(text,left+(narrow?99:173)+ch*(narrow?102:124),row,narrow?100:121,22,
                    channel_ink[ch],narrow?C::caption:C::body);
        }
    }else c.label(L"Sin energía en este rango",left,row,230,22,muted,C::body);
    if(p.w>630){
        if(f.dropped_frames||f.gaps)wcscpy_s(text,L"FFT · Historial incompleto");
        else swprintf_s(text,L"Hann   ·   FFT %u   ·   %.2f Hz/bin",f.fft_size,axis.step);
        c.label(text,right-220,row,220,22,f.dropped_frames||f.gaps?warning:muted,C::caption,true);
    }
    if(view.held||layout.compact()){
        c.box(left+6,top+6,157,22,panel);
        c.label(view.held?L"FFT CONGELADA":L"Esc   ·   Volver al EQ",left+6,top+6,157,22,
                view.held?warning:muted,C::caption,true);
    }
}
}
