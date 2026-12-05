package lj.eq;

/** Non-overlapping Hann FFT and stereo sample-peak meter; one audio worker writes. */
final class SignalMeter {
    static final int N=4096;
    record Reading(int rate,double left,double right,double[] spectrum, double rmsLeft, double rmsRight, double correlation) {}
    private final double[] samples=new double[N], re=new double[N], im=new double[N];
    private static final double[] WINDOW=new double[N], COS=new double[N/2], SIN=new double[N/2];
    static { for(int j=0;j<N;j++)WINDOW[j]=.5-.5*Math.cos(2*Math.PI*j/(N-1));for(int j=0;j<N/2;j++){COS[j]=Math.cos(-2*Math.PI*j/N);SIN[j]=Math.sin(-2*Math.PI*j/N);} }
    private int pos; private double left,right,energyL,energyR,cross;
    volatile Reading reading;
    void reset(){pos=0;left=right=energyL=energyR=cross=0;reading=null;}
    void feed(byte[] data,int frames,int width,int channels,int rate){
        double scale=Math.scalb(1.0, 1-width*8); int p=0;
        for(int i=0;i<frames;i++){
            double l=AudioProcessor.readPcm(data,p,width)*scale; p+=width;
            double r=channels==2?AudioProcessor.readPcm(data,p,width)*scale:l; if(channels==2)p+=width;
            energyL+=l*l;energyR+=r*r;cross+=l*r;left=Math.max(left,Math.abs(l));right=Math.max(right,Math.abs(r));samples[pos++]=(l+r)*.5;
            if(pos==N){
                for(int j=0;j<N;j++){re[j]=samples[j]*WINDOW[j];im[j]=0;}
                for(int j=1,k=0;j<N;j++){int bit=N>>1;while((k&bit)!=0){k^=bit;bit>>=1;}k^=bit;if(j<k){double t=re[j];re[j]=re[k];re[k]=t;}}
                for(int len=2;len<=N;len*=2){int step=N/len;for(int start=0;start<N;start+=len)for(int k=0;k<len/2;k++){int a=start+k,b=a+len/2;double c=COS[k*step],s=SIN[k*step],u=re[b]*c-im[b]*s,v=re[b]*s+im[b]*c;re[b]=re[a]-u;im[b]=im[a]-v;re[a]+=u;im[a]+=v;}}
                double[] db=new double[N/2];for(int k=0;k<db.length;k++)db[k]=20*Math.log10(Math.max(1e-9,Math.hypot(re[k],im[k])*4.0/(N-1)));
                reading=new Reading(rate,db(left),db(right),db,db(Math.sqrt(energyL/N)),db(Math.sqrt(energyR/N)), energyL > 1e-12 && energyR > 1e-12 ? Math.max(-1, Math.min(1, cross/Math.sqrt(energyL*energyR))) : Double.NaN);pos=0;left=right=energyL=energyR=cross=0;
            }
        }
    }
    private static double db(double x){return 20*Math.log10(Math.max(1e-9,x));}
}
