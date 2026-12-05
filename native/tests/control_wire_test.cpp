#include <ljeq/control_wire.hpp>
#include <ljeq/direct_effect.hpp>
#include <iostream>
#include <stdexcept>
#include <limits>
using namespace ljeq;
void check(bool x){if(!x)throw std::runtime_error("control wire regression");}
int main(){
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    wire::Bytes bytes{};wire::Message m{};s.balance=-25;s.bands[6].gain_db=-6;
    for(unsigned n=5;n<=LJEQ_MAX_BANDS;++n){s.count=n;auto len=wire::encode(s,42,bytes);check(len==wire::header+wire::body+n*wire::band_bytes+wire::checksum);auto data=std::span(bytes).first(len);check(wire::decode(data,m)&&m.sequence==42&&m.settings.count==n&&m.settings.balance==-25);
        for(std::size_t i=0;i<len;++i){bytes[i]^=1;check(!wire::decode(data,m));bytes[i]^=1;}for(std::size_t i=0;i<len;++i)check(!wire::decode(data.first(i),m));}
    s.count=8;auto len=wire::encode(s,1,bytes);auto data=std::span(bytes).first(len);check(wire::decode(data,m)&&m.settings.bands[6].gain_db==-6);
    // Valid CRC does not make an out-of-range message acceptable.
    auto malformed=bytes;std::size_t p=wire::header+20;wire::put(malformed,p,std::bit_cast<uint64_t>(std::numeric_limits<double>::quiet_NaN()),8);p=len-4;auto sum=wire::crc(std::span(malformed).first(p));wire::put(malformed,p,sum,4);check(!wire::decode(std::span(malformed).first(len),m));check(m.sequence==1);
    s.bands[0].gain_db=-24;s.bands[1].gain_db=24;
    auto extreme=wire::encode(s,2,bytes);check(extreme&&wire::decode(std::span(bytes).first(extreme),m)&&m.settings.bands[0].gain_db==-24&&m.settings.bands[1].gain_db==24);
    s.bands[0].gain_db=-24.01;check(!wire::encode(s,2,bytes));s.bands[0].gain_db=0;s.bands[1].gain_db=0;
    s.preamp_db=1;check(!wire::encode(s,2,bytes));s.preamp_db=0;check(!wire::encode(s,0,bytes));check(!wire::encode(s,2,std::span(bytes).first(10)));
    DirectEffect effect;check(effect.lock(48000,2,480,s)==LJEQ_OK);wire::Session session;auto submit=[&](const auto& v){return effect.submit(v);};
    for(uint64_t seq=1;seq<=7;++seq){len=wire::encode(s,seq,bytes);check(session.accept(std::span(bytes).first(len),submit)==LJEQ_OK);}
    len=wire::encode(s,8,bytes);data=std::span(bytes).first(len);check(session.accept(data,submit)==LJEQ_BUSY&&session.accepted_sequence()==7);
    float pcm[960]{};check(effect.process(pcm,pcm,480).status==LJEQ_OK);check(session.accept(data,submit)==LJEQ_OK&&session.accepted_sequence()==8);check(session.accept(data,submit)==LJEQ_INVALID);
    len=wire::encode(s,7,bytes);check(session.accept(std::span(bytes).first(len),submit)==LJEQ_INVALID);
    // Tagged updates distinguish queue acceptance from completed PCM transitions.
    DirectEffect tagged;check(tagged.lock(48000,2,480,s)==LJEQ_OK);
    uint64_t observed=99;check(tagged.processed_revision(observed)==LJEQ_OK&&observed==0);
    for(uint64_t seq=1;seq<=7;++seq){s.bands[6].gain_db=-double(seq);check(tagged.submit(s,seq)==LJEQ_OK);}
    s.bands[6].gain_db=6;check(tagged.submit(s,8)==LJEQ_BUSY);
    check(tagged.processed_revision(observed)==LJEQ_OK&&observed==0);
    check(tagged.process(pcm,pcm,480).status==LJEQ_OK);
    check(tagged.submit(s,8)==LJEQ_OK);
    for(unsigned i=0;i<20;++i)check(tagged.process(pcm,pcm,480).status==LJEQ_OK);
    check(tagged.processed_revision(observed)==LJEQ_OK&&observed==8);
    check(tagged.reset()==LJEQ_OK&&tagged.processed_revision(observed)==LJEQ_OK&&observed==0);
    for(unsigned i=0;i<20;++i)check(tagged.process(pcm,pcm,480).status==LJEQ_OK);
    check(tagged.processed_revision(observed)==LJEQ_OK&&observed==8);
    std::cout<<"OK: 12 wire sizes, byte corruption, truncation, semantic validation, real DSP backpressure and replay rejection\n";
}
