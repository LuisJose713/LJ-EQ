package lj.eq;

import java.util.Locale;
import javax.sound.sampled.*;

/** Explicit virtual cable routing; no driver installation or OS setting changes. */
final class SystemAudioRoute {
    static boolean knownVirtual(String name){String n=name.toLowerCase(Locale.ROOT);return n.contains("vb-audio")||n.contains("vb audio")||n.contains("cable input")||n.contains("cable output")||n.contains("blackhole")||n.contains("black hole");}
    static boolean knownVirtual(Mixer.Info info){return knownVirtual(info.getName()+" "+info.getDescription()+" "+info.getVendor());}
    static boolean supported(Mixer.Info info,boolean input,int rate,int bits){
        try {AudioFormat f=new AudioFormat(rate,bits,2,true,false);return AudioSystem.getMixer(info).isLineSupported(new DataLine.Info(input?TargetDataLine.class:SourceDataLine.class,f));}
        catch(IllegalArgumentException|SecurityException e){return false;}
    }
    static String guide(boolean mac,boolean windows){
        if(mac)return "Instala BlackHole 2ch desde su sitio oficial. En Sonido, selecciona BlackHole como salida del sistema. En LJ-EQ, usa BlackHole como entrada y los altavoces físicos como salida.";
        if(windows)return "Instala VB-CABLE desde su sitio oficial. En Configuración de sonido, envía Windows o tu reproductor a CABLE Input. En LJ-EQ, elige CABLE Output como entrada y tus altavoces físicos como salida.";
        return "Configura un dispositivo virtual de audio compatible con Java Sound. Envía el reproductor a ese dispositivo y selecciona su entrada de captura y una salida física diferente.";
    }
}
