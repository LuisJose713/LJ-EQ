#include <ljeq/endpoint_control.hpp>
#include <ljeq/direct_effect.hpp>
#include <iostream>
#include <stdexcept>
#include <numbers>
#include <cmath>
using namespace ljeq;
void check(bool b){if(!b)throw std::runtime_error("endpoint control regression");}
int main(){
    constexpr std::u16string_view endpoint=u"{0.0.0.00000000}.{99887766-5544-3322-1100-AABBCCDDEEFF}",other=u"{0.0.0.00000000}.{99887766-5544-3322-1100-AABBCCDDEE00}";
    ljeq_settings_v1 a{},b{};check(ljeq_defaults(&a,sizeof(a))==LJEQ_OK);b=a;
    a.bands[3].hz=b.bands[3].hz=1000;a.bands[3].gain_db=-12;b.bands[3].gain_db=6;
    DirectEffect effect;check(effect.lock(48000,2,480,b)==LJEQ_OK);
    wire::StereoBytes payload{};wire::EndpointBytes packet{};wire::ReplyBytes reply{};wire::ProgressBytes progress{};
    wire::EndpointControl control;wire::Reply ack{};wire::Progress state{};
    unsigned calls=0;auto submit=[&](const wire::StereoMessage& m){++calls;return m.domain?effect.submit_split(m.domain,m.first,m.second,m.sequence):effect.submit(m.first,m.sequence);};
    const auto n=wire::encode_stereo(LJEQ_EQ_LR,a,b,1,payload);
    const auto size=wire::encode_endpoint(endpoint,std::span(payload).first(n),packet);
    check(size>0);auto bytes=std::span(packet).first(size);
    check(!control.request(bytes,other,submit,reply)&&calls==0);
    for(std::size_t i=0;i<size;++i){packet[i]^=1;check(!control.request(bytes,endpoint,submit,reply));packet[i]^=1;}
    check(calls==0);
    check(control.request(bytes,endpoint,submit,reply)&&wire::decode_reply(reply,1,ack)&&ack.status==LJEQ_OK);
    check(control.request(bytes,endpoint,submit,reply)&&calls==1);
    uint64_t processed=99;check(effect.processed_revision(processed)==LJEQ_OK&&processed==0);
    check(control.progress(processed,progress)&&wire::decode_progress(progress,state)&&state.accepted==1&&state.processed==0);
    float x[960]{},y[960]{};
    for(unsigned i=0;i<480;++i)x[2*i]=x[2*i+1]=float(.1*std::sin(2*std::numbers::pi*i/48.));
    for(unsigned i=0;i<60;++i)check(effect.process(x,y,480).status==LJEQ_OK);
    check(effect.processed_revision(processed)==LJEQ_OK&&processed==1);
    check(control.progress(processed,progress)&&wire::decode_progress(progress,state)&&state.processed==1);
    double in=0,l=0,r=0;for(unsigned i=0;i<480;++i){in+=double(x[2*i])*x[2*i];l+=double(y[2*i])*y[2*i];r+=double(y[2*i+1])*y[2*i+1];}
    check(std::abs(10*std::log10(l/in)+12)<.03&&std::abs(10*std::log10(r/in)-6)<.03);
    check(!control.progress(2,progress));
    for(std::size_t i=0;i<progress.size();++i){progress[i]^=1;check(!wire::decode_progress(progress,state));progress[i]^=1;}
    check(state.accepted==1&&state.processed==1);
    std::cout<<"OK: endpoint isolation, corruption rejection, idempotent stereo delivery, actual PCM and processed revision\n";
}
