#include <ljeq/smooth_transition.hpp>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
using ljeq::smooth_transition;
void check(bool v){if(!v)throw std::runtime_error("smooth transition");}
int main(){
    check(smooth_transition(0,0)==1.);
    for(unsigned rate:{44100u,48000u,88200u,96000u,176400u,192000u}){
        for(unsigned total:{rate/50,rate/20}){
            check(smooth_transition(0,total)==0.&&smooth_transition(total,total)==1.);
            check(smooth_transition(total+1,total)==1.);
            check(smooth_transition(1,total)<4./(double(total)*total));
            check(1.-smooth_transition(total-1,total)<4./(double(total)*total));
            double prev=0;
            for(unsigned i=1;i<=total;++i){
                const auto m=smooth_transition(i,total);
                check(std::isfinite(m)&&m>=prev&&m<=1.);
                check(m-prev<=1.51/total);
                check(std::abs(m+smooth_transition(total-i,total)-1.)<1e-12);
                prev=m;
            }
        }
    }
    std::cout<<"PASS: 12 rate/duration combinations, monotonic convex weights, endpoint continuity and symmetry\n";
}
