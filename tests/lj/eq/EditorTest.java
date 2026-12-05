package lj.eq;

import javax.swing.*;
import java.awt.*;
import java.awt.event.*;
import java.awt.geom.Point2D;
import java.awt.image.BufferedImage;
import java.util.Random;

/** Regressions for the curve, editor gestures and persisted session. Run on the Swing event thread. */
public final class EditorTest {
    private EditorTest() {}
    public static void main(String[] args) throws Exception {
        filters(); persistence(); SwingUtilities.invokeAndWait(EditorTest::editor);
        System.out.println("OK: biquads, cascade, bypass, snapshots, graph gestures, numeric controls and layouts");
    }
    private static void check(boolean value, String reason) { if (!value) throw new AssertionError(reason); }
    private static void near(double actual, double expected, double tolerance, String why) {
        check(Double.isFinite(actual) && Math.abs(actual - expected) <= tolerance, why + " (" + actual + " vs " + expected + ")");
    }
    private static double response(Equalizer.Band b, double hz) {
        double omega = 2 * Math.PI * hz / Equalizer.SAMPLE_RATE;
        return Biquad.from(b, Equalizer.SAMPLE_RATE).db(Math.cos(omega), Math.sin(omega));
    }
    private static void filters() {
        Equalizer eq = new Equalizer(); Random rng = new Random(73);
        for (double hz : new double[]{20, 60, 1000, 8500, 20000}) near(eq.outputDb(hz), 0, 0, "neutral startup");
        for (Equalizer.Kind type : Equalizer.Kind.values()) for (double hz : new double[]{20, 55, 1000, 8500, 20000}) {
            for (double gain : new double[]{-12, -4, 0, 5.5, 12}) for (double t : new double[]{0, .5, 1}) {
                Equalizer.Band b = new Equalizer.Band(type, hz, gain); b.q = Equalizer.fromLog(t, .25, 10); b.slope = .1 + .9 * t;
                near(response(b, hz), gain * b.centreFactor(), 1e-6, "centre or shelf midpoint");
                near(response(b, 0), type == Equalizer.Kind.LOW ? gain : 0, 1e-6, "DC shelf plateau");
                near(response(b, Equalizer.SAMPLE_RATE / 2.), type == Equalizer.Kind.HIGH ? gain : 0, 1e-6, "Nyquist plateau");
                double f = Equalizer.fromLog(rng.nextDouble(), 20, 20000), boost = response(b, f); b.gain = -gain;
                near(boost + response(b, f), 0, 1e-6, "reciprocal boost and cut");
            }
        }
        Equalizer.Band peak = new Equalizer.Band(Equalizer.Kind.BELL, 1000, 6); peak.q = .5; double broad = response(peak, 1500); peak.q = 4;
        check(response(peak, 1500) < broad, "narrowing Q reduces the flanks");
        eq.apply(Equalizer.Preset.CONTOUR); double sum = 0; for (Equalizer.Band b : eq.bands) sum += response(b, 1200);
        near(eq.outputDb(1200), sum, 1e-7, "cascade"); eq.setEnabled(false);
        near(eq.outputDb(1200), sum - response(eq.current(), 1200), 1e-7, "individual disable"); eq.setBypass(true);
        near(eq.outputDb(1200), 0, 0, "global bypass"); eq.setBypass(false); eq.setEnabled(true); near(eq.outputDb(1200), sum, 1e-7, "restore bypass");
        eq.set(Equalizer.Param.SHAPE, 0); near(eq.current().q, .25, 0, "q lower limit"); eq.move(25000, 19);
        near(eq.current().hz, 20000, 0, "frequency upper limit"); near(eq.current().gain, 12, 0, "gain upper limit");
        eq.set(Equalizer.Param.FREQUENCY, Double.NaN); near(eq.current().hz, 20000, 0, "nonfinite input");
    }
    private static void persistence() {
        Equalizer eq = new Equalizer(); eq.apply(Equalizer.Preset.GUITAR); eq.select(4); eq.setEnabled(false); eq.set(Equalizer.Param.SHAPE, .44); eq.setBypass(true);
        String snapshot = Session.encode(eq); check(Session.encode(Session.decode(snapshot)).equals(snapshot), "snapshot round trip");
        String flat = Session.encode(new Equalizer());
        for (String broken : new String[]{"", "garbage", snapshot.replace("0.44", "NaN"), snapshot + ";more", snapshot.replace("HIGH", "BADFILTER")})
            check(Session.encode(Session.decode(broken)).equals(flat), "invalid snapshot must discard the whole curve");
        if (Boolean.getBoolean("lj.testPreferences")) {
            check(Session.save(eq), "save preferences"); check(snapshot.equals(Session.encode(Session.load())), "reopen from preferences");
        }
    }
    private static void layout(Container c) { c.doLayout(); for (Component child : c.getComponents()) if (child instanceof Container nested) layout(nested); }
    private static void render(Editor e, int w, int h) {
        e.setSize(w, h); layout(e); BufferedImage screen = new BufferedImage(w, h, BufferedImage.TYPE_INT_RGB);
        Graphics2D g = screen.createGraphics(); e.printAll(g); g.dispose();
        check(e.graph.getWidth() > 440 && e.graph.getHeight() > 155, "plot space at " + w + " × " + h);
        for (ParameterRow p : e.parameters) check(p.slider.getHeight() >= 13 && p.field.getWidth() >= 45, "precision controls remain usable");
    }
    private static void sendMouse(CurveView g, int kind, double x, double y, int clicks, int mods) {
        int button = kind == MouseEvent.MOUSE_DRAGGED ? MouseEvent.NOBUTTON : MouseEvent.BUTTON1;
        g.dispatchEvent(new MouseEvent(g, kind, 0L, mods, (int)Math.round(x), (int)Math.round(y), clicks, false, button));
    }
    private static void drag(CurveView graph, int idx, int dx, int dy, boolean fine) {
        Point2D n = graph.node(idx); int mods = InputEvent.BUTTON1_DOWN_MASK | (fine ? InputEvent.SHIFT_DOWN_MASK : 0);
        sendMouse(graph, MouseEvent.MOUSE_PRESSED, n.getX(), n.getY(), 1, mods);
        sendMouse(graph, MouseEvent.MOUSE_DRAGGED, n.getX() + dx, n.getY() + dy, 1, mods);
        sendMouse(graph, MouseEvent.MOUSE_RELEASED, n.getX() + dx, n.getY() + dy, 1, 0);
    }
    private static void editor() {
        Main.theme(); Equalizer eq = new Equalizer(); Editor e = new Editor(eq); render(e, 1184, 698);
        ((JMenuItem)e.presetMenu().getComponent(1)).doClick(0); check(eq.preset == Equalizer.Preset.CONTOUR, "preset menu");
        e.chips[3].doClick(0); check(eq.selected == 3, "band selector");
        ParameterRow gain = e.parameters[Equalizer.Param.GAIN.ordinal()]; gain.field.setText("+2,5"); gain.field.postActionEvent(); near(eq.current().gain, 2.5, 0, "Spanish decimal");
        gain.field.setText("-1.7"); gain.field.postActionEvent(); near(eq.current().gain, -1.7, 0, "period accepted");
        gain.field.setText("95"); gain.field.postActionEvent(); near(eq.current().gain, -1.7, 0, "invalid numeric value");
        gain.field.getActionMap().get("revert").actionPerformed(new ActionEvent(gain.field, 0, "")); check(gain.field.getText().equals("-1,7"), "escape restores valid text");
        gain.slider.setValue(gain.slider.getMaximum()); near(eq.current().gain, 12, 0, "slider to model"); check(gain.field.getText().equals("+12,0"), "slider refreshes field");
        ((JMenuItem)e.filterMenu().getComponent(0)).doClick(0); check(!eq.current().bell(), "filter type menu");
        ParameterRow shape = e.parameters[Equalizer.Param.SHAPE.ordinal()]; shape.field.setText("0,46"); shape.field.postActionEvent(); near(eq.current().slope, .46, 0, "shelf S");
        e.active.doClick(0); check(!eq.current().enabled && eq.activeCount() == 4, "band switch"); e.active.doClick(0);
        double db = eq.outputDb(2300); e.bypass.doClick(0); near(eq.outputDb(2300), 0, 0, "bypass button"); e.bypass.doClick(0); near(eq.outputDb(2300), db, 0, "restore settings");
        ((JMenuItem)e.presetMenu().getComponent(0)).doClick(0); Point2D before = e.graph.node(2); drag(e.graph, 2, 32, -22, false);
        check(eq.selected == 2 && eq.current().hz > 1000 && eq.current().gain > .2, "node drag changes frequency and gain"); Point2D moved = e.graph.node(2);
        near(moved.getX(), before.getX() + 32, 1.2, "anchor follows mouse x"); near(moved.getY(), before.getY() - 22, 1.2, "anchor follows mouse y");
        drag(e.graph, 2, 30, -20, true); Point2D fine = e.graph.node(2); check(fine.getY() < moved.getY() && fine.getY() > moved.getY() - 9, "fine drag");
        ((JMenuItem)e.presetMenu().getComponent(1)).doClick(0); Point2D shelf = e.graph.node(0); drag(e.graph, 0, 13, -7, false); Point2D after = e.graph.node(0);
        near(after.getY(), shelf.getY() - 7, 1.2, "shelf handle on composite response");
        e.chips[2].doClick(0); Point2D n = e.graph.node(2); double q = eq.current().q;
        e.graph.dispatchEvent(new MouseWheelEvent(e.graph, MouseEvent.MOUSE_WHEEL, 0L, 0, (int)n.getX(), (int)n.getY(), 0, false, MouseWheelEvent.WHEEL_UNIT_SCROLL, 1, -1));
        check(eq.current().q > q, "wheel adjusts Q");
        sendMouse(e.graph, MouseEvent.MOUSE_PRESSED, n.getX(), n.getY(), 2, 0); near(eq.current().gain, 0, 0, "double click zeroes band");
        e.graph.getActionMap().get("shift UP").actionPerformed(new ActionEvent(e.graph, 0, "")); near(eq.current().gain, .1, 0, "keyboard fine gain");
        for (int i = 0; i < 5; i++) { eq.select(i); eq.setKind(Equalizer.Kind.BELL); eq.move(1000, 12); }
        near(eq.outputDb(1000), 60, 1e-6, "stacked extreme gains");
        Rectangle plot = e.graph.plane(); near(e.graph.node(4).getY(), plot.getMinY(), 1.2, "adaptive chart fits stacked bands");
        render(e, 888, 568); render(e, 1440, 840);
    }
}
