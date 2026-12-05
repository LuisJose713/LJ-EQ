import java.io.*;
import java.nio.file.*;
import javax.sound.sampled.*;

/** Deterministic synthetic PCM tone/chord for smoke testing. No third-party music. */
public class GenerateDemo {
    public static void main(String[] args) throws IOException {
        int rate=48000, frames=rate*4; byte[] pcm=new byte[frames*4];
        double[] hz={110,164.8138,220,329.6276,440,659.2551,880,1320,2640,5280};
        for(int i=0;i<frames;i++) {
            double t=i/(double)rate, envelope=Math.min(1,Math.min(t/.05,(4-t)/.12));
            double l=0,r=0;
            for(int k=0;k<hz.length;k++) {
                double weight=.06/Math.sqrt(k+1), p=2*Math.PI*hz[k]*t;
                l+=weight*Math.sin(p); r+=weight*Math.sin(p+.12*k);
            }
            int a=(int)Math.round(32767*envelope*l), b=(int)Math.round(32767*envelope*r);
            pcm[4*i]=(byte)a; pcm[4*i+1]=(byte)(a>>8); pcm[4*i+2]=(byte)b; pcm[4*i+3]=(byte)(b>>8);
        }
        Path out=Path.of(args[0]); Files.createDirectories(out.toAbsolutePath().getParent());
        try(AudioInputStream audio=new AudioInputStream(new ByteArrayInputStream(pcm),new AudioFormat(rate,16,2,true,false),frames)) {
            AudioSystem.write(audio,AudioFileFormat.Type.WAVE,out.toFile());
        }
    }
}
