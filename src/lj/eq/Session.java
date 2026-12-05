package lj.eq;

import java.util.StringJoiner;
import java.util.prefs.BackingStoreException;
import java.util.prefs.Preferences;

final class Session {
    private static final String KEY = "curve-v1";
    private Session() {}
    private static Preferences storage() { return Preferences.userRoot().node("lj-audio/lj-eq"); }
    static Equalizer load() {
        try { String saved=storage().get(KEY, ""); return saved.isEmpty() ? new Equalizer(8) : decode(saved); } catch (SecurityException e) { return new Equalizer(8); }
    }
    static boolean save(Equalizer eq) {
        return saveSnapshot(encode(eq));
    }
    static boolean saveSnapshot(String snapshot) {
        try { Preferences prefs = storage(); prefs.put(KEY, snapshot); prefs.flush(); return true; }
        catch (SecurityException | BackingStoreException e) { return false; }
    }
    static String encode(Equalizer eq) {
        StringJoiner rows = new StringJoiner(";");
        if (eq.balance != 0 || eq.width != 100) rows.add("4," + eq.selected + "," + eq.bypass + "," + (eq.preset == null ? "CUSTOM" : eq.preset.name()) + "," + eq.preampDb + "," + eq.channelMode.name() + "," + eq.balance + "," + eq.width);
        else rows.add((eq.channelMode == Equalizer.Channels.STEREO ? "2," : "3,") + eq.selected + "," + eq.bypass + "," + (eq.preset == null ? "CUSTOM" : eq.preset.name()) + "," + eq.preampDb + (eq.channelMode == Equalizer.Channels.STEREO ? "" : "," + eq.channelMode.name()));
        for (Equalizer.Band b : eq.bands) rows.add(b.kind.name() + "," + b.enabled + "," + b.hz + "," + b.gain + "," + b.q + "," + b.slope);
        return rows.toString();
    }
    private static boolean bool(String value) {
        if (value.equals("true")) return true;
        if (value.equals("false")) return false;
        throw new IllegalArgumentException();
    }
    private static double number(String value, double min, double max) {
        double v = Double.parseDouble(value);
        if (!Double.isFinite(v) || v < min || v > max) throw new IllegalArgumentException();
        return v;
    }
    static Equalizer decode(String text) {
        Equalizer result = new Equalizer();
        if (text.isEmpty() || text.length() > 4096) return result;
        try {
            String[] rows = text.split(";", -1); int n=rows.length-1; if (n < 5 || n > Equalizer.MAX_BANDS) return result;
            String[] head = rows[0].split(",", -1); if (!(head.length == 4 && head[0].equals("1")) && !(head.length == 5 && head[0].equals("2")) && !(head.length == 6 && head[0].equals("3")) && !(head.length == 8 && head[0].equals("4"))) return result;
            int selected = Integer.parseInt(head[1]); if (selected < 0 || selected >= n) return result;
            boolean bypass = bool(head[2]); Equalizer.Preset preset = head[3].equals("CUSTOM") ? null : Equalizer.Preset.valueOf(head[3]);
            Equalizer.Band[] loaded = new Equalizer.Band[n];
            for (int i = 0; i < loaded.length; i++) {
                String[] a = rows[i + 1].split(",", -1); if (a.length != 6) return result;
                Equalizer.Band b = new Equalizer.Band(Equalizer.Kind.valueOf(a[0]), number(a[2], Equalizer.FREQ_MIN, Equalizer.FREQ_MAX), number(a[3], -Equalizer.GAIN_MAX, Equalizer.GAIN_MAX));
                b.enabled = bool(a[1]); b.q = number(a[4], Equalizer.Q_MIN, Equalizer.Q_MAX); b.slope = number(a[5], Equalizer.SLOPE_MIN, Equalizer.SLOPE_MAX); loaded[i] = b;
            }
            double preamp = head.length >= 5 ? number(head[4], -24, 0) : 0;
            Equalizer.Channels mode = head.length >= 6 ? Equalizer.Channels.valueOf(head[5]) : Equalizer.Channels.STEREO;
            int balance = head.length == 8 ? Integer.parseInt(head[6]) : 0;
            int width = head.length == 8 ? Integer.parseInt(head[7]) : 100;
            new StereoControls(balance, width);
            result = new Equalizer(n); result.balance = balance; result.width = width; result.channelMode = mode; result.preampDb = preamp; result.selected = selected; result.preset = preset; result.bypass = bypass;
            for (int i = 0; i < loaded.length; i++) { result.bands[i] = loaded[i]; result.filters[i] = Biquad.from(loaded[i], Equalizer.SAMPLE_RATE); }
            return result;
        } catch (IllegalArgumentException invalidSnapshot) { return new Equalizer(); }
    }
}
