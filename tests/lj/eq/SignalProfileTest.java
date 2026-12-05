package lj.eq;
import javax.sound.sampled.AudioFormat;
import java.nio.ByteBuffer;
import java.util.List;
import java.util.concurrent.Flow;
public final class SignalProfileTest {
    static void check(boolean ok,String msg){if(!ok)throw new AssertionError(msg);}
    public static void main(String[] args) {
        check(new SignalFormat(44100,16,2).kbps()==1411.2,"CD PCM");
        check(new SignalFormat(192000,24,2).kbps()==9216,"Hi-Res PCM");
        check(new SignalFormat(96000,24,1).kbps()==2304,"mono PCM");
        check(SignalFormat.bufferMs(5760,new AudioFormat(48000,24,2,true,false))==20,"buffer");
        int count=0;
        for(int n=5;n<=12;n++)for(var p:Equalizer.Preset.values()){
            Equalizer eq=new Equalizer(n);eq.applyListeningPreset(p);
            check(eq.bandCount()==n&&eq.preset==p,"profile");
            for(double hz:new double[]{30,80,300,1000,3600,11500,19000})check(Double.isFinite(eq.outputDb(hz)),"finite response");
            if(p==Equalizer.Preset.FLAT)check(eq.preampDb==0,"flat unity");
            else check(eq.preampDb<=0,"headroom");
            check(Session.encode(eq).equals(Session.encode(Session.decode(Session.encode(eq)))),"profile persistence");count++;
        }
        var limited=new Updates.LimitedBody();boolean[] cancelled={false};
        limited.onSubscribe(new Flow.Subscription(){public void request(long n){}public void cancel(){cancelled[0]=true;}});
        limited.onNext(List.of(ByteBuffer.allocate(262145)));
        check(cancelled[0]&&limited.getBody().toCompletableFuture().isCompletedExceptionally(),"oversize update cancelled");
        System.out.println("OK: PCM rate, buffer, "+count+" profile/count combinations, bounded update response");
    }
}
