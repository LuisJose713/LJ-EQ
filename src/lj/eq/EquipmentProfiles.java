package lj.eq;

import javax.swing.*;
import java.awt.Component;

/** Equipment starting points, not measured room or device calibration. */
final class EquipmentProfiles {
    private static final double[] HZ={40,100,250,630,1600,4000,8000,16000};
    enum Profile {
        LAPTOP("Parlante de portátil / PC pequeño",new double[]{-6,-3,-2,0,1,2,1,0},-6),
        DESKTOP("Parlantes de escritorio",new double[]{-3,-1,-1,0,1,1,0,0},-4),
        HEADPHONES("Audífonos Hi-Fi · neutro",new double[]{0,0,0,0,0,0,0,0},0),
        SUBWOOFER("Sistema 2.1 con subwoofer",new double[]{0,-1,-1,0,0,1,0,0},-3),
        OUTDOOR("Consola / sonido exterior",new double[]{-4,-2,-1,0,1,1,0,0},-6),
        REFERENCE("Sistema Hi-Fi · referencia",new double[]{0,0,0,0,0,0,0,0},0);
        final String label; final double[] gains; final double preamp;
        Profile(String label,double[] gains,double preamp){this.label=label;this.gains=gains;this.preamp=preamp;}
        @Override public String toString(){return label;}
    }
    private static double gain(Profile profile,double hz){
        if(hz<=HZ[0])return profile.gains[0];
        for(int i=1;i<HZ.length;i++)if(hz<=HZ[i])return profile.gains[i-1]+Equalizer.logRatio(hz,HZ[i-1],HZ[i])*(profile.gains[i]-profile.gains[i-1]);
        return profile.gains[HZ.length-1];
    }
    static void apply(Equalizer eq,Profile profile){
        Equalizer next=new Equalizer(eq.bandCount());next.setSampleRate(eq.sampleRate);
        for(int i=0;i<next.bandCount();i++){next.select(i);next.set(Equalizer.Param.GAIN,gain(profile,next.current().hz));}
        next.select(eq.selected);next.channelMode=eq.channelMode;next.balance=eq.balance;next.width=eq.width;
        next.setPreamp(profile.preamp==0?0:Math.min(profile.preamp,next.recommendedPreamp()));
        Profiles.apply(eq,next);
    }
    static void choose(Component parent,Equalizer eq){
        JComboBox<Profile> options=new JComboBox<>(Profile.values());
        if(JOptionPane.showConfirmDialog(parent,new Object[]{"Elige tu equipo de sonido.",options,"Reemplaza la curva y activa el EQ; conserva canales y balance.","Son ajustes iniciales, no una calibración ni protección del parlante."},"Perfiles de equipo",JOptionPane.OK_CANCEL_OPTION)==JOptionPane.OK_OPTION)apply(eq,(Profile)options.getSelectedItem());
    }
}
