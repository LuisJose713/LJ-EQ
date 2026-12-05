#include <ljeq/api.h>
#include <stdio.h>
#include <math.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"failed line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void){
    ljeq_settings_v1 s;
    ljeq_engine* e=0;
    CHECK(ljeq_abi_version()==1);
    CHECK(ljeq_defaults(&s,sizeof(s)-1)==LJEQ_INVALID);
    CHECK(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    CHECK(ljeq_create(48000,3,&s,&e)==LJEQ_INVALID && e==0);
    s.abi_version=2;CHECK(ljeq_create(48000,2,&s,&e)==LJEQ_INVALID && e==0);s.abi_version=1;
    CHECK(ljeq_create(48000,2,&s,&e)==LJEQ_OK && e!=0);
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
    ljeq_destroy(e);ljeq_destroy(0);
    puts("OK: C ABI v1, defaults, validation, bounded block, queue full, real mono transition, invalid PCM");return 0;
}
