package lj.eq;
import javax.swing.*;
import java.awt.*;
import static lj.eq.Style.*;
final class MeterPanel extends JPanel {
    final SignalMeter meter; final Timer refresh=new Timer(70,e->repaint());
    MeterPanel(SignalMeter m){meter=m;setBackground(BG);setPreferredSize(new Dimension(760,390));}
    @Override public void addNotify(){super.addNotify();refresh.start();}
    @Override public void removeNotify(){refresh.stop();super.removeNotify();}
    @Override protected void paintComponent(Graphics raw){super.paintComponent(raw);Graphics2D g=graphics(raw);int w=getWidth(),h=getHeight(),x=50,y=62,r=w-25,b=h-110;
        text(g,"ANALIZADOR FFT · 4096 muestras",medium(18),TXT,20,28);text(g,"Espectro mono de salida · dBFS · picos L/R · último bloque",regular(12),SOFT,20,48);
        for(int d=0;d>=-90;d-=15){int yy=y+(int)((-d)/90.0*(b-y));line(g,LINE,1,x,yy,r,yy);text(g,""+d,mono(11),MUTED,12,yy+4);}
        for(int f:new int[]{20,50,100,200,500,1000,2000,5000,10000,20000}){int xx=x+(int)(Math.log(f/20.)/Math.log(1000)*(r-x));line(g,LINE,1,xx,y,xx,b);text(g,f>=1000?(f/1000)+"k":""+f,mono(10),SOFT,xx-8,b+17);}
        SignalMeter.Reading a=meter.reading;if(a!=null){g.setColor(LIME);int px=-1,py=0;for(int xx=x;xx<=r;xx++){double freq=20*Math.pow(1000,(xx-x)/(double)(r-x));int k=Math.max(1,Math.min(a.spectrum().length-1,(int)Math.round(freq*SignalMeter.N/a.rate())));int yy=y+(int)(-Math.max(-90,Math.min(0,a.spectrum()[k]))/90*(b-y));if(px>=0)g.drawLine(px,py,xx,yy);px=xx;py=yy;}}
        for(int i=0;i<2;i++){double v=a==null?-90:i==0?a.left():a.right();int yy=h-72+i*30; text(g,i==0?"L":"R",mono(13),TXT,20,yy+12);g.setColor(PANEL);g.fillRoundRect(x,yy,r-x-76,14,6,6);g.setColor(v>=-.1?BANDS[0]:LIME);g.fillRoundRect(x,yy,(int)((r-x-76)*Math.max(0,Math.min(1,(v+60)/60))),14,6,6);text(g,a==null?"—":String.format(java.util.Locale.ROOT,"%.1f dB",v),mono(11),SOFT,r-66,yy+12);}
        g.dispose();}
}
