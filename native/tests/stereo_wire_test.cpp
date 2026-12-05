#include <ljeq/stereo_wire.hpp>
#include <ljeq/direct_effect.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("stereo wire regression");}
int main(){
    ljeq_settings_v1 a{},b{};check(ljeq_defaults(&a,sizeof(a))==LJEQ_OK);b=a;
    a.count=16;a.bands[3].gain_db=-24;b.bands[4].gain_db=24;
    wire::StereoBytes bytes{};wire::StereoMessage m{};
    for(auto domain:{LJEQ_EQ_LR,LJEQ_EQ_MS}){
        const auto n=wire::encode_stereo(domain,a,b,9,bytes);check(n&&wire::decode_stereo(std::span(bytes).first(n),m));
        check(m.domain==domain&&m.sequence==9&&m.first.count==16&&m.second.count==8&&m.first.bands[3].gain_db==-24&&m.second.bands[4].gain_db==24);
        for(std::size_t i=0;i<n;++i){
            bytes[i]^=1;check(!wire::decode_stereo(std::span(bytes).first(n),m));bytes[i]^=1;
            check(!wire::decode_stereo(std::span(bytes).first(i),m));
        }
        check(m.sequence==9&&m.domain==domain);
    }
    wire::StereoSession session;DirectEffect effect;check(effect.lock(48000,2,480,a)==LJEQ_OK);
    unsigned calls=0;auto submit=[&](const wire::StereoMessage& p){++calls;return p.domain?effect.submit_split(p.domain,p.first,p.second,p.sequence):effect.submit(p.first,p.sequence);};
    for(uint64_t seq=1;seq<=7;++seq){const auto n=wire::encode_stereo(LJEQ_EQ_LR,a,b,seq,bytes);check(session.accept(std::span(bytes).first(n),submit)==LJEQ_OK);}
    auto n=wire::encode_stereo(LJEQ_EQ_MS,a,b,8,bytes);
    check(session.accept(std::span(bytes).first(n),submit)==LJEQ_BUSY&&session.accepted_sequence()==7);
    float pcm[960]{};check(effect.process(pcm,pcm,480).status==LJEQ_OK);
    check(session.accept(std::span(bytes).first(n),submit)==LJEQ_OK&&session.accepted_sequence()==8);
    check(session.accept(std::span(bytes).first(n),submit)==LJEQ_INVALID&&calls==9);
    n=wire::encode_stereo(0,a,b,9,bytes);check(n&&session.accept(std::span(bytes).first(n),submit)==LJEQ_OK);
    b.width=99;check(!wire::encode_stereo(LJEQ_EQ_MS,a,b,10,bytes));
    check(session.accepted_sequence()==9);
    std::cout<<"OK: legacy and stereo framing, bit corruption, truncation, queue pressure and shared revision sequence\n";
}
