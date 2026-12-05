package lj.eq;
import java.util.Arrays;
import java.nio.file.*;
public final class StereoTest {
    static void check(boolean b,String m){if(!b)throw new AssertionError(m);}
    static void near(double a,double b){check(Math.abs(a-b)<1e-9,a+" != "+b);}
    public static void main(String[] args)throws Exception {
        int cases=0;
        for(int w:new int[]{0,25,50,100,125,150}) for(int b:new int[]{-100,-50,0,50,100}) for(var mode:Equalizer.Channels.values()) {
            var s=new StereoControls(b,w);
            for(double l:new double[]{-1,0,1})for(double r:new double[]{-1,0,1})for(int c=0;c<2;c++)check(Math.abs(s.route(mode,c,2,l,r))<=1+1e-12,"matrix peak"); cases++;
        }
        var st=Equalizer.Channels.STEREO;
        near(new StereoControls(0,0).route(st,0,2,.8,.2),.5);
        near(new StereoControls(100,100).route(st,0,2,.8,.2),0);
        near(new StereoControls(100,100).route(st,1,2,.8,.2),.2);
        near(new StereoControls(0,150).route(st,0,2,1,-1),1);
        for(int rate:new int[]{44100,48000,96000,192000}) for(int bits:new int[]{16,24}) {
            int n=rate/50, k=1<<(bits-3), bytes=bits/8; var eq=new Equalizer(8);eq.setSampleRate(rate);eq.setStereoControls(100,100);
            var c=new AudioProcessor.Curve(eq);byte[] in=ChannelModeTest.pcm(n,bits,2,k,k/2), out=new byte[in.length];
            check(!new AudioProcessor(rate,2,c).process(in,n,bytes,out,bytes,2,c),"clip");check(Arrays.equals(out,ChannelModeTest.pcm(n,bits,2,0,k/2)),"PCM balance");
        }
        var m=new SignalMeter();int n=SignalMeter.N;
        m.feed(ChannelModeTest.pcm(n,16,2,1000,1000),n,2,2,48000);near(m.reading.correlation(),1);
        m.feed(ChannelModeTest.pcm(n,16,2,1000,-1000),n,2,2,48000);near(m.reading.correlation(),-1);
        m.feed(new byte[n*4],n,2,2,48000);check(Double.isNaN(m.reading.correlation()),"silence correlation");
        var eq=new Equalizer(8);eq.setStereoControls(-35,125);check(Session.decode(Session.encode(eq)).width==125,"session");
        Path dir=Files.createTempDirectory("ljeq-stereo"),file=dir.resolve("stereo.ljeq");try{Profiles.save(file,eq);var loaded=Profiles.read(file);var target=new Equalizer();Profiles.apply(target,loaded);check(target.balance==-35&&target.width==125,"profile");}finally{Files.deleteIfExists(file);Files.deleteIfExists(dir);}
        System.out.println("OK: "+cases+" bounded stereo matrices, PCM balance, phase correlation, saved controls");
    }
}
