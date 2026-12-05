#pragma once
#include <ljeq/control_reply.hpp>
namespace ljeq::wire {
// One producer on a non-real-time control thread. Transport is supplied by
// the caller and must authenticate the peer, enforce deadlines and retain
// the authorized session across retries. No transport or thread is created here.
class ProfileSender {
public:
    enum class State { idle, pending, retry, accepted, rejected };
private:
    Bytes packet{};
    std::size_t size=0;
    uint64_t offered=0,accepted=0;
    State status=State::idle;
public:
    // Replaces the unsent/retrying snapshot, never queues obsolete drag events.
    // Invalid input preserves the previous snapshot and state.
    bool offer(const ljeq_settings_v1& settings) noexcept {
        if(offered==std::numeric_limits<uint64_t>::max())return false;
        Bytes next{};const auto n=encode(settings,offered+1,next);
        if(!n)return false;
        packet=next;size=n;++offered;status=State::pending;return true;
    }
    State state()const noexcept{return status;}
    uint64_t offered_sequence()const noexcept{return offered;}
    uint64_t accepted_sequence()const noexcept{return accepted;}
    // Exactly one request per call; scheduler owns retry backoff. Do not call
    // recursively or concurrently. A failed exchange may have been accepted.
    template<class Exchange> State pump(Exchange&& exchange){
        if(status!=State::pending&&status!=State::retry)return status;
        ReplyBytes bytes{};Reply reply{};
        if(!exchange(std::span(packet).first(size),bytes)||!decode_reply(bytes,offered,reply)){
            status=State::retry;return status;
        }
        if(reply.status==LJEQ_OK){accepted=offered;status=State::accepted;}
        else if(reply.status==LJEQ_BUSY||reply.status==LJEQ_NO_MEMORY)status=State::retry;
        else status=State::rejected;
        return status;
    }
};
}
