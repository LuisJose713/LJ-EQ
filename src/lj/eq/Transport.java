package lj.eq;

import javax.swing.*;
import javax.sound.sampled.*;
import javax.swing.border.EmptyBorder;
import javax.swing.filechooser.FileNameExtensionFilter;
import java.awt.*;
import static lj.eq.Style.*;

final class Transport extends JPanel {
    final WavPlayer player;
    private final Equalizer eq;
    private final Style.Button open = new Style.Button("Abrir WAV", ButtonIcon.FILE), play = new Style.Button("Reproducir", ButtonIcon.PLAY);
    private final JLabel status = label("", regular(13), SOFT), format = label("", mono(11), MUTED), peak = label("Clip de salida", medium(12), BANDS[0]);
    private JFileChooser chooser;
    private WavPlayer.View current = new WavPlayer.View(null, WavPlayer.State.EMPTY, "", false, "");
    Transport(Equalizer model) {
        super(new BorderLayout(14, 0)); eq = model; setBackground(HEADER);
        setBorder(BorderFactory.createCompoundBorder(BorderFactory.createMatteBorder(1, 0, 0, 0, LINE), new EmptyBorder(6, 26, 7, 26)));
        JPanel left = clear(new FlowLayout(FlowLayout.LEFT, 0, 0)); open.setPreferredSize(new Dimension(112, 31)); play.setPreferredSize(new Dimension(112, 31));
        left.add(open); left.add(Box.createHorizontalStrut(7)); left.add(play); left.add(Box.createHorizontalStrut(7)); Style.Button studio=new Style.Button("Audio / Pro", ButtonIcon.DOWN); studio.setPreferredSize(new Dimension(112,31)); left.add(studio); studio.addActionListener(e->tools(studio)); add(left, BorderLayout.WEST); add(status, BorderLayout.CENTER);
        JPanel right = clear(new GridBagLayout()); right.add(peak); right.add(Box.createHorizontalStrut(8)); right.add(format); add(right, BorderLayout.EAST);
        player = new WavPlayer(eq, this::showView, null);
        open.addActionListener(e -> chooseFile());
        play.addActionListener(e -> { if (current.state() == WavPlayer.State.PLAYING) player.stop(); else player.play(); });
        peak.setToolTipText("Al menos una muestra alcanzó el límite de salida. Reduce la ganancia de las bandas."); showView(current);
    }
    private void tools(JButton anchor){
        JPopupMenu m=new JPopupMenu();
        JMenu channels = new JMenu("Canales · " + eq.channelMode.label);
        ButtonGroup modes = new ButtonGroup();
        for (Equalizer.Channels mode : Equalizer.Channels.values()) {
            JRadioButtonMenuItem item = new JRadioButtonMenuItem(mode.label, eq.channelMode == mode);
            item.addActionListener(e -> eq.setChannelMode(mode)); modes.add(item); channels.add(item);
        }
        channels.setToolTipText("Mono suma L/R al 50%; solo L o R duplica ese canal. Bypass desactiva EQ, no la ruta."); m.add(channels);
        JMenuItem stereo = new JMenuItem("Balance y amplitud estéreo…");
        stereo.addActionListener(e -> stereoDialog()); m.add(stereo);
        JMenuItem info=new JMenuItem("Información de señal y buffers");info.addActionListener(e->JOptionPane.showMessageDialog(this,player.diagnostics()+"\nCanales DSP: "+eq.channelMode.label,"Señal PCM · diagnóstico",JOptionPane.INFORMATION_MESSAGE));m.add(info);
        JMenuItem a=new JMenuItem("Entrada en vivo / consola / cable virtual");a.addActionListener(e->liveDialog());m.add(a);
        JMenuItem b=new JMenuItem("Salida WAV / DAC y profundidad");b.addActionListener(e->outputDialog());m.add(b);
        JMenuItem c=new JMenuItem("Analizador FFT y medidores L/R");c.addActionListener(e->{JDialog d=new JDialog(SwingUtilities.getWindowAncestor(this),"LJ-EQ · Signal Lab",Dialog.ModalityType.MODELESS);d.setDefaultCloseOperation(WindowConstants.DISPOSE_ON_CLOSE);d.add(new MeterPanel(player.meter));d.pack();d.setLocationRelativeTo(this);d.setVisible(true);});m.add(c);
        JMenuItem p=new JMenuItem("Preamp / headroom ("+Equalizer.signed(eq.preampDb)+" dB)");p.addActionListener(e->{JSlider s=new JSlider(-24,0,(int)eq.preampDb);s.setMajorTickSpacing(6);s.setPaintTicks(true);s.setPaintLabels(true);if(JOptionPane.showConfirmDialog(this,s,"Preamp · atenuación antes de cuantizar (dB)",JOptionPane.OK_CANCEL_OPTION)==JOptionPane.OK_OPTION)eq.setPreamp(s.getValue());});m.add(p);
        JMenuItem h=new JMenuItem("Calcular margen de seguridad (headroom)");h.addActionListener(e->{double db=eq.recommendedPreamp();if(db < -24){JOptionPane.showMessageDialog(this,"La curva requiere aproximadamente "+Equalizer.signed(db)+" dB de margen conservador. Reduce las ganancias positivas antes de continuar. No es un limitador ni garantiza ausencia de picos transitorios.");return;}if(JOptionPane.showConfirmDialog(this,"Aplicar preamp de "+Equalizer.signed(db)+" dB según la suma de ganancias positivas? No garantiza ausencia de picos transitorios.","Headroom",JOptionPane.OK_CANCEL_OPTION)==JOptionPane.OK_OPTION)eq.setPreamp(db);});m.add(h);
        JMenuItem u=new JMenuItem("Actualizaciones de GitHub");u.addActionListener(e->Updates.configure(this));m.add(u);m.show(anchor,0,-m.getPreferredSize().height);
    }
    void showDiagnostics() { JOptionPane.showMessageDialog(this,player.diagnostics()+"\nCanales DSP: "+eq.channelMode.label,"Señal PCM · diagnóstico",JOptionPane.INFORMATION_MESSAGE); }
    void showMeters() {
        JDialog d=new JDialog(SwingUtilities.getWindowAncestor(this),"LJ-EQ · Signal Lab",Dialog.ModalityType.MODELESS);d.setDefaultCloseOperation(WindowConstants.DISPOSE_ON_CLOSE);d.add(new MeterPanel(player.meter));d.pack();d.setLocationRelativeTo(this);d.setVisible(true);
    }
    void channelDialog() {
        JComboBox<Equalizer.Channels> modes=new JComboBox<>(Equalizer.Channels.values());modes.setSelectedItem(eq.channelMode);
        modes.setRenderer(new DefaultListCellRenderer(){@Override public Component getListCellRendererComponent(JList<?> list,Object value,int index,boolean selected,boolean focus){return super.getListCellRendererComponent(list,value instanceof Equalizer.Channels mode?mode.label:value,index,selected,focus);}});
        JSlider balance=new JSlider(-100,100,eq.balance),width=new JSlider(0,150,eq.width);
        for(JSlider slider:new JSlider[]{balance,width}){slider.setMajorTickSpacing(50);slider.setPaintTicks(true);slider.setPaintLabels(true);}
        JPanel panel=new JPanel(new GridLayout(0,1,5,5));panel.add(new JLabel("Distribución de canales"));panel.add(modes);panel.add(new JLabel("Balance · izquierda / centro / derecha"));panel.add(balance);panel.add(new JLabel("Amplitud · 0 mono / 100 original / 150 amplia"));panel.add(width);
        if(JOptionPane.showConfirmDialog(this,panel,"Stereo Lab · canales",JOptionPane.OK_CANCEL_OPTION)==JOptionPane.OK_OPTION){eq.setChannelMode((Equalizer.Channels)modes.getSelectedItem());eq.setStereoControls(balance.getValue(),width.getValue());}
    }
    private void stereoDialog() {
        JSlider balance = new JSlider(-100, 100, eq.balance), width = new JSlider(0, 150, eq.width);
        balance.setMajorTickSpacing(50); balance.setPaintTicks(true); balance.setPaintLabels(true);
        width.setMajorTickSpacing(50); width.setPaintTicks(true); width.setPaintLabels(true);
        JPanel panel = new JPanel(new GridLayout(0,1,4,4));
        panel.add(new JLabel("Balance: -100 izquierda · 0 centro · +100 derecha")); panel.add(balance);
        panel.add(new JLabel("Amplitud: 0 mono · 100 original · 150 amplia")); panel.add(width);
        panel.add(new JLabel("Sobre 100% se atenúa el centro para evitar ganancia adicional."));
        if (JOptionPane.showConfirmDialog(this,panel,"Control estéreo",JOptionPane.OK_CANCEL_OPTION)==JOptionPane.OK_OPTION) eq.setStereoControls(balance.getValue(),width.getValue());
    }
    private static Mixer.Info[] devices(boolean input){return java.util.Arrays.stream(AudioSystem.getMixerInfo()).filter(i->{try{Mixer m=AudioSystem.getMixer(i);return java.util.Arrays.stream(input?m.getTargetLineInfo():m.getSourceLineInfo()).anyMatch(l->(input?TargetDataLine.class:SourceDataLine.class).isAssignableFrom(l.getLineClass()));}catch(Exception e){return false;}}).toArray(Mixer.Info[]::new);}
    void systemAudioDialog(){
        if(player.liveInput && current.state()==WavPlayer.State.PLAYING){
            if(JOptionPane.showConfirmDialog(this,"Hay una ruta en vivo. ¿Detenerla? Si usas un cable virtual, restaura los altavoces en el sistema.","Audio global",JOptionPane.YES_NO_OPTION)==JOptionPane.YES_OPTION)player.stop();
            return;
        }
        String guide=SystemAudioRoute.guide(Main.isMac(),System.getProperty("os.name", "").toLowerCase(java.util.Locale.ROOT).contains("win"));
        JTextArea instructions=new JTextArea(guide+"\n\nBaja el volumen antes de empezar. No uses el mismo cable como salida ni actives Escuchar este dispositivo. Para restaurar el sonido normal, detén LJ-EQ y vuelve a seleccionar tus altavoces en el sistema.",7,48);instructions.setEditable(false);instructions.setLineWrap(true);instructions.setWrapStyleWord(true);
        if(JOptionPane.showConfirmDialog(this,instructions,"Audio del sistema · cable virtual",JOptionPane.OK_CANCEL_OPTION)==JOptionPane.OK_OPTION)liveDialog(true);
    }
    void liveDialog(){liveDialog(false);}
    private void liveDialog(boolean system){
        Mixer.Info[] ins=devices(true),outs=devices(false);if(system){ins=java.util.Arrays.stream(ins).filter(SystemAudioRoute::knownVirtual).toArray(Mixer.Info[]::new);outs=java.util.Arrays.stream(outs).filter(i->!SystemAudioRoute.knownVirtual(i)&&!GlobalAudioFormats.ambiguousOutput(i.getName())).toArray(Mixer.Info[]::new);}if(ins.length==0||outs.length==0){JOptionPane.showMessageDialog(this,system?"No se detectó un cable virtual compatible y una salida distinta. Comprueba el controlador y reinicia LJ-EQ.":"No hay dispositivos de entrada/salida PCM disponibles.");return;}
        JComboBox<Mixer.Info> in=new JComboBox<>(ins),out=new JComboBox<>(outs);JComboBox<Integer> rate=new JComboBox<>(new Integer[]{44100,48000,88200,96000,176400,192000}),bits=new JComboBox<>(new Integer[]{24,16});rate.setSelectedItem(48000);if(system)bits.setSelectedItem(16);
        if(system){globalRouteDialog(in,out);return;}
        JPanel p=new JPanel(new GridLayout(0,1,4,4));p.add(new JLabel("Entrada (interfaz o cable virtual)"));p.add(in);p.add(new JLabel("Salida física / DAC (no el cable virtual)"));p.add(out);p.add(new JLabel("Frecuencia Hz (sin conversión en LJ-EQ)"));p.add(rate);p.add(new JLabel("Profundidad PCM"));p.add(bits);p.add(new JLabel("Baja el volumen y evita rutas de realimentación."));
        if(JOptionPane.showConfirmDialog(this,p,"Ruta de audio en vivo · experimental",JOptionPane.OK_CANCEL_OPTION)!=JOptionPane.OK_OPTION)return;
        Mixer.Info i=(Mixer.Info)in.getSelectedItem(),o=(Mixer.Info)out.getSelectedItem();if(i.equals(o)){JOptionPane.showMessageDialog(this,"Entrada y salida deben ser distintas.");return;}
        int hz=(Integer)rate.getSelectedItem(),depth=(Integer)bits.getSelectedItem();
        if(!SystemAudioRoute.supported(i,true,hz,depth)||!SystemAudioRoute.supported(o,false,hz,depth)){JOptionPane.showMessageDialog(this,"Los dispositivos no anuncian ese formato PCM. Prueba 48 kHz / 16 bits o verifica su configuración.","Formato no disponible",JOptionPane.WARNING_MESSAGE);return;}
        if(system&&JOptionPane.showConfirmDialog(this,"Confirma que la salida elegida es física y el volumen está bajo. ¿Iniciar ruta?","Activar audio del sistema",JOptionPane.OK_CANCEL_OPTION)!=JOptionPane.OK_OPTION)return;
        player.stop();eq.setSampleRate(hz);player.startInput(i,o,hz,depth);
    }
    private void globalRouteDialog(JComboBox<Mixer.Info> in,JComboBox<Mixer.Info> out){
        JComboBox<GlobalAudioFormats.Format> formats=new JComboBox<>();
        JLabel hint=new JLabel("Selecciona una entrada y una salida física.");
        Runnable refresh=()->{
            Mixer.Info i=(Mixer.Info)in.getSelectedItem(),o=(Mixer.Info)out.getSelectedItem();
            formats.removeAllItems();
            if(i!=null&&o!=null&&!i.equals(o))for(var f:GlobalAudioFormats.common(v->SystemAudioRoute.supported(i,true,v.rate(),v.bits()),v->SystemAudioRoute.supported(o,false,v.rate(),v.bits())))formats.addItem(f);
            hint.setText(formats.getItemCount()==0?"Sin formato común anunciado. Revisa los dispositivos.":"Formato PCM anunciado por ambos dispositivos; se verificará al abrir.");
        };
        in.addActionListener(e->refresh.run());out.addActionListener(e->refresh.run());refresh.run();
        JPanel panel=new JPanel(new GridLayout(0,1,6,6));panel.add(new JLabel("Entrada · cable virtual"));panel.add(in);panel.add(new JLabel("Salida · altavoces, audífonos o DAC físico"));panel.add(out);panel.add(new JLabel("Formato común · sin conversión en LJ-EQ"));panel.add(formats);panel.add(hint);
        panel.add(new JLabel("Confirma que la salida es física y baja el volumen antes de iniciar."));
        if(JOptionPane.showConfirmDialog(this,panel,"Audio global · conectar",JOptionPane.OK_CANCEL_OPTION)!=JOptionPane.OK_OPTION)return;
        var f=(GlobalAudioFormats.Format)formats.getSelectedItem();
        Mixer.Info i=(Mixer.Info)in.getSelectedItem(),o=(Mixer.Info)out.getSelectedItem();
        if(f==null||i==null||o==null||i.equals(o)||SystemAudioRoute.knownVirtual(o)||GlobalAudioFormats.ambiguousOutput(o.getName())){JOptionPane.showMessageDialog(this,"No hay una ruta válida. No se inició el audio.","Audio global",JOptionPane.WARNING_MESSAGE);return;}
        player.stop();eq.setSampleRate(f.rate());player.startInput(i,o,f.rate(),f.bits());
    }
    void outputDialog(){
        JComboBox<Object> out=new JComboBox<>();out.addItem("Salida predeterminada");for(Mixer.Info i:devices(false))out.addItem(i);if(player.outputMixer!=null)out.setSelectedItem(player.outputMixer);
        JCheckBox strict=new JCheckBox("Mantener profundidad PCM (sin reducción a 16 bits)",player.strictDepth);JPanel p=new JPanel(new GridLayout(0,1));p.add(out);p.add(strict);
        if(JOptionPane.showConfirmDialog(this,p,"Salida de archivos WAV",JOptionPane.OK_CANCEL_OPTION)==JOptionPane.OK_OPTION){player.stop();player.outputMixer=out.getSelectedItem() instanceof Mixer.Info m?m:null;player.strictDepth=strict.isSelected();}
    }
    void chooseFile() {
        if (Main.isMac() && SwingUtilities.getWindowAncestor(this) instanceof Frame owner) {
            FileDialog dialog=new FileDialog(owner,"Abrir WAV",FileDialog.LOAD);
            dialog.setFilenameFilter((dir,name)->name.toLowerCase(java.util.Locale.ROOT).endsWith(".wav")||name.toLowerCase(java.util.Locale.ROOT).endsWith(".wave"));
            dialog.setVisible(true);
            if(dialog.getFile()!=null&&dialog.getDirectory()!=null)player.load(new java.io.File(dialog.getDirectory(),dialog.getFile()));
            dialog.dispose();return;
        }
        if (chooser == null) {
            chooser = new JFileChooser(); chooser.setDialogTitle("Abrir un WAV local"); chooser.setAcceptAllFileFilterUsed(false);
            chooser.setFileFilter(new FileNameExtensionFilter("Audio WAV (*.wav)", "wav", "wave"));
            if (current.track() != null) chooser.setCurrentDirectory(current.track().file().getParentFile());
        }
        if (chooser.showOpenDialog(this) == JFileChooser.APPROVE_OPTION) player.load(chooser.getSelectedFile());
    }
    private void showView(WavPlayer.View v) {
        current = v; WavPlayer.Track t = v.track(); boolean playing = v.state() == WavPlayer.State.PLAYING;
        if (t != null && eq.sampleRate != t.rate()) eq.setSampleRate(t.rate());
        play.on = playing; play.setText(playing ? "Detener" : "Reproducir"); play.setEnabled(playing || v.state() == WavPlayer.State.READY);
        String label = player!=null && player.liveInput ? (v.route().startsWith("Abriendo")?"Conectando entrada…":"Entrada PCM en vivo · EQ activo según Bypass") : t == null ? "Elige una pista para escuchar la curva" : t.file().getName();
        if (v.state() == WavPlayer.State.LOADING) label = "Abriendo archivo…";
        else if (!v.issue().isEmpty()) label = v.issue();
        else if (t != null && t.frames() > 0) { long s = t.frames() / t.rate(); label += String.format("   ·   %d:%02d", s / 60, s % 60); }
        status.setForeground(v.issue().isEmpty() ? SOFT : BANDS[0]); status.setText(label); status.setToolTipText(label);
        String detail = t == null ? "Sin señal activa" : new SignalFormat(t.rate(), t.bits(), t.channels()).summary();
        format.setText(v.route().isEmpty() ? detail : v.route()); format.setToolTipText(player == null ? "Formato PCM" : player.signalDetails.replace("\n", " | ")); peak.setVisible(v.clip()); revalidate(); repaint();
    }
}
