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

## Local development only
Run `bash Validar-macos.sh` from the repository root. GitHub Actions recipes are archived and must not be reactivated. The build creates local test binaries only, not a release DMG. The PCM adapter now supports latest-only edit delivery, L/R and M/S submissions, processed revision reporting, meter readings and quiescent advanced configuration. Regression tests include rapid edits and channel isolation.

The optional tap diagnostic is deliberately unmuted, private and opt-in. Run the command printed by the script only while playing music and grant system audio permission if prompted. It captures for five seconds, applies a test attenuation to an in-memory copy, reports block counts, and tears down its private tap and aggregate. It does not play back processed audio, store recordings, change the default device or mute the original. No recording in CTest. Unsupported PCM and permission failures are reported rather than silently changing routing. Live audible EQ still needs a validated render bridge and reliable failover before muting the source. These new SDK-specific sources have not yet been compiled on a real Mac.

## Editor and render handoff
The local SwiftUI editor now edits linked, L/R and M/S domains; switching between split domains asks for confirmation before replacing one curve. Filter type and enable state are editable. The new portable RenderBridge provides preallocated single-producer/single-consumer PCM transfer, startup priming, latched overflow/underrun and device-loss faults, and silence on invalid or stale blocks. Its synthetic regression passed locally on Linux with GCC AddressSanitizer and UndefinedBehaviorSanitizer. It is not yet connected to Core Audio playback. Use a common clock or a separately validated drift compensation strategy before routing live playback; never mute the original on the basis of this test. No GitHub Actions, release or installer.

## Capture → DSP → render pipeline
`playback_pipeline.hpp` composes the existing DirectEffect with the same-clock render bridge. It exposes a single immutable generation, preallocated capture processing, latest profile delivery and latched failure protection; synthetic tests cover L/R, mono, fast edits, underrun and device loss. The pipeline has not yet been attached to HAL callbacks or compiled on macOS. Do not mute original playback before a verified live route and rollback mechanism. Windows main is unchanged.

## Private tap pipeline diagnostic
The opt-in `--capture` diagnostic now processes real captured PCM through the same playback pipeline and immediately drains the render FIFO in memory. It checks a known -6 dB attenuation on every non-silent block, keeps the original stream unmuted and does not replay or record any samples. The synthetic suite additionally exercises all 16 filters with independent L/R gains. These changes still require a local macOS SDK build and permission-granted hardware run; the diagnostic uses one callback, not an independent output clock, and is not system-wide audible EQ.

## Automatic session recovery
The SwiftUI editor now debounces session writes, flushes on window disappearance/termination, maintains the previous validated session as a recovery copy and attempts startup recovery from a valid backup. Corrupt bounded files are archived before replacement; unreadable, oversized, symlink or unknown recovery files are preserved rather than blindly overwritten. One main editor window prevents competing autosave writers within a process. These are code changes pending a real macOS Swift build and persistence tests. System dependency installation is not required for the planned public Core Audio tap path; any future optional external driver must be explicitly approved, signed/notarized and version-pinned before installation.

## Private capture recovery
The unmuted opt-in tap diagnostic now checks progress, PCM validity, default endpoint and nominal sample rate every 100 ms. A stalled callback or changed output may rebuild the private route, at most three attempts with increasing delay, and only after successful teardown. Permission/setup errors, invalid PCM and incomplete teardown do not retry. The portable health policy has a dedicated regression target. This is not automatic physical playback recovery; no Mac SDK or hardware validation has been performed.

## Physical output callback check (opt-in, silent)
`--output-check` adds the current output-only stereo device to the private tap aggregate, uses it as clock source and requests HAL tap drift compensation. It rejects duplex, multi-stream, mismatched-rate and unsupported PCM layouts before IO starts. The single callback checks equal input/output frame counts and DSP results while writing only zero samples to the physical output buffer. The original system audio remains unmuted; no microphone, capture files, duplicate playback or default-device changes. This prepares the actual same-clock route, but neither audible EQ nor verified clock behavior is claimed until a real Mac run. Based on Apple's public Core Audio tap documentation: https://developer.apple.com/documentation/coreaudio/capturing-system-audio-with-core-audio-taps .

## Explicit audible laboratory mode
`--audible-lab` requires typed YES, completes an unmuted silent-output preflight, then opens a new private tap scoped to the same device/stream, excludes the rendering process, and requests `CATapMutedWhenTapped` only for a five-second trial. It sends verified -6 dB processed samples to the aggregate output. It refuses changed output/rate, invalid layouts and failed preflight, never auto-restarts a muted route, and attempts immediate teardown on errors. Apple documents that this mute mode suppresses original audio only during tap reads: https://developer.apple.com/documentation/coreaudio/catapmutebehavior . This remains opt-in laboratory source, not the SwiftUI production route; no real SDK, listening or crash-restore validation yet. A fault may temporarily interrupt audio; no claim of guaranteed restoration.

## SwiftUI live control lab
The editor now exposes an explicit start/stop button. A private control worker performs the silent preflight and, only on success, opens a bounded 30-second audible route. Full validated static L/R or M/S profiles are delivered via a latest-only mailbox; the UI distinguishes submitted and processed revisions. The audio callback never takes the mailbox lock. Dynamic profiles are rejected rather than silently degraded. A failure or stop tears down the route and does not automatically restart a muted tap. The output is clamped for laboratory safety, so this is not a production mastering path. The code, mailbox regression and Swift/ObjC++ linkage require compilation and physical validation; no background capture or driver install.
