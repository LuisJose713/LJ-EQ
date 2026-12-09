#ifndef LJEQ_MAC_STUDIO_ROUTE_H
#define LJEQ_MAC_STUDIO_ROUTE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct LJRoute LJRoute;
// Explicit, bounded audible laboratory session. No automatic startup.
// Profile bytes copied synchronously; HAL work runs on a private worker.
// 1 preflight, 2 starting, 3 processing, 4 stopping, 5 stopped, 6 failed.
// Duration is deliberately restricted to 30 or 300 seconds until hardware validation.
LJRoute* ljroute_start(const char* profile,uint32_t size,uint32_t seconds);
// Explicit continuous stereo session; silent preflight and watchdog mandatory.
// Never start at login or restart after a fault without user consent.
LJRoute* ljroute_start_continuous(const char* profile,uint32_t size);
// Optional explicit same-device reconnect consent; at most two attempts per session.
LJRoute* ljroute_start_continuous_recovering(const char* profile,uint32_t size);
uint32_t ljroute_recoveries(const LJRoute*);
// Fixed linked-stereo audition, at most 30 seconds; profile never mutated.
LJRoute* ljroute_start_solo(const char* profile,uint32_t size,uint32_t selected);
// Explicit five-second silent Hi-Fi topology check; no audible replacement.
// processed == 1 on successful completion, 0 on cancellation or failure.
LJRoute* ljroute_start_hifi_check(uint32_t mode);
// One second, -40 dBFS peak, explicit physical slot; no capture.
LJRoute* ljroute_start_channel_tone(uint32_t channels,uint32_t slot,uint32_t bass);
// Check a copied draft and explicit six-slot candidate map. Unused roles=255.
// The diagnostic never authorizes audible output or persists a device map.
LJRoute* ljroute_start_hifi_profile_check(const char* bytes,uint32_t size,const uint32_t* slots,uint32_t count);
// Explicit 30-second audible validation after a fresh unmuted preflight.
// The UI must supply its exact confirmed session identity and active role mask.
LJRoute* ljroute_start_hifi_audible(const char* bytes,uint32_t size,const uint32_t* slots,uint32_t count,
                                  const char* identity,uint32_t identity_size,uint32_t confirmed_roles);
// Continuous Hi-Fi; EQ-only edits, fixed verified physical topology.
LJRoute* ljroute_start_hifi_continuous(const char*,uint32_t,const uint32_t*,uint32_t,const char*,uint32_t,uint32_t);
uint32_t ljroute_hifi_edit_ready(const LJRoute*);
uint64_t ljroute_hifi_submit(LJRoute*,const char*,uint32_t);
// Internal processed PCM peaks, in candidate physical slot order.
int ljroute_hifi_peaks(const LJRoute*,float* peaks,uint32_t capacity,uint32_t* channels);
// Exact session-local endpoint identity, available only after successful cleanup.
uint32_t ljroute_checked_identity(const LJRoute*,char* bytes,uint32_t capacity);
uint64_t ljroute_submit(LJRoute*,const char* profile,uint32_t size);
uint32_t ljroute_status(const LJRoute*);
uint64_t ljroute_processed(const LJRoute*);
// Cumulative counters for this audible generation, not a claim of physical sound.
// Failure codes: 0 none, 1 setup/permission/format, 2 stalled PCM, 3 output changed,
// 4 invalid PCM, 5 clock, 6 profile rejected/stalled, 7 cleanup, 8 no signal,
// 9 source cannot be treated as stereo without losing discrete channels.
typedef struct LJRouteReading {
    uint64_t frames,limited_samples,processed;
    uint32_t sample_rate,failure,remaining_seconds;
} LJRouteReading;
int ljroute_read(const LJRoute*,LJRouteReading*);
// 96 logarithmic peak-dBFS buckets from post-protection PCM; returns 0 if unavailable/stale.
int ljroute_spectrum(const LJRoute*,float* left,float* right,uint32_t count,uint64_t* end_frame,uint64_t* dropped,uint64_t* gaps);
// Estimated LUFS and 4x reconstructed session peak (not certified).
// flags: 1 M, 2 S, 4 I, 8 peak, 16 loss, 32 integrated overflow, 64 resumed segment.
typedef struct LJRouteMetrics {
    uint64_t end_frame,dropped,gaps;
    uint32_t flags;
    double momentary,short_term,integrated,peak_l,peak_r;
} LJRouteMetrics;
int ljroute_metrics(const LJRoute*,LJRouteMetrics*);
// Suspend optional analysis only; DSP and safety supervision remain active.
void ljroute_set_analysis(LJRoute*,uint32_t enabled);
void ljroute_stop(LJRoute*);
void ljroute_destroy(LJRoute*);
// App main thread: request stop and poll; never join a HAL worker on UI.
void ljroute_request_shutdown(void);
int ljroute_shutdown_pending(void);
int ljroute_cleanup_failed(void);
#ifdef __cplusplus
}
#endif
#endif
