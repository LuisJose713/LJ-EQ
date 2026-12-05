package lj.eq;

import javax.swing.*;
import java.awt.*;
import java.awt.event.*;
import static lj.eq.Style.*;

/** Desktop commands shared between the toolbar and menu bar. No command starts live capture automatically. */
final class StudioNavigation {
    private final Editor editor;
    private final int shortcut;
    StudioNavigation(Editor editor, boolean mac) {
        this.editor = editor;
        shortcut = mac ? InputEvent.META_DOWN_MASK : InputEvent.CTRL_DOWN_MASK;
    }
    private JMenuItem item(String title, int key, Runnable action) {
        JMenuItem item = new JMenuItem(title);
        if (key != 0) item.setAccelerator(KeyStroke.getKeyStroke(key, shortcut));
        item.addActionListener(e -> action.run());
        return item;
    }
    private void save(){Profiles.exportDialog(editor,editor.eq);}
    private void load(){Profiles.importDialog(editor,editor.eq,editor.transport.player::stop);}
    JMenuBar menuBar() {
        JMenuBar bar=new JMenuBar();bar.setBackground(HEADER);bar.setBorder(BorderFactory.createMatteBorder(0,0,1,0,LINE));
        JMenu file=new JMenu("Archivo"), audio=new JMenu("Audio"), tools=new JMenu("Herramientas"), help=new JMenu("Ayuda");
        file.add(item("Abrir WAV…",KeyEvent.VK_O,editor.transport::chooseFile));
        file.addSeparator();file.add(item("Guardar perfil…",KeyEvent.VK_S,this::save));file.add(item("Cargar perfil…",KeyEvent.VK_L,this::load));
        audio.add(item("Canales y estéreo…",0,editor.transport::channelDialog));
        audio.add(item("Configurar salida / DAC…",0,editor.transport::outputDialog));
        audio.add(item("Entrada en vivo (experimental)…",0,editor.transport::liveDialog));
        audio.addSeparator();audio.add(item("Detener audio",KeyEvent.VK_PERIOD,editor.transport.player::stop));
        audio.addSeparator();audio.add(item("Audio del sistema · cable virtual…",0,editor.transport::systemAudioDialog));
        audio.add(item("Perfiles de equipo…",0,()->EquipmentProfiles.choose(editor,editor.eq)));
        tools.add(item("Signal Lab · FFT y niveles",KeyEvent.VK_M,editor.transport::showMeters));
        tools.add(item("Diagnóstico de señal",KeyEvent.VK_I,editor.transport::showDiagnostics));
        help.add(item("Comprobar actualizaciones",0,()->Updates.check(editor,true)));
        help.add(item("Configurar repositorio…",0,()->Updates.configure(editor)));
        help.add(item("Acerca de LJ-EQ",0,()->JOptionPane.showMessageDialog(editor,new Object[]{"LJ-EQ Studio · "+Updates.VERSION,"DSP de 64 bits · PCM 16/24 bits","Audio del sistema: integración nativa pendiente."},"LJ-EQ Studio",JOptionPane.INFORMATION_MESSAGE)));
        for(JMenu menu:new JMenu[]{file,audio,tools,help})bar.add(menu);
        return bar;
    }
    JPanel toolbar() {
        JPanel bar=new JPanel(new BorderLayout(10,0));bar.setBackground(HEADER);
        bar.setBorder(BorderFactory.createCompoundBorder(BorderFactory.createMatteBorder(0,0,1,0,LINE),BorderFactory.createEmptyBorder(7,14,7,14)));
        JPanel actions=clear(new FlowLayout(FlowLayout.LEFT,6,0));
        add(actions,"Guardar",this::save);add(actions,"Cargar",this::load);add(actions,"Canales",editor.transport::channelDialog);add(actions,"Equipo",()->EquipmentProfiles.choose(editor,editor.eq));add(actions,"Signal Lab",editor.transport::showMeters);add(actions,"Audio global",editor.transport::systemAudioDialog);
        bar.add(actions,BorderLayout.WEST);
        JButton stop=new JButton("Detener audio");stop.setForeground(BANDS[0]);stop.setToolTipText("Detiene el reproductor y la ruta de entrada de LJ-EQ; no silencia otras aplicaciones.");stop.addActionListener(e->editor.transport.player.stop());
        JPanel right=clear(new FlowLayout(FlowLayout.RIGHT,8,0));right.add(label("STUDIO  "+Updates.VERSION,mono(11),MUTED));right.add(stop);bar.add(right,BorderLayout.EAST);
        return bar;
    }
    private static void add(JPanel panel,String title,Runnable action){JButton b=new JButton(title);b.setCursor(Cursor.getPredefinedCursor(Cursor.HAND_CURSOR));b.addActionListener(e->action.run());panel.add(b);}
}
