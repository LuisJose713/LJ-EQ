#pragma once
#include <ljeq/engine.hpp>
#include <atomic>
#include <cstdint>

namespace ljeq {
// Single control producer, single audio consumer. No concurrent reset/destruction.
// Full queues reject new snapshots; producer retries outside the audio callback.
template<class T> class SnapshotQueue {
    static constexpr std::size_t capacity=8;
    static_assert(std::atomic<std::size_t>::is_always_lock_free);
    std::array<T,capacity> slots{};
    alignas(64) std::atomic<std::size_t> write{0};
    alignas(64) std::atomic<std::size_t> read{0};
public:
    bool push(const T& p) noexcept {
        auto w=write.load(std::memory_order_relaxed),next=(w+1)%capacity;
        if(next==read.load(std::memory_order_acquire))return false;
        slots[w]=p;write.store(next,std::memory_order_release);return true;
    }
    bool pop(T& p) noexcept {
        auto r=read.load(std::memory_order_relaxed);
        if(r==write.load(std::memory_order_acquire))return false;
        p=slots[r];read.store((r+1)%capacity,std::memory_order_release);return true;
    }
};
using ControlQueue=SnapshotQueue<Prepared>;
// SPSC triple-buffer mailbox. Each slot is exclusively owned by the writer,
// reader, or atomic middle index. Publish/exchange transfers ownership;
// the reader never copies a slot still owned by the writer. A dirty middle
// bit records publication, so old snapshots are never reconsumed.
template<class T> class LatestSnapshot {
    static constexpr unsigned dirty=4,mask=3;
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::array<T,3> slots{};
    alignas(64) std::atomic<unsigned> middle{1};
    alignas(64) unsigned writer=0;
    alignas(64) unsigned reader=2;
public:
    void push(const T& p) noexcept {
        slots[writer]=p;
        writer=middle.exchange(writer|dirty,std::memory_order_acq_rel)&mask;
    }
    bool pop(T& p) noexcept {
        if(!(middle.load(std::memory_order_acquire)&dirty))return false;
        reader=middle.exchange(reader,std::memory_order_acq_rel)&mask;
        p=slots[reader];return true;
    }
    // Quiescent only.
    void clear() noexcept {writer=0;reader=2;middle.store(1,std::memory_order_relaxed);}
};
// Owned by desktop playback or embedded in the native APO. The producer never edits
// consumer scratch or the current bank. All filters arrive in one exchange.
struct PlaybackPacket {
    RoomMix room{};
    Prepared filters{};
    std::array<DynamicEq::PreparedBand,LJEQ_DYNAMIC_SLOTS> bands{};
};
struct PlaybackControl {
    LatestSnapshot<PlaybackPacket> mailbox;
    std::uint64_t submitted=0; // producer only
    PlaybackPacket incoming{}; // audio thread only
#if defined(LJEQ_STATIC_API)
    SpatialRoom spatial{48000};
    RoomMix room{};
    // Temporary linked EQ has its own mailbox. Never let an audition replace
    // an unconsumed persistent edit. Restore from prepared filters on expiry.
    struct Preview {
        Prepared filters{};
        unsigned frames=0;
        bool listen=false,delta=false;
        double attenuation=1;
    };
    LatestSnapshot<Preview> preview;
    Preview audition{};
    Prepared saved{};
    unsigned remaining=0;
    bool auditioning=false;
#endif
    std::array<DynamicEq::PreparedBand,LJEQ_DYNAMIC_SLOTS> active{};
};
// Drain only a bounded number of queued updates at each block boundary.
// Use only prepared snapshots at the current sample rate.
class RealtimeControl {
    Engine engine;
    ControlQueue queue;
    LatestSnapshot<Prepared> latest;
    bool latest_mode=false;
    SnapshotQueue<DynamicEq::PreparedBand> dynamic_queue;
    Prepared pending{};
    bool has_pending=false;
    std::uint64_t current_revision=0,transition_revision=0;
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    std::atomic<std::uint64_t> processed_revision{0};
    bool begin_edit(const Prepared& p,bool dynamic_change=false) noexcept {
        if(!engine.transition(p,dynamic_change))return false;
        // Publication still happens after processing this nonempty block.
        if(engine.transitioning())transition_revision=p.revision;
        else current_revision=p.revision;
        return true;
    }
public:
    bool reset(const Prepared& p,std::size_t channels) noexcept {
        if(!engine.reset(p,channels))return false;
        Prepared unused{};while(queue.pop(unused)){}latest.clear();has_pending=false;
        DynamicEq::PreparedBand discarded{};while(dynamic_queue.pop(discarded)){}
        current_revision=p.revision;transition_revision=0;processed_revision.store(0,std::memory_order_relaxed);return true;
    }
    bool configure_dynamic(unsigned slot,const ljeq_dynamic_band_v1& band) noexcept {return engine.configure_dynamic(slot,band);}
    bool submit_dynamic(const DynamicEq::PreparedBand& p) noexcept {return dynamic_queue.push(p);}
    bool configure_limiter(bool enabled,double ceiling_db,double release_ms) noexcept {return engine.configure_limiter(enabled,ceiling_db,release_ms);}
    bool configure_lookahead(double ceiling,double release,double delay) noexcept {return engine.configure_lookahead(ceiling,release,delay);}
    bool configure_intersample(double ceiling,double release) noexcept {return engine.configure_intersample(ceiling,release);}
    std::size_t latency_frames() const noexcept {return engine.latency_frames();}
    double min_gain() const noexcept {return engine.min_gain();}
    double end_gain() const noexcept {return engine.end_gain();}
    // Select before the first live submission, with both threads quiescent.
    void enable_latest() noexcept {latest_mode=true;}
    void enable_native_adaptive_replay() noexcept {engine.enable_adaptive_replay();}
    bool submit(const Prepared& p) noexcept {if(latest_mode){latest.push(p);return true;}return queue.push(p);}
    std::uint64_t processed() const noexcept {return processed_revision.load(std::memory_order_acquire);}
    void initialize_playback(PlaybackControl& state,const PlaybackPacket& initial) noexcept {
        // Quiescent lock/reset. A queued edit from the old stream must never
        // reappear after reset. Acknowledge only on the first real PCM block.
        state.mailbox.clear();
#if defined(LJEQ_STATIC_API)
        state.spatial.configure(initial.filters.rate);state.room=initial.room;
        state.preview.clear();state.saved=initial.filters;
        state.remaining=0;state.auditioning=false;
#endif
        current_revision=initial.filters.revision;
        state.submitted=initial.filters.revision;
        state.active=initial.bands;
        for(const auto& band:state.active)engine.install_dynamic(band);
    }
    bool process(float* samples,std::size_t frames,PlaybackControl* playback=nullptr) noexcept {
        // Empty callbacks cannot advance PCM or acknowledge a revision.
        if(!samples||!frames)return false;
        SpatialRoom* spatial=nullptr;
        RoomMix target{};
        if(playback){
            // The static fade lasts at least as long as each dynamic fade.
            // Never acknowledge an edit while any part of it is still queued.
            auto& p=playback->incoming;
            if(!engine.transitioning()&&playback->mailbox.pop(p)){
#if defined(LJEQ_STATIC_API)
                playback->saved=p.filters;playback->remaining=0;playback->auditioning=false;
#endif
                static_assert(LJEQ_DYNAMIC_SLOTS<=32);
                std::uint32_t changes=0;
                for(std::size_t i=0;i<p.bands.size();++i)
                    if(p.bands[i]!=playback->active[i])changes|=1u<<i;
                bool fade=changes!=0;
#if defined(LJEQ_STATIC_API)
                fade=fade||playback->room!=p.room;
                playback->room=p.room;
#endif
                if(begin_edit(p.filters,fade)&&changes){
                    for(std::size_t i=0;i<p.bands.size();++i){
                        if(!(changes&(1u<<i)))continue;
                        engine.offer_dynamic(p.bands[i]);
                        playback->active[i]=p.bands[i];
                    }
                }
            }
#if defined(LJEQ_STATIC_API)
            else if(!engine.transitioning()){
                auto& temp=playback->audition;
                if(playback->preview.pop(temp)&&temp.filters.revision==playback->saved.revision){
                    if(temp.listen){
                        temp.filters=playback->saved;
                        const double common=temp.filters.domain==EqDomain::linked?temp.filters.gain:
                            std::max(temp.filters.gain,temp.filters.second_gain);
                        temp.filters.listen_gain=temp.attenuation;
                        temp.filters.dry_gain=temp.delta?common*temp.attenuation:0.;
                    }
                    if(!temp.frames)playback->remaining=0;
                    else if(begin_edit(temp.filters)){
                        playback->remaining=temp.frames;
                        playback->auditioning=true;
                    }
                }
                if(playback->auditioning&&!playback->remaining&&begin_edit(playback->saved))
                    playback->auditioning=false;
            }
            target=playback->room;
            if(target!=RoomMix{}||!playback->spatial.dry())spatial=&playback->spatial;
            if(playback->remaining)
                playback->remaining=frames>=playback->remaining?0:playback->remaining-static_cast<unsigned>(frames);
#endif
        }else{
            DynamicEq::PreparedBand dynamic{};
            for(unsigned i=0;i<7&&dynamic_queue.pop(dynamic);++i)engine.offer_dynamic(dynamic);
            Prepared value{};
            for(std::size_t i=0;i<7&&queue.pop(value);++i){pending=value;has_pending=true;}
            if(latest_mode&&latest.pop(value)){pending=value;has_pending=true;}
            if(has_pending&&!engine.transitioning()){
                begin_edit(pending);
                has_pending=false;
            }
        }
        const bool was_transitioning=engine.transitioning();
        const bool clipped=engine.process(samples,frames,playback!=nullptr,spatial,target);
        if(frames&&samples&&!engine.transitioning()){
            if(was_transitioning)current_revision=transition_revision;
            processed_revision.store(current_revision,std::memory_order_release);
        }
        return clipped;
    }
};
}
