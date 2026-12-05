package lj.eq;
import javax.swing.*;
public final class ProTest {
    static void check(boolean b,String m){if(!b)throw new AssertionError(m);}
    public static void main(String[] args)throws Exception{
        for(int n=5;n<=12;n++){Equalizer eq=new Equalizer(n);eq.setPreamp(-6);check(eq.bandCount()==n,"count "+n);check(Session.encode(eq).equals(Session.encode(Session.decode(Session.encode(eq)))),"session "+n);}
        Equalizer eq=new Equalizer(12);eq.setPreamp(-6);byte[] pcm=new byte[SignalMeter.N*6],out=new byte[pcm.length];int bin=128;int rate=48000;
        for(int i=0;i<SignalMeter.N;i++){int v=(int)Math.round(.5*8388608*Math.sin(2*Math.PI*bin*i/SignalMeter.N));for(int j=0;j<3;j++)pcm[i*6+j]=(byte)(v>>(8*j));}
        AudioProcessor dsp=new AudioProcessor(rate,2,new AudioProcessor.Curve(eq));check(!dsp.process(pcm,SignalMeter.N,3,out,3,2,new AudioProcessor.Curve(eq)),"no clip");
        SignalMeter meter=new SignalMeter();meter.feed(out,SignalMeter.N,3,2,rate);var a=meter.reading;check(Math.abs(a.left()+12.0206)<.001,"24-bit preamp "+a.left());check(a.right()<-150,"stereo isolation");int peak=1;for(int k=2;k<a.spectrum().length;k++)if(a.spectrum()[k]>a.spectrum()[peak])peak=k;check(peak==bin,"FFT peak "+peak);check(Math.abs(a.spectrum()[peak]+18.0412)<.01,"FFT amplitude");
        check(Updates.compare("v0.10.0","0.9.0")>0,"semver");check(Updates.compare("v0.3.0","0.3.0")==0,"same version");check(Updates.compare("v0.2.9","0.3.0")<0,"older version");
        SwingUtilities.invokeAndWait(()->{try{Main.theme();Editor e=new Editor(new Equalizer(8));for(int n=5;n<=12;n++){e.eq.setBandCount(n);check(e.mode.getText().equals(n+" bandas"),"selector");StudioTest.render(e,888,568,null);StudioTest.render(e,1280,780,null);}e.transport.player.close();}catch(Exception e){throw new RuntimeException(e);}});
        System.out.println("OK: 5–12 bands, 24-bit preamp, stereo sample peaks, FFT tone/amplitude, version ordering, responsive layouts");
    }
}
