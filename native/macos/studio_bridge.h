#ifndef LJEQ_MAC_STUDIO_BRIDGE_H
#define LJEQ_MAC_STUDIO_BRIDGE_H
#include <stdint.h>
#include "studio_route.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct LJStudio LJStudio;
// A single offline 4.4 s measurement. Peaks and RMS in dBFS, M/S/I in LUFS,
// provisional range in LU. Readiness bits 1/2/4/8 correspond to M/S/I/range.
typedef struct LJReferenceMeters {
    double peak_l,peak_r,rms,momentary,short_term,integrated,range;
    uint32_t flags;
} LJReferenceMeters;
int ljstudio_reference_pcm(const char* profile,uint32_t length,LJReferenceMeters*,float* spectrum_db,uint32_t count);
typedef struct LJHiFiWorkspace LJHiFiWorkspace;
LJHiFiWorkspace* ljhifi_create(void);
void ljhifi_destroy(LJHiFiWorkspace*);
int ljhifi_select_mode(LJHiFiWorkspace*,uint32_t);
int ljhifi_select_role(LJHiFiWorkspace*,uint32_t);
int ljhifi_select_band(LJHiFiWorkspace*,uint32_t);
uint32_t ljhifi_mode(const LJHiFiWorkspace*);
uint32_t ljhifi_role(const LJHiFiWorkspace*);
uint32_t ljhifi_roles(const LJHiFiWorkspace*);
uint32_t ljhifi_band(const LJHiFiWorkspace*);
int ljhifi_gain(LJHiFiWorkspace*,uint32_t,uint32_t,uint32_t,double);
uint64_t ljhifi_epoch(const LJHiFiWorkspace*);
double ljhifi_preamp(const LJHiFiWorkspace*);
uint32_t ljhifi_bypass(const LJHiFiWorkspace*);
int ljhifi_edit(LJHiFiWorkspace*,uint64_t,uint32_t,double);
int ljhifi_reset(LJHiFiWorkspace*,uint32_t,uint32_t);
int ljhifi_save(LJHiFiWorkspace*,const char*);
int ljhifi_load(LJHiFiWorkspace*,const char*);
int ljhifi_restore(LJHiFiWorkspace*,const char*);
uint32_t ljhifi_dirty(const LJHiFiWorkspace*);
// Export the current draft only; no disk writes or audio activation.
uint32_t ljhifi_export(const LJHiFiWorkspace*,char* bytes,uint32_t capacity);
int ljhifi_flush(LJHiFiWorkspace*,const char*);
typedef struct LJBand { double hz,gain,q,slope; uint32_t kind,enabled; } LJBand;
int ljhifi_get(const LJHiFiWorkspace*,uint32_t,LJBand*);
// Selected output EQ only. Static reference at 48 kHz, independent of the HAL.
int ljhifi_render_curve(LJHiFiWorkspace*,double* db,uint32_t count);
void ljhifi_release_curve_cache(LJHiFiWorkspace*);
typedef struct LJDynamicBand { double hz,q,threshold,range,attack,release; uint32_t enabled; } LJDynamicBand;
// Dynamic settings are linked stereo and must be edited before a live route.
int ljstudio_dynamic_get(const LJStudio*,uint32_t,LJDynamicBand*);
int ljstudio_dynamic_set(LJStudio*,uint32_t,LJDynamicBand);
// UI-thread-only model. No hardware audio access or playback.
LJStudio* ljstudio_create(void);
void ljstudio_destroy(LJStudio*);
// 0 music, 1 equipment. Changes only the selected static curve; preserves dynamic bank.
uint32_t ljstudio_preset_count(uint32_t family);
int ljstudio_preset(LJStudio*,uint32_t family,uint32_t index);
// M/S center focus/reduction, not AI stem separation. Full profile change.
int ljstudio_vocal_preset(LJStudio*,uint32_t mode,uint32_t selected);
// Natural modes 2/3 only, intensity 1..100. No route activation.
int ljstudio_vocal_intensity(LJStudio*,uint32_t mode,uint32_t selected,uint32_t intensity);
// Prepare a reversible crossfeed profile from linked stereo; never starts audio.
int ljstudio_crossfeed(LJStudio*,uint32_t level,uint32_t selected,uint32_t* side_selected);
uint32_t ljstudio_count(const LJStudio*);
int ljstudio_resize_bands(LJStudio*,uint32_t count);
uint32_t ljstudio_selected(const LJStudio*);
int ljstudio_select_band(LJStudio*,uint32_t index);
// UI dial kinds: 0 frequency, 1 gain, 2 Q, 3 shelf slope.
int32_t ljstudio_dial_position(uint32_t kind,double value);
double ljstudio_dial_value(uint32_t kind,int32_t tick);
// Desplazamiento vertical de SwiftUI en puntos, positivo hacia abajo.
int32_t ljstudio_dial_drag(int32_t start,double dy,uint32_t fine);
int ljstudio_get(const LJStudio*,uint32_t,LJBand*);
int ljstudio_set(LJStudio*,uint32_t,LJBand);
int ljstudio_set_grouped(LJStudio*,uint32_t,LJBand,uint32_t record);
int ljstudio_stereo_get(const LJStudio*,uint32_t* mode,int32_t* balance,uint32_t* width);
int ljstudio_stereo_set(LJStudio*,uint32_t mode,int32_t balance,uint32_t width);
// Read-only routing diagram. Row-major output x input coefficients: LL, LR, RL, RR.
int ljstudio_stereo_matrix(uint32_t mode,int32_t balance,uint32_t width,double* gains,uint32_t capacity);
int ljstudio_headroom(LJStudio*);
int ljstudio_headroom_at_rate(LJStudio*,uint32_t rate);
typedef struct LJPreampResult {
    double preamp_db;
    uint32_t limited,changed;
} LJPreampResult;
int ljstudio_auto_preamp(LJStudio*,uint32_t rate,LJPreampResult*);
typedef struct LJCurveReadout {
    double peak_db,hz;
    uint32_t valid,boost,limited;
} LJCurveReadout;
LJCurveReadout ljstudio_curve_readout(const LJStudio*,const double* db,uint32_t count);
// On-demand static profile estimate; never mutates the editor.
typedef struct LJAudioAdvice {
    double eq_peak_db,current_preamp_db,recommended_preamp_db;
    double strongest_boost_hz,strongest_boost_db;
    uint32_t margin_limited;
} LJAudioAdvice;
int ljstudio_advisor(const LJStudio*,uint32_t rate,LJAudioAdvice*);
void ljstudio_clear_history(LJStudio*);
int ljstudio_can_undo(const LJStudio*);
int ljstudio_can_redo(const LJStudio*);
int ljstudio_undo(LJStudio*);
int ljstudio_redo(LJStudio*);
double ljstudio_preamp(const LJStudio*);
int ljstudio_set_preamp(LJStudio*,double);
int ljstudio_set_preamp_grouped(LJStudio*,double,uint32_t record);
uint32_t ljstudio_bypass(const LJStudio*);
int ljstudio_set_bypass(LJStudio*,uint32_t);
int ljstudio_curve(const LJStudio*,double*,uint32_t);
int ljstudio_curve_phase(const LJStudio*,double*,double*,uint32_t);
// Static response evaluated at the actual route rate; no profile mutations.
int ljstudio_curve_at_rate(const LJStudio*,uint32_t rate,double* db,double* phase,uint32_t count);
// Caché por editor. Solo desde el hilo de la interfaz, nunca desde Core Audio.
int ljstudio_render_curve(LJStudio*,uint32_t rate,double* db,double* phase,uint32_t count);
// Individual enabled filter, without preamp. Same grid as ljstudio_render_curve.
int ljstudio_band_curve(const LJStudio*,uint32_t rate,uint32_t index,double* db,uint32_t count);
void ljstudio_release_curve_cache(LJStudio*);
// Session-local A/B reference, complete validated profile including dynamics.
int ljstudio_store_reference(LJStudio*);
int ljstudio_has_reference(const LJStudio*);
// Static response of the component selected when A was saved, at B's display rate.
int ljstudio_reference_curve(const LJStudio*,uint32_t rate,double* db,uint32_t count,
                             uint32_t* domain,uint32_t* active);
int ljstudio_compare_reference(LJStudio*);
typedef struct LJABLevel {
    double difference_db,reference_preamp,current_preamp;
    uint32_t feasible;
} LJABLevel;
int ljstudio_estimate_ab(const LJStudio*,uint32_t rate,LJABLevel*);
typedef struct LJSpectrumAdvice {
    double left_db,right_db,lo_hz,hi_hz;
    uint32_t signal;
} LJSpectrumAdvice;
int ljstudio_spectrum_advice(const float* left,const float* right,uint32_t count,LJSpectrumAdvice*);
uint32_t ljstudio_curve_samples(double physical_width);
// Logical plot coordinates, with a common inset for curve, nodes and hit test.
typedef struct LJGraphPlot { double left,top,right,bottom; } LJGraphPlot;
LJGraphPlot ljstudio_graph_plot(double width,double height);
double ljstudio_graph_x(LJGraphPlot,double hz);
double ljstudio_graph_y(LJGraphPlot,double db);
double ljstudio_graph_drag_delta(LJGraphPlot,double dy);
double ljstudio_graph_drag_gain(LJGraphPlot,double start,double dy,uint32_t fine);
int ljstudio_reset(LJStudio*);
// 0 linked, 1 L/R, 2 M/S. Clone linked curve on entry; preserve both
// curves across LR/MS; linking retains primary, with UI confirmation.
uint32_t ljstudio_domain(const LJStudio*);
uint32_t ljstudio_active(const LJStudio*);
int ljstudio_set_domain(LJStudio*,uint32_t);
int ljstudio_select_domain(LJStudio*,uint32_t);
// UTF-8 profile bytes, bounded; import is transactional and never discards
// advanced data. Caller owns buffers. Export returns 0 on failure.
uint32_t ljstudio_export(const LJStudio*,char*,uint32_t);
int ljstudio_import(LJStudio*,const char*,uint32_t);
#ifdef __cplusplus
}
#endif
#endif
