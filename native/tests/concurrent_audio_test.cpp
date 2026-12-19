#include <ljeq/direct_effect.hpp>
#include <atomic>
#include <array>
#include <span>
#include <thread>
#include <cmath>
#include <numbers>
#include <limits>
#include <stdexcept>
#include <iostream>
using namespace ljeq;
void check(bool v){if(!v)throw std::runtime_error("concurrent PCM control regression");}
int main(){
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        constexpr unsigned frames=256;
        constexpr uint64_t final=5000;
        ljeq_settings_v1 flat{};check(ljeq_defaults(&flat,sizeof(flat))==LJEQ_OK);
        flat.count=LJEQ_MAX_BANDS;
        for(unsigned i=0;i<LJEQ_MAX_BANDS;++i){
            flat.bands[i].kind=LJEQ_BELL;flat.bands[i].hz=40*std::pow(400.,i/double(LJEQ_MAX_BANDS-1));
            flat.bands[i].gain_db=0;flat.bands[i].q=1;flat.bands[i].enabled=1;
        }
        DirectEffect effect;
        check(effect.lock(rate,2,frames,flat)==LJEQ_OK&&effect.enable_latest_control()==LJEQ_OK);
        auto invalid=flat;invalid.preamp_db=3;
        check(effect.submit_split(LJEQ_EQ_LR,flat,invalid,1)==LJEQ_INVALID);
        std::atomic<bool> go=false,done=false,producer_ok=true;
        std::atomic<uint64_t> failed_sequence=0;
        std::atomic<int32_t> failed_status=LJEQ_OK;
        std::thread producer([&]{
            while(!go.load(std::memory_order_acquire))std::this_thread::yield();
            auto a=flat,b=flat;
            for(uint64_t seq=1;seq<=final;++seq){
                for(unsigned i=0;i<LJEQ_MAX_BANDS;++i){
                    a.bands[i].gain_db=seq==final?0:double((seq+i)%13)-6;
                    b.bands[i].gain_db=seq==final?0:double((seq+2*i)%11)-5;
                }
                a.preamp_db=seq==final?-6:-12;b.preamp_db=seq==final?-3:-12;
                const auto rc=seq==final?effect.submit_split(LJEQ_EQ_LR,a,b,seq):seq%3==1?effect.submit(a,seq):effect.submit_split(seq%3==2?LJEQ_EQ_MS:LJEQ_EQ_LR,a,b,seq);
                if(rc!=LJEQ_OK){producer_ok=false;if(!failed_sequence.load()){failed_sequence=seq;failed_status=rc;}}
            }
            done.store(true,std::memory_order_release);
        });
        std::array<float,frames*2> input{},output{};
        uint64_t last=0,revision=0,block=0,sample_cursor=0;bool audio_ok=true;
        go.store(true,std::memory_order_release);
        auto process=[&](bool inject,unsigned n){
            for(unsigned i=0;i<n;++i)
                input[2*i]=input[2*i+1]=float(.1*std::sin(2*std::numbers::pi*1000*(sample_cursor+i)/rate));
            if(inject&&block%23==0){input[0]=std::numeric_limits<float>::quiet_NaN();input[1]=std::numeric_limits<float>::infinity();}
            const auto r=effect.process(std::span<const float>(input).first(n*2),std::span<float>(output).first(n*2),n);
            audio_ok&=r.status==LJEQ_OK||r.status==LJEQ_CLIPPED;
            for(unsigned i=0;i<n*2;++i)audio_ok&=std::isfinite(output[i])&&std::abs(output[i])<=1;
            audio_ok&=effect.processed_revision(revision)==LJEQ_OK&&revision>=last&&revision<=final;
            last=revision;++block;sample_cursor+=n;
        };
        // Bound CPU time even if the producer is delayed; always join before
        // assertions or destruction. The consumer continues through the final fade.
        // Real audio hosts can deliver short or odd-sized buffers. Preserve
        // continuous phase and test both tiny blocks and the configured maximum.
        constexpr std::array<unsigned,8> sizes{1,7,31,64,127,129,255,frames};
        while(!done.load(std::memory_order_acquire)&&block<200000){
            process(true,sizes[block%sizes.size()]);if(block%64==0)std::this_thread::yield();
        }
        producer.join();
        // Exercise every size even if the producer finishes before the consumer.
        for(unsigned n:sizes)process(false,n);
        // Settle at the full block size before measuring the final gain.
        for(unsigned i=0;i<200;++i)process(false,frames);
        if(!producer_ok.load()||!audio_ok||revision!=final)std::cerr<<rate<<" Hz: first failed submission "<<failed_sequence.load()<<" status "<<failed_status.load()<<", audio valid "<<audio_ok<<", final processed "<<revision<<" / "<<final<<'\n';
        check(producer_ok.load()&&audio_ok&&revision==final);
        double in=0,l=0,r=0;
        for(unsigned i=0;i<frames;++i){in+=double(input[2*i])*input[2*i];l+=double(output[2*i])*output[2*i];r+=double(output[2*i+1])*output[2*i+1];}
        const double left=10*std::log10(l/in),right=10*std::log10(r/in);
        if(!(in>0&&std::abs(left+6)<.03&&std::abs(right+3)<.03))std::cerr<<rate<<" Hz: final gains "<<left<<", "<<right<<'\n';
        check(in>0&&std::abs(left+6)<.03&&std::abs(right+3)<.03);
        std::cout<<rate<<" Hz: concurrent static edits, variable blocks, finite PCM, final revision "<<revision<<" and -6/-3 dB verified\n";
    }
}
