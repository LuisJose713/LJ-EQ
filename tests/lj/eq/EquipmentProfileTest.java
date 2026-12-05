package lj.eq;

public final class EquipmentProfileTest {
    static void check(boolean ok,String detail){if(!ok)throw new AssertionError(detail);}
    public static void main(String[] args){
        int cases=0;
        for(int n=5;n<=12;n++)for(var profile:EquipmentProfiles.Profile.values()){
            Equalizer eq=new Equalizer(n);eq.setStereoControls(-20,80);eq.setChannelMode(Equalizer.Channels.SWAP);eq.setBypass(true);
            int[] calls={0};eq.changed=()->calls[0]++;
            EquipmentProfiles.apply(eq,profile);
            check(eq.bandCount()==n&&eq.channelMode==Equalizer.Channels.SWAP&&eq.balance==-20&&eq.width==80&&!eq.bypass&&calls[0]==1,"atomic profile");
            check(Session.encode(eq).equals(Session.encode(Session.decode(Session.encode(eq)))),"persist");
            for(double hz:new double[]{40,100,250,1000,4000,16000})check(Double.isFinite(eq.outputDb(hz)),"finite");cases++;
        }
        Equalizer eq=new Equalizer(8);EquipmentProfiles.apply(eq,EquipmentProfiles.Profile.LAPTOP);
        check(eq.bands[0].gain==-6&&eq.bands[5].gain==2&&eq.preampDb<=-6,"PC curve");
        int rate=48000,n=rate;byte[] input=new byte[n*4],out=new byte[input.length];
        for(int i=0;i<n;i++){int v=(int)Math.round(3000*Math.sin(2*Math.PI*40*i/rate));for(int c=0;c<2;c++){input[i*4+c*2]=(byte)v;input[i*4+c*2+1]=(byte)(v>>8);}}
        var curve=new AudioProcessor.Curve(eq);check(!new AudioProcessor(rate,2,curve).process(input,n,2,out,2,2,curve),"clipping");
        double a=0,b=0;for(int i=n/2;i<n;i++){double x=AudioProcessor.readPcm(input,i*4,2),y=AudioProcessor.readPcm(out,i*4,2);a+=x*x;b+=y*y;}
        check(Math.abs(10*Math.log10(b/a)-(eq.preampDb+eq.outputDb(40)))<.05,"actual PCM attenuation");
        check(SystemAudioRoute.knownVirtual("CABLE Output (VB-Audio Virtual Cable)")&&SystemAudioRoute.knownVirtual("BlackHole 2ch")&&!SystemAudioRoute.knownVirtual("Realtek Speakers"),"virtual device filter");
        System.out.println("OK: "+cases+" equipment profiles, PCM attenuation and route classification");
    }
}
