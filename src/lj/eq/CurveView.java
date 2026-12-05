package lj.eq;

import javax.swing.*;
import java.awt.*;
import java.awt.event.*;
import java.awt.geom.*;
import static lj.eq.Style.*;

final class CurveView extends JPanel {
    private static final int[] TICKS = {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000};
    private final Equalizer eq;
    private int hover = -1, dragging = -1;
    private Point lastMouse;
    private double targetX, targetY, dragRange;
    private int cachedWidth = -1;
    private double[] sum = {}, individual = {};
    private double range = 12;

    CurveView(Equalizer model) {
        eq = model; setOpaque(false); setFocusable(true); setName("graph");
        getAccessibleContext().setAccessibleName("Gráfico de respuesta en frecuencia");
        getAccessibleContext().setAccessibleDescription("Elige una banda con 1 a 9, 0 para la 10 o con sus tarjetas. Usa las flechas para frecuencia y ganancia. Mayús ajusta con precisión.");
        MouseAdapter mouse = new MouseAdapter() {
            @Override public void mouseMoved(MouseEvent e) { hover = hit(e.getPoint()); updateCursor(); repaint(); }
            @Override public void mouseExited(MouseEvent e) { if (dragging < 0) { hover = -1; updateCursor(); repaint(); } }
            @Override public void mousePressed(MouseEvent e) {
                if (!SwingUtilities.isLeftMouseButton(e)) return;
                requestFocusInWindow(); int i = hit(e.getPoint()); if (i < 0) return;
                eq.select(i); hover = i;
                if (e.getClickCount() == 2) { eq.set(Equalizer.Param.GAIN, 0); return; }
                Point2D n = node(i); dragging = i; lastMouse = e.getPoint(); targetX = n.getX(); targetY = n.getY(); dragRange = range;
                updateCursor(); repaint();
            }
            @Override public void mouseDragged(MouseEvent e) {
                if (dragging < 0 || eq.selected != dragging) return;
                Rectangle plot = plane(); double step = e.isShiftDown() ? 0.18 : 1;
                targetX = Equalizer.clamp(targetX + (e.getX() - lastMouse.x) * step, plot.x, plot.getMaxX());
                targetY = Equalizer.clamp(targetY + (e.getY() - lastMouse.y) * step, plot.y, plot.getMaxY());
                lastMouse = e.getPoint();
                double hz = Math.round(Equalizer.fromLog((targetX - plot.x) / plot.width, Equalizer.FREQ_MIN, Equalizer.FREQ_MAX));
                double total = (0.5 - (targetY - plot.y) / plot.height) * 2 * dragRange;
                double gain = (total - eq.sumExcept(hz, dragging)) / eq.current().centreFactor();
                eq.move(hz, gain);
                if (Math.abs(gain) > Equalizer.GAIN_MAX) targetY = y(plot, eq.handleDb(dragging));
            }
            @Override public void mouseReleased(MouseEvent e) { if (dragging >= 0) { dragging = -1; invalidateData(); hover = hit(e.getPoint()); updateCursor(); repaint(); } }
            @Override public void mouseWheelMoved(MouseWheelEvent e) {
                int i = hit(e.getPoint()); if (i < 0 || e.getPreciseWheelRotation() == 0) return;
                eq.select(i); Equalizer.Band b = eq.current(); double dir = -e.getPreciseWheelRotation();
                double v = b.value(Equalizer.Param.SHAPE);
                eq.set(Equalizer.Param.SHAPE, b.bell() ? v * Math.pow(e.isShiftDown() ? 1.02 : 1.12, dir) : v + dir * (e.isShiftDown() ? .01 : .05));
                e.consume();
            }
        };
        addMouseListener(mouse); addMouseMotionListener(mouse); addMouseWheelListener(mouse);
        for (int i = 0; i < 10; i++) { int band = i; bind(Integer.toString((i+1)%10), () -> eq.select(band)); }
        bind("shift 1", () -> eq.select(10)); bind("shift 2", () -> eq.select(11));
        for (boolean fine : new boolean[]{false, true}) {
            String prefix = fine ? "shift " : "";
            bind(prefix + "LEFT", () -> nudgeFrequency(-1, fine)); bind(prefix + "RIGHT", () -> nudgeFrequency(1, fine));
            bind(prefix + "UP", () -> eq.set(Equalizer.Param.GAIN, eq.current().gain + (fine ? .1 : .5)));
            bind(prefix + "DOWN", () -> eq.set(Equalizer.Param.GAIN, eq.current().gain - (fine ? .1 : .5)));
        }
        addFocusListener(new FocusAdapter() {
            @Override public void focusGained(FocusEvent e) { repaint(); }
            @Override public void focusLost(FocusEvent e) { repaint(); }
        });
    }
    private void bind(String key, Runnable run) {
        getInputMap(WHEN_FOCUSED).put(KeyStroke.getKeyStroke(key), key);
        getActionMap().put(key, new AbstractAction() { @Override public void actionPerformed(ActionEvent e) { run.run(); } });
    }
    private void nudgeFrequency(int direction, boolean fine) {
        double hz = eq.current().hz;
        double v = fine ? hz + direction : hz + direction * Math.max(1, Math.abs(hz * (Math.pow(2, direction / 12.0) - 1)));
        eq.set(Equalizer.Param.FREQUENCY, v);
    }
    private void updateCursor() { setCursor(Cursor.getPredefinedCursor(dragging >= 0 ? Cursor.MOVE_CURSOR : hover >= 0 ? Cursor.HAND_CURSOR : Cursor.DEFAULT_CURSOR)); }
    Rectangle plane() { return new Rectangle(54, 28, Math.max(1, getWidth() - 84), Math.max(1, getHeight() - 66)); }
    private static double x(Rectangle r, double hz) { return r.x + Equalizer.logRatio(hz, Equalizer.FREQ_MIN, Equalizer.FREQ_MAX) * r.width; }
    private double y(Rectangle r, double db) { return r.y + (0.5 - db / (2 * range)) * r.height; }
    Point2D node(int i) { Rectangle r = plane(); ensureData(r); return new Point2D.Double(x(r, eq.bands[i].hz), y(r, eq.handleDb(i))); }
    void invalidateData() { cachedWidth = -1; if (hover >= eq.bandCount()) hover = -1; if (dragging >= eq.bandCount()) dragging = -1; repaint(); }
    private void ensureData(Rectangle r) {
        int w = r.width; if (w == cachedWidth) return; cachedWidth = w;
        if (sum.length != w + 1) { sum = new double[w + 1]; individual = new double[w + 1]; }
        double max = 0;
        for (int i = 0; i <= w; i++) {
            double hz = Equalizer.fromLog((double) i / w, Equalizer.FREQ_MIN, Equalizer.FREQ_MAX);
            double w0 = Math.PI * 2 * hz / eq.sampleRate, c = Math.cos(w0), s = Math.sin(w0), value = 0;
            individual[i] = eq.filters[eq.selected].db(c, s);
            for (int band = 0; band < eq.bandCount(); band++) if (eq.bands[band].enabled) {
                value += band == eq.selected ? individual[i] : eq.filters[band].db(c, s);
            }
            sum[i] = value; max = Math.max(max, Math.abs(value));
        }
        for (int i = 0; i < eq.bandCount(); i++) max = Math.max(max, Math.abs(eq.handleDb(i)));
        range = dragging >= 0 ? dragRange : Math.min(144, 12 * Math.max(1, Math.ceil((max - .000001) / 12)));
    }
    private int hit(Point p) {
        int chosen = -1; double best = 18.1;
        for (int i = 0; i < eq.bandCount(); i++) {
            double d = node(i).distance(p);
            if (d < best - .2 || (i == eq.selected && d <= best + .2 && d <= 18)) { best = d; chosen = i; }
        }
        return chosen;
    }
    @Override protected void paintComponent(Graphics raw) {
        Graphics2D g = graphics(raw); int w = getWidth(), h = getHeight();
        surface(g, w, h, 12, PLOT, hasFocus() ? alpha(LIME, 145) : GRID);
        Rectangle r = plane(); ensureData(r); drawGrid(g, r);
        Color bandInk = eq.current().enabled ? BANDS[eq.selected] : MUTED;
        Graphics2D data = (Graphics2D)g.create(); data.clip(new Rectangle2D.Double(r.x - 1, r.y - 1, r.width + 2, r.height + 2));
        double zero = y(r, 0);
        Path2D total = path(r, sum), selected = path(r, individual);
        double sx = x(r, eq.current().hz);
        data.setColor(alpha(bandInk, 54)); data.setStroke(new BasicStroke(1, BasicStroke.CAP_BUTT, BasicStroke.JOIN_ROUND, 10, new float[]{2.5f, 4.5f}, 0));
        data.draw(new Line2D.Double(sx, r.y, sx, r.getMaxY()));
        if (!eq.bypass) {
            Path2D fill = (Path2D)total.clone(); fill.lineTo(r.getMaxX(), zero); fill.lineTo(r.x, zero); fill.closePath();
            data.setPaint(new GradientPaint(0, r.y, alpha(LIME, 56), 0, (float)r.getMaxY(), alpha(LIME, 8))); data.fill(fill);
        }
        data.setColor(alpha(bandInk, eq.current().enabled ? 190 : 110));
        data.setStroke(new BasicStroke(1.5f, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND, 10, new float[]{4, 5}, 0)); data.draw(selected);
        if (eq.bypass) {
            data.setColor(DIM); data.setStroke(new BasicStroke(1.5f, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND, 10, new float[]{4, 4}, 0)); data.draw(total);
            line(data, LIME, 2.4f, r.x, zero, r.getMaxX(), zero);
        } else {
            data.setColor(LIME); data.setStroke(new BasicStroke(2.6f, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND)); data.draw(total);
        }
        data.dispose();
        for (int i = 0; i < eq.bandCount(); i++) if (i != eq.selected) drawNode(g, i);
        drawNode(g, eq.selected);
        int detail = dragging >= 0 ? dragging : hover;
        if (detail >= 0) drawTip(g, detail);
        g.dispose();
    }
    private void drawGrid(Graphics2D g, Rectangle r) {
        for (int base : new int[]{10,100,1000,10000}) for (int k = 1; k <= 9; k++) {
            int hz = base * k; if (hz < Equalizer.FREQ_MIN || hz > Equalizer.FREQ_MAX) continue;
            boolean major = k == 1 || k == 2 || k == 5;
            double xx = x(r, hz); line(g, major ? GRID : alpha(GRID, 95), 1, xx, r.y, xx, r.getMaxY());
        }
        for (int i = -4; i <= 4; i++) {
            double db = i * range / 4, yy = y(r, db); boolean major = i % 2 == 0;
            line(g, i == 0 ? c(0x626F69) : major ? GRID : alpha(GRID, 95), i == 0 ? 1.35f : 1f, r.x, yy, r.getMaxX(), yy);
            if (major) {
                String label = (db > 0 ? "+" : "") + (int) db; Font f = mono(11.5f);
                text(g, label, f, i == 0 ? SOFT : MUTED, r.x - 10 - g.getFontMetrics(f).stringWidth(label), (float)yy + 4);
            }
        }
        text(g, "dB", mono(10.5f), MUTED, 14, 15); text(g, "Hz", mono(10.5f), MUTED, 14, (float)r.getMaxY() + 23);
        for (int hz : TICKS) {
            if (r.width < 510 && (hz == 200 || hz == 2000)) continue;
            String label = hz < 1000 ? "" + hz : (hz / 1000) + "k";
            centered(g, label, mono(11.5f), MUTED, x(r, hz), r.getMaxY() + 19);
        }
    }
    private Path2D path(Rectangle r, double[] values) {
        Path2D p = new Path2D.Double(); p.moveTo(r.x, y(r, values[0]));
        for (int i = 1; i < values.length; i++) p.lineTo(r.x + i, y(r, values[i]));
        return p;
    }
    private void drawNode(Graphics2D g, int i) {
        Point2D pos = node(i); double cx = pos.getX(), cy = pos.getY(); boolean sel = i == eq.selected, active = eq.bands[i].enabled;
        double radius = sel ? 12 : 10;
        Color ink = active ? BANDS[i] : DIM;
        if (sel || i == hover) {
            g.setColor(alpha(ink, 36)); g.fill(new Ellipse2D.Double(cx - 17, cy - 17, 34, 34));
            g.setColor(alpha(ink, 185)); g.setStroke(new BasicStroke(1)); g.draw(new Ellipse2D.Double(cx - 17, cy - 17, 34, 34));
        }
        Ellipse2D dot = new Ellipse2D.Double(cx - radius, cy - radius, radius * 2, radius * 2);
        g.setColor(active ? ink : PLOT); g.fill(dot); g.setStroke(new BasicStroke(1.6f)); g.setColor(active ? PLOT : ink); g.draw(dot);
        centered(g, Integer.toString(i + 1), medium(sel ? 14 : 12), active ? FIELD : SOFT, cx, cy - .4);
    }
    private void drawTip(Graphics2D g, int i) {
        Equalizer.Band b = eq.bands[i]; Point2D n = node(i);
        String value = Equalizer.frequency(b.hz) + "  /  " + Equalizer.signed(b.gain) + " dB";
        Font f = mono(11.5f); int width = g.getFontMetrics(f).stringWidth(value) + 18;
        double tx = Equalizer.clamp(n.getX() - width / 2., 4, getWidth() - width - 4);
        double ty = n.getY() > 51 ? n.getY() - 44 : n.getY() + 20;
        Graphics2D tip = (Graphics2D)g.create(); tip.translate(tx, ty); surface(tip, width, 24, 8, FIELD, LINE);
        centered(tip, value, f, TXT, width / 2., 12); tip.dispose();
    }
}
