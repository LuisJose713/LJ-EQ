#include <ljeq/cable_playback.hpp>
#include <ljeq/stream_bridge.hpp>
#include <ljeq/stream_watchdog.hpp>
#include <atomic>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <thread>
#include <string_view>
#include <vector>
using namespace ljeq;

#define REQUIRE(x) do { if(!(x))throw std::runtime_error(#x); } while(false)
AdvancedProfile flat(){
    AdvancedProfile p{};
    REQUIRE(ljeq_defaults(&p.first,sizeof(p.first))==LJEQ_OK);
    p.second=p.first;
    return p;
}
ljeq_dynamic_band_v1 cut(double db){
    return {sizeof(ljeq_dynamic_band_v1),1,1000,4,-60,db,2,50};
}
// The sum of two boosts can exceed the editable preamp range. Compare
// settled PCM to the expected linear response, including the quiet channel.
void verify_stacked_bass(unsigned rate){
    auto p=flat();
    for(unsigned i:{0u,1u})p.first.bands[i]={50.,18.,2.,1.,LJEQ_BELL,1};
    CablePlayback player;
    REQUIRE(player.start(rate,2,p));
    const unsigned block=rate/100;
    std::vector<float> pcm(2*block);
    for(unsigned pass=0;pass<3;++pass){
        if(pass==1){p.domain=LJEQ_EQ_LR;p.second.preamp_db=-24;}
        if(pass==2)p.second.bypass=1;
        if(pass)REQUIRE(player.update(p));
        double power=0,error=0,min_gain=1;
        const double left=.7*std::pow(10.,-1./20.);
        const double right=pass==0?left:pass==1?.7*std::pow(10.,-61./20.):.7;
        for(unsigned n=0;n<100;++n){
            for(unsigned i=0;i<block;++i)
                pcm[2*i]=pcm[2*i+1]=float(.7*std::sin(std::numbers::pi*(n*block+i)/block));
            REQUIRE(ljeq_process(player.get(),pcm.data(),block)==LJEQ_OK);
            if(n<60)continue;
            ljeq_meter_v2 meter{};
            REQUIRE(ljeq_meter_read_v2(player.get(),&meter,sizeof(meter))==LJEQ_OK);
            REQUIRE(!meter.audio.clip_blocks);
            min_gain=std::min(min_gain,double(meter.limiter_min_gain));
            for(unsigned i=0;i<block;++i){
                const double tone=std::sin(std::numbers::pi*(n*block+i)/block);
                const double l=pcm[2*i]/left,r=pcm[2*i+1]/right;
                power+=tone*tone;
                error+=(l-tone)*(l-tone)+(r-tone)*(r-tone);
            }
        }
        const double residual=std::sqrt(error/(2*power));
        std::cout<<rate<<" Hz, pass "<<pass<<", trim "<<player.attenuation_db()
                 <<" dB, limiter gain "<<min_gain<<", relative RMS error "<<residual<<std::endl;
        REQUIRE(std::abs(player.attenuation_db()-37.)<.001&&p.first.preamp_db==0);
        REQUIRE(min_gain>.9999&&residual<.0001);
        REQUIRE(player.processed()==player.requested());
    }
}
// Both resonances fit in one interval of the 320-step log sweep. Measure
// a sine near the combined maximum through the actual playback engine.
void verify_narrow_overlap(unsigned rate){
    auto p=flat();
    p.first.bands[0]={19800.,10.,10.,1.,LJEQ_BELL,1};
    p.first.bands[1]={19950.,10.,10.,1.,LJEQ_BELL,1};
    CablePlayback player;
    REQUIRE(player.start(rate,2,p));
    const double hz=rate==44100?19817.:19875.;
    double in=0,out=0;
    std::array<float,512> pcm{};
    for(unsigned start=0;start<rate;start+=256){
        const unsigned frames=std::min(256u,rate-start);
        for(unsigned i=0;i<frames;++i){
            const auto pos=start+i;
            pcm[2*i]=static_cast<float>(.25*std::sin(2*std::numbers::pi*hz*pos/rate));
            if(pos>=rate/2)in+=double(pcm[2*i])*pcm[2*i];
        }
        REQUIRE(ljeq_process(player.get(),pcm.data(),frames)==LJEQ_OK);
        for(unsigned i=0;i<frames;++i){
            REQUIRE(pcm[2*i+1]==0);
            if(start+i>=rate/2)out+=double(pcm[2*i])*pcm[2*i];
        }
    }
    const double db=10*std::log10(out/in);
    REQUIRE(std::abs(db+1.)<.002);
    std::cout<<rate<<" Hz: measured inter-band response "<<db<<" dB\n";
}
void verify_hidden_analysis(){
    REQUIRE(ljeq_spectrum_discard_pending(nullptr)==LJEQ_INVALID);
    CablePlayback player;
    auto profile=flat();
    REQUIRE(player.start(48000,2,profile));
    auto* e=player.get();
    ljeq_spectrum_v1 fft{};
    ljeq_loudness_v1 loud{};
    std::array<float,960> block{};
    block.fill(.25f);
    REQUIRE(ljeq_process(e,block.data(),480)==LJEQ_OK&&ljeq_spectrum_poll(e,&fft,sizeof(fft))==LJEQ_BUSY);
    for(unsigned i=0;i<100;++i){
        if(i==20){profile.first.preamp_db=-6;REQUIRE(player.update(profile));}
        block.fill(.25f);
        REQUIRE(ljeq_process(e,block.data(),480)==LJEQ_OK);
        if(i>25)REQUIRE(std::abs(block.back()-.25*std::pow(10.,-.3))<1e-6);
        REQUIRE(ljeq_spectrum_discard_pending(e)==LJEQ_OK);
        REQUIRE(ljeq_loudness_poll(e,&loud,sizeof(loud))==LJEQ_OK);
    }
    REQUIRE(player.processed()==player.requested()&&loud.end_frame==48480);
    REQUIRE(!loud.gaps&&!loud.dropped_frames&&(loud.flags&LJEQ_LOUD_M_READY));
    REQUIRE(ljeq_spectrum_poll(e,&fft,sizeof(fft))==LJEQ_BUSY);
    std::array<float,4096> silence{};
    REQUIRE(ljeq_process(e,silence.data(),2047)==LJEQ_OK&&ljeq_spectrum_poll(e,&fft,sizeof(fft))==LJEQ_BUSY);
    REQUIRE(ljeq_process(e,silence.data(),1)==LJEQ_OK&&ljeq_spectrum_poll(e,&fft,sizeof(fft))==LJEQ_OK);
    REQUIRE(fft.end_frame==48480+2048&&!fft.dropped_frames&&!fft.gaps&&fft.left[0]==0&&fft.right[0]==0);
}
void verify_bridge(unsigned rate){
    CablePlayback player;
    auto p=flat();
    REQUIRE(player.start(rate,2,p)&&player.supports_split());
    const WaveFormat format{SampleType::ieee_float,rate,2,32,32,8};
    const unsigned block=rate/100,target=rate/50;
    auto bridge=std::make_unique<StreamBridge<2,true>>(player.get(),format,format,target);
    REQUIRE(bridge->ready());
    std::vector<float> pcm(2*block);
    std::vector<uint8_t> bytes(8*block);
    REQUIRE(bridge->pull(bytes,block)==LJEQ_OK);
    REQUIRE(!bridge->playback_stats().missing_frames&&!player.processed());
    REQUIRE(bridge->push({},target,true));
    // Each 10 ms block contains exactly ten cycles. Compare both output
    // channels with the input RMS after settling, including the resampler.
    auto measure=[&](double left,double right,bool opposite=false){
        double power[2]{};
        for(unsigned n=0;n<20;++n){
            for(unsigned i=0;i<block;++i){
                pcm[2*i]=float(.1*std::sin(2*std::numbers::pi*1000*i/rate));
                pcm[2*i+1]=opposite?-pcm[2*i]:pcm[2*i];
            }
            REQUIRE(encode_wave_pcm(format,pcm,bytes,block)&&bridge->push(bytes,block));
            REQUIRE(bridge->pull(bytes,block)==LJEQ_OK&&decode_wave_pcm(format,bytes,pcm,block));
            for(unsigned i=0;i<pcm.size();++i){
                REQUIRE(std::isfinite(pcm[i]));
                if(n>=15)power[i%2]+=double(pcm[i])*pcm[i];
            }
        }
        const auto db=[&](unsigned c){return 10*std::log10(power[c]/(.005*5*block));};
        REQUIRE(std::abs(db(0)-left)<.05&&std::abs(db(1)-right)<.05);
        REQUIRE(player.processed()==player.requested()&&!bridge->playback_stats().missing_frames);
    };
    measure(0,0);
    p.domain=LJEQ_EQ_LR;p.first.preamp_db=-3;p.second.preamp_db=-12;
    REQUIRE(player.update(p));
    measure(-3,-12);
    p.second.bypass=1;
    REQUIRE(player.update(p));
    measure(-3,0);
    p.second.bypass=0;p.domain=LJEQ_EQ_MS;
    REQUIRE(player.update(p));
    measure(-3,-3);
    measure(-12,-12,true);
    p.dynamic.back()=cut(-9);
    REQUIRE(player.update(p));
    measure(-12,-12);
    const auto accepted=player.requested();
    auto bad=p;bad.first.preamp_db=0;bad.dynamic[0]=cut(-3);bad.dynamic.back().q=0;
    REQUIRE(!player.update(bad)&&player.edit_rejected()&&player.requested()==accepted);
    measure(-12,-12);
    p=flat();p.dynamic.fill(cut(-1));
    REQUIRE(player.update(p)&&!player.edit_rejected());
    measure(-16,-16);
    REQUIRE(player.update(flat()));
    measure(0,0);
    for(int i=0;i<4;++i)REQUIRE(bridge->pull(bytes,block)==LJEQ_OK);
    REQUIRE(bridge->playback_stats().missing_frames>0);
    REQUIRE(bridge->stats().missing_frames==block+bridge->playback_stats().missing_frames);
    std::cout<<rate<<" Hz: linked, L/R, M/S, bypass, 16 dynamic slots and removal within 0.05 dB\n";
}
// Simultaneous bass and vocal tone. A limiter pinned by the boost used
// to keep attenuating the entire mix well after the cut was committed.
void verify_extreme_edits(unsigned rate){
    auto p=flat();
    EditorModel model;
    REQUIRE(model.bind(rate,p.first)&&model.new_flat_layout(31));
    p.first=model.draft();
    auto& bass=p.first.bands[0];
    bass={100.,0,1.,.85,LJEQ_LOW,1};
    CablePlayback player;
    REQUIRE(player.start(rate,2,p));
    const unsigned block=rate/100;
    const WaveFormat format{SampleType::ieee_float,rate,2,32,32,8};
    auto bridge=std::make_unique<StreamBridge<2,true>>(player.get(),format,format,2*block);
    std::vector<float> pcm(2*block);
    std::vector<uint8_t> bytes(8*block);
    REQUIRE(bridge->push({},2*block,true));
    for(unsigned n=0;n<160;++n){
        if(n==20||n==75||n==105||n>=120){
            bass.gain_db=n==20?18.:n==75?-18.:n==105?0.:(n%2?16.:-16.);
            REQUIRE(player.update(p)&&p.first.preamp_db==0);
            if(n==20)REQUIRE(std::abs(player.attenuation_db()-19)<.01);
            if(n==75||n==105)REQUIRE(player.attenuation_db()==0);
        }
        for(unsigned i=0;i<block;++i){
            const double w=2*std::numbers::pi*(n*block+i)/rate;
            pcm[2*i]=pcm[2*i+1]=float(.55*std::sin(50*w)+.16*std::sin(1000*w));
        }
        REQUIRE(encode_wave_pcm(format,pcm,bytes,block)&&bridge->push(bytes,block));
        REQUIRE(bridge->pull(bytes,block)==LJEQ_OK&&decode_wave_pcm(format,bytes,pcm,block));
        double power=0;
        for(float x:pcm){REQUIRE(std::isfinite(x)&&std::abs(x)<.892);power+=x*x;}
        if(n>3)REQUIRE(power/pcm.size()>.0001);
        ljeq_meter_v2 meter{};
        REQUIRE(ljeq_meter_read_v2(player.get(),&meter,sizeof(meter))==LJEQ_OK);
        REQUIRE(!meter.audio.clip_blocks);
        if(n==74||n==79||n==115)REQUIRE(meter.limiter_min_gain>.9999);
    }
    REQUIRE(!bridge->playback_stats().missing_frames&&!bridge->stats().dropped_frames);
    p.first.bands[0].gain_db=0;
    for(unsigned i:{5u,17u,30u}){
        auto copy=p;
        copy.first.bands[i].gain_db=12;
        REQUIRE(protect_playback(copy,rate)>12.9);
        REQUIRE(protect_playback(copy,rate)==0);
        copy.first.bypass=1;
        REQUIRE(protect_playback(copy,rate)==0);
    }
    p.domain=LJEQ_EQ_MS;p.second=p.first;
    p.first.bands[17].gain_db=10;p.second.preamp_db=-4;
    REQUIRE(protect_playback(p,rate)>10.9);
    REQUIRE(std::abs(p.first.preamp_db-p.second.preamp_db-4)<1.e-8);
    std::cout<<rate<<" Hz: 31 bands, alternating bass edits, no missing or dropped frames, no limiter tail\n";
}
// A high-Q 25 Hz bell rings for much longer than the 40 ms history.
// Repeated 0.1 dB edits used to cost over 5 dB even at constant input.
// Use 31 non-neutral stages and compare complete cycles at fixed level.
void verify_bass_continuity(unsigned rate,double q,double gain){
    auto p=flat();
    EditorModel model;
    REQUIRE(model.bind(rate,p.first)&&model.new_flat_layout(31));
    p.first=model.draft();
    for(unsigned j=0;j<31;++j)p.first.bands[j].gain_db=j%2?-.3:-.1;
    auto& bass=p.first.bands[1];
    bass={25.,gain,q,.85,LJEQ_BELL,1};
    CablePlayback player;
    REQUIRE(player.start(rate,2,p));
    const unsigned block=rate/100;
    std::vector<float> pcm(block*2);
    double before=0,during=0;
    for(unsigned n=0;n<400;++n){
        if(n>=200&&n%4==0){
            bass.gain_db=gain+(n%8?0.:.1);
            REQUIRE(player.update(p));
        }
        for(unsigned i=0;i<block;++i){
            const auto x=float(.32*std::sin(2*std::numbers::pi*25*(n*block+i)/rate));
            pcm[2*i]=x;pcm[2*i+1]=-x;
        }
        REQUIRE(ljeq_process(player.get(),pcm.data(),block)==LJEQ_OK);
        double power=0;
        for(unsigned i=0;i<block;++i){
            REQUIRE(std::isfinite(pcm[2*i])&&pcm[2*i]==-pcm[2*i+1]);
            power+=double(pcm[2*i])*pcm[2*i];
        }
        if(n>=100&&n<200)before+=power;
        if(n>=300)during+=power;
        if(n>=200&&n%4==3)REQUIRE(player.processed()==player.requested());
    }
    const double delta=10*std::log10(during/before);
    std::cout<<rate<<" Hz: 31 active bands, 25 Hz Q="<<q<<" gain="<<gain
             <<" dB, change during fine edits "<<delta<<" dB\n";
    REQUIRE(std::abs(delta)<.12);
}
void verify_edit_time(unsigned rate,unsigned count){
    auto profile=flat();
    EditorModel model;
    REQUIRE(model.bind(rate,profile.first)&&model.new_flat_layout(count));
    profile.first=model.draft();
    CablePlayback player;
    REQUIRE(player.start(rate,2,profile));
    std::vector<float> frames(2*(rate/25),.04f);
    REQUIRE(ljeq_process(player.get(),frames.data(),rate/25)==LJEQ_OK);
    profile.first.bands[0].gain_db=5.;
    REQUIRE(player.update(profile));
    const unsigned limit=count==12?8:4;
    const unsigned expected=(rate/25-2)/(limit-1)+rate/50;
    REQUIRE(ljeq_process(player.get(),frames.data(),expected-1)==LJEQ_OK);
    REQUIRE(player.processed()==1);
    REQUIRE(ljeq_process(player.get(),frames.data(),1)==LJEQ_OK);
    REQUIRE(player.processed()==2);
    std::cout<<count<<" bands at "<<rate<<" Hz: "<<1000.*expected/rate<<" ms DSP transition\n";
}
void verify_capture_reserve(unsigned rate,unsigned packets){
    using Bridge=StreamBridge<2,true>;
    const unsigned block=rate/100;
    const auto target=Bridge::live_target(rate,packets*block,packets*block);
    REQUIRE(target<=8192);
    if(packets==1)REQUIRE(target==Bridge::live_target(rate,block/2,block/2));
    if(packets==3)REQUIRE(target==Bridge::live_target(rate,8192,8192));
    const WaveFormat format{SampleType::ieee_float,rate,2,32,32,8};
    CablePlayback player;
    REQUIRE(player.start(rate,2,flat()));
    auto bridge=std::make_unique<Bridge>(player.get(),format,format,target);
    REQUIRE(bridge->ready());
    // Start exactly at the threshold. Render consecutive 10 ms periods
    // without more input, including the two 30 ms endpoints in the trace.
    std::vector<float> pcm(2*target,.125f);
    std::vector<uint8_t> input(target*8),output(block*8);
    REQUIRE(encode_wave_pcm(format,pcm,input,target));
    REQUIRE(bridge->push(input,target)&&bridge->push(input,block));
    const auto reserve=std::min<unsigned>(2*packets,8192/block);
    for(unsigned i=0;i<=reserve;++i){
        REQUIRE(bridge->pull(output,block)==LJEQ_OK);
        REQUIRE(!bridge->playback_stats().missing_frames);
        REQUIRE(decode_wave_pcm(format,output,pcm,block));
        REQUIRE(std::abs(pcm[2*block-1]-.125f)<.0001f);
    }
    // A longer stall must still be visible to the UI and watchdog.
    REQUIRE(bridge->pull(output,block)==LJEQ_OK);
    REQUIRE(bridge->playback_stats().missing_frames>0);
    REQUIRE(!bridge->playback_stats().dropped_frames);
    // The reserve does not consume the capacity for late render service.
    // A real overflow still counts every excess frame.
    bridge=std::make_unique<Bridge>(player.get(),format,format,target);
    REQUIRE(bridge->push({},target,true));
    REQUIRE(bridge->push({},8192,true)&&bridge->push({},8192,true));
    REQUIRE(bridge->stats().queued_frames==target+16384);
    REQUIRE(!bridge->push({},17,true)&&bridge->stats().dropped_frames==17);
    std::cout<<rate<<" Hz: "<<target<<" queued frames protect "<<reserve<<" x 10 ms render periods\n";
}
void verify_startup(){
    constexpr unsigned block=480,rate=48000;
    const WaveFormat format{SampleType::ieee_float,rate,1,32,32,4};
    CablePlayback player;
    REQUIRE(player.start(rate,1,flat()));
    auto bridge=std::make_unique<StreamBridge<1,true>>(player.get(),format,format,2*block);
    REQUIRE(bridge->ready());
    std::array<uint8_t,4*block> buffer{};
    StreamWatchdog watchdog(0,2000,rate/2);
    auto check_render=[&](unsigned now){
        REQUIRE(bridge->pull(buffer,block)==LJEQ_OK);
        watchdog.rendered(now,block);
        const auto counters=bridge->playback_stats();
        return watchdog.check(now,counters.missing_frames,counters.dropped_frames);
    };
    // Render starts 550 ms before the first packet. The two-second stall
    // timeout is still in force, but the 500 ms playback loss budget is intact.
    for(unsigned i=1;i<=55;++i)REQUIRE(check_render(i*10)==StreamFault::none);
    REQUIRE(!player.processed()&&bridge->stats().missing_frames==55*block);
    REQUIRE(bridge->push({},3*block,true));
    watchdog.captured(560,3*block);
    REQUIRE(check_render(560)==StreamFault::none&&player.processed()==1);
    REQUIRE(bridge->playback_stats().missing_frames==0);
    // Refill silence after the first real packet must count. A genuine
    // outage still trips the original fault threshold.
    for(unsigned i=1;i<60&&watchdog.status()==StreamFault::none;++i)check_render(560+i*10);
    REQUIRE(watchdog.status()==StreamFault::excessive_underrun);
    REQUIRE(bridge->playback_stats().missing_frames>rate/2);
}
void verify_control(){
    CablePlayback player;
    auto p=flat();p.domain=LJEQ_EQ_LR;
    REQUIRE(!player.start(48000,1,p));
    p.domain=0;
    REQUIRE(player.start(48000,1,p)&&!player.supports_split());
    p.domain=LJEQ_EQ_MS;
    REQUIRE(!player.update(p));
    player.stop();
    p=flat();p.first.bypass=1;p.dynamic[0]=cut(-6);
    REQUIRE(player.start(48000,2,p));
    auto* e=player.get();
    REQUIRE(ljeq_submit(e,&p.first)==LJEQ_INVALID&&ljeq_enable_latest_control(e)==LJEQ_INVALID);
    REQUIRE(ljeq_submit_dynamic_band(e,0,&p.dynamic[0])==LJEQ_INVALID);
    ljeq_playback_v1 v{};v.first=p.first;
    REQUIRE(ljeq_submit_playback(e,&v,2)==LJEQ_INVALID);
    v.struct_size=sizeof(v);
    REQUIRE(ljeq_submit_playback(e,&v,1)==LJEQ_INVALID);
    v.dynamic_bands[15].enabled=1;
    REQUIRE(ljeq_submit_playback(e,&v,2)==LJEQ_INVALID);
    std::array<float,1920> pcm{};
    REQUIRE(ljeq_process(e,pcm.data(),0)==LJEQ_OK&&!player.processed());
    REQUIRE(ljeq_process(e,pcm.data(),1)==LJEQ_OK&&player.processed()==1);
    REQUIRE(player.update(flat()));
    REQUIRE(ljeq_process(e,pcm.data(),959)==LJEQ_OK&&player.processed()==1);
    REQUIRE(ljeq_process(e,pcm.data(),1)==LJEQ_OK&&player.processed()==2);
    pcm.fill(1.5f);
    REQUIRE(ljeq_process(e,pcm.data(),960)>=0);
    const double ceiling=std::pow(10.,-1./20);
    for(float x:pcm)REQUIRE(std::abs(x)<=ceiling+1e-6&&x>.8);
}
void stress(){
    CablePlayback player;
    REQUIRE(player.start(48000,2,flat()));
    std::atomic<bool> done{false};
    std::jthread writer([&]{
        auto p=flat();
        for(unsigned n=0;n<10000;++n){
            p.domain=n%3;p.first.preamp_db=-double(n%20);
            p.dynamic[n%16]=cut(-double(n%6));
            REQUIRE(player.update(p));
        }
        p=flat();p.domain=LJEQ_EQ_LR;p.second.preamp_db=-6;
        REQUIRE(player.update(p));
        done.store(true);
    });
    std::array<float,256> pcm{};
    uint64_t last=0;
    unsigned tail=0;
    while(tail<60){
        if(done.load())++tail;
        pcm.fill(.1f);
        REQUIRE(ljeq_process(player.get(),pcm.data(),128)==LJEQ_OK);
        const auto current=player.processed();
        REQUIRE(current>=last&&current<=10002);
        last=current;
        for(float x:pcm)REQUIRE(std::isfinite(x)&&std::abs(x)<.9);
    }
    writer.join();
    REQUIRE(last==10002&&last==player.requested());
    REQUIRE(std::abs(pcm[0]-.1)<1e-6&&std::abs(pcm[1]-.05011872)<1e-6);
}
// Accelerated 30-minute continuity check. No wall-clock sleeps or hardware.
// Drain analysis synchronously so worker scheduling cannot mask DSP loss.
void soak(){
    constexpr unsigned rate=48000,block=480,target=960,blocks=30*60*100;
    const WaveFormat format{SampleType::ieee_float,rate,2,32,32,8};
    CablePlayback player;
    auto p=flat();
    p.first.count=16;p.first.preamp_db=-8;
    for(unsigned i=0;i<16;++i){
        const double hz=40*std::pow(400.,i/15.);
        p.first.bands[i]={hz,i%2?5.:-3.,1,.85,LJEQ_BELL,1};
        p.dynamic[i]=cut(-1);p.dynamic[i].hz=hz;
    }
    p.second=p.first;p.domain=LJEQ_EQ_LR;
    REQUIRE(player.start(rate,2,p));
    auto bridge=std::make_unique<StreamBridge<2,true>>(player.get(),format,format,target);
    std::array<float,block*2> pcm{};
    std::array<uint8_t,block*8> input{},output{};
    for(unsigned i=0;i<block;++i){
        pcm[2*i]=float(.2*std::sin(2*std::numbers::pi*i*10/block));
        pcm[2*i+1]=float(.15*std::sin(2*std::numbers::pi*i*3/block));
    }
    REQUIRE(encode_wave_pcm(format,pcm,input,block)&&bridge->push({},target,true));
    ljeq_spectrum_v1 fft{};ljeq_loudness_v1 loud{};ljeq_meter_v3 meter{};
    for(unsigned n=0;n<blocks;++n){
        if(n%100==0){
            p.domain=(n/100)%3;
            p.second.bands[(n/100)%16].gain_db=n%200?4:-4;
            p.dynamic[(n/100)%16].range_db=n%200?-1:-2;
            REQUIRE(player.update(p));
        }
        REQUIRE(bridge->push(input,block)&&bridge->pull(output,block)==LJEQ_OK);
        REQUIRE(decode_wave_pcm(format,output,pcm,block));
        double power=0;
        for(float v:pcm){REQUIRE(std::isfinite(v)&&std::abs(v)<=.891252);power+=double(v)*v;}
        if(n>=3)REQUIRE(power>.0001);
        if(n%100==99)REQUIRE(player.requested()==player.processed());
        for(;;){
            const auto rc=ljeq_spectrum_poll(player.get(),&fft,sizeof(fft));
            if(rc==LJEQ_BUSY)break;
            REQUIRE(rc==LJEQ_OK&&!fft.gaps&&!fft.dropped_frames);
        }
        const auto rc=ljeq_loudness_poll(player.get(),&loud,sizeof(loud));
        REQUIRE(rc==LJEQ_BUSY||(rc==LJEQ_OK&&!loud.gaps&&!loud.dropped_frames));
        REQUIRE(ljeq_meter_read_v3(player.get(),&meter,sizeof(meter))==LJEQ_OK);
        REQUIRE(meter.audio.audio.frames==uint64_t(n+1)*block&&!meter.audio.audio.clip_blocks);
        if(n%30000==29999)std::cout<<(n+1)/6000<<" min PCM, revision "<<player.processed()<<std::endl;
    }
    REQUIRE(!bridge->stats().missing_frames&&!bridge->stats().dropped_frames);
    REQUIRE(fft.end_frame>=(blocks-10)*block&&loud.end_frame>=(blocks-100)*block);
}
int main(int argc,char** argv){
    try{
        if(argc==2&&std::string_view(argv[1])=="--soak"){soak();return 0;}
        REQUIRE(argc==1);
        verify_startup();
        verify_hidden_analysis();
        verify_control();
        for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u}){
            for(unsigned packets:{1u,2u,3u})verify_capture_reserve(rate,packets);
            verify_narrow_overlap(rate);
            verify_stacked_bass(rate);
        }
        for(unsigned rate:{44100,48000,96000,192000}){verify_bridge(rate);verify_extreme_edits(rate);verify_edit_time(rate,12);verify_edit_time(rate,31);}
        for(unsigned rate:{44100u,48000u,96000u,192000u}){
            verify_bass_continuity(rate,10.,10.);
            verify_bass_continuity(rate,1.4,10.);
            verify_bass_continuity(rate,10.,-10.);
        }
        stress();
    }catch(const std::exception& ex){std::cerr<<ex.what()<<'\n';return 1;}
}
