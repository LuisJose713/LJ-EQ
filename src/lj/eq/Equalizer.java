package lj.eq;

import java.util.Arrays;
import java.util.Locale;

/** The editable curve. It deliberately has no dependency on a GUI or an audio device. */
final class Equalizer {
    static final int SAMPLE_RATE = 48_000;
    static final int MAX_BANDS = 12;
    static final double FREQ_MIN = 20, FREQ_MAX = 20_000, GAIN_MAX = 12;
    static final double Q_MIN = 0.25, Q_MAX = 10, SLOPE_MIN = 0.10, SLOPE_MAX = 1;
    static final double[] CENTRES = {80, 300, 1000, 3600, 11500};
    static final Locale SPANISH = Locale.forLanguageTag("es-CO");

    enum Kind {
        LOW("Estante de graves"), BELL("Campana"), HIGH("Estante de agudos");
        final String label;
        Kind(String label) { this.label = label; }
    }
    enum Channels {
        STEREO("Estéreo"), MONO("Mono (L+R)"), LEFT("Solo izquierdo"), RIGHT("Solo derecho"), SWAP("Intercambiar L/R");
        final String label;
        Channels(String label) { this.label = label; }
        double route(int channel, double left, double right) {
            return switch (this) {
                case STEREO -> channel == 0 ? left : right;
                case MONO -> (left + right) * .5;
                case LEFT -> left;
                case RIGHT -> right;
                case SWAP -> channel == 0 ? right : left;
            };
        }
    }
    enum Param { FREQUENCY, GAIN, SHAPE }
    enum Preset {
        FLAT("Plana", new double[]{0, 0, 0, 0, 0}),
        CONTOUR("Contorno suave", new double[]{4.5, -3.0, 3.2, -2.4, 3.5}),
        GUITAR("Detalle de guitarra", new double[]{-3, -2, 1.5, 3, 0.5}),
        ROCK("Rock", new double[]{2, -1.5, 0, 2, 1}),
        METAL("Metal", new double[]{1.5, -2, 1, 2, 0.5}),
        JAZZ("Jazz", new double[]{1, 0.5, 0, -0.5, 1.5}),
        BLUES("Blues", new double[]{1, 1, 1.5, 0.5, -0.5}),
        REGGAETON("Reggaetón", new double[]{3, -1, -0.5, 1, 1}),
        HIP_HOP("Hip-hop", new double[]{3, -1.5, 0, 1, 0.5}),
        CLASSICAL("Clásica", new double[]{0, -0.5, 0, 0.5, 1}),
        ELECTRONIC("Electrónica", new double[]{2.5, -1.5, 0, 1.5, 1.5}),
        VOCALS("Voces / acústica", new double[]{-1.5, -1, 1, 2, 0.5});
        final String label;
        final double[] gains;
        Preset(String label, double[] gains) { this.label = label; this.gains = gains; }
    }

    static final class Band {
        Kind kind;
        boolean enabled = true;
        double hz, gain, q = 1, slope = 0.85;
        Band(Kind kind, double hz, double gain) { this.kind = kind; this.hz = hz; this.gain = gain; }
        boolean bell() { return kind == Kind.BELL; }
        double min(Param p) {
            return switch (p) { case FREQUENCY -> FREQ_MIN; case GAIN -> -GAIN_MAX; case SHAPE -> bell() ? Q_MIN : SLOPE_MIN; };
        }
        double max(Param p) {
            return switch (p) { case FREQUENCY -> FREQ_MAX; case GAIN -> GAIN_MAX; case SHAPE -> bell() ? Q_MAX : SLOPE_MAX; };
        }
        double value(Param p) {
            return switch (p) { case FREQUENCY -> hz; case GAIN -> gain; case SHAPE -> bell() ? q : slope; };
        }
        double centreFactor() { return bell() ? 1.0 : 0.5; }
    }

    Band[] bands;
    Biquad[] filters;
    int selected = 2;
    boolean bypass;
    Channels channelMode = Channels.STEREO;
    int balance = 0, width = 100;
    double preampDb;
    int sampleRate = SAMPLE_RATE;
    Preset preset;
    Runnable changed = () -> {};

    Equalizer() { this(5); }
    Equalizer(int n) { setBandCount(n); }
    int bandCount() { return bands.length; }
    void setBandCount(int n) {
        if (n < 5 || n > MAX_BANDS) throw new IllegalArgumentException("Bandas no válidas");
        if (bands != null && bands.length == n) return;
        Preset next = preset == null ? Preset.FLAT : preset;
        Band[] old = bands;
        boolean preserve = old != null && preset == null;
        bands = new Band[n]; filters = new Biquad[n]; selected = Math.min(selected, n - 1);
        if (!preserve) { apply(next); return; }
        for (int i = 0; i < n; i++) {
            bands[i] = i < old.length ? old[i] : new Band(Kind.BELL, centre(i), 0);
            rebuild(i);
        }
        changed.run();
    }
    private double centre(int i) {
        if (bandCount() == 5) return CENTRES[i];
        if (bandCount() != 8 && bandCount() != 12) return Math.round(fromLog(i / (bandCount()-1.0), 30, 17000));
        double[] hz = bandCount() == 8 ? new double[]{40, 100, 250, 630, 1600, 4000, 8000, 16000}
            : new double[]{30, 55, 100, 180, 330, 600, 1100, 2000, 3600, 6500, 11000, 17000};
        return hz[i];
    }
    private double presetGain(Preset p, double hz) {
        if (hz <= CENTRES[0]) return p.gains[0];
        for (int j=1; j<CENTRES.length; j++) if (hz <= CENTRES[j]) {
            double t=logRatio(hz,CENTRES[j-1],CENTRES[j]);
            return Math.round((p.gains[j-1]+t*(p.gains[j]-p.gains[j-1]))*10)/10.0;
        }
        return p.gains[CENTRES.length-1];
    }
    Band current() { return bands[selected]; }
    static double clamp(double x, double lo, double hi) { return Math.max(lo, Math.min(hi, x)); }
    static double logRatio(double v, double min, double max) { return Math.log(v / min) / Math.log(max / min); }
    static double fromLog(double t, double min, double max) { return min * Math.pow(max / min, t); }
    static String zone(double hz) {
        if (hz < 60) return "Subgraves";
        if (hz < 200) return "Graves";
        if (hz < 500) return "Cuerpo";
        if (hz < 2200) return "Medios";
        if (hz < 6000) return "Presencia";
        if (hz < 10000) return "Brillo";
        return "Aire";
    }
    static String ordinal(int index) { return String.format(Locale.ROOT, "%02d", index + 1); }
    static String fmt(double v, int decimals) { return String.format(SPANISH, "%." + decimals + "f", v); }
    static String signed(double v) { return (v > 0 ? "+" : "") + fmt(v, 1); }
    static String frequency(double hz) {
        if (hz < 1000) return Math.round(hz) + " Hz";
        String s = fmt(hz / 1000, 2).replaceAll("0+$", "").replaceAll("[,.]$", "");
        return s + " kHz";
    }
    private void rebuild(int index) { filters[index] = Biquad.from(bands[index], sampleRate); }
    private void edited() { rebuild(selected); preset = null; changed.run(); }
    void select(int i) {
        if (i >= 0 && i < bandCount() && i != selected) { selected = i; changed.run(); }
    }
    void apply(Preset p) {
        for (int i = 0; i < bandCount(); i++) {
            Kind kind = i == 0 ? Kind.LOW : i == bandCount() - 1 ? Kind.HIGH : Kind.BELL;
            bands[i] = new Band(kind, centre(i), presetGain(p, centre(i)));
            rebuild(i);
        }
        preset = p;
        changed.run();
    }
    void applyListeningPreset(Preset p) {
        apply(p);
        setPreamp(p == Preset.FLAT ? 0 : recommendedPreamp());
    }
    void setSampleRate(int rate) {
        if (rate == sampleRate) return;
        if (rate < 44100 || rate > 192000) throw new IllegalArgumentException("Frecuencia de muestreo fuera de rango");
        sampleRate = rate;
        for (int i = 0; i < bandCount(); i++) rebuild(i);
        changed.run();
    }
    /** Conservative bound: every permitted filter has maximum positive gain <= its gain setting. */
    double recommendedPreamp() {
        double total = 0;
        for (Band b : bands) if (b.enabled) total += Math.max(0, b.gain);
        return -Math.ceil((total + 1) * 10) / 10.0;
    }
    void setPreamp(double db) { if (Double.isFinite(db)) { preampDb = clamp(db, -24, 0); changed.run(); } }
    void setStereoControls(int balance, int width) {
        if (balance < -100 || balance > 100 || width < 0 || width > 150) throw new IllegalArgumentException("Controles estéreo fuera de rango");
        if (this.balance != balance || this.width != width) { this.balance = balance; this.width = width; changed.run(); }
    }
    void setChannelMode(Channels mode) { if (mode != null && channelMode != mode) { channelMode = mode; changed.run(); } }
    void setBypass(boolean value) { if (bypass != value) { bypass = value; changed.run(); } }
    void setEnabled(boolean value) { if (current().enabled != value) { current().enabled = value; edited(); } }
    void setKind(Kind k) { if (current().kind != k) { current().kind = k; edited(); } }
    private static double normalized(Band band, Param p, double v) {
        double factor = switch (p) { case FREQUENCY -> 1; case GAIN -> 10; case SHAPE -> 100; };
        return Math.round(clamp(v, band.min(p), band.max(p)) * factor) / factor;
    }
    void set(Param p, double v) {
        if (!Double.isFinite(v)) return;
        Band b = current();
        v = normalized(b, p, v);
        if (b.value(p) == v) return;
        switch (p) {
            case FREQUENCY -> b.hz = v;
            case GAIN -> b.gain = v;
            case SHAPE -> { if (b.bell()) b.q = v; else b.slope = v; }
        }
        edited();
    }
    void move(double hz, double gain) {
        if (!Double.isFinite(hz) || !Double.isFinite(gain)) return;
        Band b = current();
        hz = normalized(b, Param.FREQUENCY, hz); gain = normalized(b, Param.GAIN, gain);
        if (hz == b.hz && gain == b.gain) return;
        b.hz = hz; b.gain = gain; edited();
    }
    double sumExcept(double hz, int skip) {
        double omega = 2 * Math.PI * hz / sampleRate;
        double c = Math.cos(omega), s = Math.sin(omega), sum = 0;
        for (int i = 0; i < bandCount(); i++) {
            if (i != skip && bands[i].enabled) sum += filters[i].db(c, s);
        }
        return sum;
    }
    double handleDb(int i) { Band b = bands[i]; return sumExcept(b.hz, i) + b.centreFactor() * b.gain; }
    double outputDb(double hz) { return bypass ? 0 : sumExcept(hz, -1); }
    int activeCount() { return (int) Arrays.stream(bands).filter(b -> b.enabled).count(); }
}
