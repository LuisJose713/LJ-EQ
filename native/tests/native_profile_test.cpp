#include <ljeq/native_preview.hpp>
#include "apo_response_fixture.hpp"
#include <ljeq/adaptive_bass.hpp>
#include <ljeq/effect_host.hpp>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
using namespace ljeq;
namespace {
void require(bool valid,const char* why){if(!valid)throw std::runtime_error(why);}
constexpr std::u16string_view id=u"render-A";
constexpr ljeq_dynamic_band_v1 reduction{sizeof(ljeq_dynamic_band_v1),1,1000,1,-60,-9,5,100};
void codec(const ljeq_settings_v1& flat){
    using namespace wire;
    NativeProfile msg{9,LJEQ_EQ_MS,flat,flat},out{};
    NativeBytes buf{};
    const auto legacy=encode_native(id,msg,buf);
    require(legacy&&decode_native(std::span(buf).first(legacy),id,out)&&!out.dynamic,"legacy round trip");
    std::span<const uint8_t> payload;
    require(decode_endpoint(std::span(buf).first(legacy),id,payload),"legacy wire unchanged");
    msg.dynamic.emplace();
    const auto empty=encode_native(id,msg,buf);
    require(empty>legacy&&decode_native(std::span(buf).first(empty),id,out)&&out.dynamic.has_value(),"explicit empty bank");
    msg.dynamic->at(15)=reduction;
    const auto n=encode_native(id,msg,buf);
    auto bytes=std::span(buf).first(n);
    require(n==empty+native_band_bytes&&decode_native(bytes,id,out)&&out.dynamic&&
            !out.dynamic->at(0).struct_size&&out.dynamic->at(15).range_db==-9,"sparse slots");
    require(!decode_endpoint(bytes,id,payload)&&!decode_native(bytes,u"render-B",out),"wrong protocol or endpoint");
    out.sequence=77;
    for(std::size_t i=0;i<n;++i){
        require(!decode_native(bytes.first(i),id,out),"truncated packet");
        buf[i]^=1;require(!decode_native(bytes,id,out),"corrupt packet");buf[i]^=1;
    }
    require(out.sequence==77&&out.dynamic->at(15).range_db==-9,"reject without mutation");
    // A valid checksum cannot turn an invalid band into a usable command.
    std::size_t pos=n-checksum-native_band_bytes;
    put(bytes,pos,2,4);
    pos=n-checksum;const auto sum=crc(bytes.first(pos));put(bytes,pos,sum,4);
    require(!decode_native(bytes,id,out),"invalid enabled flag");
    msg.dynamic->at(15).q=0;
    require(!encode_native(id,msg,buf),"invalid Q");
    msg.first.count=msg.second.count=LJEQ_MAX_BANDS;
    msg.dynamic->fill(reduction);
    const std::u16string longest(endpoint_limit,u'X');
    const auto dry=encode_native(longest,msg,buf);
    require(dry+4==buf.size()&&decode_native(std::span(buf).first(dry),longest,out)&&out.room==RoomMix{},"v1 dry");
    msg.room={100,78,33};
    require(encode_native(longest,msg,buf)==buf.size()&&decode_native(buf,longest,out)&&out.room==msg.room&&
            out.dynamic->at(0).enabled&&out.dynamic->at(15).enabled&&out.domain==LJEQ_EQ_MS,"maximum packet");
}
void room_codec(const ljeq_settings_v1& flat){
    using namespace wire;
    NativeProfile msg{19,0,flat,flat},out{};
    NativeBytes buf{};
    msg.room={35,0,0};
    require(!encode_native(id,msg,buf),"room needs explicit bank");
    msg.dynamic.emplace();
    msg.first.bypass=1;require(!encode_native(id,msg,buf),"room bypass");
    msg.first.bypass=0;msg.room.rear=101;
    require(!encode_native(id,msg,buf),"room bounds");
    msg.room={42,28,12};msg.dynamic->at(15)=reduction;
    const auto n=encode_native(id,msg,buf);
    auto data=std::span(buf).first(n);
    require(n&&decode_native(data,id,out)&&out.room==msg.room&&out.dynamic->at(15).enabled,"room plus dynamics");
    for(std::size_t i=0;i<n;++i){
        require(!decode_native(data.first(i),id,out),"truncated room");
        buf[i]^=1;require(!decode_native(data,id,out),"corrupt room");buf[i]^=1;
    }
    for(unsigned invalid:{0u,101u,101u<<8,101u<<16,1u<<25,1u<<31}){
        std::size_t at=n-checksum-native_band_bytes-4;
        put(data,at,invalid,4);
        at=n-checksum;const auto sum=crc(data.first(at));put(data,at,sum,4);
        require(!decode_native(data,id,out)&&out.room==msg.room,"invalid mix with valid checksum");
    }
}
void room_audio(unsigned rate,const ljeq_settings_v1& flat){
    DirectEffect host;
    constexpr unsigned frames=64;
    constexpr RoomMix full{100,100,100};
    require(host.lock(rate,1,frames,flat)==LJEQ_OK&&host.bind_native(1,full)==LJEQ_INVALID,"mono room");
    host.unlock();
    require(host.lock(rate,2,frames,flat)==LJEQ_OK&&host.bind_native(1)==LJEQ_OK,"room bind");
    auto bypass=flat;bypass.bypass=1;
    require(host.submit_native(0,bypass,flat,{},2,full)==LJEQ_INVALID&&
        host.submit_native(0,flat,flat,{},2,{0,101,0})==LJEQ_INVALID,"invalid mix unchanged");
    std::array<float,frames*2> in{},out{};
    uint64_t revision=0;
    const auto process=[&](){
        require(host.process(in,out,frames).status==LJEQ_OK&&
                host.processed_revision(revision)==LJEQ_OK,"room PCM");
        for(float x:out)require(std::isfinite(x)&&std::abs(x)<=1,"room bounded");
    };
    const unsigned blocks=rate/frames/10+1;
    process();require(revision==1,"dry startup");
    require(host.submit_native(0,flat,flat,{},2,full)==LJEQ_OK,"enable mix");
    process();require(revision==1,"early room acknowledgement");
    for(unsigned i=0;i<blocks;++i)process();
    require(revision==2,"room acknowledged");
    in[0]=1;process();in[0]=0;
    require(std::abs(out[0]-float(1/2.12))<1e-6,"room normalized");
    const auto arrival=unsigned(.00032*rate+.5);
    for(unsigned i=0;i<arrival;++i)require(out[2*i+1]==0,"early crossfeed");
    require(out[2*arrival+1]>.005f,"crossfeed");
    require(host.reset()==LJEQ_OK,"reset wet");
    for(unsigned i=0;i<blocks;++i){process();require(out==in,"room tail after reset");}
    in[0]=1;process();require(out[2*arrival+1]>.005f&&revision==2,"wet restored");
    for(unsigned i=0;i<frames;++i){in[i*2]=.95f;in[i*2+1]=-.875f;}
    require(host.submit_native(0,bypass,flat,{},3)==LJEQ_OK,"bypass");
    for(unsigned i=0;i<blocks;++i)process();
    require(out==in&&revision==3,"dry bit exact");
    require(host.submit_native(0,flat,flat,{},4,full)==LJEQ_OK&&
            host.submit_native(0,flat,flat,{},5)==LJEQ_OK,"replace room edit");
    for(unsigned i=0;i<blocks;++i){process();require(out==in,"obsolete reflections");}
    require(revision==5,"room latest wins");
}
void effects_bypass(unsigned rate,const ljeq_settings_v1& flat){
    constexpr unsigned frames=64;
    for(unsigned domain:{0u,LJEQ_EQ_LR,LJEQ_EQ_MS}){
        wire::NativeProfile original{1,domain,flat,flat};
        original.first.preamp_db=-12;original.second.preamp_db=-6;
        original.first.bands[0].gain_db=12;
        if(!domain){original.first.balance=60;original.first.width=25;}
        original.dynamic.emplace().at(15)=reduction;
        original.room={55,45,40};
        DirectEffect host;
        require(host.lock(rate,2,frames,flat)==LJEQ_OK&&host.bind_native(1)==LJEQ_OK,"FX startup");
        std::array<float,frames*2> in{},out{},wet{};
        for(unsigned i=0;i<frames;++i){
            in[i*2]=float(.45*std::sin(2*std::numbers::pi*i/frames));
            in[i*2+1]=float(.16*std::cos(4*std::numbers::pi*i/frames));
        }
        const auto blocks=rate/frames/5+1;
        for(unsigned revision=2;revision<=5;++revision){
            original.sequence=revision;
            original.bypass_effects=revision%2!=0;
            wire::NativeBytes bytes{};wire::NativeProfile next{};
            const auto n=wire::encode_native(id,original,bytes);
            require(n&&wire::decode_native(std::span(bytes).first(n),id,next)&&next.domain==domain&&
                next.bypass_effects==original.bypass_effects&&next.first.preamp_db==-12&&
                next.room==original.room&&next.dynamic->at(15).enabled,"preserve FX snapshot");
            next.prepare_render();
            require(host.submit_native(next.domain,next.first,next.second,*next.dynamic,next.sequence,next.room)==LJEQ_OK,"FX submit");
            if(next.bypass_effects)require(host.solo_native(0,revision)==LJEQ_INVALID&&
                host.preview_native(&flat,revision)==LJEQ_INVALID,"FX bypass blocks preview");
            for(unsigned i=0;i<blocks;++i)require(host.process(in,out,frames).status==LJEQ_OK,"FX process");
            uint64_t done=0;require(host.processed_revision(done)==LJEQ_OK&&done==revision,"FX revision");
            if(!next.bypass_effects){
                require(out!=in,"restored FX");
                if(revision==2)wet=out;
                else for(unsigned i=0;i<out.size();++i)require(std::abs(wet[i]-out[i])<.0001,"restored mix");
            }else{
                require(out==in,"neutral stereo after FX bypass");
                require(host.reset()==LJEQ_OK&&host.process(in,out,frames).status==LJEQ_OK&&out==in,"dry reset");
            }
        }
    }
}
void rapid_left_edits(unsigned rate,const ljeq_settings_v1& flat){
    // Exercise the complete native mailbox, including edits queued while
    // warming and fading. The right channel must match an uninterrupted host.
    auto left=flat,right=flat;
    left.count=right.count=LJEQ_MAX_BANDS;
    left.bands[3].hz=1000;
    right.bands[3].hz=25;right.bands[3].q=10;right.bands[3].gain_db=12;
    constexpr unsigned frames=64;
    DirectEffect live,reference;
    for(auto* host:{&live,&reference}){
        require(host->lock_split(rate,frames,LJEQ_EQ_LR,left,right)==LJEQ_OK,"split host");
        require(host->bind_native(1)==LJEQ_OK,"bind split profile");
    }
    std::array<float,frames*2> input{},actual{},expected{};
    unsigned pos=0;
    uint64_t processed=0;
    auto block=[&](){
        for(unsigned i=0;i<frames;++i){
            const double t=2*std::numbers::pi*pos++/rate;
            input[2*i]=float(.08*std::sin(1000*t));
            input[2*i+1]=float(.1*std::sin(25*t));
        }
        require(live.process(input,actual,frames).status==LJEQ_OK&&
                reference.process(input,expected,frames).status==LJEQ_OK,"split PCM");
        for(unsigned i=0;i<frames;++i)
            require(actual[2*i+1]==expected[2*i+1],"left edit disturbed right bass");
        uint64_t rev=0;
        require(live.processed_revision(rev)==LJEQ_OK&&rev>=processed,"revision order");
        processed=rev;
    };
    while(pos<rate/4)block();
    require(processed==1,"initial profile reached PCM");
    constexpr uint64_t last=257;
    const auto gain=[](uint64_t rev){return rev==1?0.:rev==last?-9.:double(rev%13)-6.;};
    for(uint64_t rev=2;rev<=last;++rev){
        const auto previous=processed;
        left.bands[3].gain_db=gain(rev);
        require(live.submit_native(LJEQ_EQ_LR,left,right,{},rev)==LJEQ_OK,"rapid left edit");
        block();
        // At 96/192 kHz the edit cycle can land on the already active gain
        // after 39/78 blocks. Only an exact repeat may finish in one block.
        require(processed<=rev,"future revision");
        if(processed==rev)require(gain(previous)==gain(rev),"acknowledged changed gain before fade");
    }
    // At most the remainder of one transition and the final one, rounded
    // to whole callbacks. The high-Q filter on the right is still running.
    const unsigned transition=(rate/25-2)/7+rate/50;
    const unsigned limit=2*((transition+frames-1)/frames);
    for(unsigned i=0;i<limit&&processed!=last;++i)block();
    require(processed==last,"last edit exceeded two transitions");
    double dry=0,wet=0;
    for(unsigned i=0;i<128;++i){
        block();
        for(unsigned j=0;j<frames;++j){
            dry+=double(input[2*j])*input[2*j];
            wet+=double(actual[2*j])*actual[2*j];
        }
    }
    // The 12 dB right boost sets a shared 13 dB trim for the entire run.
    require(std::abs(10*std::log10(wet/dry)+9+13)<.03,"last left gain with linked trim");
}
void repeated_profile(unsigned rate,const ljeq_settings_v1& flat){
    const unsigned fade=rate/50;
    DirectEffect live;
    auto a=flat,b=flat;
    a.bands[3].gain_db=6;b.bands[3].gain_db=-4;
    require(live.lock_split(rate,fade,LJEQ_EQ_MS,a,b)==LJEQ_OK&&live.bind_native(1)==LJEQ_OK,"repeat startup");
    std::array<float,7680> x{},y{};
    x.fill(.04f);
    auto process=[&](unsigned frames,uint64_t expected){
        require(live.process(x,y,frames).status==LJEQ_OK,"repeat PCM");
        uint64_t rev=0;
        require(live.processed_revision(rev)==LJEQ_OK&&rev==expected,"revision boundary");
    };
    process(1,1);
    require(live.submit_native(LJEQ_EQ_MS,a,b,{},2)==LJEQ_OK,"repeat split");
    process(0,1);process(1,2);
    b.preamp_db=-6;
    require(live.submit_native(LJEQ_EQ_MS,a,b,{},3)==LJEQ_OK,"side gain");
    process(fade-1,2);
    require(live.submit_native(LJEQ_EQ_MS,a,b,{},4)==LJEQ_OK,"repeat during fade");
    process(1,3);process(0,3);process(1,4);
    wire::NativeBands dynamic{};dynamic.back()=reduction;
    require(live.submit_native(LJEQ_EQ_MS,a,b,dynamic,5)==LJEQ_OK,"dynamic-only edit");
    process(fade-1,4);process(1,5);
    require(live.submit_native(LJEQ_EQ_MS,a,b,dynamic,6)==LJEQ_OK,"repeat dynamic profile");
    process(1,6);
    require(live.submit_native(LJEQ_EQ_MS,a,b,{},7)==LJEQ_OK,"clear active dynamics");
    process(fade-1,6);process(1,7);
    live.unlock();
    require(live.lock(rate,2,fade,flat)==LJEQ_OK&&live.bind_native(8)==LJEQ_OK,"routing startup");
    process(1,8);
    a=flat;a.balance=50;
    require(live.submit_native(0,a,a,{},9)==LJEQ_OK,"balance-only edit");
    process(fade-1,8);process(1,9);
    require(std::abs(y[0]-.02f)<1.e-7f&&std::abs(y[1]-.04f)<1.e-7f,"new balance reaches PCM");
    require(live.submit_native(0,a,a,{},10)==LJEQ_OK,"repeat balance");
    process(1,10);
}
// This exercises the static host used by the system APO with no Windows
// device, audio cable, external equalizer, or playback worker.
void native_headroom(unsigned rate,const ljeq_settings_v1& flat){
    const unsigned frames=rate/100;
    std::array<float,3840> pcm{},out{};
    auto bass=flat;
    for(unsigned i:{0u,1u})bass.bands[i]={50.,18.,2.,1.,LJEQ_BELL,1};
    DirectEffect host;
    require(host.lock(rate,2,frames,bass)==LJEQ_OK&&host.bind_native(1)==LJEQ_OK,"boosted startup");
    uint32_t delay=1;
    require(host.latency_frames(delay)==LJEQ_OK&&!delay,"sample protection added latency");
    auto verify=[&](uint64_t revision,double left_db,double right_db){
        double reference=0,error=0;
        const double l=.7*std::pow(10.,left_db/20.),r=-.35*std::pow(10.,right_db/20.);
        for(unsigned n=0;n<100;++n){
            for(unsigned i=0;i<frames;++i){
                const double x=std::sin(std::numbers::pi*(n*frames+i)/frames);
                pcm[2*i]=float(.7*x);pcm[2*i+1]=float(-.35*x);
            }
            require(host.process(pcm,out,frames).status==LJEQ_OK,"native clipping");
            if(n<60)continue;
            ljeq_meter_v2 meter{};
            require(host.meter(meter)==LJEQ_OK&&!meter.audio.clip_blocks&&
                    meter.limiter_min_gain>.9999,"steady tone needed limiting");
            for(unsigned i=0;i<frames;++i){
                const double x=std::sin(std::numbers::pi*(n*frames+i)/frames);
                const double dl=out[2*i]/l-x,dr=out[2*i+1]/r-x;
                error+=dl*dl+dr*dr;reference+=2*x*x;
            }
        }
        uint64_t done=0;
        require(host.processed_revision(done)==LJEQ_OK&&done==revision,"headroom revision");
        require(std::sqrt(error/reference)<.0001,"wrong native gain or waveform");
    };
    verify(1,-1,-1);
    auto right=flat;right.preamp_db=-24;
    require(host.submit_native(LJEQ_EQ_LR,bass,right,{},2)==LJEQ_OK,"live linked trim");
    verify(2,-1,-61);
    right.bypass=1;
    require(host.submit_native(LJEQ_EQ_LR,bass,right,{},3)==LJEQ_OK,"queued edit");
    require(host.submit_native(0,flat,flat,{},2)==LJEQ_INVALID&&host.reset()==LJEQ_OK,"reset after stale edit");
    verify(3,-1,0);
    require(host.submit_native(LJEQ_EQ_MS,bass,bass,{},4)==LJEQ_OK,"M/S boosted edit");
    verify(4,-1,-1);
    // Recover a neutral stream with neither a stale trim nor a -1 dB
    // ceiling. Then check a single overshoot preserves the stereo ratio.
    require(host.submit_native(0,flat,flat,{},5)==LJEQ_OK&&host.reset()==LJEQ_OK,"neutral reset");
    pcm[0]=1.f;pcm[1]=-1.f;
    require(host.process(pcm,out,1).status==LJEQ_OK&&out[0]==1.f&&out[1]==-1.f,"neutral full scale");
    pcm[0]=2.f;pcm[1]=-.5f;
    require(host.process(pcm,out,1).status==LJEQ_OK&&out[0]==1.f&&out[1]==-.25f,"stereo transient");
    require(host.reset()==LJEQ_OK,"clear gain history");
    pcm[0]=.75f;
    require(host.process(pcm,out,1).status==LJEQ_OK&&out[0]==.75f&&out[1]==-.5f,"stale limiter gain");
    // Drive a complete endpoint envelope through the live native path.
    // The two dynamic detectors must still engage after the static trim.
    wire::NativeProfile sent{6,0,flat,flat},decoded{};
    sent.first.bands[0]={42.,12.,1.,1.,LJEQ_BELL,1};
    require(set_adaptive_bass(sent.dynamic.emplace(),rate,2),"adaptive profile");
    wire::NativeBytes bytes{};
    const auto size=wire::encode_native(id,sent,bytes);
    require(size&&wire::decode_native(std::span(bytes).first(size),id,decoded)&&decoded.dynamic&&
            host.submit_native(decoded.domain,decoded.first,decoded.second,*decoded.dynamic,decoded.sequence)==LJEQ_OK,
            "native adaptive delivery");
    double dry=0,wet=0;
    for(unsigned n=0;n<150;++n){
        for(unsigned i=0;i<frames;++i)
            pcm[2*i]=pcm[2*i+1]=float(.7*std::sin(2*std::numbers::pi*42*(n*frames+i)/rate));
        require(host.process(pcm,out,frames).status==LJEQ_OK,"adaptive render");
        if(n<50)continue;
        for(unsigned i=0;i<frames;++i){
            dry+=double(pcm[2*i])*pcm[2*i];wet+=double(out[2*i])*out[2*i];
        }
    }
    const double change=10*std::log10(wet/dry);
    require(std::abs(change+4.074)<.06,"adaptive depth after automatic trim");
    std::cout<<rate<<" Hz: native +36 dB at 50 Hz, -37 dB trim, no clipped blocks\n";
}
// Exercise the native binding at zero delay with deliberately over-range
// float PCM. Use irregular block boundaries and verify stereo-linked gain.
void native_overload(unsigned rate,const ljeq_settings_v1& flat){
    DirectEffect host;
    constexpr unsigned frames=127;
    std::array<float,2*frames> in{},out{};
    require(host.lock(rate,2,frames,flat)==LJEQ_OK&&host.bind_native(0)==LJEQ_OK,"overload startup");
    double reference=0,error=0;
    for(unsigned pos=0;pos<rate/2;){
        const auto n=std::min(frames,rate/2-pos);
        for(unsigned i=0;i<n;++i){
            in[2*i]=float(1.6*std::sin(2*std::numbers::pi*50*(pos+i)/rate+.123));
            in[2*i+1]=-.25f*in[2*i];
        }
        require(host.process(in,out,n).status==LJEQ_OK,"native overload clipping");
        for(unsigned i=0;i<n;++i){
            require(std::abs(out[2*i])<=1.f&&out[2*i+1]==-.25f*out[2*i],"linked bass ceiling");
            if(pos+i<rate/4)continue;
            const double x=in[2*i]/1.6;
            reference+=x*x;error+=(out[2*i]-x)*(out[2*i]-x);
        }
        pos+=n;
    }
    const double residual=std::sqrt(error/reference);
    require(residual<.00001,"native sustained bass modulation");
    require(host.reset()==LJEQ_OK,"reset after bass");
    in[0]=.75f;in[1]=-.5f;
    require(host.process(in,out,1).status==LJEQ_OK&&out[0]==in[0]&&out[1]==in[1],"hold leaked through reset");
    std::cout<<rate<<" Hz: 50 Hz overload normalized RMS error "<<residual<<"\n";
}
void volatile_commands(const ljeq_settings_v1& flat){
    using namespace wire;
    NativeBytes packet{};
    for(const auto action:{PreviewAction::cancel,PreviewAction::tone,PreviewAction::solo,PreviewAction::delta,PreviewAction::match}){
        PreviewRequest req{7,100,48000,2,action,action==PreviewAction::solo?30u:0u,flat},decoded{};
        if(action==PreviewAction::match)req.slot=2400;
        const auto size=encode_preview(id,req,packet);
        auto data=std::span(packet).first(size);
        NativeProfile persisted{};
        require(size&&!decode_native(data,id,persisted)&&decode_preview(data,id,1600,decoded)&&
                decoded.sequence==7&&decoded.slot==req.slot&&decoded.action==action&&decoded.rate==48000&&
                decoded.channels==2,"volatile request");
        require(!decode_preview(data,id,99,decoded)&&!decode_preview(data,id,1601,decoded)&&
                !decode_preview(data,u"render-B",101,decoded),"stale or foreign command");
        for(std::size_t i=0;i<size;++i){
            require(!decode_preview(data.first(i),id,101,decoded),"truncated volatile command");
            data[i]^=1;
            require(!decode_preview(data,id,101,decoded),"corrupt volatile command");
            data[i]^=1;
        }
    }
    PreviewRequest invalid{1,100,48000,2,PreviewAction::solo,LJEQ_MAX_BANDS};
    require(!encode_preview(id,invalid,packet),"invalid solo slot");
    invalid.action=PreviewAction::delta;invalid.channels=1;
    require(!encode_preview(id,invalid,packet),"mono delta denied");
    invalid.channels=2;invalid.slot=2401;
    require(!encode_preview(id,invalid,packet),"out of range temporary trim");
}
void solo_audio(unsigned rate,const ljeq_settings_v1& flat){
    const unsigned frames=rate/100;
    std::array<float,3840> in{},out{};
    DirectEffect host;
    auto s=flat;s.preamp_db=-3;s.bands[2].hz=1000.;s.bands[2].q=4.;s.bands[3].enabled=0;
    require(host.lock(rate,2,frames,s)==LJEQ_OK&&host.bind_native(17)==LJEQ_OK,"solo startup");
    auto measure=[&](unsigned blocks,double hz){
        double x=0,y=0;
        for(unsigned block=0;block<blocks;++block){
            for(unsigned i=0;i<frames;++i){
                in[2*i]=float(.5*std::sin(2*std::numbers::pi*hz*(block*frames+i)/rate));
                in[2*i+1]=-.5f*in[2*i];
            }
            require(host.process(in,out,frames).status==LJEQ_OK,"solo render");
            if(block+5>=blocks)for(unsigned i=0;i<frames;++i){
                require(out[2*i+1]==-.5f*out[2*i],"solo stereo image");
                x+=in[2*i]*in[2*i];y+=out[2*i]*out[2*i];
            }
        }
        uint64_t rev=0;
        require(host.processed_revision(rev)==LJEQ_OK&&rev==17,"solo must not commit");
        return 10*std::log10(y/x);
    };
    require(host.solo_native(2,16)==LJEQ_INVALID&&host.solo_native(3,17)==LJEQ_INVALID&&
            host.solo_native(s.count,17)==LJEQ_INVALID,"invalid solo");
    require(host.solo_native(2,17)==LJEQ_OK&&std::abs(measure(25,1000)+15)<.01,"solo centre");
    require(measure(25,100)<-40,"solo rejection");
    require(host.preview_native(nullptr,17)==LJEQ_OK&&std::abs(measure(25,1000)+3)<.01,"solo cancel");
    require(host.solo_native(0,17)==LJEQ_OK&&measure(30,1000)<-60,"solo low pass");
    require(host.solo_native(7,17)==LJEQ_OK&&measure(30,1000)<-55,"solo high pass");
    require(host.reset()==LJEQ_OK&&std::abs(measure(10,1000)+3)<.01,"solo reset");
    require(host.monitor_native(16,true,0)==LJEQ_INVALID&&host.monitor_native(17,false,2401)==LJEQ_INVALID,
            "reject stale delta or excessive A/B trim");
    require(host.monitor_native(17,true,0)==LJEQ_OK&&measure(25,1000)<-100,"flat delta nulls including preamp");
    require(host.monitor_native(17,false,350)==LJEQ_OK&&std::abs(measure(25,1000)+6.5)<.01,"temporary A/B cut");
    require(host.preview_native(nullptr,17)==LJEQ_OK&&std::abs(measure(25,1000)+3)<.01,"restore after A/B");
    if(rate==48000)require(host.monitor_native(17,true,0)==LJEQ_OK&&std::abs(measure(510,1000)+3)<.01,
                           "delta expires without Studio");
    if(rate==48000)require(host.solo_native(2,17)==LJEQ_OK&&std::abs(measure(510,1000)+3)<.01,"solo expiry");
}
void tone_preview(const ljeq_settings_v1& flat){
    DirectEffect host;
    constexpr unsigned rate=48000,frames=480;
    auto saved=flat,preview=flat;
    saved.preamp_db=-6;preview.preamp_db=-12;
    require(host.lock(rate,2,frames,saved)==LJEQ_OK&&host.bind_native(7)==LJEQ_OK,"preview lock");
    std::array<float,frames*2> input{},output{};
    input.fill(.5f);
    auto verify=[&](unsigned blocks,double db,uint64_t revision){
        for(unsigned i=0;i<blocks;++i)require(host.process(input,output,frames).status==LJEQ_OK,"preview process");
        uint64_t done=0;
        require(host.processed_revision(done)==LJEQ_OK&&done==revision&&
                std::abs(output.back()-.5*std::pow(10.,db/20))<1e-6,"preview level or revision");
    };
    require(host.preview_native(&preview,6)==LJEQ_INVALID,"stale preview");
    verify(3,-6,7);
    require(host.preview_native(&preview,7)==LJEQ_OK,"preview");
    verify(499,-12,7);verify(6,-6,7);
    require(host.preview_native(&preview,7)==LJEQ_OK,"restart preview");verify(5,-12,7);
    require(host.preview_native(nullptr,7)==LJEQ_OK,"cancel preview");verify(5,-6,7);
    require(host.preview_native(&preview,7)==LJEQ_OK&&host.reset()==LJEQ_OK,"reset preview");verify(5,-6,7);
    require(host.preview_native(&preview,7)==LJEQ_OK&&host.submit_native(0,flat,flat,{},8)==LJEQ_OK,"persistent priority");
    verify(20,0,8);
    preview.width=120;
    require(host.preview_native(&preview,8)==LJEQ_INVALID,"routing changed");
    auto right=flat;right.preamp_db=-6;
    require(host.submit_native(LJEQ_EQ_LR,flat,right,{},9)==LJEQ_OK,"split delta profile");
    require(host.monitor_native(9,true,0)==LJEQ_OK,"split delta");
    for(int i=0;i<30;++i)require(host.process(input,output,frames).status==LJEQ_OK,"split delta render");
    require(std::abs(output[0])<1.e-7&&std::abs(output[1]-.5*(std::pow(10.,-.3)-1.))<1.e-6,
            "subtract the dry stereo signal at the common gain");
    require(host.submit_native(0,flat,flat,{},10)==LJEQ_OK,"new edit ends delta");
    verify(30,0,10);
}
void system_response(){
    constexpr unsigned rate=48000,frames=480;
    ljeq_settings_v1 left{},right{};
    require(test::apo_flat(left),"16 band defaults");
    right=left;
    DirectEffect host;
    uint64_t revision=1;
    const auto relock=[&]{
        host.unlock();
        return host.lock_split(rate,frames,LJEQ_EQ_LR,left,right)==LJEQ_OK&&host.bind_native(revision)==LJEQ_OK;
    };
    const auto publish=[&](const ljeq_settings_v1& a,const ljeq_settings_v1& b){
        left=a;right=b;
        return host.submit_native(LJEQ_EQ_LR,left,right,{},++revision)==LJEQ_OK;
    };
    const auto measure=[&](double hz,double expected_l,double expected_r,double amplitude){
        std::array<float,frames*2> in{},out{};
        double dry=0,l=0,r=0;
        for(unsigned block=0;block<200;++block){
            for(unsigned i=0;i<frames;++i)
                in[2*i]=in[2*i+1]=float(amplitude*std::sin(2*std::numbers::pi*hz*(block*frames+i)/rate));
            if(host.process(in,out,frames).status!=LJEQ_OK)return false;
            if(block<100)continue;
            for(unsigned i=0;i<frames;++i){
                dry+=double(in[2*i])*in[2*i];
                l+=double(out[2*i])*out[2*i];r+=double(out[2*i+1])*out[2*i+1];
            }
        }
        uint64_t done=0;
        return host.processed_revision(done)==LJEQ_OK&&done==revision&&
            std::abs(10*std::log10(l/dry)-expected_l)<.08&&std::abs(10*std::log10(r/dry)-expected_r)<.08;
    };
    const auto flat=left;
    require(relock()&&test::check_apo_bands(flat,publish,measure,[&]{return host.reset()==LJEQ_OK;},relock),
            "native 16-band response and shared trim");
}
void audio(unsigned rate,const ljeq_settings_v1& flat){
    DirectEffect host;
    const unsigned frames=rate/100;
    require(host.lock(rate,2,frames,flat)==LJEQ_OK&&host.bind_native(0)==LJEQ_OK,"neutral startup");
    std::array<float,3840> x{},y{};
    for(unsigned i=0;i<frames;++i)x[2*i]=x[2*i+1]=float(.05*std::sin(2*std::numbers::pi*1000*i/rate));
    const auto read=[&](){uint64_t rev=0;require(host.processed_revision(rev)==LJEQ_OK,"revision");return rev;};
    const auto block=[&](){require(host.process(x,y,frames).status==LJEQ_OK,"PCM");};
    const auto measure=[&](double left,double right){
        for(unsigned i=0;i<60;++i)block();
        double a=0,b=0,c=0;
        for(unsigned i=0;i<frames;++i){a+=x[2*i]*x[2*i];b+=y[2*i]*y[2*i];c+=y[2*i+1]*y[2*i+1];}
        require(std::abs(10*std::log10(b/a)-left)<.04&&std::abs(10*std::log10(c/a)-right)<.04,"PCM gain");
    };
    measure(0,0);
    wire::NativeBands bands{};bands[15]=reduction;
    auto left=flat;left.preamp_db=-3;
    require(host.submit_native(LJEQ_EQ_LR,left,flat,bands,1)==LJEQ_OK,"submit L/R + dynamics");
    block();require(read()==0,"never acknowledge during fade");
    // A domain switch with a full history needs at least 40/7 ms of
    // catch-up. Neither new channel gain nor dynamics may leak in early.
    require(std::equal(x.begin(),x.begin()+2*(rate/250),y.begin()),"early dynamic during static warmup");
    for(unsigned i=0;i<3;++i)block();
    require(read()==1,"complete within four 10 ms blocks");
    measure(-12,-9);require(read()==1,"complete profile");
    auto invalid=bands;invalid[0]=reduction;invalid[0].attack_ms=0;
    require(host.submit_native(0,flat,flat,invalid,2)==LJEQ_INVALID&&
            host.submit_native(0,flat,flat,{},1)==LJEQ_INVALID,"invalid or stale revision");
    measure(-12,-9);
    for(unsigned i=2;i<=2000;++i){
        bands[15].range_db=i==2000?-6.:-double(i%24);
        require(host.submit_native(0,flat,flat,bands,i)==LJEQ_OK,"latest complete update");
    }
    measure(-6,-6);require(read()==2000,"coalesced burst reaches PCM");
    require(host.submit_native(0,flat,flat,{},2001)==LJEQ_OK,"queued edit");
    bands[15].range_db=-7;
    require(host.submit_native(0,flat,flat,bands,2002)==LJEQ_OK,"supersede before reset");
    require(host.reset()==LJEQ_OK&&read()==0,"reset pending edit");
    block();require(read()==2002,"no redundant startup fade");
    measure(-7,-7);require(read()==2002,"discard stale pending revisions");
    require(host.submit_native(0,flat,flat,{},2003)==LJEQ_OK,"clear dynamics");
    measure(0,0);require(read()==2003,"clear processed");
    host.unlock();
    require(host.lock(rate,1,frames,flat)==LJEQ_OK&&host.configure_intersample(-2,100)==LJEQ_OK&&
            host.bind_native(7)==LJEQ_OK&&host.submit_native(LJEQ_EQ_MS,flat,flat,bands,8)==LJEQ_INVALID&&
            host.submit_native(0,flat,flat,bands,8)==LJEQ_OK,"mono + guard");
    uint32_t before=0,after=0;
    require(host.latency_frames(before)==LJEQ_OK&&before&&host.reset()==LJEQ_OK&&
            host.latency_frames(after)==LJEQ_OK&&before==after,"stable delay");
    block();require(read()==8,"mono revision");
    std::cout<<rate<<" Hz: linked, L/R + dynamic -12/-9 dB, 2000 revisions, mono + guard OK\n";
}
}
int main(){
    ljeq_settings_v1 flat{};require(ljeq_defaults(&flat,sizeof(flat))==LJEQ_OK,"defaults");
    codec(flat);room_codec(flat);
    volatile_commands(flat);tone_preview(flat);system_response();
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u}){solo_audio(rate,flat);room_audio(rate,flat);effects_bypass(rate,flat);}
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u}){native_headroom(rate,flat);native_overload(rate,flat);}
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        audio(rate,flat);
        rapid_left_edits(rate,flat);
        repeated_profile(rate,flat);
    }
}
