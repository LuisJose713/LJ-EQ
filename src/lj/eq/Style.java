package lj.eq;

import javax.swing.*;
import javax.swing.border.EmptyBorder;
import java.awt.*;
import java.awt.geom.*;
import java.io.InputStream;

final class Style {
    static final Color BG = c(0x10141C), HEADER = c(0x151B25), PANEL = c(0x1B2330), PLOT = c(0x111823),
            FIELD = c(0x111722), LINE = c(0x303D50), GRID = c(0x273346), TXT = c(0xF0F4FA),
            SOFT = c(0xB5C3D4), MUTED = c(0x91A3BA), DIM = c(0x71859E), LIME = c(0x70E7D6);
    static final Color[] BANDS = {c(0xF5A67E), c(0xF6CD77), c(0xA5D98B), c(0x70DFC1), c(0x63D2EA), c(0x83B5FF), c(0xA8A0FF), c(0xD4A4F4), c(0xF5A1D0), c(0xF38A9D), c(0xE5BCA4), c(0xC5D6F3)};
    private static final Font REGULAR = face("Roboto-Regular.ttf", Font.PLAIN);
    private static final Font MEDIUM = face("Roboto-Medium.ttf", Font.BOLD);
    private static final Font MONO = new Font(Font.MONOSPACED, Font.PLAIN, 12);
    private Style() {}
    static Color c(int hex) { return new Color(hex); }
    static Color alpha(Color c, int a) { return new Color(c.getRed(), c.getGreen(), c.getBlue(), a); }
    private static Font face(String file, int fallbackStyle) {
        try (InputStream in = Style.class.getResourceAsStream("/fonts/" + file)) {
            if (in != null) return Font.createFont(Font.TRUETYPE_FONT, in);
        } catch (Exception ignored) { /* A system font keeps the editor usable without the resource. */ }
        return new Font(Font.SANS_SERIF, fallbackStyle, 12);
    }
    static Font regular(float size) { return REGULAR.deriveFont(size); }
    static Font medium(float size) { return MEDIUM.deriveFont(size); }
    static Font mono(float size) { return MONO.deriveFont(size); }
    static Graphics2D graphics(Graphics g) {
        Graphics2D p = (Graphics2D) g.create();
        p.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        p.setRenderingHint(RenderingHints.KEY_TEXT_ANTIALIASING, RenderingHints.VALUE_TEXT_ANTIALIAS_ON);
        p.setRenderingHint(RenderingHints.KEY_STROKE_CONTROL, RenderingHints.VALUE_STROKE_PURE);
        return p;
    }
    static void text(Graphics2D g, String s, Font f, Color ink, float x, float baseline) {
        g.setFont(f); g.setColor(ink); g.drawString(s, x, baseline);
    }
    static void centered(Graphics2D g, String s, Font f, Color ink, double x, double y) {
        FontMetrics m = g.getFontMetrics(f);
        text(g, s, f, ink, (float)(x - m.stringWidth(s) / 2.0), (float)(y + (m.getAscent() - m.getDescent()) / 2.0));
    }
    static JLabel label(String s, Font f, Color ink) {
        JLabel label = new JLabel(s) {
            @Override public Dimension getPreferredSize() {
                Dimension size = super.getPreferredSize();
                // Fractional desktop scaling can round glyph advances differently from layout.
                return new Dimension(size.width + Math.max(5, (getText().length() + 2) / 3), size.height);
            }
        };
        label.setFont(f); label.setForeground(ink); return label;
    }
    static JPanel clear(LayoutManager layout) { JPanel p = new JPanel(layout); p.setOpaque(false); return p; }
    static void line(Graphics2D g, Color color, float width, double x1, double y1, double x2, double y2) {
        g.setColor(color); g.setStroke(new BasicStroke(width, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND));
        g.draw(new Line2D.Double(x1, y1, x2, y2));
    }
    static void surface(Graphics2D g, int w, int h, int r, Color fill, Color edge) {
        RoundRectangle2D shape = new RoundRectangle2D.Double(.5, .5, w - 1., h - 1., r, r);
        g.setColor(fill); g.fill(shape); g.setColor(edge); g.setStroke(new BasicStroke(1)); g.draw(shape);
    }
    static class Card extends JPanel {
        Card(LayoutManager m) { super(m); setOpaque(false); }
        @Override protected void paintComponent(Graphics g) {
            Graphics2D p = graphics(g); surface(p, getWidth(), getHeight(), 18, PANEL, LINE); p.dispose();
        }
    }
    static final class Mark extends JComponent {
        Mark() { setPreferredSize(new Dimension(43, 43)); }
        static void draw(Graphics2D g, int size) {
            Graphics2D p = (Graphics2D)g.create(); p.scale(size / 44., size / 44.);
            p.setColor(LIME); p.fill(new RoundRectangle2D.Double(0, 0, 44, 44, 12, 12));
            Path2D wave = new Path2D.Double(); wave.moveTo(6.5, 26); wave.lineTo(13, 26); wave.lineTo(18, 14);
            wave.lineTo(21.7, 31); wave.lineTo(27.8, 10.5); wave.lineTo(31, 21.5); wave.lineTo(37.5, 21.5);
            p.setStroke(new BasicStroke(2.8f, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND)); p.setColor(BG); p.draw(wave); p.dispose();
        }
        @Override protected void paintComponent(Graphics g) { Graphics2D p = graphics(g); draw(p, Math.min(getWidth(), getHeight())); p.dispose(); }
    }
    static void filterIcon(Graphics2D p, Equalizer.Kind kind, double x, double y, double scale, Color col) {
        Graphics2D g = (Graphics2D)p.create(); g.translate(x, y); g.scale(scale, scale);
        line(g, alpha(col, 75), 1, 0, 11.5, 31, 11.5);
        Path2D path = new Path2D.Double();
        switch (kind) {
            case BELL -> { path.moveTo(0, 11.5); path.curveTo(11, 11.5, 10, 1, 15.5, 1); path.curveTo(21, 1, 20, 11.5, 31, 11.5); }
            case LOW -> { path.moveTo(0, 2); path.lineTo(8, 2); path.curveTo(15, 2, 16, 11.5, 24, 11.5); path.lineTo(31, 11.5); }
            case HIGH -> { path.moveTo(0, 11.5); path.lineTo(7, 11.5); path.curveTo(15, 11.5, 16, 2, 23, 2); path.lineTo(31, 2); }
        }
        g.setColor(col); g.setStroke(new BasicStroke(1.65f, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND)); g.draw(path); g.dispose();
    }
    enum ButtonIcon { DOWN, POWER, DOT, FILE, PLAY }
    static class Button extends JButton {
        final ButtonIcon icon;
        boolean on;
        Color accent = LIME;
        Button(String title, ButtonIcon icon) {
            super(title); this.icon = icon; setFont(medium(14)); setForeground(TXT); setOpaque(false);
            setContentAreaFilled(false); setFocusPainted(false); setBorderPainted(false); setRolloverEnabled(true);
            setBorder(new EmptyBorder(4, 12, 4, 12)); setCursor(Cursor.getPredefinedCursor(Cursor.HAND_CURSOR));
        }
        @Override public Dimension getPreferredSize() {
            Dimension d = super.getPreferredSize();
            return isPreferredSizeSet() ? d : new Dimension(d.width + 23, Math.max(34, d.height));
        }
        @Override protected void paintComponent(Graphics raw) {
            Graphics2D g = graphics(raw); int w = getWidth(), h = getHeight();
            Color ink = !isEnabled() ? DIM : on ? accent : TXT;
            Color bg = on ? alpha(accent, 18) : FIELD;
            if (getModel().isRollover()) bg = on ? alpha(accent, 34) : c(0x29374A);
            surface(g, w, h, 11, bg, hasFocus() ? LIME : on ? alpha(accent, 145) : LINE);
            Font f = getFont(); int tw = g.getFontMetrics(f).stringWidth(getText());
            int start = icon == ButtonIcon.DOWN ? 12 : Math.max(8, (w - tw - 20) / 2);
            if (icon == ButtonIcon.DOWN) {
                double cx = w - 15, cy = h / 2.; line(g, MUTED, 1.5f, cx - 3, cy - 1.5, cx, cy + 1.5); line(g, MUTED, 1.5f, cx, cy + 1.5, cx + 3, cy - 1.5);
            } else if (icon == ButtonIcon.POWER) {
                double cy = h / 2.; g.setColor(ink); g.setStroke(new BasicStroke(1.6f, BasicStroke.CAP_ROUND, BasicStroke.JOIN_ROUND));
                g.draw(new Arc2D.Double(start, cy - 5.5, 12, 12, 128, 284, Arc2D.OPEN)); line(g, ink, 1.6f, start + 6, cy - 7, start + 6, cy - 1); start += 20;
            } else if (icon == ButtonIcon.FILE) {
                double y = h / 2.; Path2D folder = new Path2D.Double();
                folder.moveTo(start, y-5); folder.lineTo(start+5,y-5); folder.lineTo(start+7,y-3); folder.lineTo(start+13,y-3);
                folder.lineTo(start+13,y+5); folder.lineTo(start,y+5); folder.closePath();
                g.setColor(ink); g.setStroke(new BasicStroke(1.4f)); g.draw(folder); start += 20;
            } else if (icon == ButtonIcon.PLAY) {
                int y = h / 2; g.setColor(ink);
                if (on) g.fillRoundRect(start+1, y-4, 9, 9, 2, 2);
                else g.fillPolygon(new int[]{start+2, start+2, start+11}, new int[]{y-6,y+6,y},3);
                start += 18;
            } else {
                g.setColor(on ? accent : DIM); g.fill(new Ellipse2D.Double(start, h / 2. - 3, 6, 6)); start += 14;
            }
            FontMetrics fm = g.getFontMetrics(f);
            text(g, getText(), f, ink, start, (h + fm.getAscent() - fm.getDescent()) / 2f); g.dispose();
        }
    }
    static JPopupMenu menu(String[] names, int selected, java.util.function.IntConsumer handler) {
        JPopupMenu menu = new JPopupMenu(); menu.setBackground(PANEL);
        menu.setBorder(BorderFactory.createCompoundBorder(BorderFactory.createLineBorder(LINE), new EmptyBorder(4, 4, 4, 4)));
        for (int i = 0; i < names.length; i++) {
            int index = i; JMenuItem item = new JMenuItem(names[i]); item.setFont(regular(14)); item.setForeground(i == selected ? LIME : TXT);
            item.setBackground(PANEL); item.setBorder(new EmptyBorder(8, 12, 8, 16)); item.addActionListener(e -> handler.accept(index)); menu.add(item);
        }
        return menu;
    }
}
