package lj.eq;

import javax.sound.sampled.*;
import javax.swing.SwingUtilities;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.AtomicReference;
import java.util.function.BooleanSupplier;

public final class AudioTest {
    static void check(boolean ok, String message) { if (!ok) throw new AssertionError(message); }
    static byte[] tone(int rate, int width, int channels, double level) {
        byte[] pcm = new byte[rate * width * channels]; int scale = 1 << (width * 8 - 1);
        for (int i = 0; i < rate; i++) {
            int value = (int)Math.round(scale * level * Math.sin(2 * Math.PI * 1000 * i / rate));
            for (int k = 0; k < width; k++) pcm[i*width*channels+k] = (byte)(value >> (8*k));
        }
        return pcm;
    }
    static double power(byte[] pcm, int width, int channels) {
        double sum = 0; int stride = width*channels;
        for (int i = pcm.length/2; i < pcm.length; i += stride) { double x = AudioProcessor.readPcm(pcm,i,width); sum += x*x; }
        return sum;
    }
    private static void dsp() {
        for (int rate : new int[]{44100,48000,96000,192000}) for (int width : new int[]{2,3}) {
            Equalizer eq = new Equalizer(); eq.setSampleRate(rate); byte[] pcm = tone(rate,width,2,.18), out = new byte[pcm.length];
            AudioProcessor.Curve flat = new AudioProcessor.Curve(eq); AudioProcessor dsp = new AudioProcessor(rate,2,flat);
            dsp.process(pcm,rate,width,out,width,2,flat); check(Arrays.equals(pcm,out), "sample-exact neutral");
            eq.set(Equalizer.Param.GAIN,6); AudioProcessor.Curve boosted = new AudioProcessor.Curve(eq);
            dsp.process(pcm,rate,width,out,width,2,boosted); double db = 10*Math.log10(power(out,width,2)/power(pcm,width,2));
            check(Math.abs(db-6)<.004, "measured boost: "+db);
            for(int at=width; at<out.length; at+=2*width) check(AudioProcessor.readPcm(out,at,width)==0,"channel isolation");
            eq.setBypass(true); AudioProcessor.Curve bypass = new AudioProcessor.Curve(eq);
            dsp.process(pcm,rate,width,out,width,2,bypass); int tail=(rate/10)*2*width;
            check(Arrays.equals(pcm,tail,pcm.length,out,tail,out.length),"bypass after crossfade");
            eq.setBypass(false); eq.set(Equalizer.Param.GAIN,12); AudioProcessor.Curve hot = new AudioProcessor.Curve(eq);
            check(dsp.process(tone(rate,width,2,.7), rate,width,out,width,2,hot),"overload is reported");
        }
        for(int n:new int[]{8,12}) {
            Equalizer expanded=new Equalizer(n); expanded.select(n-1); expanded.setKind(Equalizer.Kind.BELL); expanded.move(1000,6);
            AudioProcessor.Curve curve=new AudioProcessor.Curve(expanded); byte[] in=tone(48000,3,2,.15), out=new byte[in.length];
            new AudioProcessor(48000,2,curve).process(in,48000,3,out,3,2,curve);
            check(Math.abs(10*Math.log10(power(out,3,2)/power(in,3,2))-6)<.004,"last expanded band affects PCM: "+n);
        }
        Equalizer eq = new Equalizer(); AudioProcessor.Curve flat=new AudioProcessor.Curve(eq);
        byte[] mono=tone(48000,3,1,.2), stereo=new byte[48000*4]; new AudioProcessor(48000,1,flat).process(mono,48000,3,stereo,2,2,flat);
        for (int i=0;i<48000;i++) {
            int actual=AudioProcessor.readPcm(stereo,4*i,2), expected=(int)Math.round(AudioProcessor.readPcm(mono,3*i,3)/256.0);
            check(actual==expected && actual==AudioProcessor.readPcm(stereo,4*i+2,2),"24 to 16 and mono to stereo");
        }
    }
    static class Capture implements WavPlayer.Sink {
        final AudioFormat format; final ByteArrayOutputStream pcm = new ByteArrayOutputStream(); final CountDownLatch closed=new CountDownLatch(1);
        Capture(WavPlayer.Track t){ format=new AudioFormat(t.rate(),t.bits(),t.channels(),true,false); }
        public AudioFormat format(){return format;}
        public void write(byte[] data,int size,BooleanSupplier live) throws Exception { pcm.write(data,0,size); }
        public void finish(BooleanSupplier live) {}
        public void close(){closed.countDown();}
    }
    private static WavPlayer.View until(BlockingQueue<WavPlayer.View> events, WavPlayer.State state) throws Exception {
        long end=System.nanoTime()+TimeUnit.SECONDS.toNanos(6);
        while(System.nanoTime()<end){ WavPlayer.View v=events.poll(100,TimeUnit.MILLISECONDS); if(v!=null && v.state()==state)return v; }
        throw new AssertionError("timeout " + state);
    }
    private static void player(File file) throws Exception {
        BlockingQueue<WavPlayer.View> events=new LinkedBlockingQueue<>(); AtomicReference<Capture> capture=new AtomicReference<>();
        Equalizer eq=new Equalizer(); WavPlayer p=new WavPlayer(eq,events::add,t->{ Capture c=new Capture(t); capture.set(c); return c; });
        SwingUtilities.invokeAndWait(()->p.load(file)); WavPlayer.View ready=until(events,WavPlayer.State.READY); check(ready.issue().isEmpty(),"track load");
        SwingUtilities.invokeAndWait(p::play); until(events,WavPlayer.State.PLAYING); check(until(events,WavPlayer.State.READY).issue().isEmpty(),"play full file");
        try (AudioInputStream in=AudioSystem.getAudioInputStream(file)){check(Arrays.equals(in.readAllBytes(),capture.get().pcm.toByteArray()),"full playback sample-exact");}
        SwingUtilities.invokeAndWait(()->p.load(new File(file.getParentFile(),"missing-file.wav"))); ready=until(events,WavPlayer.State.READY);
        check(!ready.issue().isEmpty() && ready.track().file().equals(file),"failed opening preserves prior track");
        SwingUtilities.invokeAndWait(p::close);
        CountDownLatch writing=new CountDownLatch(1), ended=new CountDownLatch(1); events.clear();
        WavPlayer stoppable=new WavPlayer(eq,events::add,t->new Capture(t){
            @Override public void write(byte[] b,int n,BooleanSupplier live) throws Exception { writing.countDown(); while(live.getAsBoolean()) Thread.sleep(3); }
            @Override public void close(){ended.countDown();}
        });
        SwingUtilities.invokeAndWait(()->stoppable.load(file)); until(events,WavPlayer.State.READY); SwingUtilities.invokeAndWait(stoppable::play);
        check(writing.await(4,TimeUnit.SECONDS),"opened output"); SwingUtilities.invokeAndWait(stoppable::stop); until(events,WavPlayer.State.READY);
        check(ended.await(4,TimeUnit.SECONDS),"stop releases output"); SwingUtilities.invokeAndWait(stoppable::close);
    }
    public static void main(String[] args) throws Exception {
        dsp(); player(new File(args[0]));
        AudioFormat fmt=new AudioFormat(44100,24,1,true,false); byte[] pcm=tone(44100,3,1,.2); Path tmp=Files.createTempFile("lj-eq-24bit-",".wav");
        try (AudioInputStream in=new AudioInputStream(new ByteArrayInputStream(pcm),fmt,44100)){ AudioSystem.write(in,AudioFileFormat.Type.WAVE,tmp.toFile()); }
        try { player(tmp.toFile()); } finally { Files.deleteIfExists(tmp); }
        System.out.println("OK: ±PCM conversion, exact flat/bypass, +6 dB at 1 kHz, L/R isolation, clipping, 16/24-bit WAV, stream, cancel, recovery; hardware mixers: "+AudioSystem.getMixerInfo().length);
    }
}
