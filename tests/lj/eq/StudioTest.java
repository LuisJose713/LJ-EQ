package lj.eq;
import javax.swing.*;
import java.awt.*;
import java.awt.image.BufferedImage;
import javax.imageio.ImageIO;
import java.io.File;
public final class StudioTest {
    static void check(boolean b,String msg){if(!b)throw new AssertionError(msg);}
    static void layout(Container c){c.doLayout();for(Component x:c.getComponents())if(x instanceof Container p)layout(p);}
    static void render(Editor e,int w,int h,String target)throws Exception{
        e.setSize(w,h);layout(e);check(e.graph.getWidth()>440 && e.graph.getHeight()>155,"graph size "+w+"x"+h+": "+e.graph.getSize());
        for(ParameterRow p:e.parameters)check(p.slider.getHeight()>=13,"controls fit");
        BufferedImage img=new BufferedImage(w,h,BufferedImage.TYPE_INT_RGB);Graphics2D g=img.createGraphics();e.printAll(g);g.dispose();
        if(target!=null) ImageIO.write(img,"png",new File(target));
    }
    public static void main(String[] args)throws Exception{
        for(int n:new int[]{5,8,12}){
            Equalizer eq=new Equalizer(n);check(eq.activeCount()==n,"band count");
            for(double f:new double[]{20,1000,20000})check(eq.outputDb(f)==0,"flat");
            for(int i=0;i<n;i++){eq.select(i);eq.setKind(Equalizer.Kind.BELL);eq.move(1000,12);}
            check(Math.abs(eq.outputDb(1000)-12*n)<1e-5,"all filters cascade");
            String state=Session.encode(eq);check(state.equals(Session.encode(Session.decode(state))),"session round trip "+n);
            eq.setBypass(true);check(eq.outputDb(1000)==0,"bypass");
        }
        SwingUtilities.invokeAndWait(()->{try{
            Main.theme();Equalizer eq=new Equalizer(8);Editor editor=new Editor(eq);
            for(int n:new int[]{8,12,5,12,8}){
                eq.setBandCount(n);check(editor.mode.getText().equals(n+" bandas"),"mode updates");
                editor.chips[n-1].doClick(0);check(eq.selected==n-1,"last chip works");
                render(editor,888,568,null);render(editor,1280,780,null);
            }
            eq.setBandCount(12);eq.apply(Equalizer.Preset.CONTOUR);eq.select(6);
            if(args.length>0)render(editor,1280,780,args[0]);
            eq.apply(Equalizer.Preset.FLAT); for(int i=0;i<12;i++){eq.select(i);eq.setKind(Equalizer.Kind.BELL);eq.move(1000,12);}
            render(editor,1280,780,null);check(Math.abs(editor.graph.node(11).getY()-editor.graph.plane().getMinY())<1.2,"144 dB fits");
            editor.transport.player.close();
        }catch(Exception x){throw new RuntimeException(x);}});
        System.out.println("OK: 5/8/12 real filters, sessions, live mode switching, layouts, 144 dB chart");
    }
}
