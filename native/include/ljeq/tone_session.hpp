#pragma once
#include <ljeq/advanced_profile.hpp>
#include <ljeq/tone_controls.hpp>

namespace ljeq {
// Optional metadata. The regular session profile is always authoritative and
// remains readable by clients without the two controls. Never stack effects
// on top of their own rendered filters when restoring an editor session.
struct ToneSession {
    static std::string encode(const ToneLayer& tone,unsigned rate){
        if(!tone.knobs.active()||tone.knobs.bass>100||tone.knobs.fidelity>100||tone.base.bypass)return {};
        const auto base=ProfileCodec::encode(tone.base,0,rate);
        if(base.empty())return {};
        auto data="LJEQ-TONE-1\n"+std::to_string(rate)+"\n"+std::to_string(tone.knobs.bass)+
            "\n"+std::to_string(tone.knobs.fidelity)+"\n"+base+"\n";
        return data+std::to_string(AdvancedProfileCodec::checksum(data));
    }
    static bool decode(std::string_view data,const AdvancedProfile& session,ToneLayer& out){
        if(session.domain||session.active||data.size()>ProfileCodec::max_bytes+128)return false;
        std::array<std::string_view,6> fields{};
        unsigned n=0,rate=0,selected=0;
        uint32_t sum=0;
        ToneLayer candidate{};
        if(!ProfileCodec::split(data,'\n',fields,n)||n!=fields.size()||fields[0]!="LJEQ-TONE-1"||
           !ProfileCodec::number(fields[5],sum)||
           AdvancedProfileCodec::checksum(data.substr(0,data.size()-fields[5].size()))!=sum||
           !ProfileCodec::number(fields[1],rate)||!ProfileCodec::number(fields[2],candidate.knobs.bass)||
           !ProfileCodec::number(fields[3],candidate.knobs.fidelity)||!candidate.knobs.active()||
           !ProfileCodec::decode(fields[4],rate,candidate.base,selected)||selected||
           render_tone(candidate.base,rate,candidate.knobs,candidate.rendered)!=ToneResult::ok||
           !same_curve(candidate.rendered,session.first))return false;
        out=candidate;
        return true;
    }
};
}
