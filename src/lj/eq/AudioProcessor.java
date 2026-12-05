package lj.eq;

import java.util.Arrays;

/** A streaming, per-channel, double-precision cascade. The audio thread owns all filter delays. */
final class AudioProcessor {
    static final class Curve {
        private final Biquad[] stages;
        private final double gain;
        private final Equalizer.Channels mode;
        private final StereoControls stereo;
        Curve(Equalizer eq) {
            mode = eq.channelMode;
            stereo = new StereoControls(eq.balance, eq.width);
            gain = eq.bypass ? 1 : Math.pow(10, eq.preampDb / 20);
            stages = new Biquad[eq.bandCount()];
            for (int i = 0; i < stages.length; i++) {
                if (!eq.bypass && eq.bands[i].enabled && eq.bands[i].gain != 0) stages[i] = eq.filters[i];
            }
        }
        boolean same(Curve other) { return this == other || (gain == other.gain && mode == other.mode && stereo.equals(other.stereo) && Arrays.equals(stages, other.stages)); }
    }
    private static final class Bank {
        final Curve curve;
        final double[][] coefficients, z1, z2;
        Bank(Curve curve, int channels) {
            this.curve = curve; int n = curve.stages.length;
            coefficients = new double[n][]; z1 = new double[channels][n]; z2 = new double[channels][n];
            for (int i = 0; i < n; i++) {
                Biquad c = curve.stages[i];
                if (c != null) coefficients[i] = new double[]{c.b0()/c.a0(), c.b1()/c.a0(), c.b2()/c.a0(), c.a1()/c.a0(), c.a2()/c.a0()};
            }
        }
        double sample(double input, int ch) {
            for (int i = 0; i < coefficients.length; i++) {
                double[] c = coefficients[i]; if (c == null) continue;
                double output = c[0] * input + z1[ch][i];
                z1[ch][i] = c[1] * input - c[3] * output + z2[ch][i];
                z2[ch][i] = c[2] * input - c[4] * output;
                input = output;
            }
            return input * curve.gain;
        }
    }
    private final int channels, fadeFrames;
    private final double[][] history;
    private int head, filled, fade;
    private Bank bank, next;
    AudioProcessor(int rate, int channels, Curve initial) {
        this.channels = channels; fadeFrames = Math.max(1, rate / 50);
        history = new double[channels][rate / 25]; bank = new Bank(initial, channels);
    }
    private void transition(Curve requested) {
        if (next != null || bank.curve.same(requested)) return;
        next = new Bank(requested, channels); fade = 0;
        int len = history[0].length, pos = (head - filled + len) % len;
        for (int i = 0; i < filled; i++) {
            for (int ch = 0; ch < channels; ch++) next.sample(history[ch][pos], ch);
            if (++pos == len) pos = 0;
        }
    }
    static int readPcm(byte[] bytes, int at, int width) {
        int n = bytes[at + width - 1];
        for (int i = width - 2; i >= 0; i--) n = (n << 8) | (bytes[at + i] & 255);
        return n;
    }
    /** PCM is signed little-endian. Mono may be duplicated when a device requires stereo. */
    boolean process(byte[] in, int frames, int inputBytes, byte[] out, int outputBytes, int outputChannels, Curve curve) {
        transition(curve); int inPos = 0, outPos = 0, maxOut = 1 << (8 * outputBytes - 1);
        double scaleIn = 1.0 / (1 << (8 * inputBytes - 1)); boolean clipped = false;
        for (int f = 0; f < frames; f++) {
            double wet = next == null ? 0 : (fade + 1.0) / fadeFrames;
            double l = readPcm(in, inPos, inputBytes) * scaleIn; inPos += inputBytes;
            double r = l;
            if (channels == 2) { r = readPcm(in, inPos, inputBytes) * scaleIn; inPos += inputBytes; }
            history[0][head] = l;
            if (channels == 2) history[1][head] = r;
            double oldL = bank.sample(l, 0), oldR = channels == 2 ? bank.sample(r, 1) : oldL;
            double newL = 0, newR = 0;
            if (next != null) { newL = next.sample(l, 0); newR = channels == 2 ? next.sample(r, 1) : newL; }
            for (int ch = 0; ch < outputChannels; ch++) {
                double y = bank.curve.stereo.route(bank.curve.mode, ch, outputChannels, oldL, oldR);
                if (next != null) y += wet * (next.curve.stereo.route(next.curve.mode, ch, outputChannels, newL, newR) - y);
                long raw = Math.round(y * maxOut);
                if (raw >= maxOut || raw < -maxOut) { clipped = true; raw = Math.max(-maxOut, Math.min(maxOut - 1L, raw)); }
                for (int k = 0; k < outputBytes; k++) out[outPos++] = (byte)(raw >> (8 * k));
            }
            if (++head == history[0].length) head = 0;
            if (filled < history[0].length) filled++;
            if (next != null && ++fade == fadeFrames) { bank = next; next = null; }
        }
        return clipped;
    }
}
