#include <ljeq/control_reply.hpp>
#include <ljeq/profile_sender.hpp>
#include <cmath>
#include <numbers>
#include <ljeq/direct_effect.hpp>
#include <iostream>
#include <stdexcept>
using namespace ljeq;
void check(bool ok){if(!ok)throw std::runtime_error("control reply regression");}
int main(){
    wire::ReplyBytes reply{};wire::Reply r{};
    for(int32_t code:{LJEQ_OK,LJEQ_BUSY,LJEQ_INVALID,LJEQ_NO_MEMORY}){
        check(wire::encode_reply({42,code},reply)&&wire::decode_reply(reply,42,r)&&r.status==code);
        check(!wire::decode_reply(reply,41,r));
        for(std::size_t i=0;i<reply.size();++i){reply[i]^=1;check(!wire::decode_reply(reply,42,r));reply[i]^=1;check(!wire::decode_reply(std::span(reply).first(i),42,r));}
    }
    check(!wire::encode_reply({0,LJEQ_OK},reply));check(!wire::encode_reply({1,LJEQ_CLIPPED},reply));
    ljeq_settings_v1 s{};check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    DirectEffect effect;check(effect.lock(48000,2,480,s)==LJEQ_OK);
    wire::AuthorizedControl control;wire::Bytes bytes{};unsigned calls=0;
    auto submit=[&](const auto& v){++calls;return effect.submit(v);};
    for(uint64_t seq=1;seq<=7;++seq){auto n=wire::encode(s,seq,bytes);check(control.request(std::span(bytes).first(n),submit,reply)&&wire::decode_reply(reply,seq,r)&&r.status==LJEQ_OK);}
    auto n=wire::encode(s,8,bytes);auto request=std::span(bytes).first(n);
    check(control.request(request,submit,reply)&&wire::decode_reply(reply,8,r)&&r.status==LJEQ_BUSY);
    float pcm[960]{};check(effect.process(pcm,pcm,480).status==LJEQ_OK);
    check(control.request(request,submit,reply)&&wire::decode_reply(reply,8,r)&&r.status==LJEQ_OK);
    check(control.request(request,submit,reply)&&wire::decode_reply(reply,8,r)&&r.status==LJEQ_OK&&calls==9);
    check(!control.request(request.first(n-1),submit,reply)&&calls==9);
    // A modified packet using an already accepted sequence is rejected.
    s.bands[3].gain_db=5;auto modified=wire::encode(s,8,bytes);
    check(control.request(std::span(bytes).first(modified),submit,reply)&&wire::decode_reply(reply,8,r)&&r.status==LJEQ_INVALID&&calls==9);
    auto old=wire::encode(s,7,bytes);
    check(control.request(std::span(bytes).first(old),submit,reply)&&wire::decode_reply(reply,7,r)&&r.status==LJEQ_INVALID&&calls==9);

    // Real PCM regression: the final drag edit must survive backpressure,
    // dropped acknowledgements and corrupted replies without double submission.
    check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);s.count=16;
    s.bands[3].hz=1000;
    DirectEffect audio;check(audio.lock(48000,2,480,s)==LJEQ_OK);
    wire::AuthorizedControl remote;wire::ProfileSender sender;
    using State=wire::ProfileSender::State;
    unsigned submitted=0;
    auto exchange=[&](std::span<const uint8_t> data,wire::ReplyBytes& response){
        wire::Message m{};if(!wire::decode(data,m))return false;
        return remote.request(data,[&](const auto& v){++submitted;return audio.submit(v,m.sequence);},response);
    };
    for(int i=0;i<7;++i){s.bands[3].gain_db=-i;check(sender.offer(s)&&sender.pump(exchange)==State::accepted);}
    s.bands[3].gain_db=-9;check(sender.offer(s)&&sender.pump(exchange)==State::retry);
    for(int i=0;i<100;++i){s.bands[3].gain_db=-1.-(i%10);check(sender.offer(s));}
    s.bands[3].gain_db=6;check(sender.offer(s));
    const auto final=sender.offered_sequence();
    check(audio.process(pcm,pcm,480).status==LJEQ_OK);
    check(sender.pump([&](auto data,auto& response){check(exchange(data,response));return false;})==State::retry);
    const auto before=submitted;
    check(sender.pump([&](auto data,auto& response){check(exchange(data,response));response[0]^=1;return true;})==State::retry);
    check(sender.pump(exchange)==State::accepted&&sender.accepted_sequence()==final&&submitted==before);
    float in[960]{},out[960]{};
    for(unsigned i=0;i<480;++i)in[2*i]=in[2*i+1]=float(.1*std::sin(2*std::numbers::pi*i/48.));
    for(unsigned i=0;i<60;++i)check(audio.process(in,out,480).status==LJEQ_OK);
    uint64_t processed=0;check(audio.processed_revision(processed)==LJEQ_OK&&processed==final);
    double a=0,b=0;for(unsigned i=0;i<960;++i){a+=double(in[i])*in[i];b+=double(out[i])*out[i];}
    check(std::abs(10*std::log10(b/a)-6)<.02);
    s.bands[3].gain_db=99;check(!sender.offer(s)&&sender.state()==State::accepted&&sender.offered_sequence()==final);
    std::cout<<"OK: reply framing, 128 corruptions and truncations, sequence binding, real queue acknowledgements\n";
}
