package lj.eq;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import javax.swing.*;
import javax.swing.filechooser.FileNameExtensionFilter;
import java.awt.Component;

/** Portable, data-only EQ snapshots. Never deserializes objects or executes profile content. */
final class Profiles {
    static final String EXT = ".ljeq";
    static final int MAX_BYTES = 4096;
    private Profiles() {}
    static void save(Path target, Equalizer eq) throws IOException {
        Path file = target.toAbsolutePath().normalize(), parent = file.getParent();
        if (parent == null) throw new IOException("Ruta inválida");
        byte[] bytes = Session.encode(eq).getBytes(StandardCharsets.UTF_8);
        if (bytes.length > MAX_BYTES) throw new IOException("Perfil demasiado grande");
        Path tmp = Files.createTempFile(parent, ".ljeq-", ".tmp");
        try {
            Files.write(tmp, bytes, StandardOpenOption.TRUNCATE_EXISTING);
            // Do not replace a known-good profile non-atomically on an unsupported filesystem.
            Files.move(tmp, file, StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
        } finally { Files.deleteIfExists(tmp); }
    }
    static Equalizer read(Path path) throws IOException {
        if (!Files.isRegularFile(path, LinkOption.NOFOLLOW_LINKS)) throw new IOException("Elige un archivo de perfil normal");
        byte[] bytes;
        try (InputStream in = Files.newInputStream(path, LinkOption.NOFOLLOW_LINKS)) { bytes = in.readNBytes(MAX_BYTES + 1); }
        if (bytes.length == 0 || bytes.length > MAX_BYTES) throw new IOException("Tamaño de perfil inválido");
        String raw = new String(bytes, StandardCharsets.UTF_8);
        Equalizer loaded = Session.decode(raw);
        // Session.decode intentionally falls back on malformed preferences. For imports, reject instead.
        if (!Session.encode(loaded).equals(raw)) throw new IOException("Perfil inválido o incompatible");
        return loaded;
    }
    static void apply(Equalizer eq, Equalizer loaded) {
        // Rebuild for the current audio stream's sample rate, not the saved device.
        Biquad[] filters = new Biquad[loaded.bandCount()];
        for (int i = 0; i < filters.length; i++) filters[i] = Biquad.from(loaded.bands[i], eq.sampleRate);
        eq.bands = loaded.bands; eq.filters = filters; eq.selected = loaded.selected;
        eq.balance = loaded.balance; eq.width = loaded.width; eq.channelMode = loaded.channelMode; eq.preampDb = loaded.preampDb; eq.bypass = loaded.bypass; eq.preset = loaded.preset;
        eq.changed.run();
    }
    private static JFileChooser chooser() {
        JFileChooser c = new JFileChooser();
        c.setAcceptAllFileFilterUsed(false);
        c.setFileFilter(new FileNameExtensionFilter("Perfil LJ-EQ (*.ljeq)", "ljeq"));
        return c;
    }
    static void exportDialog(Component parent, Equalizer eq) {
        JFileChooser c = chooser(); c.setDialogTitle("Guardar mi configuración");
        c.setSelectedFile(new File("Mi-sonido.ljeq"));
        if (c.showSaveDialog(parent) != JFileChooser.APPROVE_OPTION) return;
        Path path = c.getSelectedFile().toPath();
        if (!path.getFileName().toString().toLowerCase(java.util.Locale.ROOT).endsWith(EXT)) path = path.resolveSibling(path.getFileName()+EXT);
        if (Files.exists(path, LinkOption.NOFOLLOW_LINKS) && JOptionPane.showConfirmDialog(parent,"¿Reemplazar el perfil existente?", "Guardar perfil", JOptionPane.YES_NO_OPTION) != JOptionPane.YES_OPTION) return;
        try { save(path, eq); JOptionPane.showMessageDialog(parent,"Perfil guardado. Puedes copiarlo a otro equipo con LJ-EQ."); }
        catch (IOException | SecurityException e) { JOptionPane.showMessageDialog(parent,"No se pudo guardar el perfil. Comprueba permisos y ubicación.","Perfil",JOptionPane.ERROR_MESSAGE); }
    }
    static void importDialog(Component parent, Equalizer eq, Runnable stop) {
        JFileChooser c = chooser(); c.setDialogTitle("Cargar mi configuración");
        if (c.showOpenDialog(parent) != JFileChooser.APPROVE_OPTION) return;
        try {
            Equalizer loaded = read(c.getSelectedFile().toPath());
            String message = "Cargar "+loaded.bandCount()+" bandas · "+loaded.channelMode.label+" · preamp "+Equalizer.signed(loaded.preampDb)+" dB.\nSe detendrá el audio. Baja el volumen antes de reanudar.";
            if (JOptionPane.showConfirmDialog(parent,message,"Cargar perfil",JOptionPane.OK_CANCEL_OPTION) != JOptionPane.OK_OPTION) return;
            stop.run(); apply(eq, loaded);
        } catch (IOException | SecurityException e) { JOptionPane.showMessageDialog(parent,"Perfil inválido o inaccesible. La curva actual no cambió.","Perfil",JOptionPane.ERROR_MESSAGE); }
    }
}
