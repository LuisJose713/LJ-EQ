package lj.eq;

import java.nio.file.*;
import java.io.IOException;
import java.util.Arrays;

public final class ProfileFileTest {
    static void check(boolean ok,String message){if(!ok)throw new AssertionError(message);}
    static void reject(Path p)throws Exception{try{Profiles.read(p);throw new AssertionError("invalid profile accepted");}catch(IOException expected){}}
    public static void main(String[] args)throws Exception{
        Path dir=Files.createTempDirectory("ljeq-test-"); Path file=dir.resolve("Cumpleanos.ljeq"); int cases=0;
        try{
            for(int n=5;n<=12;n++)for(var p:Equalizer.Preset.values()){
                Equalizer source=new Equalizer(n);source.applyListeningPreset(p);source.select(n-1);source.move(1234,2.5);source.setEnabled(false);
                Profiles.save(file,source);Equalizer loaded=Profiles.read(file);check(Session.encode(source).equals(Session.encode(loaded)),"file roundtrip");
                Equalizer target=new Equalizer(5);target.setSampleRate(192000);int[] calls={0};target.changed=()->calls[0]++;Profiles.apply(target,loaded);
                check(target.sampleRate==192000&&calls[0]==1,"sample rate and atomic curve publication");
                check(Session.encode(target).equals(Session.encode(source)),"restore all parameters");
                source.setSampleRate(192000);for(double hz:new double[]{40,100,1000,8000,18000})check(Math.abs(source.outputDb(hz)-target.outputDb(hz))<1e-9,"response restored");cases++;
            }
            for(String s:new String[]{"", "garbage", "2,0,false,CUSTOM,NaN", "x".repeat(4097)}){Files.writeString(file,s);reject(file);}
            byte[] invalid=new byte[4097];Arrays.fill(invalid,(byte)0xff);Files.write(file,invalid);reject(file);
            System.out.println("OK: "+cases+" portable profile roundtrips and malformed input rejection");
        }finally{Files.deleteIfExists(file);Files.deleteIfExists(dir);}
    }
}
