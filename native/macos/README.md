# macOS native — phase 1 (2026-12-06)
Branch development/macos-native; Windows main remains untouched. Initial scope: Core Audio Float32 buffer adapter, shared C++ 16-band DSP, synthetic PCM tests at 44.1/48/96 kHz. No capture, playback, driver installation, default-device mutation or physical audio claim.

## Route decision
Prefer public Core Audio process taps (macOS 14.2+) with private aggregate device, explicit system audio recording consent (NSAudioCaptureUsageDescription), exclude own playback process, initially unmuted diagnostics. A tap captures rather than inserts an effect; only enable original-output muting after validated processed playback and reliable rollback. Test device changes, clock drift, exclusive/protected content, permission denial and crash recovery. AU effects are host-specific, not automatic system-wide inserts. HAL virtual device is a separate fallback requiring explicit installation approval. No SIP/Gatekeeper changes.

Apple references:
- https://developer.apple.com/documentation/CoreAudio/capturing-system-audio-with-core-audio-taps
- https://developer.apple.com/documentation/bundleresources/information-property-list/nsaudiocaptureusagedescription
- https://developer.apple.com/documentation/CoreAudio/creating-an-audio-server-driver-plug-in
- https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution

Apple Silicon arm64 first; Intel later if needed. Distribution requires Developer ID signing, hardened runtime and notarization. No credentials assumed. Next: read-only HAL endpoint probe, tap lifecycle, output bridge and native UI. Physical testing on a real Mac is mandatory before claiming system-wide audio.

Build on macOS: cmake -S native -B build-mac -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=14.2 -DLJEQ_MACOS_PCM_TRIAL=ON; cmake --build build-mac --config Release; ctest --test-dir build-mac -C Release --output-on-failure.
