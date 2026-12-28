#ifndef LJEQ_API_H
#define LJEQ_API_H
#include <stdint.h>
#if defined(LJEQ_STATIC_API)
# define LJEQ_API
#elif defined(_WIN32)
# if defined(LJEQ_BUILD_DLL)
#  define LJEQ_API __declspec(dllexport)
# else
#  define LJEQ_API __declspec(dllimport)
# endif
#else
# define LJEQ_API __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
extern "C" {
#endif
#define LJEQ_ABI_VERSION 3u
#define LJEQ_MAX_BANDS 31u
#define LJEQ_DYNAMIC_SLOTS 16u
/* Per-band gain range; positive gain requires sufficient headroom. */
#define LJEQ_MAX_BAND_GAIN_DB 24.0
/* ABI 3 expands settings storage; rebuild all DLL clients together.
   The historical settings type name is retained for source compatibility. */
#define LJEQ_MAX_BLOCK_FRAMES 8192u
#define LJEQ_OK 0
#define LJEQ_CLIPPED 1
#define LJEQ_INVALID -1
#define LJEQ_BUSY -2
#define LJEQ_NO_MEMORY -3
#define LJEQ_LOW 0u
#define LJEQ_BELL 1u
#define LJEQ_HIGH 2u
/* Additive filter kinds. HPF, LPF and notch use frequency and Q, no gain. */
#define LJEQ_HPF 3u
#define LJEQ_LPF 4u
#define LJEQ_NOTCH 5u
#define LJEQ_HPF24 6u
#define LJEQ_LPF24 7u
#define LJEQ_LAST_FILTER LJEQ_LPF24
#define LJEQ_STEREO 0u
#define LJEQ_MONO 1u
#define LJEQ_LEFT 2u
#define LJEQ_RIGHT 3u
#define LJEQ_SWAP 4u
typedef struct ljeq_band_v1 {
    double hz, gain_db, q, slope;
    uint32_t kind, enabled;
} ljeq_band_v1;
typedef struct ljeq_settings_v1 {
    uint32_t abi_version, struct_size, count, bypass;
    uint32_t mode, width;
    int32_t balance;
    uint32_t reserved;
    double preamp_db;
    ljeq_band_v1 bands[LJEQ_MAX_BANDS];
} ljeq_settings_v1;
typedef struct ljeq_meter_v1 {
    float peak_l, peak_r, rms_l, rms_r, correlation;
    uint32_t reserved;
    uint64_t frames, clip_blocks;
} ljeq_meter_v1;
/* Additive meter snapshot; meter v1 layout unchanged. Linear gains in [0,1]. */
typedef struct ljeq_meter_v2 {
    ljeq_meter_v1 audio;
    float limiter_min_gain, limiter_end_gain;
} ljeq_meter_v2;
/* Optional experimental intersample estimator. Flags: bit 0 enabled, bit 1 measured.
   Linear peaks may exceed 1; interpolated intervals lag by about delay_frames. */
typedef struct ljeq_meter_v3 {
    ljeq_meter_v2 audio;
    uint32_t peak_flags, delay_frames;
    float reconstructed_l, reconstructed_r;
} ljeq_meter_v3;
#define LJEQ_SPECTRUM_MAX_BINS 4097u
/* Worker-owned spectrum. end_frame is exclusive, relative to enabling/reset.
   dropped_frames is a cumulative observation, not a synchronized audio counter. */
typedef struct ljeq_spectrum_v1 {
    uint32_t fft_size, rate, bins, reserved;
    uint64_t end_frame, dropped_frames, gaps;
    float left[LJEQ_SPECTRUM_MAX_BINS], right[LJEQ_SPECTRUM_MAX_BINS];
} ljeq_spectrum_v1;
/* Worker-owned readings. Flags distinguish readiness, provisional range,
   history overflow and any analysis loss. end_frame is exclusive/session-relative. */
#define LJEQ_LOUD_M_READY 1u
#define LJEQ_LOUD_S_READY 2u
#define LJEQ_LOUD_I_READY 4u
#define LJEQ_LOUD_R_READY 8u
#define LJEQ_LOUD_R_60S 16u
#define LJEQ_LOUD_OVERFLOW 32u
#define LJEQ_LOUD_LOSS 64u
typedef struct ljeq_loudness_v1 {
    uint32_t flags, reserved;
    uint64_t end_frame, dropped_frames, gaps;
    double momentary, short_term, integrated, range, range_low, range_high;
} ljeq_loudness_v1;
typedef struct ljeq_dynamic_band_v1 {
    uint32_t struct_size, enabled;
    double hz, q, threshold_db, range_db, attack_ms, release_ms;
} ljeq_dynamic_band_v1;
typedef struct ljeq_engine ljeq_engine;
/* Optional dynamic bell attenuation after static EQ/stereo reconstruction and
   before final limiter. 16 slots, linked stereo detector, off by default.
   Range -24..0 dB; threshold -80..-6 dBFS (averaged detector power);
   Q .25..10, attack 1..200 ms, release 10..2000 ms.
   Quiescent configuration only. Independent from static EQ bypass. */
LJEQ_API int32_t ljeq_configure_dynamic_band(ljeq_engine* engine, uint32_t slot, const ljeq_dynamic_band_v1* band);
/* Live, single producer; queues prepared coefficients, crossfades 20 ms.
   OK means accepted into queue, BUSY means retry; latest queued per-slot
   update supersedes obsolete waiting updates. Do not mix with quiescent
   configure on the same engine after live submission; use live API instead. */
LJEQ_API int32_t ljeq_submit_dynamic_band(ljeq_engine* engine, uint32_t slot, const ljeq_dynamic_band_v1* band);
LJEQ_API uint32_t ljeq_abi_version(void);
/* Initialize caller-owned settings, with a flat 8-band response. */
LJEQ_API int32_t ljeq_defaults(ljeq_settings_v1* settings, uint32_t bytes);
/* Create/destroy outside the audio callback; quiesce producer and consumer before destroy. */
LJEQ_API int32_t ljeq_create(uint32_t rate, uint32_t channels, const ljeq_settings_v1* settings, ljeq_engine** out);
LJEQ_API void ljeq_destroy(ljeq_engine* engine);
/* Check the immutable interleaved PCM layout before binding a bridge.
   Returns LJEQ_OK on an exact match, LJEQ_INVALID otherwise. */
LJEQ_API int32_t ljeq_check_format(const ljeq_engine* engine, uint32_t rate, uint32_t channels);
/* Optional linked sample-peak limiter. Configure only while audio/control are quiescent.
   enabled=0/1; ceiling -12..0 dBFS, release 10..1000 ms. No lookahead/true-peak. */
LJEQ_API int32_t ljeq_configure_limiter(ljeq_engine* engine, uint32_t enabled, double ceiling_db, double release_ms);
/* Select mutually exclusive delayed sample-peak mode (1..10 ms), not True Peak.
   Quiescent only: mode change discards delayed audio. configure_limiter selects
   the previous zero-delay mode. Invalid configuration leaves mode unchanged. */
LJEQ_API int32_t ljeq_configure_lookahead(ljeq_engine* engine, double ceiling_db, double release_ms, double delay_ms);
/* Optional conservative 4x finite-kernel intersample guard; not a certified
   true-peak limiter. Quiescent configuration only; 31 frames of delay.
   Ceiling -12..0 dB, release 10..1000 ms. Mutually exclusive limiter modes. */
LJEQ_API int32_t ljeq_configure_intersample(ljeq_engine* engine, double ceiling_db, double release_ms);
/* Algorithmic audio delay only; call while configuration is stable. */
LJEQ_API int32_t ljeq_latency_frames(ljeq_engine* engine, uint32_t* frames);
/* One control producer. BUSY means retry later on control thread; no settings were queued. */
LJEQ_API int32_t ljeq_submit(ljeq_engine* engine, const ljeq_settings_v1* settings);
/* Optional caller-owned revision. Use increasing nonzero tags from one producer.
   Intermediate snapshots may be coalesced. Untagged submission clears the tag
   when its transition completes. BUSY never changes the accepted settings. */
LJEQ_API int32_t ljeq_submit_revision(ljeq_engine* engine, const ljeq_settings_v1* settings, uint64_t revision);
/* Opt-in latest-only static snapshot delivery. Call before first submission,
   with both producer and consumer quiescent. Older unpublished edits may be
   superseded; valid static submissions no longer return BUSY due to queue full.
   Dynamic-band submissions retain their separate bounded FIFO. */
LJEQ_API int32_t ljeq_enable_latest_control(ljeq_engine* engine);
/* Additive API; existing settings layout and profile/wire formats unchanged.
   Stereo engines only. First/second are L/R or M/S, independently validated.
   Both settings must have neutral global stereo controls (STEREO, 0, 100).
   Per-domain bypass and preamp are independent. A normal submit returns to
   linked EQ. The final limiter acts on reconstructed L/R. */
#define LJEQ_EQ_LR 1u
#define LJEQ_EQ_MS 2u
/* Initialize a stereo split engine directly, without an initial linked-EQ
   transition. As with create(), output is null on failure. */
LJEQ_API int32_t ljeq_create_split(uint32_t rate, uint32_t domain, const ljeq_settings_v1* first, const ljeq_settings_v1* second, ljeq_engine** out);
LJEQ_API int32_t ljeq_submit_split(ljeq_engine* engine, uint32_t domain, const ljeq_settings_v1* first, const ljeq_settings_v1* second, uint64_t revision);
/* Desktop playback mode. The complete profile is validated and prepared on
   the control thread. Mono requires domain=0. A zero dynamic struct_size
   denotes an empty slot. Bypass affects the static filter bank and preamp.
   Do not mix single-bank submissions with this mode. One producer, strictly
   increasing nonzero revisions; only the newest pending profile is retained. */
typedef struct ljeq_playback_v1 {
    uint32_t struct_size, domain;
    ljeq_settings_v1 first, second;
    ljeq_dynamic_band_v1 dynamic_bands[LJEQ_DYNAMIC_SLOTS];
} ljeq_playback_v1;
LJEQ_API int32_t ljeq_create_playback(uint32_t rate, uint32_t channels, const ljeq_playback_v1* profile, uint64_t revision, ljeq_engine** out);
LJEQ_API int32_t ljeq_submit_playback(ljeq_engine* engine, const ljeq_playback_v1* profile, uint64_t revision);
/* Nonnegative playback attenuation in dB, applied to active banks only.
   Submitted with the filter revision, independent of the saved preamp. */
LJEQ_API int32_t ljeq_create_playback_trimmed(uint32_t rate,uint32_t channels,const ljeq_playback_v1* profile,uint64_t revision,double trim_db,ljeq_engine** out);
LJEQ_API int32_t ljeq_submit_playback_trimmed(ljeq_engine* engine,const ljeq_playback_v1* profile,uint64_t revision,double trim_db);
/* Most recent revision whose DSP transition has completed on a nonempty PCM
   block. Zero before processing, or for untagged settings. Does not confirm
   physical playback or compensate for any enabled lookahead delay. */
LJEQ_API int32_t ljeq_processed_revision(ljeq_engine* engine, uint64_t* revision);
/* One audio consumer; caller owns an interleaved float buffer of frames * channels samples. */
LJEQ_API int32_t ljeq_process(ljeq_engine* engine, float* samples, uint32_t frames);
/* UI/control thread: coherent post-DSP block meter, or BUSY; no hardware latency claim. */
LJEQ_API int32_t ljeq_meter_read(ljeq_engine* engine, ljeq_meter_v1* out, uint32_t bytes);
LJEQ_API int32_t ljeq_meter_read_v2(ljeq_engine* engine, ljeq_meter_v2* out, uint32_t bytes);
/* Off by default; configure only with processing and control quiescent. */
LJEQ_API int32_t ljeq_configure_peak_meter(ljeq_engine* engine, uint32_t enabled);
LJEQ_API int32_t ljeq_meter_read_v3(ljeq_engine* engine, ljeq_meter_v3* out, uint32_t bytes);
/* 0 disables; 1024/2048/4096/8192 enables. Configure only with audio/control/analysis quiescent. */
LJEQ_API int32_t ljeq_configure_spectrum(ljeq_engine* engine, uint32_t fft_size);
/* Single analysis worker, never the audio callback. BUSY leaves output unchanged. */
LJEQ_API int32_t ljeq_spectrum_poll(ljeq_engine* engine, ljeq_spectrum_v1* out, uint32_t bytes);
/* Same single consumer as spectrum_poll. Skip queued and partial FFT windows
   while hidden. Audio, sample clock, loss counters and loudness continue. */
LJEQ_API int32_t ljeq_spectrum_discard_pending(ljeq_engine* engine);
/* 0 disables, 1 starts a fresh session. Quiesce audio/control/analysis. */
LJEQ_API int32_t ljeq_configure_loudness(ljeq_engine* engine, uint32_t enabled);
/* Single worker only. BUSY leaves output unchanged. Any loss invalidates I/LRA
   until a new session. M/S refer to the contiguous segment ending at end_frame. */
LJEQ_API int32_t ljeq_loudness_poll(ljeq_engine* engine, ljeq_loudness_v1* out, uint32_t bytes);
#ifdef __cplusplus
}
#endif
#endif
