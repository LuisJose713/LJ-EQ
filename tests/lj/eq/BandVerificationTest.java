package lj.eq;

/** End-to-end signed PCM tests, exercising every UI-selectable band at its actual centre. */
public final class BandVerificationTest {
    static final int[] RATES={44100,48000,88200,96000,176400,192000};
    static void check(boolean ok,String m){if(!ok)throw new AssertionError(m);}
    static byte[] tone(int rate,double hz){
        byte[] a=new byte[rate*6];
        for(int i=0;i<rate;i++){int x=(int)Math.round(8388608*.06*Math.sin(2*Math.PI*hz*i/rate));for(int k=0;k<3;k++)a[6*i+k]=(byte)(x>>(8*k));}
        return a;
    }
    static double amplitude(byte[] a,int rate,double hz){
        double sin=0,cos=0;int start=rate/2;
        for(int i=start;i<rate;i++){double x=AudioProcessor.readPcm(a,i*6,3);double phase=2*Math.PI*hz*i/rate;sin+=x*Math.sin(phase);cos+=x*Math.cos(phase);}
        return Math.hypot(sin,cos);
    }
    public static void main(String[] args){
        int cases=0;double worst=0;
        for(int rate:RATES)for(int n=5;n<=12;n++)for(int i=0;i<n;i++){
            Equalizer eq=new Equalizer(n);eq.setSampleRate(rate);eq.select(i);double hz=eq.current().hz;
            byte[] in=tone(rate,hz),out=new byte[in.length];
            for(double gain:new double[]{6,-6}){
                eq.set(Equalizer.Param.GAIN,gain);AudioProcessor.Curve c=new AudioProcessor.Curve(eq);
                check(!new AudioProcessor(rate,2,c).process(in,rate,3,out,3,2,c),"unexpected clip");
                double actual=20*Math.log10(amplitude(out,rate,hz)/amplitude(in,rate,hz));
                double expected=eq.outputDb(hz);double error=Math.abs(actual-expected);worst=Math.max(worst,error);
                check(error<.08,"band "+i+"/"+n+" @ "+rate+": "+actual+" vs "+expected);
                check(Math.abs(actual)>2.5,"band has no effect");
                for(int j=3;j<out.length;j+=6)check(AudioProcessor.readPcm(out,j,3)==0,"L/R leakage");
                cases++;
            }
            eq.setEnabled(false);AudioProcessor.Curve off=new AudioProcessor.Curve(eq);new AudioProcessor(rate,2,off).process(in,rate,3,out,3,2,off);
            check(java.util.Arrays.equals(in,out),"disabled band changes signal");
        }
        Equalizer e=new Equalizer(8);e.select(4);e.move(1700,6);e.set(Equalizer.Param.SHAPE,2.5);double response=e.outputDb(1700);
        e.setBandCount(12);check(e.bands[4].hz==1700&&e.bands[4].q==2.5&&e.bands[4].gain==6,"expansion loses settings");check(Math.abs(response-e.outputDb(1700))<1e-8,"expansion changes sound");
        check(e.recommendedPreamp()==-7,"headroom calculation");e.setBandCount(8);check(Math.abs(response-e.outputDb(1700))<1e-8,"reduction loses retained response");
        System.out.printf(java.util.Locale.ROOT,"OK: %d boost/cut PCM cases; max response error %.5f dB; disabled band exact; L/R isolated; custom resize preserved%n",cases,worst);
    }
}
