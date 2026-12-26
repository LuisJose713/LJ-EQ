cmake_minimum_required(VERSION 3.20)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" LJEQ_VERSION LIMIT_COUNT 1)
project(LJEQNative VERSION ${LJEQ_VERSION} LANGUAGES C CXX)
add_library(ljeq_dsp INTERFACE)
target_include_directories(ljeq_dsp INTERFACE include)
target_compile_features(ljeq_dsp INTERFACE cxx_std_20)
add_library(ljeq_native SHARED src/api.cpp)
target_link_libraries(ljeq_native PRIVATE ljeq_dsp)
target_include_directories(ljeq_native PUBLIC include)
target_compile_definitions(ljeq_native PRIVATE LJEQ_BUILD_DLL)
set_target_properties(ljeq_native PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN YES)
include(CTest)
if(BUILD_TESTING)
  add_executable(ljeq_session_mixer_test tests/session_mixer_test.cpp)
  target_link_libraries(ljeq_session_mixer_test PRIVATE ljeq_dsp)
  add_test(NAME native_session_mixer COMMAND ljeq_session_mixer_test)
  add_executable(ljeq_engine_test tests/engine_test.cpp)
  target_link_libraries(ljeq_engine_test PRIVATE ljeq_dsp)
  add_test(NAME native_dsp COMMAND ljeq_engine_test)
  add_executable(ljeq_smooth_transition_test tests/smooth_transition_test.cpp)
  target_link_libraries(ljeq_smooth_transition_test PRIVATE ljeq_dsp)
  add_test(NAME native_smooth_transition COMMAND ljeq_smooth_transition_test)
  find_package(Threads REQUIRED)
  add_executable(ljeq_dynamic_live_test tests/dynamic_live_test.cpp)
  target_link_libraries(ljeq_dynamic_live_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_dynamic_live COMMAND ljeq_dynamic_live_test)
  add_executable(ljeq_band_audition_test tests/band_audition_test.cpp)
  target_link_libraries(ljeq_band_audition_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_band_audition COMMAND ljeq_band_audition_test)
  add_executable(ljeq_adaptive_bass_test tests/adaptive_bass_test.cpp)
  target_link_libraries(ljeq_adaptive_bass_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_adaptive_bass COMMAND ljeq_adaptive_bass_test)
  add_executable(ljeq_night_mode_test tests/night_mode_test.cpp)
  target_link_libraries(ljeq_night_mode_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_night_mode COMMAND ljeq_night_mode_test)
  add_executable(ljeq_dynamic_eq_test tests/dynamic_eq_test.cpp)
  target_link_libraries(ljeq_dynamic_eq_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_dynamic_eq COMMAND ljeq_dynamic_eq_test)
  add_executable(ljeq_split_eq_test tests/split_eq_test.cpp)
  target_link_libraries(ljeq_split_eq_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_split_eq COMMAND ljeq_split_eq_test)
  add_executable(ljeq_stereo_control_test tests/stereo_control_test.cpp)
  target_link_libraries(ljeq_stereo_control_test PRIVATE ljeq_dsp Threads::Threads)
  add_test(NAME native_stereo_control COMMAND ljeq_stereo_control_test)
  add_executable(ljeq_api_test tests/api_test.c)
  target_link_libraries(ljeq_api_test PRIVATE ljeq_native)
  if(UNIX AND NOT APPLE)
    target_link_libraries(ljeq_api_test PRIVATE m)
  endif()
  add_test(NAME native_c_abi COMMAND ljeq_api_test)
  add_executable(ljeq_audio_fifo_test tests/audio_fifo_test.cpp)
  target_link_libraries(ljeq_audio_fifo_test PRIVATE ljeq_dsp Threads::Threads)
  add_test(NAME native_audio_fifo COMMAND ljeq_audio_fifo_test)
  add_executable(ljeq_meter_test tests/meter_test.cpp)
  target_link_libraries(ljeq_meter_test PRIVATE ljeq_dsp Threads::Threads)
  add_test(NAME native_meter COMMAND ljeq_meter_test)
  add_executable(ljeq_wave_format_test tests/wave_format_test.cpp)
  target_link_libraries(ljeq_wave_format_test PRIVATE ljeq_dsp)
  add_test(NAME native_wave_format COMMAND ljeq_wave_format_test)
  add_executable(ljeq_route_policy_test tests/route_policy_test.cpp)
  target_link_libraries(ljeq_route_policy_test PRIVATE ljeq_dsp)
  add_test(NAME native_route_policy COMMAND ljeq_route_policy_test)
  add_executable(ljeq_surround_capture_test tests/surround_capture_test.cpp)
  target_link_libraries(ljeq_surround_capture_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_surround_capture COMMAND ljeq_surround_capture_test)
  add_executable(ljeq_spatial_room_test tests/spatial_room_test.cpp)
  target_link_libraries(ljeq_spatial_room_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_spatial_room COMMAND ljeq_spatial_room_test)
  add_executable(ljeq_stream_bridge_test tests/stream_bridge_test.cpp)
  target_link_libraries(ljeq_stream_bridge_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_stream_bridge COMMAND ljeq_stream_bridge_test)
  add_executable(ljeq_drift_resampler_test tests/drift_resampler_test.cpp)
  target_link_libraries(ljeq_drift_resampler_test PRIVATE ljeq_dsp)
  add_test(NAME native_drift_resampler COMMAND ljeq_drift_resampler_test)
  add_executable(ljeq_adaptive_bridge_test tests/adaptive_bridge_test.cpp)
  target_link_libraries(ljeq_adaptive_bridge_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_adaptive_bridge COMMAND ljeq_adaptive_bridge_test)
  add_executable(ljeq_stream_watchdog_test tests/stream_watchdog_test.cpp)
  target_link_libraries(ljeq_stream_watchdog_test PRIVATE ljeq_dsp)
  add_test(NAME native_stream_watchdog COMMAND ljeq_stream_watchdog_test)
  add_executable(ljeq_direct_effect_test tests/direct_effect_test.cpp)
  target_link_libraries(ljeq_direct_effect_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_direct_effect COMMAND ljeq_direct_effect_test)
  add_executable(ljeq_effect_host_test tests/effect_host_test.cpp)
  target_link_libraries(ljeq_effect_host_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_effect_host COMMAND ljeq_effect_host_test)
  add_executable(ljeq_control_wire_test tests/control_wire_test.cpp)
  target_link_libraries(ljeq_control_wire_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_control_wire COMMAND ljeq_control_wire_test)
  find_package(Threads REQUIRED)
  add_executable(ljeq_concurrent_audio_test tests/concurrent_audio_test.cpp)
  target_link_libraries(ljeq_concurrent_audio_test PRIVATE ljeq_dsp ljeq_native Threads::Threads)
  add_test(NAME native_concurrent_audio COMMAND ljeq_concurrent_audio_test)
  set_tests_properties(native_concurrent_audio PROPERTIES TIMEOUT 120)
  # Exercise the APO's in-allocation control path without a device or COM.
  add_executable(ljeq_native_profile_test tests/native_profile_test.cpp src/api.cpp)
  target_compile_definitions(ljeq_native_profile_test PRIVATE LJEQ_STATIC_API)
  target_link_libraries(ljeq_native_profile_test PRIVATE ljeq_dsp)
  add_test(NAME native_apo_profile COMMAND ljeq_native_profile_test)
  add_executable(ljeq_latest_control_test tests/latest_control_test.cpp)
  target_link_libraries(ljeq_latest_control_test PRIVATE ljeq_dsp ljeq_native Threads::Threads)
  add_test(NAME native_latest_control COMMAND ljeq_latest_control_test)
  set_tests_properties(native_latest_control PROPERTIES TIMEOUT 30)
  add_executable(ljeq_endpoint_control_test tests/endpoint_control_test.cpp)
  target_link_libraries(ljeq_endpoint_control_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_endpoint_control COMMAND ljeq_endpoint_control_test)
  add_executable(ljeq_stereo_wire_test tests/stereo_wire_test.cpp)
  target_link_libraries(ljeq_stereo_wire_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_stereo_wire COMMAND ljeq_stereo_wire_test)
  add_executable(ljeq_control_reply_test tests/control_reply_test.cpp)
  target_link_libraries(ljeq_control_reply_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_control_reply COMMAND ljeq_control_reply_test)
  add_executable(ljeq_effect_reset_test tests/effect_reset_test.cpp)
  target_link_libraries(ljeq_effect_reset_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_effect_reset COMMAND ljeq_effect_reset_test)
  add_executable(ljeq_realtime_budget_test tests/realtime_budget_test.cpp)
  target_link_libraries(ljeq_realtime_budget_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_realtime_budget COMMAND ljeq_realtime_budget_test)
  add_executable(ljeq_transition_budget_test tests/transition_budget_test.cpp)
  target_link_libraries(ljeq_transition_budget_test PRIVATE ljeq_dsp)
  add_test(NAME native_transition_budget COMMAND ljeq_transition_budget_test)
  add_executable(ljeq_peak_limiter_test tests/peak_limiter_test.cpp)
  target_link_libraries(ljeq_peak_limiter_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_peak_limiter COMMAND ljeq_peak_limiter_test)
  add_executable(ljeq_limiter_meter_test tests/limiter_meter_test.cpp)
  target_link_libraries(ljeq_limiter_meter_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_limiter_meter COMMAND ljeq_limiter_meter_test)
  add_executable(ljeq_oversampled_peak_test tests/oversampled_peak_test.cpp)
  target_link_libraries(ljeq_oversampled_peak_test PRIVATE ljeq_dsp)
  add_test(NAME native_oversampled_peak COMMAND ljeq_oversampled_peak_test)
  add_executable(ljeq_peak_meter_test tests/peak_meter_test.cpp)
  target_link_libraries(ljeq_peak_meter_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_peak_meter COMMAND ljeq_peak_meter_test)
  add_executable(ljeq_lookahead_limiter_test tests/lookahead_limiter_test.cpp)
  target_link_libraries(ljeq_lookahead_limiter_test PRIVATE ljeq_dsp)
  add_test(NAME native_lookahead_limiter COMMAND ljeq_lookahead_limiter_test)
  add_executable(ljeq_intersample_guard_test tests/intersample_guard_test.cpp)
  target_link_libraries(ljeq_intersample_guard_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_intersample_guard COMMAND ljeq_intersample_guard_test)
  add_executable(ljeq_lookahead_host_test tests/lookahead_host_test.cpp)
  target_link_libraries(ljeq_lookahead_host_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_lookahead_host COMMAND ljeq_lookahead_host_test)
  add_executable(ljeq_full_dsp_budget_test tests/full_dsp_budget_test.cpp)
  target_link_libraries(ljeq_full_dsp_budget_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_full_dsp_budget COMMAND ljeq_full_dsp_budget_test)
  add_executable(ljeq_crossover_test tests/crossover_test.cpp)
  target_link_libraries(ljeq_crossover_test PRIVATE ljeq_dsp)
  add_test(NAME native_crossover COMMAND ljeq_crossover_test)
  add_executable(ljeq_bass_manager_test tests/bass_manager_test.cpp)
  target_link_libraries(ljeq_bass_manager_test PRIVATE ljeq_dsp)
  add_test(NAME native_bass_manager COMMAND ljeq_bass_manager_test)
  add_executable(ljeq_bass_output_test tests/bass_output_test.cpp)
  target_link_libraries(ljeq_bass_output_test PRIVATE ljeq_dsp)
  add_test(NAME native_bass_output COMMAND ljeq_bass_output_test)
  add_executable(ljeq_speaker_alignment_test tests/speaker_alignment_test.cpp)
  target_link_libraries(ljeq_speaker_alignment_test PRIVATE ljeq_dsp)
  add_test(NAME native_speaker_alignment COMMAND ljeq_speaker_alignment_test)
  add_executable(ljeq_spectrum_test tests/spectrum_test.cpp)
  target_link_libraries(ljeq_spectrum_test PRIVATE ljeq_dsp)
  add_test(NAME native_spectrum COMMAND ljeq_spectrum_test)
  add_executable(ljeq_spectrum_tap_test tests/spectrum_tap_test.cpp)
  target_link_libraries(ljeq_spectrum_tap_test PRIVATE ljeq_dsp Threads::Threads)
  add_test(NAME native_spectrum_tap COMMAND ljeq_spectrum_tap_test)
  add_executable(ljeq_spectrum_host_test tests/spectrum_host_test.cpp)
  target_link_libraries(ljeq_spectrum_host_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_spectrum_host COMMAND ljeq_spectrum_host_test)
  add_executable(ljeq_loudness_test tests/loudness_test.cpp)
  target_link_libraries(ljeq_loudness_test PRIVATE ljeq_dsp)
  add_test(NAME native_loudness COMMAND ljeq_loudness_test)
  add_executable(ljeq_integrated_loudness_test tests/integrated_loudness_test.cpp)
  target_link_libraries(ljeq_integrated_loudness_test PRIVATE ljeq_dsp)
  add_test(NAME native_integrated_loudness COMMAND ljeq_integrated_loudness_test)
  add_executable(ljeq_loudness_range_test tests/loudness_range_test.cpp)
  target_link_libraries(ljeq_loudness_range_test PRIVATE ljeq_dsp)
  add_test(NAME native_loudness_range COMMAND ljeq_loudness_range_test)
  add_executable(ljeq_loudness_host_test tests/loudness_host_test.cpp)
  target_link_libraries(ljeq_loudness_host_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_loudness_host COMMAND ljeq_loudness_host_test)
  add_executable(ljeq_analysis_worker_test tests/analysis_worker_test.cpp)
  target_link_libraries(ljeq_analysis_worker_test PRIVATE ljeq_dsp ljeq_native Threads::Threads)
  add_test(NAME native_analysis_worker COMMAND ljeq_analysis_worker_test)
  add_executable(ljeq_live_analysis_budget_test tests/live_analysis_budget_test.cpp)
  target_link_libraries(ljeq_live_analysis_budget_test PRIVATE ljeq_dsp ljeq_native Threads::Threads)
  add_test(NAME native_live_analysis_budget COMMAND ljeq_live_analysis_budget_test)
  add_executable(ljeq_loudness_cache_test tests/loudness_cache_test.cpp)
  target_link_libraries(ljeq_loudness_cache_test PRIVATE ljeq_dsp)
  add_test(NAME native_loudness_cache COMMAND ljeq_loudness_cache_test)
  add_executable(ljeq_editor_model_test tests/editor_model_test.cpp)
  target_link_libraries(ljeq_editor_model_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_editor_model COMMAND ljeq_editor_model_test)
  add_executable(ljeq_live_band_edit_test tests/live_band_edit_test.cpp)
  target_link_libraries(ljeq_live_band_edit_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_live_band_edit COMMAND ljeq_live_band_edit_test)
  add_executable(ljeq_headroom_test tests/headroom_test.cpp)
  target_link_libraries(ljeq_headroom_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_headroom COMMAND ljeq_headroom_test)
  add_executable(ljeq_response_peak_test tests/response_peak_test.cpp)
  target_link_libraries(ljeq_response_peak_test PRIVATE ljeq_dsp)
  add_test(NAME native_response_peak COMMAND ljeq_response_peak_test)
  add_executable(ljeq_response_precision_test tests/response_precision_test.cpp)
  target_link_libraries(ljeq_response_precision_test PRIVATE ljeq_dsp)
  add_test(NAME native_response_precision COMMAND ljeq_response_precision_test)
  add_executable(ljeq_crossfeed_plan_test tests/crossfeed_plan_test.cpp)
  target_link_libraries(ljeq_crossfeed_plan_test PRIVATE ljeq_dsp)
  add_test(NAME native_crossfeed_plan COMMAND ljeq_crossfeed_plan_test)
  add_executable(ljeq_crossfeed_side_test tests/crossfeed_side_test.cpp)
  target_link_libraries(ljeq_crossfeed_side_test PRIVATE ljeq_dsp)
  add_test(NAME native_crossfeed_side COMMAND ljeq_crossfeed_side_test)
  add_executable(ljeq_tone_controls_test tests/tone_controls_test.cpp)
  target_link_libraries(ljeq_tone_controls_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_tone_controls COMMAND ljeq_tone_controls_test)
  add_executable(ljeq_listening_scene_test tests/listening_scene_test.cpp)
  target_link_libraries(ljeq_listening_scene_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_listening_scene COMMAND ljeq_listening_scene_test)
  add_executable(ljeq_crossfeed_profile_test tests/crossfeed_profile_test.cpp)
  target_link_libraries(ljeq_crossfeed_profile_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_crossfeed_profile COMMAND ljeq_crossfeed_profile_test)
  add_executable(ljeq_ab_level_test tests/ab_level_test.cpp)
  target_link_libraries(ljeq_ab_level_test PRIVATE ljeq_dsp)
  add_test(NAME native_ab_level COMMAND ljeq_ab_level_test)
  add_executable(ljeq_spectrum_advisor_test tests/spectrum_advisor_test.cpp)
  target_link_libraries(ljeq_spectrum_advisor_test PRIVATE ljeq_dsp)
  add_test(NAME native_spectrum_advisor COMMAND ljeq_spectrum_advisor_test)
  add_executable(ljeq_gain_slider_test tests/gain_slider_test.cpp)
  target_link_libraries(ljeq_gain_slider_test PRIVATE ljeq_dsp)
  add_test(NAME native_gain_slider COMMAND ljeq_gain_slider_test)
  add_executable(ljeq_studio_gain_layout_test tests/studio_gain_layout_test.cpp)
  target_link_libraries(ljeq_studio_gain_layout_test PRIVATE ljeq_dsp)
  add_test(NAME native_studio_gain_layout COMMAND ljeq_studio_gain_layout_test)
  add_executable(ljeq_console_layout_test tests/console_layout_test.cpp)
  target_link_libraries(ljeq_console_layout_test PRIVATE ljeq_dsp)
  add_test(NAME native_console_layout COMMAND ljeq_console_layout_test)
  add_executable(ljeq_console_meter_test tests/console_meter_test.cpp)
  target_link_libraries(ljeq_console_meter_test PRIVATE ljeq_dsp)
  add_test(NAME native_console_meter COMMAND ljeq_console_meter_test)
  add_executable(ljeq_studio_analysis_test tests/studio_analysis_test.cpp)
  target_link_libraries(ljeq_studio_analysis_test PRIVATE ljeq_dsp)
  add_test(NAME native_studio_analysis COMMAND ljeq_studio_analysis_test)
  add_executable(ljeq_group_delay_test tests/group_delay_test.cpp)
  target_link_libraries(ljeq_group_delay_test PRIVATE ljeq_dsp)
  add_test(NAME native_group_delay COMMAND ljeq_group_delay_test)
  add_executable(ljeq_precision_dial_test tests/precision_dial_test.cpp)
  target_link_libraries(ljeq_precision_dial_test PRIVATE ljeq_dsp)
  add_test(NAME native_precision_dial COMMAND ljeq_precision_dial_test)
  add_executable(ljeq_audio_advisor_test tests/audio_advisor_test.cpp)
  target_link_libraries(ljeq_audio_advisor_test PRIVATE ljeq_dsp)
  add_test(NAME native_audio_advisor COMMAND ljeq_audio_advisor_test)
  add_executable(ljeq_deployment_gate_test tests/deployment_gate_test.cpp)
  target_link_libraries(ljeq_deployment_gate_test PRIVATE ljeq_dsp)
  add_test(NAME native_deployment_gate COMMAND ljeq_deployment_gate_test)
  add_executable(ljeq_effect_registry_test tests/effect_registry_test.cpp)
  target_link_libraries(ljeq_effect_registry_test PRIVATE ljeq_dsp)
  add_test(NAME native_effect_registry COMMAND ljeq_effect_registry_test)
  add_executable(ljeq_system_profile_test tests/system_profile_test.cpp)
  target_link_libraries(ljeq_system_profile_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_system_profile COMMAND ljeq_system_profile_test)
  add_executable(ljeq_update_channel_test tests/update_channel_test.cpp)
  target_link_libraries(ljeq_update_channel_test PRIVATE ljeq_dsp)
  add_test(NAME native_update_channel COMMAND ljeq_update_channel_test)
  add_executable(ljeq_edit_history_test tests/edit_history_test.cpp)
  target_link_libraries(ljeq_edit_history_test PRIVATE ljeq_dsp)
  add_test(NAME native_edit_history COMMAND ljeq_edit_history_test)
  add_executable(ljeq_graph_geometry_test tests/graph_geometry_test.cpp)
  target_link_libraries(ljeq_graph_geometry_test PRIVATE ljeq_dsp)
  add_test(NAME native_graph_geometry COMMAND ljeq_graph_geometry_test)
  add_executable(ljeq_studio_layout_test tests/studio_layout_test.cpp)
  target_link_libraries(ljeq_studio_layout_test PRIVATE ljeq_dsp)
  add_test(NAME native_studio_layout COMMAND ljeq_studio_layout_test)
  add_executable(ljeq_dpi_geometry_test tests/dpi_geometry_test.cpp)
  target_link_libraries(ljeq_dpi_geometry_test PRIVATE ljeq_dsp)
  add_test(NAME native_dpi_geometry COMMAND ljeq_dpi_geometry_test)
  add_executable(ljeq_vocal_presets_test tests/vocal_presets_test.cpp)
  target_link_libraries(ljeq_vocal_presets_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_vocal_presets COMMAND ljeq_vocal_presets_test)
  add_executable(ljeq_vocal_natural_test tests/vocal_natural_test.cpp)
  target_link_libraries(ljeq_vocal_natural_test PRIVATE ljeq_dsp)
  add_test(NAME native_vocal_natural COMMAND ljeq_vocal_natural_test)
  add_executable(ljeq_vocal_intensity_test tests/vocal_intensity_test.cpp)
  target_link_libraries(ljeq_vocal_intensity_test PRIVATE ljeq_dsp)
  add_test(NAME native_vocal_intensity COMMAND ljeq_vocal_intensity_test)
  add_executable(ljeq_music_presets_test tests/music_presets_test.cpp)
  target_link_libraries(ljeq_music_presets_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_music_presets COMMAND ljeq_music_presets_test)
  add_executable(ljeq_advanced_profile_test tests/advanced_profile_test.cpp)
  target_link_libraries(ljeq_advanced_profile_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_advanced_profile COMMAND ljeq_advanced_profile_test)
  add_executable(ljeq_cable_playback_test tests/cable_playback_test.cpp)
  target_link_libraries(ljeq_cable_playback_test PRIVATE ljeq_dsp ljeq_native Threads::Threads)
  add_test(NAME native_cable_playback COMMAND ljeq_cable_playback_test)
  add_executable(ljeq_profile_codec_test tests/profile_codec_test.cpp)
  target_link_libraries(ljeq_profile_codec_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_profile_codec COMMAND ljeq_profile_codec_test)
  add_executable(ljeq_calibration_import_test tests/calibration_import_test.cpp)
  target_link_libraries(ljeq_calibration_import_test PRIVATE ljeq_dsp)
  add_test(NAME native_calibration_import COMMAND ljeq_calibration_import_test)
  add_executable(ljeq_workspace_visibility_test tests/workspace_visibility_test.cpp)
  target_link_libraries(ljeq_workspace_visibility_test PRIVATE ljeq_dsp)
  add_test(NAME native_workspace_visibility COMMAND ljeq_workspace_visibility_test)
  add_executable(ljeq_workspace_presets_test tests/workspace_presets_test.cpp)
  target_link_libraries(ljeq_workspace_presets_test PRIVATE ljeq_dsp)
  add_test(NAME native_workspace_presets COMMAND ljeq_workspace_presets_test)
  add_executable(ljeq_studio_session_test tests/studio_session_test.cpp)
  target_link_libraries(ljeq_studio_session_test PRIVATE ljeq_dsp ljeq_native Threads::Threads)
  add_test(NAME native_studio_session COMMAND ljeq_studio_session_test)
  add_executable(ljeq_equipment_presets_test tests/equipment_presets_test.cpp)
  target_link_libraries(ljeq_equipment_presets_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_equipment_presets COMMAND ljeq_equipment_presets_test)
endif()

option(LJEQ_WINDOWS_PROBE "Build experimental Windows endpoint diagnostic" OFF)
if(LJEQ_WINDOWS_PROBE)
  if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "Windows probe requires MSVC and the Windows SDK")
  endif()
  add_executable(ljeq_endpoint_probe windows/endpoint_probe.cpp)
  target_link_libraries(ljeq_endpoint_probe PRIVATE ljeq_dsp ole32 uuid propsys)
endif()

option(LJEQ_WINDOWS_STREAM_TRIAL "Build experimental Windows shared-mode stream trial" OFF)
if(LJEQ_WINDOWS_STREAM_TRIAL)
  if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "Windows stream trial requires MSVC and the Windows SDK")
  endif()
  add_executable(ljeq_stream_trial windows/stream_trial.cpp)
  target_link_libraries(ljeq_stream_trial PRIVATE ljeq_dsp ljeq_native ole32 uuid propsys)
endif()

option(LJEQ_WINDOWS_APO_ADAPTER "Compile-check experimental APO SDK adapter" OFF)
if(LJEQ_WINDOWS_APO_ADAPTER)
  if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "APO adapter requires MSVC and Windows audio SDK/WDK headers")
  endif()
  add_library(ljeq_apo_adapter OBJECT windows/apo_adapter.cpp)
  target_link_libraries(ljeq_apo_adapter PRIVATE ljeq_dsp ljeq_native)
endif()

option(LJEQ_WINDOWS_CONTROL_PIPE_TRIAL "Build same-logon Windows IPC diagnostic" OFF)
if(LJEQ_WINDOWS_CONTROL_PIPE_TRIAL)
  if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "Control pipe trial requires MSVC and the Windows SDK")
  endif()
  add_executable(ljeq_control_pipe_trial windows/control_pipe_trial.cpp)
  target_compile_definitions(ljeq_control_pipe_trial PRIVATE _WIN32_WINNT=0x0A00)
  target_link_libraries(ljeq_control_pipe_trial PRIVATE ljeq_dsp ljeq_native advapi32 bcrypt)
  set_property(TARGET ljeq_control_pipe_trial PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  if(BUILD_TESTING)
    add_test(NAME windows_control_ipc COMMAND ljeq_control_pipe_trial selftest)
    set_tests_properties(windows_control_ipc PROPERTIES TIMEOUT 60)
  endif()
endif()

option(LJEQ_WINDOWS_APO_COM_TRIAL "Build LJ-EQ Native Audio Engine (local COM host)" OFF)
option(LJEQ_WINDOWS_APO_RESIDENT_ENGINE "Use AERT locked DSP engine allocation in the APO lab DLL" OFF)
option(LJEQ_WINDOWS_APO_VIRTUALLOCK_ENGINE "Use dedicated VirtualAlloc/VirtualLock pages instead of AERT in the resident lab DLL" OFF)
if(LJEQ_WINDOWS_APO_VIRTUALLOCK_ENGINE AND NOT LJEQ_WINDOWS_APO_RESIDENT_ENGINE)
  message(FATAL_ERROR "VirtualLock backend requires resident APO engine")
endif()
option(LJEQ_WINDOWS_EDITOR_PREVIEW "Build the native Windows Studio" OFF)
option(LJEQ_WINDOWS_INSTALLER_CANDIDATE "Build the unsigned Windows Studio setup (NSIS)" OFF)
option(LJEQ_WINDOWS_INSTALLER_OFFER_VB_CABLE "Offer VB-CABLE Standard for the Studio DSP" OFF)
option(LJEQ_WINDOWS_INSTALLER_OFFER_EXTERNAL_APO "Offer optional external APO installation during Studio setup" OFF)
option(LJEQ_WINDOWS_AUTO_DEVICE_ENROLL "Experimental automatic third-party endpoint enrollment (lab only)" OFF)
if(WIN32 AND MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND (LJEQ_WINDOWS_APO_COM_TRIAL OR LJEQ_WINDOWS_EDITOR_PREVIEW))
  add_library(ljeq_native_preflight STATIC windows/apo_preflight.cpp)
  target_compile_options(ljeq_native_preflight PRIVATE /utf-8)
  target_link_libraries(ljeq_native_preflight PUBLIC ljeq_dsp ole32 uuid propsys advapi32 cfgmgr32)
  set_property(TARGET ljeq_native_preflight PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_executable(ljeq_apo_preflight windows/apo_preflight_main.cpp)
  target_compile_options(ljeq_apo_preflight PRIVATE /utf-8)
  target_link_libraries(ljeq_apo_preflight PRIVATE ljeq_native_preflight)
  set_property(TARGET ljeq_apo_preflight PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
if(LJEQ_WINDOWS_APO_COM_TRIAL)
  if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "COM trial requires 64-bit MSVC and Windows SDK/WDK headers")
  endif()
  # Embed the exact same DSP implementation in the effect DLL; the editor
  # continues to use the shared C ABI. No sibling DLL lookup in the audio host.
  add_library(ljeq_apo_com_trial SHARED windows/apo_com_trial.cpp windows/apo_exports.def src/api.cpp)
  target_compile_definitions(ljeq_apo_com_trial PRIVATE LJEQ_STATIC_API)
  # Microsoft APO implementation guidance: no embedded manifest in an APO
  # loaded in protected audio. Do not change Studio or other executables.
  # https://learn.microsoft.com/windows-hardware/drivers/audio/implementing-audio-processing-objects
  target_link_options(ljeq_apo_com_trial PRIVATE /MANIFEST:NO)
  # Keep private full symbols from the exact optimized Release APO for
  # driver submission/crash diagnosis; never include PDBs in the installer.
  # /DEBUG changes linker defaults, so explicitly preserve Release
  # dead-code elimination, identical COMDAT folding and nonincremental link.
  target_compile_options(ljeq_apo_com_trial PRIVATE $<$<CONFIG:Release>:/Zi>)
  target_link_options(ljeq_apo_com_trial PRIVATE
    $<$<CONFIG:Release>:/DEBUG:FULL>
    $<$<CONFIG:Release>:/OPT:REF>
    $<$<CONFIG:Release>:/OPT:ICF>
    $<$<CONFIG:Release>:/INCREMENTAL:NO>
    $<$<CONFIG:Release>:/PDBALTPATH:%_PDB%>)
  if(LJEQ_WINDOWS_APO_RESIDENT_ENGINE)
    target_compile_definitions(ljeq_apo_com_trial PRIVATE LJEQ_APO_RESIDENT_ENGINE)
    if(LJEQ_WINDOWS_APO_VIRTUALLOCK_ENGINE)
      target_compile_definitions(ljeq_apo_com_trial PRIVATE LJEQ_APO_VIRTUALLOCK_ENGINE)
    else()
      target_link_libraries(ljeq_apo_com_trial PRIVATE audioeng)
    endif()
  endif()
  target_link_libraries(ljeq_apo_com_trial PRIVATE ljeq_dsp ole32 uuid propsys)
  add_executable(ljeq_apo_property_test tests/windows_apo_property_test.cpp)
  target_compile_options(ljeq_apo_property_test PRIVATE /utf-8)
  target_link_libraries(ljeq_apo_property_test PRIVATE ljeq_dsp ljeq_native ole32 uuid propsys)
  add_executable(ljeq_apo_com_smoke windows/apo_com_smoke.cpp)
  target_link_libraries(ljeq_apo_com_smoke PRIVATE ljeq_dsp ole32 uuid)
  add_executable(ljeq_apo_pcm_smoke windows/apo_pcm_smoke.cpp)
  find_package(Threads REQUIRED)
  target_link_libraries(ljeq_apo_pcm_smoke PRIVATE ljeq_dsp ljeq_native ole32 uuid propsys Threads::Threads)
  set_property(TARGET ljeq_apo_com_trial ljeq_apo_com_smoke ljeq_apo_pcm_smoke ljeq_apo_property_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  if(BUILD_TESTING)
    add_test(NAME windows_apo_property COMMAND ljeq_apo_property_test)
    add_test(NAME windows_apo_com_smoke COMMAND ljeq_apo_com_smoke $<TARGET_FILE:ljeq_apo_com_trial> "${CMAKE_CURRENT_SOURCE_DIR}/windows/LJEQ-ApoComponent.inf")
    if(LJEQ_WINDOWS_APO_VIRTUALLOCK_ENGINE)
      add_test(NAME windows_apo_pcm_smoke COMMAND ljeq_apo_pcm_smoke $<TARGET_FILE:ljeq_apo_com_trial> --resident-lab)
    else()
      add_test(NAME windows_apo_pcm_smoke COMMAND ljeq_apo_pcm_smoke $<TARGET_FILE:ljeq_apo_com_trial>)
    endif()
    set_tests_properties(windows_apo_pcm_smoke PROPERTIES TIMEOUT 180)
  endif()
endif()

if(LJEQ_WINDOWS_EDITOR_PREVIEW)
  if(NOT WIN32 OR NOT (MSVC OR MINGW))
    message(FATAL_ERROR "Windows Studio requires a Windows SDK toolchain")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/windows/install-external-apo.ps1")
  file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/windows/install-external-apo.ps1" LJEQ_EXTERNAL_HELPER_SHA256)
  configure_file(windows/build_version.hpp.in generated/build_version.hpp @ONLY)
  find_package(Threads REQUIRED)
  enable_language(RC)
  # windres can lose the resource file's code_page pragma during preprocessing.
  # Set the input encoding for Studio and every test using the same dialogs.
  if(MINGW)
    set_property(SOURCE windows/studio_resources.rc APPEND PROPERTY COMPILE_OPTIONS --codepage=65001)
  endif()
  add_library(ljeq_studio_window OBJECT windows/editor_preview.cpp windows/endpoint_keys.cpp windows/app_mixer.cpp)
  target_include_directories(ljeq_studio_window PUBLIC "${CMAKE_CURRENT_BINARY_DIR}/generated")
  target_compile_definitions(ljeq_studio_window PUBLIC UNICODE _UNICODE NOMINMAX WINVER=0x0A00 _WIN32_WINNT=0x0A00)
  target_link_libraries(ljeq_studio_window PUBLIC ljeq_dsp ljeq_native cfgmgr32 user32 gdi32 dwmapi d2d1 dwrite comdlg32 comctl32 uxtheme shell32 ole32 uuid propsys avrt winhttp advapi32 Threads::Threads)
  if(TARGET ljeq_native_preflight)
    target_link_libraries(ljeq_studio_window PUBLIC ljeq_native_preflight)
    target_compile_definitions(ljeq_studio_window PUBLIC LJEQ_NATIVE_PREFLIGHT)
  endif()
  target_compile_options(ljeq_studio_window PUBLIC $<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/utf-8>)
  add_executable(ljeq_editor_preview WIN32 windows/studio_resources.rc)
  target_link_libraries(ljeq_editor_preview PRIVATE ljeq_studio_window)
  set_target_properties(ljeq_editor_preview PROPERTIES LINKER_LANGUAGE CXX)
  # Restricted per-output enrollment; no system APO installation by Studio.
  if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    add_executable(ljeq_apo_device_enroll WIN32 windows/apo_device_enroll.cpp)
    target_compile_definitions(ljeq_apo_device_enroll PRIVATE UNICODE _UNICODE NOMINMAX WINVER=0x0A00 _WIN32_WINNT=0x0A00)
    target_link_libraries(ljeq_apo_device_enroll PRIVATE ljeq_dsp ole32 uuid shell32 advapi32 ktmw32)
    set_property(TARGET ljeq_apo_device_enroll PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    # Keep the helper compile-tested, but do not ship or call it in the
    # ordinary Studio path until physical registration/rollback is validated.
    if(LJEQ_WINDOWS_AUTO_DEVICE_ENROLL)
      target_compile_definitions(ljeq_studio_window PRIVATE LJEQ_AUTO_DEVICE_ENROLL)
      if(LJEQ_WINDOWS_INSTALLER_CANDIDATE)
        install(TARGETS ljeq_apo_device_enroll RUNTIME DESTINATION .)
      endif()
    endif()
    if(BUILD_TESTING)
      add_test(NAME windows_enroll_reject_invalid COMMAND ljeq_apo_device_enroll invalid)
      set_tests_properties(windows_enroll_reject_invalid PROPERTIES WILL_FAIL TRUE TIMEOUT 10)
    endif()
  endif()
  if(MINGW)
    set_target_properties(ljeq_native PROPERTIES PREFIX "")
    target_link_options(ljeq_native PRIVATE -static $<$<CONFIG:Release>:-s>)
    target_link_options(ljeq_editor_preview PRIVATE -static -municode $<$<CONFIG:Release>:-s>)
  endif()
  if(BUILD_TESTING)
    add_executable(ljeq_windows_band_edit_test tests/windows_band_edit_test.cpp windows/studio_resources.rc)
    target_link_libraries(ljeq_windows_band_edit_test PRIVATE ljeq_studio_window)
    set_property(TARGET ljeq_windows_band_edit_test PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_test(NAME windows_band_edit COMMAND ljeq_windows_band_edit_test)
    set_tests_properties(windows_band_edit PROPERTIES TIMEOUT 30)
    add_executable(ljeq_route_dialog_test tests/windows_route_dialog_test.cpp windows/endpoint_keys.cpp windows/studio_resources.rc)
    target_compile_definitions(ljeq_route_dialog_test PRIVATE UNICODE _UNICODE NOMINMAX WINVER=0x0A00 _WIN32_WINNT=0x0A00)
    target_compile_options(ljeq_route_dialog_test PRIVATE $<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/utf-8>)
    target_link_libraries(ljeq_route_dialog_test PRIVATE ljeq_dsp ljeq_native user32 gdi32 dwmapi comctl32 shell32 ole32 uuid propsys avrt Threads::Threads)
    add_test(NAME windows_route_dialog COMMAND ljeq_route_dialog_test)
    set_tests_properties(windows_route_dialog PROPERTIES TIMEOUT 30)
    add_executable(ljeq_profile_recovery_test tests/windows_profile_recovery_test.cpp)
    target_compile_definitions(ljeq_profile_recovery_test PRIVATE UNICODE _UNICODE NOMINMAX WINVER=0x0A00 _WIN32_WINNT=0x0A00)
    target_compile_options(ljeq_profile_recovery_test PRIVATE $<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/utf-8>)
    target_link_libraries(ljeq_profile_recovery_test PRIVATE ljeq_dsp ljeq_native shell32 ole32 uuid comdlg32)
    add_test(NAME windows_profile_recovery COMMAND ljeq_profile_recovery_test)
    add_executable(ljeq_apo_link_test tests/windows_apo_link_test.cpp)
    target_compile_definitions(ljeq_apo_link_test PRIVATE UNICODE _UNICODE NOMINMAX WINVER=0x0A00 _WIN32_WINNT=0x0A00)
    target_link_libraries(ljeq_apo_link_test PRIVATE ljeq_dsp shell32 ole32 uuid advapi32 Threads::Threads)
    add_test(NAME windows_apo_link COMMAND ljeq_apo_link_test)
    set_tests_properties(windows_apo_link PROPERTIES TIMEOUT 15)
  endif()
  # The C ABI owns its engine allocation/destruction inside ljeq_native.dll.
  # Static MSVC CRT for the portable preview and its DSP DLL; validate on a clean PC.
  set_property(TARGET ljeq_editor_preview ljeq_studio_window ljeq_native PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  install(TARGETS ljeq_editor_preview ljeq_native RUNTIME DESTINATION .)
  install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/windows/PORTABLE.txt" DESTINATION .)
  set(studio_usage_policy "${CMAKE_CURRENT_SOURCE_DIR}/../docs/PERSONAL-USE.md")
  install(FILES "${studio_usage_policy}" DESTINATION . RENAME "USO-PERSONAL.md")
  set(CPACK_PACKAGE_NAME "LJ-EQ-Studio-Native")
  set(CPACK_PACKAGE_VENDOR "LJ-EQ")
  set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
  set(CPACK_PACKAGE_FILE_NAME "LJ-EQ-Studio-${PROJECT_VERSION}-x64")
  set(CPACK_GENERATOR ZIP)
  if(LJEQ_WINDOWS_INSTALLER_CANDIDATE)
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
      message(FATAL_ERROR "The Studio installer candidate requires Windows x64")
    endif()
    # Explicit opt-in for QA; never change the default ZIP publication path.
    # Only Studio files and the opt-in external-engine setup helper are installed.
    # Do not register experimental APO, remove third-party effects, or delete LocalAppData.
    set(CPACK_GENERATOR NSIS)
    # Show the notice from the same document that ships in both packages.
    # NSIS requires a UTF-8 BOM to display the Spanish text correctly.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${studio_usage_policy}")
    file(READ "${studio_usage_policy}" notice)
    string(FIND "${notice}" "\n## " notice_end)
    if(notice_end LESS 1)
      message(FATAL_ERROR "Missing personal-use notice before the first section of PERSONAL-USE.md")
    endif()
    string(SUBSTRING "${notice}" 0 ${notice_end} notice)
    string(REGEX REPLACE "^# " "" notice "${notice}")
    string(REGEX REPLACE "\\[([^]]+)\\]\\(([^)]+)\\)" "\\1 (\\2)" notice "${notice}")
    string(ASCII 239 187 191 utf8_bom)
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_BINARY_DIR}/Studio-uso-personal.txt")
    file(CONFIGURE OUTPUT "${CPACK_RESOURCE_FILE_LICENSE}" CONTENT "${utf8_bom}${notice}" @ONLY NEWLINE_STYLE CRLF)
    set(CPACK_PACKAGE_FILE_NAME "LJ-EQ-Studio-${PROJECT_VERSION}-x64-Setup-UNSIGNED")
    set(CPACK_PACKAGE_INSTALL_DIRECTORY "LJ-EQ Studio")
    set(CPACK_NSIS_INSTALL_ROOT "$PROGRAMFILES64")
    set(CPACK_NSIS_INSTALLED_ICON_NAME "ljeq_editor_preview.exe")
    set(CPACK_CREATE_DESKTOP_LINKS "ljeq_editor_preview")
    set(CPACK_NSIS_FINISH_TITLE "LJ-EQ Studio instalado")
    set(CPACK_NSIS_FINISH_TITLE_3LINES OFF)
    set(CPACK_NSIS_MUI_ICON "${CMAKE_CURRENT_SOURCE_DIR}/windows/ljeq_studio.ico")
    set(CPACK_NSIS_MUI_UNIICON "${CMAKE_CURRENT_SOURCE_DIR}/windows/ljeq_studio.ico")
    # CPack's optional uninstall runs before our checks and answers Yes in
    # silent mode. Keep the installed copy until an explicit in-place update.
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL OFF)
    set(CPACK_NSIS_MODIFY_PATH OFF)
    set(CPACK_NSIS_EXTRA_PREINSTALL_COMMANDS [=[
      FindWindow $0 "LJEQEditorPreview"
      StrCmp $0 0 ljeq_check_target
      MessageBox MB_OK|MB_ICONEXCLAMATION "Usa Archivo > Salir de LJ-EQ para cerrar Studio antes de instalar. Comprueba también el icono junto al reloj." /SD IDOK
      Goto ljeq_abort_install
      ljeq_check_target:
      ReadRegStr $0 SHCTX "Software\LJ-EQ\LJ-EQ Studio" ""
      StrCmp $0 "" ljeq_check_empty
      StrCmp $0 "$INSTDIR" 0 ljeq_unknown_target
      IfFileExists "$INSTDIR\ljeq_editor_preview.exe" 0 ljeq_unknown_target
      IfFileExists "$INSTDIR\Uninstall.exe" 0 ljeq_unknown_target
      MessageBox MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION "¿Reemplazar los archivos de Studio en $INSTDIR?$\r$\nLos perfiles se conservan en tu cuenta. Guarda antes una copia del paquete anterior y de tus perfiles." /SD IDNO IDYES ljeq_install_ready
      Goto ljeq_abort_install
      ljeq_check_empty:
      FindFirst $0 $1 "$INSTDIR\*"
      ljeq_next_entry:
      StrCmp $1 "" ljeq_empty_target
      StrCmp $1 "." ljeq_skip_entry
      StrCmp $1 ".." ljeq_skip_entry
      FindClose $0
      Goto ljeq_unknown_target
      ljeq_skip_entry:
      FindNext $0 $1
      Goto ljeq_next_entry
      ljeq_empty_target:
      FindClose $0
      Goto ljeq_install_ready
      ljeq_unknown_target:
      MessageBox MB_OK|MB_ICONEXCLAMATION "Elige una carpeta vacía para instalar Studio o usa la ubicación de la instalación registrada. Si está incompleta, revísala primero." /SD IDOK
      ljeq_abort_install:
      SetErrorLevel 2
      Abort
      ljeq_install_ready:
      ClearErrors
    ]=])
    # Remove only the startup command owned by this installation and
    # current Windows user. Preserve profiles and explicit opt-out.
    set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS [=[
      FindWindow $0 "LJEQEditorPreview"
      StrCmp $0 0 ljeq_uninstall_location
      MessageBox MB_OK|MB_ICONEXCLAMATION "Usa Archivo > Salir de LJ-EQ antes de desinstalar Studio." /SD IDOK
      SetErrorLevel 2
      Abort
      ljeq_uninstall_location:
      ReadRegStr $0 SHCTX "Software\LJ-EQ\LJ-EQ Studio" ""
      StrCmp $0 "$INSTDIR" ljeq_uninstall_ready
      MessageBox MB_OK|MB_ICONEXCLAMATION "La ubicación de Studio no coincide con el registro de instalación. Comprueba la carpeta antes de continuar." /SD IDOK
      SetErrorLevel 2
      Abort
      ljeq_uninstall_ready:
      ClearErrors
      ReadRegStr $0 HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "LJ-EQ Studio"
      IfErrors ljeq_startup_cleanup_done
      StrCmp $0 '"$INSTDIR\ljeq_editor_preview.exe" --startup-minimized' 0 ljeq_startup_cleanup_done
      DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "LJ-EQ Studio"
      IfErrors ljeq_startup_cleanup_done
      DeleteRegValue HKCU "Software\LJ-EQ\Studio" "StartupConfigured"
      ljeq_startup_cleanup_done:
    ]=])


    # Preserve the working audio route by default. Keep the helper available
    # for explicit in-app setup; only an opt-in installer offers it at install.
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/windows/install-external-apo.ps1" DESTINATION .)
    set(CPACK_VERBATIM_VARIABLES ON)
    if(LJEQ_WINDOWS_INSTALLER_OFFER_VB_CABLE)
      install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/windows/install-vb-cable.ps1" DESTINATION .)
      string(APPEND CPACK_NSIS_EXTRA_INSTALL_COMMANDS [=[
      IfSilent ljeq_cable_skip
      SetRegView 64
      ClearErrors
      ReadRegStr $0 HKLM "SYSTEM\CurrentControlSet\Services\VBAudioVACMME" "ImagePath"
      IfErrors ljeq_cable_offer
      StrCmp $0 "" ljeq_cable_offer ljeq_cable_done
      ljeq_cable_offer:
      MessageBox MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION "¿Instalar VB-CABLE para usar el motor propio de LJ-EQ? Se descargará y verificará el controlador de VB-Audio (1,3 MB). Requiere reiniciar después.$\r$\n$\r$\nVB-CABLE es donationware. Puedes apoyar al autor en www.vb-cable.com." IDNO ljeq_cable_done
      DetailPrint "Descargando y verificando VB-CABLE de VB-Audio..."
      ClearErrors
      ExecWait '"$WINDIR\Sysnative\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File "$INSTDIR\install-vb-cable.ps1"' $0
      IfErrors ljeq_cable_failed
      StrCmp $0 "0" ljeq_cable_done
      StrCmp $0 "3010" 0 ljeq_cable_failed
      MessageBox MB_OK|MB_ICONINFORMATION "VB-CABLE instalado. Reinicia Windows cuando termines. En Studio abre Audio > Ruta de audio y elige CABLE Output y tus audífonos. Pulsa Iniciar con cable y selecciona CABLE Input como salida de Windows."
      Goto ljeq_cable_done
      ljeq_cable_failed:
      MessageBox MB_OK|MB_ICONEXCLAMATION "Studio se instaló, pero no se pudo confirmar VB-CABLE. Vuelve a ejecutar el instalador con conexión o revisa Audio > Ruta de audio. Conserva tu salida actual."
      ljeq_cable_done:
      SetRegView 32
      ClearErrors
      ljeq_cable_skip:
      ]=])
    endif()
    if(LJEQ_WINDOWS_INSTALLER_OFFER_EXTERNAL_APO)
      string(APPEND CPACK_NSIS_EXTRA_INSTALL_COMMANDS [=[
      IfSilent ljeq_apo_skip
      SetRegView 64
      ClearErrors
      ReadRegStr $0 HKLM "SOFTWARE\EqualizerAPO" "InstallPath"
      IfErrors ljeq_apo_check_config
      StrCmp $0 "" ljeq_apo_check_config ljeq_apo_done
      ljeq_apo_check_config:
      ClearErrors
      ReadRegStr $0 HKLM "SOFTWARE\EqualizerAPO" "ConfigPath"
      IfErrors ljeq_apo_check_default
      StrCmp $0 "" ljeq_apo_check_default ljeq_apo_done
      ljeq_apo_check_default:
      IfFileExists "$PROGRAMFILES64\EqualizerAPO\*.*" ljeq_apo_done
      MessageBox MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION "¿Instalar también Equalizer APO 1.4.2 como respaldo opcional? Su instalador oficial (12 MB) permite elegir los dispositivos. El motor de LJ-EQ con VB-CABLE funciona sin este respaldo." IDNO ljeq_apo_done
      ClearErrors
      ExecWait '"$SYSDIR\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File "$INSTDIR\install-external-apo.ps1"' $0
      IfErrors ljeq_apo_failed
      StrCmp $0 "0" ljeq_apo_done
      ljeq_apo_failed:
      MessageBox MB_OK|MB_ICONEXCLAMATION "Studio se instaló, pero no se pudo confirmar Equalizer APO. Revisa Audio > Ruta de audio o consulta el proyecto oficial en SourceForge."
      ljeq_apo_done:
      SetRegView 32
      ljeq_apo_skip:
      ]=])
    endif()

  endif()
  set(CPACK_PACKAGE_VERSION_MAJOR ${PROJECT_VERSION_MAJOR})
  set(CPACK_PACKAGE_VERSION_MINOR ${PROJECT_VERSION_MINOR})
  set(CPACK_PACKAGE_VERSION_PATCH ${PROJECT_VERSION_PATCH})
  set(CPACK_NSIS_DISPLAY_NAME "LJ-EQ Studio")
  set(CPACK_NSIS_PACKAGE_NAME "LJ-EQ Studio")
  set(CPACK_NSIS_EXECUTABLES_DIRECTORY ".")
  set(CPACK_PACKAGE_EXECUTABLES "ljeq_editor_preview" "LJ-EQ Studio")
  include(CPack)
endif()

if(BUILD_TESTING)
  add_executable(ljeq_recovery_budget_test tests/recovery_budget_test.cpp)
  target_link_libraries(ljeq_recovery_budget_test PRIVATE ljeq_dsp)
  add_test(NAME native_recovery_budget COMMAND ljeq_recovery_budget_test)
endif()

if(BUILD_TESTING)
  add_executable(ljeq_hifi_multichannel_test tests/hifi_multichannel_test.cpp)
  target_link_libraries(ljeq_hifi_multichannel_test PRIVATE ljeq_dsp)
  add_test(NAME native_hifi_multichannel COMMAND ljeq_hifi_multichannel_test)
endif()

# Compilar todas las pruebas registradas por convención, sin crear ni empaquetar Studio.
if(BUILD_TESTING)
  get_property(ljeq_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
  list(FILTER ljeq_targets INCLUDE REGEX "^ljeq_.*_test$")
  add_custom_target(ljeq_regression_tests)
  add_dependencies(ljeq_regression_tests ${ljeq_targets})
endif()
