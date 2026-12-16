#pragma once
#include <ljeq/studio_analysis.hpp>
#include <cwchar>
#include <span>

// Shared geometry for the Win32 controls, pointer hit testing and drawing.
namespace studio_ui::analysis_view {
using namespace palette;
namespace signal=ljeq::analysis;
inline constexpr int width=1080,height=650;
inline constexpr int left=80,top=164,right=708,bottom=415;
inline constexpr COLORREF channel_ink[]{aqua,RGB(143,171,255)};
struct Control {int x,y,w,h;const wchar_t* name;};
inline constexpr Control controls[]{
    {380,99,75,32,L"Todo"},{461,99,82,32,L"Graves"},{549,99,82,32,L"Medios"},{637,99,80,32,L"Agudos"},
    {788,19,124,36,L"Congelar"},{922,19,138,36,L"Reiniciar picos"},
    {155,99,96,32,L"Izquierda"},{257,99,96,32,L"Derecha"}
};
inline constexpr unsigned freeze=4,reset=5,trace=6;
struct Display {
    signal::Levels levels{};
    ljeq_spectrum_v1 fft{};
    ljeq_loudness_v1 loud{};
    const wchar_t* source=L"Sin señal";
    wchar_t endpoint[256]{};
    double correlation=0,cursor=-1;
    unsigned band=0,channels=3;
    bool frozen=false;
    bool active() const noexcept {return levels.channel[0].valid||levels.channel[1].valid||signal::valid(fft);}
    bool selected(unsigned i) const noexcept {
        return i>=trace?(channels&(1u<<(i-trace)))!=0:i==band||(i==freeze&&frozen);
    }
    void toggle_trace(unsigned i) noexcept {
        const auto bit=1u<<(i-trace);
        channels=channels==bit?3:channels^bit;
    }
    const wchar_t* name(unsigned i) const noexcept {return i==freeze&&frozen?L"Reanudar":controls[i].name;}
};
inline double db(double x){return x>0?20.*std::log10(x):-INFINITY;}
inline void number(wchar_t (&s)[64],double v,bool ready=true){
    if(!ready||std::isnan(v)||v==INFINITY)wcscpy_s(s,L"—");
    else if(v==-INFINITY)wcscpy_s(s,L"−∞");
    else swprintf_s(s,L"%.1f",v);
}

template<class C>
void button(C& c,const Display& d,unsigned i,float x,float y,bool focus,bool down,bool enabled,bool hot=false){
    const auto& b=controls[i];
    const bool on=d.selected(i);
    if(i>=trace){
        const auto ink=on?channel_ink[i-trace]:disabled;
        c.surface(x,y,float(b.w),float(b.h),hot||down?hover:rail,focus?silver:on?outline:rule,6);
        c.line(x+9,y+16,x+23,y+16,ink,on?2.5f:1.f);
        c.label(d.name(i),x+26,y,b.w-30,float(b.h),ink,C::caption,true);
        return;
    }
    const auto ink=on&&i==freeze?warning:aqua;
    c.surface(x,y,float(b.w),float(b.h),down||hot?hover:on?(i==freeze?selected:active):raised,focus?silver:on?ink:outline,6);
    c.label(d.name(i),x,y,float(b.w),float(b.h),!enabled?disabled:on?ink:silver,C::body,true);
}

template<class C>
void spectrum_panel(C& c,const Display& d){
    const auto& f=d.fft;
    const signal::Axis axis(f,signal::bands[d.band]);
    wchar_t text[100]{},v[64]{};
    c.surface(20,82,716,434,panel,rule);
    c.label(L"Espectro",40,97,126,34,silver,C::value);
    c.surface(left,top,right-left,bottom-top,inset,rule,2);
    const auto x=[&](double hz){return left+float(axis.fraction(hz))*(right-left);};
    const auto y=[](double mag){return top-float(std::clamp(db(mag),-100.,0.))*(bottom-top)/100.f;};
    c.label(L"dBFS",28,137,48,18,muted,C::caption,true);
    for(int tick=0;tick<=10;++tick){
        const float row=top+float(bottom-top)*tick/10;
        if(tick&&tick<10)c.line(left,row,right,row,tick%2?rail:rule);
        if(tick%2==0){
            swprintf_s(text,L"%d",-tick*10);
            c.label(text,29,row-10,44,20,muted,C::caption,true);
        }
    }
    float last=-100;
    for(int hz:{20,25,30,40,50,60,80,100,125,160,200,250,300,400,500,600,800,1000,
                1250,1500,2000,2500,3000,4000,5000,6000,7000,8000,9000,10000,12000,14000,16000,18000,20000}){
        if(hz<axis.range.low||hz>axis.range.high)continue;
        const float col=x(hz);
        const bool standard=hz==20||hz==50||hz==100||hz==200||hz==500||
                            hz==1000||hz==2000||hz==5000||hz==10000||hz==20000;
        const bool major=d.band?col-last>48&&(right-col>46||hz==axis.range.high):standard;
        c.line(col,top,col,bottom,major?rule:rail);
        if(major){
            if(hz>=1000)swprintf_s(text,L"%gk",hz/1000.);
            else swprintf_s(text,L"%d",hz);
            c.label(text,col-23,bottom+4,46,20,muted,C::caption,true);
            last=col;
        }
    }
    c.line(38,449,718,449,rule);
    if(!axis.step){
        c.box(132,248,525,85,inset);
        c.label(L"Esperando señal",left,257,right-left,36,silver,C::value,true);
        c.label(L"Usa la salida de Windows o activa la prueba interna desde el EQ.",left,296,right-left,26,muted,C::body,true);
        c.label(L"Sin espectro disponible",43,460,420,42,muted,C::body);
        return;
    }
    // Draw actual bin centres. The cursor and its labels use the same bin.
    std::array<D2D1_POINT_2F,LJEQ_SPECTRUM_MAX_BINS+2> points{};
    for(int ch=1;ch>=0;--ch){
        if(!(d.channels&(1u<<ch)))continue;
        const auto* values=ch?f.right:f.left;
        unsigned n=0;
        // Keep the highest real bin in each two-DIP column. Reduces overdraw
        // at the right of the log scale without losing narrow peaks.
        int column=-1;
        for(unsigned i=axis.first;i<=axis.last;++i){
            const D2D1_POINT_2F p{x(i*axis.step),y(signal::magnitude(values[i]))};
            const int next=int(p.x*.5f);
            if(next!=column){points[n++]=p;column=next;}
            else if(p.y<points[n-1].y)points[n-1]=p;
        }
        points[n]={points[n-1].x,bottom};points[n+1]={points[0].x,bottom};
        c.path({points.data(),n+2},channel_ink[ch],true,1,.105f);
        c.path({points.data(),n},channel_ink[ch],false,1.65f);
        if(n==1)c.circle(points[0].x,points[0].y,3,channel_ink[ch],inset,1);
    }
    const unsigned bin=d.cursor<0?axis.strongest(f,d.channels):axis.nearest(d.cursor);
    if(bin){
        const float col=x(bin*axis.step);
        c.line(col,top,col,bottom,selection,1);
        for(int ch=1;ch>=0;--ch){
            if(!(d.channels&(1u<<ch)))continue;
            const double mag=signal::magnitude(ch?f.right[bin]:f.left[bin]);
            if(db(mag)>=-100)c.circle(col,y(mag),4,channel_ink[ch],inset,1.5f);
            number(v,db(mag));
            swprintf_s(text,L"%ls   %ls dBFS",ch?L"R":L"L",v);
            c.label(text,219+ch*136,465,136,32,channel_ink[ch],C::body);
        }
        swprintf_s(text,L"%.1f Hz",bin*axis.step);
        c.label(d.cursor<0?L"MÁXIMO VISIBLE":L"CURSOR",42,455,172,20,muted,C::caption);
        c.label(text,42,474,170,30,selection,C::value);
    }else c.label(L"Sin energía en este rango",42,461,383,40,muted,C::body);
    swprintf_s(text,L"Hann   ·   FFT %u   ·   %.2f Hz/bin",f.fft_size,axis.step);
    c.label(text,494,466,226,30,muted,C::caption,true);
}

template<class C>
void level_panel(C& c,const Display& d){
    c.surface(752,82,308,434,panel,rule);
    c.label(L"Niveles",772,97,78,34,silver,C::value);
    c.label(L"dBFS",849,101,49,30,muted,C::caption);
    c.label(L"0 VU ≈ −18 dBFS RMS",906,100,143,30,muted,C::caption,true);
    wchar_t s[64]{};
    for(int ch=0;ch<2;++ch){
        const auto& m=d.levels.channel[ch];
        const int row=140+ch*183;
        const auto color=channel_ink[ch];
        c.surface(768,row,276,170,inset,rule,7);
        c.label(ch?L"R":L"L",779,row+5,23,28,color,C::value,true);
        // Linear deflection relative to +3 VU at the right stop.
        const auto polar=[&](double ratio,float radius){
            const double a=1.94*std::clamp(ratio,0.,1.)-.97;
            return D2D1_POINT_2F{906+radius*float(std::sin(a)),row+95-(radius-10)*float(std::cos(a))};
        };
        const auto scale=[](double vu){return std::pow(10.,(vu-3.)/20.);};
        for(int i=0;i<64;++i){
            auto a=polar(i/64.,79),b=polar((i+1)/64.,79);
            c.line(a.x,a.y,b.x,b.y,i/64.<scale(0)?steel:overload,2);
        }
        for(int vu:{-20,-10,-7,-5,-3,-2,-1,0,1,2,3}){
            const bool major=vu==-20||vu==-10||vu==-5||vu==-3||vu==0||vu==3;
            auto a=polar(scale(vu),79),b=polar(scale(vu),major?69.f:74.f),t=polar(scale(vu),93);
            const auto ink=vu>0?overload:muted;
            c.line(a.x,a.y,b.x,b.y,ink,major?1.5f:1.f);
            if(major){
                swprintf_s(s,vu>0?L"+%d":L"%d",vu);
                c.label(s,t.x-14,t.y-8,28,17,ink,C::caption,true);
            }
        }
        c.label(L"VU",997,row+9,40,20,muted,C::caption,true);
        if(m.valid){
            auto tip=polar(scale(db(m.smooth)+18),78);
            c.line(906,row+95,tip.x,tip.y,color,2);
        }
        c.circle(906,row+95,5,raised,m.valid?color:steel,1.5f);
        for(int j=0;j<3;++j){
            const double value=j==0?db(m.rms):j==1?m.peak:m.held;
            number(s,value,m.valid);
            const int x=777+j*86;
            c.label(j==0?L"RMS":j==1?L"PICO":L"RET. 2 s",x,row+120,86,18,muted,C::caption,true);
            c.label(s,x,row+136,86,27,m.valid&&value>=0?overload:j==2?selection:silver,C::value,true);
        }
        for(int i=0;i<52;++i){
            const float x=776+i*5;
            c.box(x,row+107,4,7,rule);
            if(m.valid&&m.peak>-60.+60.*i/52)c.box(x,row+107,4,7,i>49?overload:i>43?warning:color);
        }
        if(m.valid&&m.held>=-60){
            const auto pos=std::clamp((m.held+60)/60,0.,1.);
            c.box(776+float(pos*256),row+104,3,13,m.held>=0?overload:selection);
        }
    }
}

template<class C>
void paint(C& c,const Display& d){
    c.clear(canvas);
    c.box(0,0,width,72,rail);c.box(0,71,width,1,rule);
    constexpr int bars[]={9,21,33,16,25,10};
    for(int i=0;i<6;++i)c.box(24+i*6,36-bars[i]*.5f,3,bars[i],i<4?aqua:spectrum);
    c.label(L"Análisis de señal",76,13,235,46,silver,C::title);
    const auto state=d.frozen?warning:d.active()?aqua:muted;
    c.circle(326,36,4,state,state,1);
    c.label(d.frozen?L"CONGELADO":d.active()?L"EN VIVO":L"EN ESPERA",340,23,96,26,state,C::caption);
    c.line(442,20,442,52,rule);
    c.label(*d.endpoint?d.endpoint:L"Salida de Windows",460,13,311,24,silver,C::body);
    wchar_t s[64]{};
    const bool loss=d.fft.gaps||d.fft.dropped_frames||(d.loud.flags&(LJEQ_LOUD_LOSS|LJEQ_LOUD_OVERFLOW));
    if(loss)wcscpy_s(s,L"Historial incompleto · revisa la señal");
    else if(signal::valid(d.fft))swprintf_s(s,L"%ls   ·   %g kHz",d.source,d.fft.rate/1000.);
    else swprintf_s(s,L"%ls",d.source);
    c.label(s,460,36,311,21,loss?warning:muted,C::caption);
    spectrum_panel(c,d);
    level_panel(c,d);
    c.surface(20,532,716,98,panel,rule);
    const auto& loud=d.loud;
    const bool provisional=(loud.flags&LJEQ_LOUD_R_READY)&&!(loud.flags&LJEQ_LOUD_R_60S);
    const wchar_t* legends[]{L"Momentánea",L"Corto plazo",L"Integrada",provisional?L"Rango provisional":L"Rango"};
    const double values[]{loud.momentary,loud.short_term,loud.integrated,loud.range};
    const unsigned ready[]{LJEQ_LOUD_M_READY,LJEQ_LOUD_S_READY,LJEQ_LOUD_I_READY,LJEQ_LOUD_R_READY};
    for(int i=0;i<4;++i){
        const int x=20+i*179;
        if(i)c.line(x,550,x,612,rule);
        c.label(legends[i],x,544,179,24,muted,C::body,true);
        number(s,values[i],(loud.flags&ready[i])!=0);
        c.instrument_number(s,x,569,179,30,i==3&&provisional?warning:silver);
        c.label(i==3?L"LU":L"LUFS",x,599,179,20,muted,C::caption,true);
    }
    c.surface(752,532,308,98,panel,rule);
    c.label(L"Correlación L/R",773,542,168,31,silver,C::body);
    const auto& lr=d.levels.channel;
    const bool measured=lr[0].valid&&lr[1].valid&&lr[0].rms>0&&lr[1].rms>0&&std::isfinite(d.correlation);
    const auto corr=measured?std::clamp(d.correlation,-1.,1.):0.;
    if(measured)swprintf_s(s,L"%+.2f",corr);else wcscpy_s(s,L"—");
    c.instrument_number(s,968,541,77,33,corr<0?warning:aqua);
    c.box(778,582,256,7,raised);
    if(measured){
        const auto end=906+float(corr*128);
        c.box(std::min(end,906.f),582,std::abs(end-906),7,corr<0?warning:aqua);
        c.box(end-1,578,2,15,silver);
    }
    c.line(906,579,906,592,steel);
    for(int i=0;i<3;++i)c.label(i==0?L"−1":i==1?L"0":L"+1",761+i*128,596,34,20,muted,C::caption,true);
}
}
