package lj.eq;

import javax.sound.sampled.AudioFormat;
import java.util.Locale;

/** PCM at the Java Sound boundary, not an assertion about the physical DAC. */
record SignalFormat(int rate, int bits, int channels) {
    SignalFormat {
        if (rate <= 0 || bits <= 0 || channels <= 0) throw new IllegalArgumentException("PCM format");
    }
    static SignalFormat of(AudioFormat f) {
        return new SignalFormat(Math.round(f.getSampleRate()), f.getSampleSizeInBits(), f.getChannels());
    }
    double kbps() { return (double)rate * bits * channels / 1000; }
    String summary() {
        return String.format(Locale.forLanguageTag("es-CO"), "%.1f kbps · %.1f kHz · %d bit · %s", kbps(), rate / 1000.0, bits, channels == 2 ? "L/R" : "mono");
    }
    static double bufferMs(int bytes, AudioFormat f) {
        return 1000.0 * bytes / (f.getFrameSize() * (double)f.getSampleRate());
    }
}
