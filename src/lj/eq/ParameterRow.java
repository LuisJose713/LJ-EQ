package lj.eq;

import javax.swing.*;
import javax.swing.border.EmptyBorder;
import javax.swing.plaf.basic.BasicSliderUI;
import java.awt.*;
import java.awt.event.*;
import java.awt.geom.*;
import static lj.eq.Style.*;

final class ParameterRow extends JPanel {
    private final Equalizer eq;
    private final Equalizer.Param param;
    private final JLabel caption = label("", medium(14), TXT), unit = label("", mono(11), MUTED);
    private final JLabel left = label("", mono(10), MUTED), right = label("", mono(10), MUTED);
    final JTextField field = new JTextField();
    final JSlider slider = new JSlider(0, 4000);
    private final JPanel entry, bounds;
    private boolean syncing, invalid;
    private Equalizer.Band bound;
    private Equalizer.Kind boundKind;
    private String original = "";
    private Color accent = LIME;

    ParameterRow(Equalizer eq, Equalizer.Param param) {
        super(new BorderLayout(0, 1)); this.eq = eq; this.param = param; setOpaque(false);
        JPanel head = clear(new BorderLayout(4, 0)); head.add(caption, BorderLayout.WEST);
        entry = new JPanel(new BorderLayout(4, 0)) {
            @Override protected void paintComponent(Graphics raw) {
                Graphics2D g = graphics(raw); surface(g, getWidth(), getHeight(), 8, FIELD, invalid ? c(0xEFA091) : field.hasFocus() ? accent : LINE); g.dispose();
            }
        };
        entry.setOpaque(false); entry.setBorder(new EmptyBorder(2, 6, 2, 7)); entry.setPreferredSize(new Dimension(90, 26));
        field.setName(param.name() + "-value"); field.setBorder(BorderFactory.createEmptyBorder()); field.setOpaque(false);
        field.setFont(mono(13)); field.setForeground(TXT); field.setCaretColor(TXT); field.setSelectionColor(c(0x415A52)); field.setSelectedTextColor(TXT);
        field.setHorizontalAlignment(JTextField.RIGHT); entry.add(field); entry.add(unit, BorderLayout.EAST); head.add(entry, BorderLayout.EAST); add(head, BorderLayout.NORTH);
        slider.setName(param.name() + "-slider"); slider.setOpaque(false); slider.setFocusable(true); slider.setUI(new Track(slider)); slider.setBorder(new EmptyBorder(0, 0, 0, 0));
        slider.setCursor(Cursor.getPredefinedCursor(Cursor.HAND_CURSOR)); slider.setPreferredSize(new Dimension(100, 21)); add(slider, BorderLayout.CENTER);
        bounds = clear(new BorderLayout()); bounds.add(left, BorderLayout.WEST); bounds.add(right, BorderLayout.EAST); add(bounds, BorderLayout.SOUTH);
        caption.setLabelFor(field);
        slider.addChangeListener(e -> { if (!syncing) eq.set(param, fromRatio(slider.getValue() / (double)slider.getMaximum())); });
        field.addFocusListener(new FocusAdapter() {
            @Override public void focusGained(FocusEvent e) { original = field.getText(); field.selectAll(); entry.repaint(); }
            @Override public void focusLost(FocusEvent e) { if (!e.isTemporary()) { commit(false); entry.repaint(); } }
        });
        field.addActionListener(e -> commit(true));
        field.getInputMap().put(KeyStroke.getKeyStroke("ESCAPE"), "revert");
        field.getActionMap().put("revert", new AbstractAction() {
            @Override public void actionPerformed(ActionEvent e) { showValue(); field.selectAll(); }
        });
        for (boolean fine : new boolean[]{false, true}) for (int delta : new int[]{-1, 1}) {
            String up = delta > 0 ? "UP" : "DOWN", horizontal = delta > 0 ? "RIGHT" : "LEFT", mod = fine ? "shift " : "";
            String key = "step" + delta + fine;
            AbstractAction step = new AbstractAction() {
                @Override public void actionPerformed(ActionEvent e) {
                    if (e.getSource() == field && !commit(true)) return;
                    Equalizer.Band b = eq.current(); double size = switch (param) {
                        case FREQUENCY -> fine ? 1 : Math.max(1, Math.round(b.hz * 0.01));
                        case GAIN -> fine ? .1 : .5;
                        case SHAPE -> fine ? .01 : b.bell() ? .1 : .05;
                    };
                    eq.set(param, b.value(param) + size * delta); showValue();
                }
            };
            field.getInputMap().put(KeyStroke.getKeyStroke(mod + up), key); field.getActionMap().put(key, step);
            slider.getInputMap().put(KeyStroke.getKeyStroke(mod + horizontal), key);
            slider.getInputMap().put(KeyStroke.getKeyStroke(mod + up), key); slider.getActionMap().put(key, step);
        }
    }
    @Override public void doLayout() {
        boolean showBounds = getHeight() >= 60;
        if (bounds.isVisible() != showBounds) bounds.setVisible(showBounds);
        super.doLayout();
    }
    private double ratio(double value) {
        Equalizer.Band b = eq.current(); double min = b.min(param), max = b.max(param);
        return param == Equalizer.Param.FREQUENCY || (param == Equalizer.Param.SHAPE && b.bell()) ? Equalizer.logRatio(value, min, max) : (value - min) / (max - min);
    }
    private double fromRatio(double t) {
        Equalizer.Band b = eq.current(); double min = b.min(param), max = b.max(param);
        return param == Equalizer.Param.FREQUENCY || (param == Equalizer.Param.SHAPE && b.bell()) ? Equalizer.fromLog(t, min, max) : min + t * (max - min);
    }
    private String format() {
        double v = eq.current().value(param);
        return switch (param) { case FREQUENCY -> Long.toString(Math.round(v)); case GAIN -> Equalizer.signed(v); case SHAPE -> Equalizer.fmt(v, 2); };
    }
    private void showValue() {
        invalid = false; original = format(); field.setText(original); entry.repaint();
    }
    private boolean commit(boolean explicit) {
        if (bound != eq.current() || (param == Equalizer.Param.SHAPE && boundKind != bound.kind)) { showValue(); return true; }
        if (field.getText().equals(original)) { showValue(); return true; }
        double v;
        try { v = Double.parseDouble(field.getText().strip().replace(',', '.').replace('−', '-')); } catch (NumberFormatException e) { v = Double.NaN; }
        if (!Double.isFinite(v) || v < bound.min(param) || v > bound.max(param)) {
            if (explicit) { invalid = true; field.selectAll(); entry.repaint(); } else showValue();
            return false;
        }
        eq.set(param, v); showValue(); if (explicit) field.selectAll(); return true;
    }
    void sync() {
        Equalizer.Band b = eq.current(); boolean targetChanged = bound != b || boundKind != b.kind;
        bound = b; boundKind = b.kind; accent = BANDS[eq.selected];
        String name = switch (param) { case FREQUENCY -> "Frecuencia"; case GAIN -> "Ganancia"; case SHAPE -> b.bell() ? "Ancho de banda" : "Pendiente"; };
        String suffix = switch (param) { case FREQUENCY -> "Hz"; case GAIN -> "dB"; case SHAPE -> b.bell() ? "Q" : "S"; };
        caption.setText(name); unit.setText(suffix); field.getAccessibleContext().setAccessibleName(name + " (" + suffix + ")");
        slider.getAccessibleContext().setAccessibleName("Ajustar " + name.toLowerCase(Equalizer.SPANISH));
        String min = switch (param) { case FREQUENCY -> "20 Hz"; case GAIN -> "−12 dB"; case SHAPE -> b.bell() ? "0,25" : "0,10"; };
        String max = switch (param) { case FREQUENCY -> "20 kHz"; case GAIN -> "+12 dB"; case SHAPE -> b.bell() ? "10,00" : "1,00"; };
        left.setText(min); right.setText(max);
        String tip = name + " entre " + min + " y " + max + ". Intro confirma el valor.";
        field.setToolTipText(tip); field.getAccessibleContext().setAccessibleDescription(tip);
        if (targetChanged || !field.isFocusOwner() || field.getText().equals(original)) showValue();
        syncing = true; try { slider.setValue((int)Math.round(ratio(b.value(param)) * slider.getMaximum())); } finally { syncing = false; }
        slider.repaint();
    }
    private final class Track extends BasicSliderUI {
        Track(JSlider slider) { super(slider); }
        @Override protected Dimension getThumbSize() { return new Dimension(16, 16); }
        @Override public void paintFocus(Graphics g) { }
        @Override public void paintTrack(Graphics raw) {
            Graphics2D g = graphics(raw); int a = xPositionForValue(slider.getMinimum()), z = xPositionForValue(slider.getMaximum());
            double y = thumbRect.getCenterY(), x = thumbRect.getCenterX();
            line(g, LINE, 3, a, y, z, y);
            double origin = param == Equalizer.Param.GAIN ? (a + z) / 2.0 : a;
            line(g, alpha(accent, 172), 3, origin, y, x, y);
            if (param == Equalizer.Param.GAIN) line(g, SOFT, 1, origin, y - 3.5, origin, y + 3.5);
            g.dispose();
        }
        @Override public void paintThumb(Graphics raw) {
            Graphics2D g = graphics(raw); double x = thumbRect.getCenterX(), y = thumbRect.getCenterY();
            if (slider.hasFocus()) { g.setColor(alpha(accent, 78)); g.fill(new Ellipse2D.Double(x - 8, y - 8, 16, 16)); }
            g.setColor(accent); g.fill(new Ellipse2D.Double(x - 5.5, y - 5.5, 11, 11)); g.dispose();
        }
        @Override protected TrackListener createTrackListener(JSlider s) {
            return new TrackListener() {
                @Override public void mousePressed(MouseEvent e) { if (SwingUtilities.isLeftMouseButton(e)) { slider.requestFocusInWindow(); slider.setValueIsAdjusting(true); slider.setValue(valueForXPosition(e.getX())); } }
                @Override public void mouseDragged(MouseEvent e) { if (slider.getValueIsAdjusting()) slider.setValue(valueForXPosition(e.getX())); }
                @Override public void mouseReleased(MouseEvent e) { slider.setValueIsAdjusting(false); }
            };
        }
    }
}
