#include "output_guard.hpp"
#include <array>
#include <limits>
#include <stdexcept>
#include <iostream>
using namespace ljeq::macos;
void check(bool v){if(!v)throw std::runtime_error("output guard regression");}
int main(){
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        OutputGuard guard;check(guard.prepare(rate));
        std::array<float,2> in{.5f,.25f},out{};
        std::uint64_t limited=0;
        check(guard.process(in,out,limited)&&out[0]<.01f&&!limited);
        float last=out[0];
        for(unsigned i=0;i<rate/100+2;++i){
            check(guard.process(in,out,limited)&&out[0]>=last);
            last=out[0];
        }
        check(std::abs(out[0]-.5f)<.0001f);
        in={2.f,-1.f};check(guard.process(in,out,limited)&&limited==2);
        check(std::abs(out[0]-.8f)<.00001f&&std::abs(out[1]+.4f)<.00001f);
        in={.5f,.25f};check(guard.process(in,out,limited)&&out[0]<.21f);
        last=out[0];
        for(unsigned i=0;i<rate;++i){
            check(guard.process(in,out,limited)&&out[0]>=last&&out[0]<=.5f);
            check(std::abs(out[1]*2-out[0])<.00001f);last=out[0];
        }
        // At high rates the per-frame release becomes smaller than one
        // Float32 ULP long before the guard is transparent.
        check(out[0]>.49999f&&limited==0);
        for(unsigned i=0;i<rate;++i)check(guard.process(in,out,limited)&&!limited);
        check(in==out);
        in={-1.f,2.f};
        check(guard.process(in,in,limited)&&limited==2);
        check(in[0]==-.4f&&in[1]==.8f);
        check(!guard.prepare(32000));
        check(!guard.process(in,out,limited)&&out[0]==0&&out[1]==0&&!limited);
        check(guard.prepare(rate));
        check(guard.process(in,out,limited)&&std::abs(out[0])<.01f&&!limited);
        in[0]=std::numeric_limits<float>::infinity();
        check(!guard.process(in,out,limited)&&out[0]==0&&out[1]==0);
        std::array<float,3> odd{1,1,1};check(!guard.process(odd,odd,limited));
        for(float v:odd)check(v==0);
    }
    std::cout<<"OK: linked output guard, startup ramp, bounded attack/release, four rates and invalid PCM\n";
}
