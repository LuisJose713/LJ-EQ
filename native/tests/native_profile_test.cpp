#include <ljeq/native_profile.hpp>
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
    require(encode_native(longest,msg,buf)==buf.size()&&decode_native(buf,longest,out)&&
            out.dynamic->at(0).enabled&&out.dynamic->at(15).enabled&&out.domain==LJEQ_EQ_MS,"maximum packet");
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
    for(uint64_t rev=2;rev<=last;++rev){
        left.bands[3].gain_db=rev==last?-9.:double(rev%13)-6.;
        require(live.submit_native(LJEQ_EQ_LR,left,right,{},rev)==LJEQ_OK,"rapid left edit");
        block();
        require(processed<rev,"acknowledged edit before fade");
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
    require(std::abs(10*std::log10(wet/dry)+9)<.03,"last left gain");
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
    codec(flat);
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        audio(rate,flat);
        rapid_left_edits(rate,flat);
    }
}
