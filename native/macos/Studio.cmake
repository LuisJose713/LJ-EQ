option(LJEQ_MACOS_PCM_TRIAL "Build macOS Core Audio PCM laboratory" OFF)
if(LJEQ_MACOS_PCM_TRIAL)
  if(NOT APPLE)
    message(FATAL_ERROR "Core Audio trial requires macOS")
  endif()
  add_executable(ljeq_macos_output_probe macos/output_probe.cpp)
  target_compile_features(ljeq_macos_output_probe PRIVATE cxx_std_20)
  target_link_libraries(ljeq_macos_output_probe PRIVATE "-framework CoreAudio" "-framework CoreFoundation")
  if(BUILD_TESTING)
    add_test(NAME macos_output_probe COMMAND ljeq_macos_output_probe)
    add_executable(ljeq_macos_pcm_test macos/pcm_test.cpp)
    target_link_libraries(ljeq_macos_pcm_test PRIVATE ljeq_dsp ljeq_native "-framework CoreAudio")
    add_test(NAME macos_pcm_adapter COMMAND ljeq_macos_pcm_test)
    add_executable(ljeq_macos_hifi_hal_render_test macos/hifi_hal_render_test.cpp)
    target_link_libraries(ljeq_macos_hifi_hal_render_test PRIVATE ljeq_dsp "-framework CoreAudio")
    add_test(NAME macos_hifi_hal_render COMMAND ljeq_macos_hifi_hal_render_test)
  endif()
endif()

# Explicit local laboratory target; never launched by CTest.
option(LJEQ_MACOS_TAP_TRIAL "Build private unmuted Core Audio tap diagnostic" OFF)
if(LJEQ_MACOS_TAP_TRIAL)
  if(NOT APPLE)
    message(FATAL_ERROR "Core Audio tap requires macOS")
  endif()
  enable_language(OBJCXX)
  add_executable(ljeq_macos_tap_probe MACOSX_BUNDLE macos/tap_probe.mm)
  set_target_properties(ljeq_macos_tap_probe PROPERTIES
    OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/macos/TapProbeInfo.plist.in")
  target_compile_options(ljeq_macos_tap_probe PRIVATE -fobjc-arc)
  target_link_libraries(ljeq_macos_tap_probe PRIVATE ljeq_dsp ljeq_native "-framework CoreAudio" "-framework Foundation")
endif()

# Portable native editor bridge; testable without Apple SDK or hardware.
add_library(ljeq_studio_bridge STATIC macos/studio_bridge.cpp)
target_link_libraries(ljeq_studio_bridge PUBLIC ljeq_dsp ljeq_native)
target_include_directories(ljeq_studio_bridge PUBLIC macos)
if(BUILD_TESTING)
  add_executable(ljeq_studio_bridge_test macos/studio_bridge_test.cpp)
  target_link_libraries(ljeq_studio_bridge_test PRIVATE ljeq_studio_bridge)
  add_test(NAME native_studio_bridge COMMAND ljeq_studio_bridge_test)
endif()

option(LJEQ_MACOS_STUDIO "Build local native SwiftUI editor" OFF)
if(LJEQ_MACOS_STUDIO)
  if(NOT APPLE)
    message(FATAL_ERROR "SwiftUI Studio requires macOS")
  endif()
  find_program(LJEQ_SWIFTC swiftc REQUIRED)
  set(studio_icon "${CMAKE_CURRENT_BINARY_DIR}/Studio.icns")
  set(logo "${CMAKE_CURRENT_SOURCE_DIR}/windows/ljeq_studio.ico")
  add_custom_command(OUTPUT "${studio_icon}"
    COMMAND /bin/bash "${CMAKE_CURRENT_SOURCE_DIR}/macos/generate_icon.sh" "${logo}" "${studio_icon}"
    DEPENDS "${logo}" "${CMAKE_CURRENT_SOURCE_DIR}/macos/generate_icon.sh"
    VERBATIM)
  add_custom_target(ljeq_studio_icon DEPENDS "${studio_icon}")
  enable_language(OBJCXX)
  add_library(ljeq_studio_route STATIC macos/tap_probe.mm)
  set_target_properties(ljeq_studio_route PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
  target_compile_definitions(ljeq_studio_route PRIVATE LJEQ_STUDIO_ROUTE=1)
  target_compile_options(ljeq_studio_route PRIVATE -fobjc-arc)
  target_link_libraries(ljeq_studio_route PRIVATE ljeq_dsp ljeq_native "-framework CoreAudio" "-framework Foundation")
  # Compile the editor through the system Swift compiler. The C header
  # supplies the stable bridge without exposing C++ internals to Swift.
  set_target_properties(ljeq_native PROPERTIES MACOSX_RPATH YES INSTALL_NAME_DIR "@rpath" BUILD_WITH_INSTALL_NAME_DIR YES)
  set(LJEQ_STUDIO_APP "${CMAKE_CURRENT_BINARY_DIR}/LJ-EQ Studio.app")
  configure_file(macos/StudioInfo.plist "${CMAKE_CURRENT_BINARY_DIR}/StudioInfo.plist" @ONLY)
  if(CMAKE_GENERATOR STREQUAL "Xcode")
    # A real application target, not a shell-only aggregate scheme.
    enable_language(Swift)
    set_source_files_properties("${studio_icon}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    add_executable(LJEQStudio MACOSX_BUNDLE
      macos/StudioApp.swift macos/StudioUpdates.swift macos/MacRelease.swift "${studio_icon}")
    add_dependencies(LJEQStudio ljeq_studio_icon)
    target_link_libraries(LJEQStudio PRIVATE ljeq_studio_bridge ljeq_studio_route ljeq_native
      "-framework CoreAudio" "-framework Foundation" "-framework ServiceManagement" "-framework Carbon" "-framework CryptoKit" "-lc++")
    set_target_properties(LJEQStudio PROPERTIES
      OUTPUT_NAME LJEQStudio
      MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/StudioInfo.plist"
      XCODE_GENERATE_SCHEME TRUE
      XCODE_ATTRIBUTE_SWIFT_VERSION "5.0"
      XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "com.ljeq.studio"
      XCODE_ATTRIBUTE_SWIFT_OBJC_BRIDGING_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/macos/studio_bridge.h"
      XCODE_ATTRIBUTE_OTHER_SWIFT_FLAGS "$(inherited) -parse-as-library"
      XCODE_ATTRIBUTE_GENERATE_INFOPLIST_FILE NO
      XCODE_ATTRIBUTE_CODE_SIGN_STYLE Manual
      XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "-"
      XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "$(inherited) @executable_path/../Frameworks"
      BUILD_WITH_INSTALL_RPATH TRUE
      INSTALL_RPATH "@executable_path/../Frameworks"
      XCODE_EMBED_FRAMEWORKS ljeq_native
      XCODE_EMBED_FRAMEWORKS_CODE_SIGN_ON_COPY TRUE)
  else()
  set(studio_swift_sources
    "${CMAKE_CURRENT_SOURCE_DIR}/macos/StudioApp.swift"
    "${CMAKE_CURRENT_SOURCE_DIR}/macos/StudioUpdates.swift"
    "${CMAKE_CURRENT_SOURCE_DIR}/macos/MacRelease.swift")
  set(studio_swift_flags -swift-version 5 -parse-as-library -target arm64-apple-macos14.2
    -import-objc-header "${CMAKE_CURRENT_SOURCE_DIR}/macos/studio_bridge.h"
    ${studio_swift_sources} "$<TARGET_FILE:ljeq_studio_bridge>" "$<TARGET_FILE:ljeq_studio_route>"
    -framework CoreAudio -framework Foundation -framework ServiceManagement -framework Carbon
    -L "$<TARGET_FILE_DIR:ljeq_native>" -lljeq_native -lc++)
  if(BUILD_TESTING)
    set(model_test "${CMAKE_CURRENT_BINARY_DIR}/ljeq_macos_editor_test")
    add_custom_command(OUTPUT "${model_test}"
      COMMAND "${LJEQ_SWIFTC}" ${studio_swift_flags} -D LJEQ_MODEL_TEST
        "${CMAKE_CURRENT_SOURCE_DIR}/macos/StudioModelTest.swift"
        -Xlinker -rpath -Xlinker @executable_path -o "${model_test}"
      DEPENDS ljeq_studio_bridge ljeq_studio_route ljeq_native ${studio_swift_sources}
        macos/StudioModelTest.swift macos/studio_bridge.h macos/studio_route.h
      VERBATIM)
    add_custom_target(ljeq_macos_editor_checks ALL DEPENDS "${model_test}")
    add_test(NAME macos_swift_editor COMMAND "${model_test}")
  endif()
  add_custom_target(ljeq_macos_studio ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "${LJEQ_STUDIO_APP}/Contents/Resources"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${studio_icon}" "${LJEQ_STUDIO_APP}/Contents/Resources/Studio.icns"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${LJEQ_STUDIO_APP}/Contents/MacOS"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${LJEQ_STUDIO_APP}/Contents/Frameworks"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:ljeq_native>" "${LJEQ_STUDIO_APP}/Contents/Frameworks/$<TARGET_FILE_NAME:ljeq_native>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_BINARY_DIR}/StudioInfo.plist" "${LJEQ_STUDIO_APP}/Contents/Info.plist"
    COMMAND "${LJEQ_SWIFTC}" ${studio_swift_flags} -O
      -Xlinker -rpath -Xlinker @executable_path/../Frameworks
      -o "${LJEQ_STUDIO_APP}/Contents/MacOS/LJEQStudio"
    DEPENDS ljeq_studio_bridge ljeq_studio_route ljeq_native ljeq_studio_icon
    VERBATIM)
  endif()
endif()

# Same-clock PCM render handoff regression; portable, no hardware or capture.
if(BUILD_TESTING)
  add_executable(ljeq_macos_render_bridge_test macos/render_bridge_test.cpp)
  target_link_libraries(ljeq_macos_render_bridge_test PRIVATE ljeq_dsp)
  add_test(NAME native_macos_render_bridge COMMAND ljeq_macos_render_bridge_test)
  add_executable(ljeq_macos_playback_pipeline_test macos/playback_pipeline_test.cpp)
  target_link_libraries(ljeq_macos_playback_pipeline_test PRIVATE ljeq_dsp ljeq_native)
  add_test(NAME native_macos_playback_pipeline COMMAND ljeq_macos_playback_pipeline_test)
  add_executable(ljeq_macos_tap_health_test macos/tap_health_test.cpp)
  target_compile_features(ljeq_macos_tap_health_test PRIVATE cxx_std_20)
  add_test(NAME native_macos_tap_health COMMAND ljeq_macos_tap_health_test)
  add_executable(ljeq_macos_continuous_recovery_test macos/continuous_recovery_test.cpp)
  target_compile_features(ljeq_macos_continuous_recovery_test PRIVATE cxx_std_20)
  add_test(NAME native_macos_continuous_recovery COMMAND ljeq_macos_continuous_recovery_test)
  add_executable(ljeq_macos_output_identity_test macos/output_identity_test.cpp)
  target_compile_features(ljeq_macos_output_identity_test PRIVATE cxx_std_20)
  add_test(NAME native_macos_output_identity COMMAND ljeq_macos_output_identity_test)
  add_executable(ljeq_macos_stereo_layout_test macos/stereo_layout_test.cpp)
  target_compile_features(ljeq_macos_stereo_layout_test PRIVATE cxx_std_20)
  add_test(NAME native_macos_stereo_layout COMMAND ljeq_macos_stereo_layout_test)
  add_executable(ljeq_macos_hifi_render_test macos/hifi_render_adapter_test.cpp)
  target_link_libraries(ljeq_macos_hifi_render_test PRIVATE ljeq_dsp)
  add_test(NAME native_macos_hifi_render COMMAND ljeq_macos_hifi_render_test)
  add_executable(ljeq_macos_channel_tone_test macos/channel_tone_test.cpp)
  target_compile_features(ljeq_macos_channel_tone_test PRIVATE cxx_std_20)
  add_test(NAME native_macos_channel_tone COMMAND ljeq_macos_channel_tone_test)
  add_executable(ljeq_macos_device_stereo_source_test macos/device_stereo_source_test.cpp)
  target_compile_features(ljeq_macos_device_stereo_source_test PRIVATE cxx_std_20)
  add_test(NAME native_macos_device_stereo_source COMMAND ljeq_macos_device_stereo_source_test)
  add_executable(ljeq_macos_live_profile_test macos/live_profile_mailbox_test.cpp)
  target_link_libraries(ljeq_macos_live_profile_test PRIVATE ljeq_dsp ljeq_native Threads::Threads)
  add_test(NAME native_macos_live_profile COMMAND ljeq_macos_live_profile_test)
  add_executable(ljeq_macos_output_guard_test macos/output_guard_test.cpp)
  target_compile_features(ljeq_macos_output_guard_test PRIVATE cxx_std_20)
  add_test(NAME native_macos_output_guard COMMAND ljeq_macos_output_guard_test)
  add_executable(ljeq_macos_display_spectrum_test macos/display_spectrum_test.cpp)
  target_link_libraries(ljeq_macos_display_spectrum_test PRIVATE ljeq_dsp)
  add_test(NAME native_macos_display_spectrum COMMAND ljeq_macos_display_spectrum_test)
  add_executable(ljeq_macos_output_metrics_test macos/output_metrics_test.cpp)
  target_link_libraries(ljeq_macos_output_metrics_test PRIVATE ljeq_dsp)
  add_test(NAME native_macos_output_metrics COMMAND ljeq_macos_output_metrics_test)
endif()
