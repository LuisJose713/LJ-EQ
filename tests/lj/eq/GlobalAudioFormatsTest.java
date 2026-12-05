package lj.eq;
public final class GlobalAudioFormatsTest {
    public static void main(String[] args){
        var list=GlobalAudioFormats.common(f->f.rate()==48000||f.rate()==96000,f->f.bits()==16&&f.rate()==48000);
        if(list.size()!=1||list.get(0).rate()!=48000||list.get(0).bits()!=16)throw new AssertionError(list);
        if(!GlobalAudioFormats.common(f->false,f->true).isEmpty())throw new AssertionError("unsupported route");
        var all=GlobalAudioFormats.common(f->true,f->true);
        if(all.size()!=12||all.get(0).rate()!=48000||all.get(0).bits()!=24)throw new AssertionError(all);
        for(String alias:new String[]{"Primary Sound Driver","Default","Controlador primario de sonido","Dispositivo predeterminado"})if(!GlobalAudioFormats.ambiguousOutput(alias))throw new AssertionError(alias);
        if(GlobalAudioFormats.ambiguousOutput("Speakers (Realtek Audio)"))throw new AssertionError("physical speakers");
        System.out.println("OK: exact common PCM formats, preference order and default alias rejection");
    }
}
