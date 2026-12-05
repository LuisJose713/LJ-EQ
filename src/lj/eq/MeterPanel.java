package lj.eq;
import javax.swing.*;
import java.awt.*;
import static lj.eq.Style.*;
final class MeterPanel extends JPanel {
    final SignalMeter meter; final Timer refresh=new Timer(70,e->repaint());
    MeterPanel(SignalMeter m){meter=m;setBackground(BG);setPreferredSize(new Dimension(860,460));}
    @Override public void addNotify(){super.addNotify();refresh.start();}
    @Override public void removeNotify(){refresh.stop();super.removeNotify();}
    @Override protected void paintComponent(Graphics raw){super.paintComponent(raw);Graphics2D g=graphics(raw);int w=getWidth(),h=getHeight(),x=50,y=62,r=w-25,b=h-164;
        text(g,"ANALIZADOR FFT · 4096 muestras",medium(18),TXT,20,28);text(g,"Espectro mono de salida · pico y RMS L/R · 4096 muestras",regular(12),SOFT,20,48);
        for(int d=0;d>=-90;d-=15){int yy=y+(int)((-d)/90.0*(b-y));line(g,LINE,1,x,yy,r,yy);text(g,""+d,mono(11),MUTED,12,yy+4);}
        for(int f:new int[]{20,50,100,200,500,1000,2000,5000,10000,20000}){int xx=x+(int)(Math.log(f/20.)/Math.log(1000)*(r-x));line(g,LINE,1,xx,y,xx,b);text(g,f>=1000?(f/1000)+"k":""+f,mono(10),SOFT,xx-8,b+17);}
        SignalMeter.Reading a=meter.reading;if(a!=null){g.setColor(LIME);int px=-1,py=0;for(int xx=x;xx<=r;xx++){double freq=20*Math.pow(1000,(xx-x)/(double)(r-x));int k=Math.max(1,Math.min(a.spectrum().length-1,(int)Math.round(freq*SignalMeter.N/a.rate())));int yy=y+(int)(-Math.max(-90,Math.min(0,a.spectrum()[k]))/90*(b-y));if(px>=0)g.drawLine(px,py,xx,yy);px=xx;py=yy;}}
        for(int i=0;i<2;i++){double v=a==null?-90:i==0?a.left():a.right(), rms=a==null?-90:i==0?a.rmsLeft():a.rmsRight();int yy=h-82+i*36; int width=Math.max(1,r-x-235); text(g,i==0?"L":"R",mono(13),TXT,20,yy+12);g.setColor(PANEL);g.fillRoundRect(x,yy,width,14,6,6);g.setColor(v>=-.1?BANDS[0]:LIME);g.fillRoundRect(x,yy,(int)(width*Math.max(0,Math.min(1,(rms+60)/60))),14,6,6);int mark=x+(int)(width*Math.max(0,Math.min(1,(v+60)/60)));line(g,TXT,2,mark,yy-2,mark,yy+16);text(g,a==null?"—":String.format(java.util.Locale.ROOT,"Pico %6.1f  RMS %6.1f dBFS",v,rms),mono(11),SOFT,r-225,yy+12);}
        double corr = a == null ? Double.NaN : a.correlation();
        text(g, "Fase L/R", medium(12), TXT, 20, h-105);
        text(g, Double.isFinite(corr) ? String.format(java.util.Locale.ROOT,"%+.2f · %s",corr,corr<-.2?"Riesgo de cancelación en mono":corr>.8?"Alta coincidencia":"Separación estéreo") : "Sin medición válida (silencio o canal ausente)", mono(11), Double.isFinite(corr)&&corr<-.2?BANDS[0]:SOFT, 105, h-105);
        g.dispose();}
}
