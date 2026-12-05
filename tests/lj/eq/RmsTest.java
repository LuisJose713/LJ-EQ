package lj.eq;
public final class RmsTest {
    static void near(double actual,double expected){if(Math.abs(actual-expected)>.002)throw new AssertionError(actual+" vs "+expected);}
    public static void main(String[] args){
        int n=SignalMeter.N; byte[] data=new byte[n*6];
        for(int i=0;i<n;i++){int l=(int)Math.round(8388608*.5*Math.sin(2*Math.PI*128*i/n)), r=-l/2;for(int j=0;j<3;j++){data[i*6+j]=(byte)(l>>(8*j));data[i*6+3+j]=(byte)(r>>(8*j));}}
        SignalMeter m=new SignalMeter();m.feed(data,n,3,2,48000);var v=m.reading;
        near(v.left(),-6.0206);near(v.right(),-12.0412);near(v.rmsLeft(),-9.0309);near(v.rmsRight(),-15.0515);
        m.reset();m.feed(new byte[n*6],n,3,2,48000);near(m.reading.rmsLeft(),-180);near(m.reading.rmsRight(),-180);
        System.out.println("OK: independent stereo peak/RMS, 24-bit sinusoid, silence and reset");
    }
}
