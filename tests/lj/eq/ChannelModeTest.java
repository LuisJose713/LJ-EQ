package lj.eq;
import java.nio.file.*;
import java.util.Arrays;
public final class ChannelModeTest {
    static void check(boolean ok, String message) { if (!ok) throw new AssertionError(message); }
    static byte[] pcm(int frames,int bits,int channels,int left,int right) {
        int w=bits/8; byte[] data=new byte[frames*w*channels];
        for(int f=0;f<frames;f++) for(int c=0;c<channels;c++) for(int k=0;k<w;k++) data[(f*channels+c)*w+k]=(byte)((c==0?left:right)>>(8*k));
        return data;
    }
    public static void main(String[] args)throws Exception {
        int cases=0;
        for(int rate:new int[]{44100,48000,88200,96000,176400,192000}) for(int bits:new int[]{16,24}) for(var mode:Equalizer.Channels.values()) {
            int w=bits/8, a=1<<(bits-3), b=-a/2;
            Equalizer eq=new Equalizer(8);eq.setSampleRate(rate);eq.setChannelMode(mode);
            var curve=new AudioProcessor.Curve(eq);byte[] in=pcm(32,bits,2,a,b),out=new byte[in.length];
            check(!new AudioProcessor(rate,2,curve).process(in,32,w,out,w,2,curve),"clip");
            int[] expected=switch(mode){case STEREO->new int[]{a,b};case MONO->new int[]{(a+b)/2,(a+b)/2};case LEFT->new int[]{a,a};case RIGHT->new int[]{b,b};case SWAP->new int[]{b,a};};
            check(Arrays.equals(out,pcm(32,bits,2,expected[0],expected[1])),"routing "+mode);
            byte[] mono=pcm(32,bits,1,a,0);check(!new AudioProcessor(rate,1,curve).process(mono,32,w,out,w,2,curve),"mono clip");check(Arrays.equals(out,pcm(32,bits,2,a,a)),"mono source");
            check(Session.decode(Session.encode(eq)).channelMode==mode,"session"); cases++;
        }
        Equalizer eq=new Equalizer(8); var initial=new AudioProcessor.Curve(eq); AudioProcessor dsp=new AudioProcessor(48000,2,initial);
        eq.setChannelMode(Equalizer.Channels.MONO);var mono=new AudioProcessor.Curve(eq);int n=960;byte[] input=pcm(n,16,2,12000,0),output=new byte[input.length];
        dsp.process(input,n,2,output,2,2,mono);
        check(AudioProcessor.readPcm(output,0,2)>11980,"transition start");check(AudioProcessor.readPcm(output,(n-1)*4,2)==6000,"transition end");check(AudioProcessor.readPcm(output,(n-1)*4+2,2)==6000,"transition end R");
        Path dir=Files.createTempDirectory("ljeq-mode");Path file=dir.resolve("test.ljeq");try{for(var mode:Equalizer.Channels.values()){eq.setChannelMode(mode);Profiles.save(file,eq);var target=new Equalizer(5);Profiles.apply(target,Profiles.read(file));check(target.channelMode==mode,"profile");}}finally{Files.deleteIfExists(file);Files.deleteIfExists(dir);}
        System.out.println("OK: "+cases+" routing combinations, mono source, mode transition and profile persistence");
    }
}
