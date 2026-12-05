package lj.eq;

import javax.swing.*;
import javax.swing.border.EmptyBorder;
import java.awt.*;
import java.awt.event.ActionEvent;
import java.util.Arrays;
import lj.eq.Style.Button;
import static lj.eq.Style.*;

final class Editor extends JPanel {
    final Equalizer eq;
    final CurveView graph;
    final Transport transport;
    final ParameterRow[] parameters = new ParameterRow[Equalizer.Param.values().length];
    final JButton[] chips = new JButton[Equalizer.MAX_BANDS];
    final Button bypass = new Button("Bypass", ButtonIcon.POWER), bank = new Button("", ButtonIcon.DOWN),
            active = new Button("Activa", ButtonIcon.DOT), kind = new Button("", ButtonIcon.DOWN);
    private final JLabel id = label("", mono(12), MUTED), title = label("", medium(30), TXT),
            count = label("", regular(13), SOFT);
    private final JPanel legend, content, topBar;
    private JPanel bandStrip, inspectorPanel, inspectorTop, inspectorRows;
    final Button mode = new Button("", ButtonIcon.DOWN);
    private int shownBands = 0;
    private boolean compact;

    Editor(Equalizer model) {
        super(new BorderLayout()); eq = model; graph = new CurveView(eq); setBackground(BG);
        legend = new JPanel() {
            @Override protected void paintComponent(Graphics raw) {
                Graphics2D g = graphics(raw); int y = getHeight() / 2;
                line(g, LIME, 2.4f, 1, y, 19, y); text(g, "Total", regular(12), SOFT, 26, y + 4);
                Color ink = eq.current().enabled ? BANDS[eq.selected] : MUTED;
                line(g, ink, 1.5f, 70, y, 76, y); line(g, ink, 1.5f, 81, y, 87, y);
                text(g, "Banda " + Equalizer.ordinal(eq.selected), regular(12), SOFT, 94, y + 4); g.dispose();
            }
        };
        legend.setOpaque(false); legend.setPreferredSize(new Dimension(147, 29));
        topBar = header(); add(topBar, BorderLayout.NORTH);
        content = clear(new BorderLayout(0, 19)); content.setBorder(new EmptyBorder(23, 26, 20, 26));
        JPanel work = clear(new BorderLayout(16, 0)); work.add(graphCard(), BorderLayout.CENTER); work.add(inspector(), BorderLayout.EAST);
        content.add(work, BorderLayout.CENTER); content.add(bandBank(), BorderLayout.SOUTH); add(content, BorderLayout.CENTER);
        transport = new Transport(eq); add(transport, BorderLayout.SOUTH);
        bypass.addActionListener(e -> eq.setBypass(!eq.bypass)); active.addActionListener(e -> eq.setEnabled(!eq.current().enabled));
        bank.addActionListener(e -> showMenu(bank, presetMenu())); kind.addActionListener(e -> showMenu(kind, filterMenu()));
        eq.changed = this::sync; sync();
    }
    JPopupMenu presetMenu() {
        Equalizer.Preset[] presets = Equalizer.Preset.values();
        JPopupMenu popup = menu(Arrays.stream(presets).map(p -> p.label).toArray(String[]::new), eq.preset == null ? -1 : eq.preset.ordinal(), i -> eq.applyListeningPreset(presets[i]));
        popup.addSeparator();
        JMenuItem save = new JMenuItem("Guardar mi configuración…");
        save.addActionListener(e -> Profiles.exportDialog(this, eq)); popup.add(save);
        JMenuItem load = new JMenuItem("Cargar mi configuración…");
        load.addActionListener(e -> Profiles.importDialog(this, eq, transport.player::stop)); popup.add(load);
        return popup;
    }
    JPopupMenu filterMenu() {
        Equalizer.Kind[] kinds = Equalizer.Kind.values();
        return menu(Arrays.stream(kinds).map(k -> k.label).toArray(String[]::new), eq.current().kind.ordinal(), i -> eq.setKind(kinds[i]));
    }
    private static void showMenu(JButton sender, JPopupMenu popup) {
        Dimension d = popup.getPreferredSize(); popup.setPopupSize(Math.max(sender.getWidth(), d.width), d.height); popup.show(sender, 0, sender.getHeight() + 3);
    }
    @Override public void doLayout() {
        boolean shortWindow = getHeight() < 642;
        if (shortWindow != compact && bandStrip != null) {
            compact = shortWindow;
            content.setBorder(new EmptyBorder(compact ? 10 : 23, 26, compact ? 9 : 20, 26));
            ((BorderLayout)content.getLayout()).setVgap(compact ? 10 : 19);
            sizeStrip();
            headerInsets(topBar, compact ? 7 : 15);
            inspectorPanel.setBorder(new EmptyBorder(compact?9:17,18,compact?9:18,18));
            ((BorderLayout)inspectorPanel.getLayout()).setVgap(compact?5:11);
            ((BorderLayout)inspectorTop.getLayout()).setVgap(compact?2:5);
            ((GridLayout)inspectorRows.getLayout()).setVgap(compact?4:10);
        }
        super.doLayout();
    }
    private static void headerInsets(JPanel bar, int vertical) {
        bar.setBorder(BorderFactory.createCompoundBorder(BorderFactory.createMatteBorder(0, 0, 1, 0, LINE), new EmptyBorder(vertical, 27, vertical, 27)));
    }
    private JPanel header() {
        JPanel bar = new JPanel(new BorderLayout()); bar.setBackground(HEADER);
        headerInsets(bar, 15);
        JPanel left = clear(new FlowLayout(FlowLayout.LEFT, 0, 0)); left.add(new Mark()); left.add(Box.createHorizontalStrut(13));
        JLabel word = label("LJ EQ", medium(29), TXT); left.add(word); left.add(Box.createHorizontalStrut(21));
        JPanel rule = new JPanel(); rule.setBackground(LINE); rule.setPreferredSize(new Dimension(1, 27)); left.add(rule); left.add(Box.createHorizontalStrut(18));
        left.add(label("STUDIO  /  EQ PARAMÉTRICO", regular(12), SOFT)); bar.add(left, BorderLayout.WEST);
        JPanel right = clear(new FlowLayout(FlowLayout.RIGHT, 0, 4)); right.add(label("Perfil musical", regular(13), MUTED)); right.add(Box.createHorizontalStrut(9));
        bank.setToolTipText("Elige un género como punto de partida. Aplica margen de ganancia; puedes editar todas las bandas."); bank.setPreferredSize(new Dimension(166, 35)); bank.setName("preset"); right.add(bank); right.add(Box.createHorizontalStrut(10));
        bypass.setPreferredSize(new Dimension(94, 35)); bypass.setToolTipText("Comparar la curva con una respuesta plana"); right.add(bypass); bar.add(right, BorderLayout.EAST); return bar;
    }
    private JPanel graphCard() {
        Card card = new Card(new BorderLayout(0, 13)); card.setBorder(new EmptyBorder(19, 18, 16, 18));
        JPanel head = clear(new BorderLayout(5, 0)); head.add(label("Respuesta en frecuencia", medium(23), TXT), BorderLayout.WEST); head.add(legend, BorderLayout.EAST);
        card.add(head, BorderLayout.NORTH); card.add(graph, BorderLayout.CENTER);
        JPanel hint = clear(new BorderLayout(6, 0)); hint.add(label("Arrastra un punto  ·  Mayús para ajuste fino", regular(12), SOFT), BorderLayout.WEST);
        hint.add(label("Curva EQ · sin preamp", regular(12), MUTED), BorderLayout.EAST); card.add(hint, BorderLayout.SOUTH); return card;
    }
    private JPanel inspector() {
        Card panel = new Card(new BorderLayout(0, 11)); inspectorPanel=panel; panel.setBorder(new EmptyBorder(17, 18, 18, 18)); panel.setPreferredSize(new Dimension(268, 380));
        JPanel top = clear(new BorderLayout(0, 5)); inspectorTop=top; JPanel identity = clear(new BorderLayout()); identity.add(id, BorderLayout.WEST);
        active.setFont(medium(12)); active.setPreferredSize(new Dimension(82, 27)); identity.add(active, BorderLayout.EAST); top.add(identity, BorderLayout.NORTH);
        top.add(title, BorderLayout.CENTER);
        JPanel type = clear(new BorderLayout(5, 0)); type.setBorder(new EmptyBorder(5, 0, 10, 0));
        type.add(label("Filtro", regular(13), MUTED), BorderLayout.WEST); kind.setPreferredSize(new Dimension(172, 32)); type.add(kind, BorderLayout.EAST); top.add(type, BorderLayout.SOUTH);
        top.setBorder(BorderFactory.createMatteBorder(0, 0, 1, 0, LINE)); panel.add(top, BorderLayout.NORTH);
        JPanel rows = clear(new GridLayout(3, 1, 0, 10)); inspectorRows=rows;
        for (Equalizer.Param p : Equalizer.Param.values()) { ParameterRow row = new ParameterRow(eq, p); parameters[p.ordinal()] = row; rows.add(row); }
        panel.add(rows, BorderLayout.CENTER); return panel;
    }
    private JPanel bandBank() {
        JPanel row = clear(new BorderLayout(0, 10)); JPanel heading = clear(new BorderLayout());
        heading.add(label("Bandas · selecciona cantidad", medium(19), TXT), BorderLayout.WEST); JPanel tools = clear(new FlowLayout(FlowLayout.RIGHT, 10, 0)); tools.add(count);
        mode.setPreferredSize(new Dimension(112, 29)); mode.setFont(medium(12)); tools.add(mode);
        mode.setToolTipText("Cambiar cantidad; se conservan las primeras bandas de una curva personalizada");
        mode.addActionListener(e -> showMenu(mode, menu(new String[]{"5 bandas", "6 bandas", "7 bandas", "8 bandas", "9 bandas", "10 bandas", "11 bandas", "12 bandas"}, eq.bandCount()-5, i -> changeMode(i+5))));
        heading.add(tools, BorderLayout.EAST); row.add(heading, BorderLayout.NORTH);
        bandStrip = clear(new GridLayout(1, 5, 8, 7));
        for (int i = 0; i < chips.length; i++) chips[i] = new BandButton(i);
        rebuildStrip(); row.add(bandStrip, BorderLayout.CENTER); return row;
    }
    private void changeMode(int n) {
        if (n == eq.bandCount()) return;
        if (n < eq.bandCount() && eq.preset == null && JOptionPane.showConfirmDialog(this, "Se eliminarán las bandas posteriores a la " + n + ". ¿Continuar?", "Cambiar bandas", JOptionPane.OK_CANCEL_OPTION) != JOptionPane.OK_OPTION) return;
        eq.setBandCount(n);
    }
    private void sizeStrip() {
        int rows = eq.bandCount() == 5 ? 1 : 2;
        bandStrip.setPreferredSize(new Dimension(500, rows * (compact ? 48 : 63) + (rows-1)*7));
    }
    private void rebuildStrip() {
        shownBands = eq.bandCount(); bandStrip.removeAll();
        bandStrip.setLayout(new GridLayout(shownBands==5?1:2, 0, 8, 7));
        for (int i=0; i<shownBands; i++) bandStrip.add(chips[i]);
        sizeStrip(); bandStrip.revalidate(); bandStrip.repaint();
    }
    private void sync() {
        Equalizer.Band b = eq.current(); Color accent = BANDS[eq.selected]; id.setText("BANDA " + Equalizer.ordinal(eq.selected)); id.setForeground(accent);
        title.setText(Equalizer.zone(b.hz)); bank.setText(eq.preset == null ? "Personalizada" : eq.preset.label); kind.setText(b.kind.label);
        active.setText(b.enabled ? "Activa" : "Inactiva"); active.accent = accent; active.on = b.enabled;
        active.getAccessibleContext().setAccessibleName(b.enabled ? "Desactivar banda" : "Activar banda");
        bypass.on = eq.bypass; bypass.getAccessibleContext().setAccessibleName(eq.bypass ? "Quitar bypass" : "Activar bypass");
        transport.player.updateCurve(eq);
        if (shownBands != eq.bandCount()) rebuildStrip();
        mode.setText(eq.bandCount() + " bandas");
        count.setText(eq.activeCount() + " / " + eq.bandCount() + " activas");
        for (ParameterRow row : parameters) row.sync();
        for (int i = 0; i < eq.bandCount(); i++) {
            Equalizer.Band band = eq.bands[i]; chips[i].getAccessibleContext().setAccessibleName("Banda " + (i + 1) + ", " + Equalizer.zone(band.hz) + ", " + Equalizer.frequency(band.hz) + ", " + Equalizer.signed(band.gain) + " dB" + (band.enabled ? "" : ", inactiva"));
            chips[i].setSelected(i == eq.selected); chips[i].repaint();
        }
        graph.invalidateData(); legend.repaint(); active.repaint(); bypass.repaint();
    }
    private final class BandButton extends JButton {
        private final int index;
        BandButton(int i) {
            index = i; setName("band-" + (i + 1)); setOpaque(false); setFocusPainted(false); setContentAreaFilled(false); setBorderPainted(false); setRolloverEnabled(true);
            setCursor(Cursor.getPredefinedCursor(Cursor.HAND_CURSOR)); addActionListener(e -> eq.select(index));
            for (int d : new int[]{-1, 1}) {
                String key = d < 0 ? "LEFT" : "RIGHT"; getInputMap().put(KeyStroke.getKeyStroke(key), key);
                getActionMap().put(key, new AbstractAction() { @Override public void actionPerformed(ActionEvent e) {
                    int next = Math.floorMod(index + d, eq.bandCount()); eq.select(next); chips[next].requestFocusInWindow();
                } });
            }
        }
        @Override protected void paintComponent(Graphics raw) {
            Graphics2D g = graphics(raw); int w = getWidth(), h = getHeight(); Equalizer.Band b = eq.bands[index];
            boolean sel = eq.selected == index; Color accent = b.enabled ? BANDS[index] : DIM;
            Color fill = sel ? blend(PANEL, accent, .085) : getModel().isRollover() ? c(0x273448) : PANEL;
            surface(g, w, h, 13, fill, hasFocus() ? LIME : sel ? alpha(accent, 205) : LINE);
            int pad = w < 150 ? 8 : 12;
            int top = h < 56 ? 7 : 10, baseline = h < 56 ? h-9 : h-12;
            g.setColor(alpha(accent, 27)); g.fillRoundRect(pad, top, 23, 18, 5, 5);
            centered(g, Equalizer.ordinal(index), mono(10), accent, pad+11.5, top+9);
            String name = Equalizer.zone(b.hz); Font f = medium(w < 140 ? 11 : 13);
            if (g.getFontMetrics(f).stringWidth(name) < w-pad*2-29) text(g, name, f, b.enabled ? TXT : MUTED, pad+29, top+14);
            Font value = mono(w<145?10:12);
            String freq = Equalizer.frequency(b.hz);
            String gain = b.enabled ? Equalizer.signed(b.gain) + " dB" : "Off";
            if (g.getFontMetrics(value).stringWidth(freq)+g.getFontMetrics(value).stringWidth(gain)+4 > w-pad*2) freq=freq.replace(" ", "");
            text(g, freq, value, SOFT, pad, baseline);
            text(g, gain, value, b.enabled ? accent : MUTED, w - pad - g.getFontMetrics(value).stringWidth(gain), baseline); g.dispose();
        }
    }
    private static Color blend(Color a, Color b, double t) {
        return new Color((int)(a.getRed() * (1-t) + b.getRed() * t), (int)(a.getGreen() * (1-t) + b.getGreen() * t), (int)(a.getBlue() * (1-t) + b.getBlue() * t));
    }
}
