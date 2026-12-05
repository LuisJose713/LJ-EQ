package lj.eq;

import java.util.*;
import java.util.function.Predicate;

/** Exact common PCM formats; no implicit resampling or depth conversion. */
final class GlobalAudioFormats {
    record Format(int rate,int bits) {
        @Override public String toString(){return rate+" Hz / "+bits+" bits · "+Equalizer.fmt(rate*bits*2/1000.0,1)+" kbps PCM";}
    }
    static List<Format> common(Predicate<Format> input,Predicate<Format> output){
        List<Format> result=new ArrayList<>();
        for(int rate:new int[]{48000,44100,96000,88200,192000,176400})
            for(int bits:new int[]{24,16}){
                Format f=new Format(rate,bits);
                if(input.test(f)&&output.test(f))result.add(f);
            }
        return List.copyOf(result);
    }
    static boolean ambiguousOutput(String name){
        String n=name.toLowerCase(Locale.ROOT).trim();
        return n.isEmpty()||n.equals("default")||n.contains("primary sound driver")||n.contains("controlador primario")||n.contains("default device")||n.contains("dispositivo predeterminado")||n.equals("default audio device");
    }
}
