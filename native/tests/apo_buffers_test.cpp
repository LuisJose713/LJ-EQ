#include <ljeq/apo_buffers.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace ljeq;
enum Flag { invalid, valid, silent };
struct Property { std::uintptr_t pBuffer; std::uint32_t u32ValidFrameCount; Flag u32BufferFlags; std::uint32_t u32Signature; };
struct V2 { Property property; std::uint64_t clock; };
constexpr ApoBufferTags<Flag> tags{11,22,valid,silent,invalid};
void check(bool value){if(!value)throw std::runtime_error("APO buffer regression");}
void exercise(unsigned rate,std::uint16_t channels){
    ljeq_settings_v1 s{};
    check(ljeq_defaults(&s,sizeof(s))==LJEQ_OK);
    s.preamp_db=-6.;
    constexpr unsigned frames=127;
    const HostConnection connection{{SampleType::ieee_float,rate,channels,32,32,static_cast<std::uint16_t>(4*channels)},frames};
    EffectHost host;
    check(host.lock(connection,connection,s)==LJEQ_OK);
    std::array<float,frames*2> input{},output{};
    const auto src=reinterpret_cast<std::uintptr_t>(input.data());
    const auto dst=reinterpret_cast<std::uintptr_t>(output.data());
    const auto run=[&](Property* a,Property* b){process_apo_buffers(host,1,&a,1,&b,tags);};
    for(unsigned mask=0;mask<4;++mask){
        input.fill(.25f);output.fill(1.f);
        Property a{src,frames,valid,tags.v1},b{dst,0,invalid,tags.v1};
        V2 x{{src,frames,valid,tags.v2},1234},y{{dst,0,invalid,tags.v2},5678};
        auto* first=mask&1?&x.property:&a;
        auto* last=mask&2?&y.property:&b;
        run(first,last);
        check(last->u32BufferFlags==valid&&last->u32ValidFrameCount==frames);
        for(unsigned i=0;i<frames*channels;++i)
            check(input[i]==.25f&&std::abs(output[i]-.25*std::pow(10.,-.3))<1e-6);
        run(first,first);
        check(first->u32BufferFlags==valid&&first->u32ValidFrameCount==frames&&std::equal(input.begin(),input.begin()+frames*channels,output.begin()));
        check(x.clock==1234&&y.clock==5678);
    }
    V2 x{{0,frames,silent,tags.v2},2},y{{dst,0,invalid,tags.v2},3};
    run(&x.property,&y.property);
    check(y.property.u32BufferFlags==silent&&y.property.u32ValidFrameCount==frames);
    for(auto bad:{Property{src,frames,valid,99},Property{src,frames+1,valid,tags.v2},
                  Property{src+1,frames,valid,tags.v2},Property{0,frames,valid,tags.v1}}){
        y.property={dst,frames,valid,tags.v2};
        run(&bad,&y.property);
        check(y.property.u32BufferFlags==invalid&&!y.property.u32ValidFrameCount);
    }
    Property unknown{dst,88,valid,99};
    run(&x.property,&unknown);
    check(unknown.u32ValidFrameCount==88&&unknown.u32BufferFlags==valid);
    check(x.clock==2&&y.clock==3);
}
}
int main(){
    for(auto rate:{44100u,48000u,88200u,96000u,176400u,192000u})
        for(unsigned channels:{1u,2u})exercise(rate,channels);
    std::cout<<"OK: 12 PCM formats, mixed V1/V2 connections, aliasing and invalid inputs\n";
}
