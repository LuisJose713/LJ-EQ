#include <ljeq/control_reply.hpp>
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
    check(control.request(request,submit,reply)&&wire::decode_reply(reply,8,r)&&r.status==LJEQ_INVALID&&calls==9);
    check(!control.request(request.first(n-1),submit,reply)&&calls==9);
    std::cout<<"OK: reply framing, 128 corruptions and truncations, sequence binding, real queue acknowledgements\n";
}
