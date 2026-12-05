package lj.eq;

import javax.swing.*;
import java.awt.*;
import java.awt.event.*;
import java.awt.image.BufferedImage;
import java.nio.file.*;
import java.net.URISyntaxException;

public final class Main {
    private Main() {}
    public static void main(String[] args) {
        System.setProperty("apple.awt.application.name", "LJ EQ");
        SwingUtilities.invokeLater(Main::open);
    }
    static void theme() {
        try { javax.swing.plaf.metal.MetalLookAndFeel.setCurrentTheme(new StudioTheme()); UIManager.setLookAndFeel(new javax.swing.plaf.metal.MetalLookAndFeel()); }
        catch (UnsupportedLookAndFeelException e) { /* Keep the installed system theme. */ }
        StudioTheme.installDefaults();
        UIManager.put("MenuItem.selectionBackground", Style.c(0x37423B)); UIManager.put("MenuItem.selectionForeground", Style.TXT);
        UIManager.put("PopupMenu.background", Style.PANEL); UIManager.put("ToolTip.background", Style.PANEL); UIManager.put("ToolTip.foreground", Style.TXT);
        UIManager.put("ToolTip.font", Style.regular(13)); UIManager.put("ToolTip.border", BorderFactory.createCompoundBorder(BorderFactory.createLineBorder(Style.LINE), BorderFactory.createEmptyBorder(4, 8, 4, 8)));
    }
    private static void open() {
        theme();
        boolean customChrome = !System.getProperty("os.name", "").toLowerCase(java.util.Locale.ROOT).contains("mac") && UIManager.getLookAndFeel().getSupportsWindowDecorations();
        JFrame.setDefaultLookAndFeelDecorated(customChrome); JDialog.setDefaultLookAndFeelDecorated(customChrome);
        Equalizer eq = Session.load(); Editor editor = new Editor(eq); editor.setPreferredSize(new Dimension(1280, 780));
        JFrame frame = new JFrame("LJ EQ Studio · " + Updates.VERSION); frame.setName("LJ EQ"); frame.setDefaultCloseOperation(WindowConstants.DO_NOTHING_ON_CLOSE);
        BufferedImage icon = new BufferedImage(128, 128, BufferedImage.TYPE_INT_ARGB); Graphics2D ig = icon.createGraphics();
        ig.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
        Style.Mark.draw(ig, 128); ig.dispose(); frame.setIconImage(icon);
        if (Taskbar.isTaskbarSupported() && Taskbar.getTaskbar().isSupported(Taskbar.Feature.ICON_IMAGE)) Taskbar.getTaskbar().setIconImage(icon);
        Rectangle available = GraphicsEnvironment.getLocalGraphicsEnvironment().getMaximumWindowBounds();
        if (available.width < 890 || available.height < 600) {
            editor.setPreferredSize(new Dimension(900, 600)); frame.setContentPane(new JScrollPane(editor));
        } else frame.setContentPane(editor);
        frame.pack(); frame.setMinimumSize(new Dimension(Math.min(888, available.width), Math.min(596, available.height)));
        frame.setSize(Math.min(frame.getWidth(), available.width), Math.min(frame.getHeight(), available.height)); frame.setLocationRelativeTo(null);
        frame.addWindowListener(new WindowAdapter() {
            @Override public void windowClosing(WindowEvent event) {
                // Accept the in-progress numeric edit before taking the snapshot.
                Component focus = KeyboardFocusManager.getCurrentKeyboardFocusManager().getFocusOwner();
                if (focus instanceof JTextField field) field.postActionEvent();
                if (!Session.save(eq)) JOptionPane.showMessageDialog(frame, "No se pudo guardar la curva para la próxima sesión.", "LJ EQ", JOptionPane.WARNING_MESSAGE);
                editor.transport.player.close();
                frame.dispose();
            }
        });
        if (Desktop.isDesktopSupported() && Desktop.getDesktop().isSupported(Desktop.Action.APP_QUIT_HANDLER)) {
            Desktop.getDesktop().setQuitHandler((event, response) -> SwingUtilities.invokeLater(() -> {
                frame.dispatchEvent(new WindowEvent(frame, WindowEvent.WINDOW_CLOSING));
                response.performQuit();
            }));
        }
        frame.setVisible(true); editor.graph.requestFocusInWindow(); Updates.check(frame,false);
        try {
            Path location = Path.of(Main.class.getProtectionDomain().getCodeSource().getLocation().toURI());
            Path demo = location.resolveSibling("audio").resolve("Prueba-de-cuerdas.wav");
            if (Files.isRegularFile(location) && Files.isRegularFile(demo)) editor.transport.player.load(demo.toFile());
        } catch (URISyntaxException | SecurityException e) { /* The file chooser also works without the bundled sample. */ }
    }
}
