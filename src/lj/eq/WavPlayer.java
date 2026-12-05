package lj.eq;

import javax.sound.sampled.*;
import javax.swing.SwingUtilities;
import java.io.*;
import java.util.concurrent.*;
import java.util.function.*;

/** UI state lives on the event thread. One worker owns the current file and sound device. */
final class WavPlayer implements AutoCloseable {
    enum State { EMPTY, LOADING, READY, PLAYING }
    record Track(File file, int rate, int bits, int channels, long frames) {
        static Track inspect(File file) throws Exception {
            AudioFileFormat header = AudioSystem.getAudioFileFormat(file);
            if (!AudioFileFormat.Type.WAVE.equals(header.getType())) throw new UnsupportedAudioFileException();
            AudioFormat fmt = header.getFormat();
            int bits = fmt.getSampleSizeInBits(), ch = fmt.getChannels(), rate = Math.round(fmt.getSampleRate());
            if (!AudioFormat.Encoding.PCM_SIGNED.equals(fmt.getEncoding()) || fmt.isBigEndian() || (bits != 16 && bits != 24)
                    || ch < 1 || ch > 2 || rate < 44100 || rate > 192000 || fmt.getSampleRate() != rate
                    || fmt.getFrameSize() != ch * bits / 8 || header.getFrameLength() == 0) throw new UnsupportedAudioFileException();
            return new Track(file, rate, bits, ch, header.getFrameLength());
        }
    }
    record View(Track track, State state, String route, boolean clip, String issue) {}
    interface Sink extends AutoCloseable {
        AudioFormat format();
        default double bufferMs() { return Double.NaN; }
        void write(byte[] data, int length, BooleanSupplier live) throws Exception;
        void finish(BooleanSupplier live) throws Exception;
        @Override void close();
    }
    interface Output { Sink open(Track t) throws Exception; }

    private final Consumer<View> view;
    private final Output device;
    private final ExecutorService worker = Executors.newSingleThreadExecutor(r -> { Thread t = new Thread(r, "LJ EQ · audio"); t.setDaemon(true); return t; });
    private volatile long generation;
    private volatile AudioProcessor.Curve curve;
    private Track track;
    private State state = State.EMPTY;
    private String route = "", issue = "";
    String signalDetails = "Sin reproducción activa.";
    private volatile ProcessingStats processing = new ProcessingStats();
    String diagnostics() { return signalDetails + "\n\n" + processing.snapshot().summary(); }
    private boolean clip;
    final SignalMeter meter = new SignalMeter();
    volatile boolean strictDepth = true;
    volatile Mixer.Info outputMixer;
    boolean liveInput;

    WavPlayer(Equalizer model, Consumer<View> view, Output output) { this.view = view; device = output; updateCurve(model); }
    void updateCurve(Equalizer model) { curve = new AudioProcessor.Curve(model); }
    private void publish() { view.accept(new View(track, state, route, clip, issue)); }
    private void post(long id, Runnable task) { SwingUtilities.invokeLater(() -> { if (generation == id) { task.run(); publish(); } }); }
    private void ready() { route=""; signalDetails="Sin reproducción activa."; liveInput=false; state = track == null ? State.EMPTY : State.READY; }
    void load(File file) {
        long id = ++generation; liveInput=false; state = State.LOADING; signalDetails = "Abriendo archivo…"; route = ""; issue = ""; clip = false; publish();
        worker.submit(() -> {
            try { Track selected = Track.inspect(file); post(id, () -> { track = selected; ready(); }); }
            catch (Exception e) { post(id, () -> { ready(); issue = problem(e); }); }
        });
    }
    void play() {
        if (track == null || state != State.READY) return;
        long id = ++generation; processing = new ProcessingStats(); Track source = track; state = State.PLAYING; signalDetails = "Abriendo salida…"; issue = ""; route = ""; clip = false; publish();
        ProcessingStats stats = processing;
        worker.submit(() -> {
            try { stream(id, source, stats); post(id, this::ready); }
            catch (Exception e) { post(id, () -> { ready(); route = ""; issue = problem(e); }); }
        });
    }
    void stop() { ++generation; ready(); issue = ""; route = ""; publish(); }
    @Override public void close() { ++generation; worker.shutdownNow(); }
    private static String problem(Exception error) {
        if (error instanceof UnsupportedAudioFileException) return "Elige un WAV PCM de 16 o 24 bits, mono o estéreo, de 44,1 a 192 kHz.";
        if (error instanceof FileNotFoundException) return "No se pudo abrir el archivo. Revisa su ubicación.";
        if (error instanceof LineUnavailableException) return "No hay una salida disponible a esta frecuencia. Revisa el dispositivo de audio.";
        if (error instanceof IOException && error.getMessage() != null) return "Audio: " + error.getMessage();
        return "No se pudo reproducir el WAV. Revisa el archivo y la salida de audio.";
    }
    private void stream(long id, Track t, ProcessingStats stats) throws Exception {
        BooleanSupplier live = () -> id == generation && !Thread.currentThread().isInterrupted();
        if (!live.getAsBoolean()) return;
        if (!t.equals(Track.inspect(t.file))) throw new IOException("el archivo cambió. Vuelve a abrirlo.");
        meter.reset();
        try (AudioInputStream in = AudioSystem.getAudioInputStream(t.file); Sink sink = device == null ? openDevice(t,outputMixer,strictDepth) : device.open(t)) {
            AudioFormat out = sink.format(); int outWidth = out.getSampleSizeInBits() / 8, outChannels = out.getChannels();
            SignalFormat inputFormat = new SignalFormat(t.rate, t.bits, t.channels), outputFormat = SignalFormat.of(out);
            double outputBuffer = sink.bufferMs();
            post(id, () -> describe(inputFormat, outputFormat, outputBuffer, Double.NaN, "WAV local"));
            AudioProcessor dsp = new AudioProcessor(t.rate, t.channels, curve);
            byte[] input = new byte[512 * t.channels * t.bits / 8], output = new byte[512 * out.getFrameSize()];
            long framesRead = 0; boolean reported = false; int read;
            while (live.getAsBoolean() && (read = in.read(input)) >= 0) {
                if (read == 0) continue;
                int n = read / in.getFormat().getFrameSize(); framesRead += n;
                long started = System.nanoTime();
                boolean over = dsp.process(input, n, t.bits / 8, output, outWidth, outChannels, curve);
                stats.record(n, t.rate, System.nanoTime() - started);
                if (over && !reported) { reported = true; post(id, () -> clip = true); }
                meter.feed(output,n,outWidth,outChannels,t.rate);
                sink.write(output, n * out.getFrameSize(), live);
            }
            if (live.getAsBoolean()) {
                if (t.frames > 0 && framesRead != t.frames) throw new IOException("archivo WAV incompleto.");
                sink.finish(live);
            }
        } finally { stats.publish(); }
    }
    void startInput(Mixer.Info input, Mixer.Info output, int rate, int bits) {
        if (input.equals(output)) throw new IllegalArgumentException("Selecciona una salida diferente para evitar realimentación.");
        long id=++generation; processing = new ProcessingStats(); track=null; liveInput=true; state=State.PLAYING; issue="";clip=false;route="Abriendo entrada…";signalDetails="Abriendo entrada…";publish();
        ProcessingStats stats = processing;
        worker.submit(()->{try{streamInput(id,input,output,rate,bits,stats);post(id,this::ready);}catch(Exception e){post(id,()->{ready();route="";issue="Entrada/salida no disponible: "+(e.getMessage()==null?e.getClass().getSimpleName():e.getMessage());});}});
    }
    private void streamInput(long id,Mixer.Info input,Mixer.Info output,int rate,int bits,ProcessingStats stats)throws Exception{
        BooleanSupplier live=()->id==generation&&!Thread.currentThread().isInterrupted();
        if(!live.getAsBoolean())return;
        AudioFormat f=new AudioFormat(rate,bits,2,true,false);int stride=f.getFrameSize();
        TargetDataLine line=AudioSystem.getTargetDataLine(f,input);
        try(line; Sink sink=openDevice(new Track(null,rate,bits,2,-1),output,true)){
            line.open(f,Math.max(512,rate/50)*stride);if (!f.matches(line.getFormat()) || !line.getFormat().matches(f)) throw new IOException("formato de captura distinto del solicitado");line.start();meter.reset();
            SignalFormat captured = SignalFormat.of(line.getFormat()), rendered = SignalFormat.of(sink.format());
            double inputBuffer = SignalFormat.bufferMs(line.getBufferSize(), line.getFormat());
            double outputBuffer = sink.bufferMs();
            post(id,()->describe(captured,rendered,outputBuffer,inputBuffer,"Entrada PCM en vivo"));
            AudioProcessor dsp=new AudioProcessor(rate,2,curve);byte[] data=new byte[256*stride],processed=new byte[data.length];boolean reported=false;
            long last=System.nanoTime();
            while(live.getAsBoolean()){
                int size=Math.min(data.length,line.available());size-=size%stride;
                if(size==0){if(System.nanoTime()-last>2_000_000_000L)throw new IOException("la entrada dejó de responder");Thread.sleep(2);continue;}
                int n=line.read(data,0,size)/stride;if(n<=0)continue;last=System.nanoTime();
                long started = System.nanoTime(); boolean over=dsp.process(data,n,bits/8,processed,bits/8,2,curve); stats.record(n,rate,System.nanoTime()-started);if(over&&!reported){reported=true;post(id,()->clip=true);}
                meter.feed(processed,n,bits/8,2,rate);sink.write(processed,n*stride,live);
            }
        } finally { stats.publish(); }
    }
    static Sink openDevice(Track track) throws LineUnavailableException { return openDevice(track,null,false); }
    static Sink openDevice(Track track, Mixer.Info mixer, boolean strict) throws LineUnavailableException {
        int[] depths = strict ? new int[]{track.bits} : track.bits == 24 ? new int[]{24, 16} : new int[]{16, 24};
        int[] channels = track.channels == 1 ? new int[]{1, 2} : new int[]{2};
        for (int bits : depths) for (int ch : channels) {
            AudioFormat f = new AudioFormat(track.rate, bits, ch, true, false); SourceDataLine line = null;
            try {
                line = mixer == null ? AudioSystem.getSourceDataLine(f) : AudioSystem.getSourceDataLine(f,mixer); line.open(f, Math.max(1024, track.rate / 20) * f.getFrameSize()); line.start();
                AudioFormat actual = line.getFormat();
                if (!actual.matches(f) || !f.matches(actual)) { line.close(); continue; }
                return new JavaSoundSink(line, actual);
            } catch (LineUnavailableException | IllegalArgumentException e) { if (line != null) line.close(); }
            catch (RuntimeException e) { if (line != null) line.close(); throw e; }
        }
        throw new LineUnavailableException();
    }
    private void describe(SignalFormat input, SignalFormat output, double outputBuffer, double inputBuffer, String source) {
        route = output.summary();
        signalDetails = source + "\nEntrada: " + input.summary() + "\nSalida Java Sound: " + output.summary()
                + "\nBuffer de salida: " + (Double.isFinite(outputBuffer) ? Equalizer.fmt(outputBuffer,1)+" ms" : "desconocido")
                + (Double.isFinite(inputBuffer) ? "\nBuffer de entrada: " + Equalizer.fmt(inputBuffer,1)+" ms" : "")
                + "\nNo es latencia extremo a extremo. Formato físico del DAC y bitrate original de streaming: no verificados.";
    }
    private record JavaSoundSink(SourceDataLine line, AudioFormat format) implements Sink {
        @Override public double bufferMs() { return SignalFormat.bufferMs(line.getBufferSize(), format); }
        @Override public void write(byte[] data, int length, BooleanSupplier live) throws Exception {
            int pos = 0; long lastProgress = System.nanoTime(); int stride = format.getFrameSize();
            while (pos < length && live.getAsBoolean()) {
                int n = Math.min(length - pos, line.available()); n -= n % stride;
                if (n > 0) {
                    int wrote = line.write(data, pos, n);
                    if (wrote > 0) { pos += wrote; lastProgress = System.nanoTime(); continue; }
                }
                if (System.nanoTime() - lastProgress > 2_000_000_000L) throw new IOException("la salida dejó de responder.");
                Thread.sleep(3);
            }
        }
        @Override public void finish(BooleanSupplier live) throws InterruptedException {
            long bufferNs = (long)(1e9 * line.getBufferSize() / (format.getSampleRate() * format.getFrameSize()));
            long deadline = System.nanoTime() + bufferNs + 250_000_000L;
            while (live.getAsBoolean() && line.available() < line.getBufferSize() && System.nanoTime() < deadline) Thread.sleep(3);
        }
        @Override public void close() { try { line.stop(); line.flush(); } finally { line.close(); } }
    }
}
