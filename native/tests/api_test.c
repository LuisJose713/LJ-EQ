#include <ljeq/api.h>
#include <stdio.h>
#include <math.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"failed line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void){
    ljeq_settings_v1 s;
    ljeq_engine* e=0;
    CHECK(ljeq_abi_version()==LJEQ_ABI_VERSION);
    CHECK(ljeq_defaults(&s,sizeof(s)-1)==LJEQ_INVALID);
    CHECK(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    CHECK(ljeq_create(48000,3,&s,&e)==LJEQ_INVALID && e==0);
    s.abi_version=1;CHECK(ljeq_create(48000,2,&s,&e)==LJEQ_INVALID && e==0);s.abi_version=LJEQ_ABI_VERSION;
    CHECK(ljeq_create(48000,2,&s,&e)==LJEQ_OK && e!=0);
    CHECK(ljeq_check_format(e,48000,2)==LJEQ_OK);
    CHECK(ljeq_check_format(e,44100,2)==LJEQ_INVALID);
    CHECK(ljeq_check_format(e,48000,1)==LJEQ_INVALID);
    CHECK(ljeq_check_format(0,48000,2)==LJEQ_INVALID);
    float x[]={.25f,-.5f};CHECK(ljeq_process(e,x,1)==LJEQ_OK && x[0]==.25f && x[1]==-.5f);
    CHECK(ljeq_process(e,x,LJEQ_MAX_BLOCK_FRAMES+1)==LJEQ_INVALID);
    CHECK(ljeq_process(e,0,1)==LJEQ_INVALID);
    s.bands[0].q=0;CHECK(ljeq_submit(e,&s)==LJEQ_INVALID);s.bands[0].q=1;
    s.mode=LJEQ_MONO;for(int i=0;i<7;++i)CHECK(ljeq_submit(e,&s)==LJEQ_OK);
    CHECK(ljeq_submit(e,&s)==LJEQ_BUSY);
    float block[1920];for(int i=0;i<960;++i){block[i*2]=.5f;block[i*2+1]=-.25f;}
    CHECK(ljeq_process(e,block,960)==LJEQ_OK);CHECK(fabsf(block[1918]-.125f)<1e-6f && fabsf(block[1919]-.125f)<1e-6f);
    float bad[]={NAN,0};CHECK(ljeq_process(e,bad,1)==LJEQ_CLIPPED && isfinite(bad[0]));
    ljeq_meter_v1 meter;CHECK(ljeq_meter_read(e,&meter,sizeof(meter)-1)==LJEQ_INVALID);
    CHECK(ljeq_meter_read(e,&meter,sizeof(meter))==LJEQ_OK && meter.frames==962 && meter.clip_blocks==1 && meter.peak_l==0);
    ljeq_destroy(e);e=0;
    CHECK(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    CHECK(ljeq_defaults(&s,sizeof(s)-4*sizeof(ljeq_band_v1))==LJEQ_INVALID);
    s.count=LJEQ_MAX_BANDS;
    for(unsigned i=0;i<s.count;++i){s.bands[i].hz=1000;s.bands[i].gain_db=0;s.bands[i].kind=LJEQ_BELL;}
    s.bands[15].gain_db=-6;
    CHECK(ljeq_create(48000,2,&s,&e)==LJEQ_OK);
    double in=0,out=0;
    for(unsigned k=0;k<50;++k){
        for(unsigned i=0;i<960;++i){const float v=.1f*sinf(6.28318530718f*1000.f*(k*960+i)/48000.f);block[2*i]=v;block[2*i+1]=0;if(k>=25)in+=v*v;}
        CHECK(ljeq_process(e,block,960)==LJEQ_OK);
        if(k>=25)for(unsigned i=0;i<960;++i){out+=block[2*i]*block[2*i];CHECK(block[2*i+1]==0);}
    }
    CHECK(fabs(10*log10(out/in)+6)<.01);
    s.bands[15].gain_db=24.01;CHECK(ljeq_submit(e,&s)==LJEQ_INVALID);
    s.bands[15].gain_db=-24.01;CHECK(ljeq_submit(e,&s)==LJEQ_INVALID);
    s.bands[15].gain_db=24;CHECK(ljeq_submit(e,&s)==LJEQ_OK);
    s.bands[15].gain_db=-24;CHECK(ljeq_submit(e,&s)==LJEQ_OK);
    s.count=LJEQ_MAX_BANDS+1;CHECK(ljeq_submit(e,&s)==LJEQ_INVALID);
    ljeq_destroy(e);ljeq_destroy(0);
    puts("OK: C ABI v2, defaults, validation, bounded block, queue full, real mono transition, invalid PCM");return 0;
}
