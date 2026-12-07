#include "live_profile_mailbox.hpp"
#include <stdexcept>
#include <iostream>
using namespace ljeq;
using namespace ljeq::macos;
void check(bool ok){if(!ok)throw std::runtime_error("live profile mailbox");}
int main(){
    AdvancedProfile p{};check(ljeq_defaults(&p.first,sizeof(p.first))==LJEQ_OK);p.second=p.first;
    LiveProfileMailbox m;std::string raw;uint64_t rev=0;
    check(!m.next(0,raw,rev)&&!m.submit("invalid"));
    auto first=AdvancedProfileCodec::encode(p,48000);check(m.submit(first)==1);
    p.domain=LJEQ_EQ_LR;p.first.preamp_db=-3;p.second.preamp_db=-9;
    auto last=AdvancedProfileCodec::encode(p,48000);
    for(unsigned i=2;i<=501;++i)check(m.submit(last)==i);
    check(m.next(0,raw,rev)&&rev==501&&raw==last&&!m.next(rev,raw,rev));
    p.dynamic[0]=default_dynamic_band();check(!m.submit(AdvancedProfileCodec::encode(p,48000)));
    check(m.next(0,raw,rev)&&rev==501&&raw==last);
    std::cout<<"OK: latest validated profile, revision tracking, unsupported dynamic rejection\n";
}
