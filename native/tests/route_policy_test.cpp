#include <ljeq/route_policy.hpp>
#include <stdexcept>
#include <iostream>
using namespace ljeq;
void check(bool x){if(!x)throw std::runtime_error("route policy regression");}
int main(){
    const WaveFormat f{SampleType::ieee_float,48000,2,32,32,8};
    Endpoint in{L"capture-id",L"Cable",Flow::capture,f,true},out{L"render-id",L"Speakers",Flow::render,f,true};
    check(validate_route(in,out,true,true)==RouteError::ok);
    check(validate_route(in,out,false,true)==RouteError::unconfirmed);
    check(validate_route(in,out,true,false)==RouteError::unconfirmed);
    auto b=out;b.id=in.id;check(validate_route(in,b,true,true)==RouteError::same_endpoint);
    b=out;b.id.clear();check(validate_route(in,b,true,true)==RouteError::missing_id);
    b=out;b.active=false;check(validate_route(in,b,true,true)==RouteError::inactive);
    b=out;b.flow=Flow::capture;check(validate_route(in,b,true,true)==RouteError::wrong_direction);
    b=out;b.mix.reset();check(validate_route(in,b,true,true)==RouteError::unsupported_format);
    b=out;b.mix->rate=44100;check(validate_route(in,b,true,true)==RouteError::rate_mismatch);
    b=out;b.mix->channels=1;check(validate_route(in,b,true,true)==RouteError::channel_mismatch);
    b=out;b.name=in.name;check(validate_route(in,b,true,true)==RouteError::ok);
    b=out;b.mix=WaveFormat{SampleType::pcm_integer,48000,2,24,24,6};check(validate_route(in,b,true,true)==RouteError::ok);
    std::cout<<"OK: 12 route policy cases, explicit confirmation, endpoint IDs, format and direction checks\n";
}
