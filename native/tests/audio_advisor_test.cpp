#include <ljeq/audio_advisor.hpp>
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>
int main(){
    using namespace ljeq;
    unsigned checks=0;
    auto check=[&](bool ok){if(!ok)throw std::runtime_error("advisor check failed");++checks;};
    const std::array<AdvisorBand,3> bands{{{80,4,true},{1000,-2,true},{4000,12,false}}};
    AudioAdvice a{};
    check(audio_advice(5.14,-2,bands,a));
    check(a.eq_peak_db==5.14&&a.current_preamp_db==-2);
    check(a.recommended_preamp_db==-6.2&&!a.margin_limited);
    check(a.strongest_boost_hz==80&&a.strongest_boost_db==4);
    check(audio_advice(5.14,-12,bands,a)&&a.recommended_preamp_db==-12);
    check(audio_advice(40,0,bands,a)&&a.margin_limited&&a.recommended_preamp_db==-24);
    check(audio_advice(23,0,bands,a)&&!a.margin_limited&&a.recommended_preamp_db==-24);
    const std::array<AdvisorBand,1> flat{{{1000,0,true}}};
    check(audio_advice(0,0,flat,a)&&a.recommended_preamp_db==-1&&a.strongest_boost_db==0);
    const auto invalid=std::numeric_limits<double>::quiet_NaN();
    for(double peak:{invalid,-1.,24.*LJEQ_MAX_BANDS+1.,std::numeric_limits<double>::infinity()}){
        check(!audio_advice(peak,0,flat,a));check(a.recommended_preamp_db==-1);
    }
    for(double preamp:{invalid,-25.,1.}){
        check(!audio_advice(0,preamp,flat,a));check(a.recommended_preamp_db==-1);
    }
    check(!audio_advice(0,0,{},a));
    std::array<AdvisorBand,LJEQ_MAX_BANDS+1> oversized{};check(!audio_advice(0,0,oversized,a));
    for(auto bad:{AdvisorBand{19,0,true},AdvisorBand{20001,0,true},AdvisorBand{1000,25,true},AdvisorBand{1000,invalid,false}}){
        check(!audio_advice(0,0,std::span(&bad,1),a));check(a.recommended_preamp_db==-1);
    }
    for(unsigned peak=0;peak<=24*LJEQ_MAX_BANDS;++peak)for(int preamp=-24;preamp<=0;++preamp){
        check(audio_advice(peak,preamp,flat,a));
        check(a.recommended_preamp_db<=preamp&&a.recommended_preamp_db>=-24);
        check(a.margin_limited==(peak>23));
    }
    std::cout<<"PASS: "<<checks<<" advisor checks\n";
}
