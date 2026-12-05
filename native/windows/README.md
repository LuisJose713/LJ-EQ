# Windows native endpoint diagnostic (experimental)

This development branch adds a read-only MMDevice diagnostic using IMMDeviceEnumerator, IMMDevice::GetId, IPropertyStore and IAudioClient::GetMixFormat. It does not call Initialize or Start, capture audio, install drivers, change defaults or send IDs anywhere. Device IDs are local opaque identifiers; do not publish them in logs.

**Not compiled with Windows SDK yet.** Requires MSVC and Windows SDK. From a Visual Studio developer prompt:

    cmake -S native -B native-win -A x64 -DLJEQ_WINDOWS_PROBE=ON
    cmake --build native-win --config Release
    ctest --test-dir native-win -C Release --output-on-failure
    native-win\Release\ljeq_endpoint_probe.exe

Verify real active render/capture endpoint names and IDs, supported mix rates/depths, unsupported devices, unplug/replug and empty lists. No physical stream claim. Next, implement event-driven shared capture and render with explicit distinct endpoints, format conversion, drift control, cancellation and safe fallback; do not auto-route or claim system-wide processing until validated. Keep this opt-in and do not merge before SDK compilation.

References: https://learn.microsoft.com/en-us/windows/win32/coreaudio/device-properties
https://learn.microsoft.com/en-us/windows/win32/api/mmdeviceapi/nf-mmdeviceapi-immdeviceenumerator-enumaudioendpoints
https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-getmixformat

Stage 3A portable stream bridge: bounded capture → decode → FIFO → native DSP → render encoding. Linux Release 8/8 CTest passed, including live -6 dB at 8 kHz, 24-bit integer to float, six integer output container/valid-bit combinations and silence on underrun. No resampler, clock drift compensation, dither or Windows audio execution. Engine must be created with the same rate/channel count as both formats and outlive the bridge. The bridge is tested independently of the Windows SDK.

## Stage 3B — experimental shared-mode audio trial

SDK-specific code is present but NOT compiled or run on Windows. Build explicitly with MSVC and the Windows SDK:

    cmake -S native -B native-win -A x64 -DLJEQ_WINDOWS_PROBE=ON -DLJEQ_WINDOWS_STREAM_TRIAL=ON
    cmake --build native-win --config Release
    ctest --test-dir native-win -C Release --output-on-failure
    native-win\Release\ljeq_endpoint_probe.exe

After manually installing a compatible VB-CABLE and routing the test application's sound to it, use the two endpoint IDs from the probe:

    native-win\Release\ljeq_stream_trial.exe "<capture-id>" "<physical-render-id>"

No default device changes, no driver install, no loopback, no microphone by default, no audio recording. The tool explicitly checks the direction and active status, recognizes VB-CABLE names heuristically, rejects named virtual outputs, requires typed START confirmation, checks matching rate/channel count, and initializes event-driven shared capture/render. Start with low physical volume. The trial stops after 30 seconds or Esc; -/+ changes 8 kHz cut within -12..0 dB, 0 resets that band, preamp stays -6 dB. It reports missing/dropped frames, discontinuities and DSP counters. It does not compensate independent clock drift, guarantee topology from names, support exclusive mode, provide an APO, own virtual device, or provide production safety. A disconnect/error terminates the trial rather than automatically switching devices. Restore the physical Windows output manually when done.

No Windows SDK build, actual endpoint playback, or measured latency yet. Portable bridge tests remain 8/8 on Linux. Do not merge or package this experimental target before a real SDK build and low-volume hardware validation. References: https://learn.microsoft.com/en-us/windows/win32/coreaudio/capturing-a-stream and https://learn.microsoft.com/en-us/windows/win32/coreaudio/rendering-a-stream

## Stage 3C — independent clock correction prototype

Portable single-worker adaptive resampler with 48-tap Blackman-windowed sinc, 256 fractional phases plus endpoint, bounded ±1000 ppm correction and preallocated storage. Startup/underrun priming, explicit silence and overflow/missing counters. Linux Release 9/9 CTest passed. Three synthetic 60-second 48 kHz streams at -300/0/+300 ppm: final correction -300/0/+300 ppm, steady-state queue 949–950/1024/1098–1099 frames, no dropped frames, at most one silent startup block, 1 kHz RMS level error below 0.00002 dB and right-channel isolation. Separate starvation/refill and overflow tests passed. Not wired into the WASAPI trial yet. This is not a physical clock test or measured end-to-end latency; response near Nyquist, jitter, distortion, variable packet cadence, performance deadlines and long hardware soak still require validation. Resampling is not bit-perfect and should not be applied to a single-clock APO. No Windows SDK compile, driver, release or Actions changes.

## Stage 3D — adaptive stream integration

Shared StreamBridge now offers fixed-clock SPSC mode (unchanged default) and single-worker adaptive mode. Windows trial source selects adaptive mode with an approximately 20 ms queue target (not measured latency). Local Linux Release 10/10 CTest passed. New 20-second synthetic end-to-end test: 24-bit capture, split packets, +300 ppm source clock, native EQ changed to -6 dB at 8 kHz midstream, float output; measured -6 dB, final correction 294.169 ppm, zero dropped frames and one intentionally silent initial block. Starvation/refill and stereo isolation verified. Windows adapter edits are not SDK-compiled; no physical latency or device test. No driver, new release, Actions change or claim of bit-perfect resampling. Next: explicit device loss/watchdog lifecycle, safe retry and broader spectral validation.

## Stage 3E — failure lifecycle

Portable single-worker watchdog: independent 2 s capture/render progress deadlines, cumulative missing-frame budget (half a second in the trial), immediate overflow fault and latched device-loss/clock faults. Linux Release 11/11 CTest passed; tests exercise healthy progress, both stall directions, zero-frame events, first-fault retention, missing/overflow boundaries and a fresh explicit restart. WASAPI trial source checks endpoint state every 250 ms, updates progress only after successful transfers and uses a render-first scope guard on early exits. Invalidated-device errors instruct the user to rerun the endpoint probe. No automatic default-device fallback, reconnection or driver installation. Windows code not SDK-compiled; polling is not a hard real-time deadline, and a blocked OS call cannot be interrupted by this worker. Physical unplug/replug and cleanup verification remain pending. Reference: https://learn.microsoft.com/en-us/windows/win32/coreaudio/recovering-from-an-invalid-device-error. Actions unchanged.

## Stage 3F — single-clock direct effect adapter

Portable DirectEffect encapsulates the native engine lifecycle and single-clock interleaved float processing for a future APO host. Supports in-place or separate/overlapping buffers, bounded frame counts, safe invalid input handling and silent input with filter tails preserved. No resampler or FIFO in this path. Lock/unlock and destruction must happen with audio and control threads quiescent. Linux Release 12/12 CTest passed, including direct effect lifecycle, buffer overlap, silence and filter tails, mono and invalid samples, live -6 dB at 8 kHz. This is NOT a COM APO implementation, Windows driver, installation or measured latency. Next: Windows APO interface/format/lifecycle integration, shared control transport, Windows SDK/WDK build and physical validation. No Actions or desktop version changes.

## Stage 3G — APO host format and packet adapter

Portable EffectHost negotiates matching float32 mono/stereo formats, one input and one output, rate/channel equality and bounded frame capacities. Maps valid/silent/invalid packets, snapshots aliased properties before updating output and rejects oversized/null buffers. Linux Release CTest 13/13 passed. SDK-facing ApoAdapter maps APO_CONNECTION_DESCRIPTOR, IAudioMediaType::GetAudioFormat and APO_CONNECTION_PROPERTY v1 into this tested host. Optional compile-check target: `cmake -S native -B native-win -A x64 -DLJEQ_WINDOWS_APO_ADAPTER=ON`. SDK-specific files are UNCOMPILED here. V2 properties are not supported yet. This is composition code, not a COM DLL, class factory, driver, registration, IPC or installed APO. Must verify actual SDK signatures, real-time memory/pageability requirements, COM lifecycle, OEM effects coexistence, signed deployment and HLK/hardware before activation. References: https://learn.microsoft.com/en-us/windows/win32/api/audioenginebaseapo/nf-audioenginebaseapo-iaudioprocessingobjectconfiguration-lockforprocess ; https://learn.microsoft.com/en-us/windows/win32/api/audioapotypes/ns-audioapotypes-apo_connection_property ; https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/implementing-audio-processing-objects. Actions unchanged.

## Stage 3H — local control wire protocol

Explicit little-endian versioned settings messages (256–536 bytes, 5–12 bands), CRC32 corruption check, finite/range validation, monotonic sequence per session and retry on DSP queue BUSY without consuming the sequence. Linux Release CTest 14/14 passed (2.60 s); all 8 message sizes, 3168 single-bit mutations at distinct byte offsets and 3168 truncations rejected, semantic invalid data with recomputed CRC rejected, actual DirectEffect queue backpressure and replay checks verified. CRC is not authentication: authorized Windows transport and ACLs still need implementation. Decode/accept must run on control thread, not RT callback. No COM DLL, registration, driver or Windows hardware test. Actions unchanged.

## Stage 3I — control acknowledgement contract

32-byte versioned reply bound to request sequence, distinguishes accepted/queued, busy, invalid and no-memory. Corruption/truncation and mismatched sequence rejected. Local Linux Release CTest 15/15 passed (2.76 s), including 128 byte corruption cases, 128 truncations and actual DSP queue busy/retry/replay responses. AuthorizedControl requires peer authorization from the transport before use; its name is not an authentication mechanism. A successful reply means queued, not audible. No Windows transport, COM DLL or hardware claims. Actions unchanged.

## Stage 3J — same-logon named-pipe diagnostic (SDK source only)

Opt-in `LJEQ_WINDOWS_CONTROL_PIPE_TRIAL` target. Run `ljeq_control_pipe_trial.exe server` and the printed client command from a separate console in the same Windows logon. Uses a random local name, first-instance creation, explicit logon SID DACL, remote-client rejection, client logon SID validation by impersonating after the read, fail-closed revert, client-side server PID and logon SID checks, message bounds and overlapped waits (30 s connect, 5 s per transfer; cancellation drain not hard bounded). One settings request and sequence-bound reply; processes only silent PCM. No hardware audio or system changes. Windows SDK compile and execution NOT performed. Same-logon processes are within this diagnostic trust boundary; no protection against malicious code under that identity. PID pinning is not production service authentication. APO service-account transport needs separate least-privilege ACL, trusted broker identity, per-user authorization and lifecycle; never run this trial as a privileged service. Test unauthorized logon, remote access, oversized requests, timeouts, PID mismatch and cancellation on Windows before further use. Microsoft references: https://learn.microsoft.com/windows/win32/ipc/named-pipe-security-and-access-rights ; https://learn.microsoft.com/windows/win32/ipc/impersonating-a-named-pipe-client ; https://learn.microsoft.com/windows/win32/fileio/cancelioex-func. Actions unchanged.

## Stage 3K — unregistered COM effect trial

DirectEffect transactional non-RT reset retains latest accepted settings, clears filter history, control queue and meters without changing host connection format. Linux GCC Release CTest 16/16 passed (3.00 s), including measured -6 dB after reset and filter-tail clearing. Optional `LJEQ_WINDOWS_APO_COM_TRIAL` target implements IAudioProcessingObject, IAudioProcessingObjectRT and IAudioProcessingObjectConfiguration with class factory and unload accounting; a local DLL-loading smoke test checks initialization, interfaces and release. SDK-specific source NOT compiled or executed here. No registry exports, INF, IAudioSystemEffects, V2 packet support, privileged IPC or system activation. No Windows audio route is installed. Windows build: `cmake -S native -B native-win -A x64 -DLJEQ_WINDOWS_APO_COM_TRIAL=ON`; build Release and run CTest. Then add a real SDK descriptor/packet test using generated PCM before any device integration; review real-time memory constraints and OEM effects. Microsoft's interface docs: https://learn.microsoft.com/windows/win32/api/audioenginebaseapo/nn-audioenginebaseapo-iaudioprocessingobject and https://learn.microsoft.com/windows-hardware/drivers/audio/implementing-audio-processing-objects. Actions unchanged.

## Stage 3L — PCM smoke and processing budget

Added unexecuted Windows SDK smoke test using a minimal test IAudioMediaType, real SDK v1 descriptors/properties, explicit local DLL loading, matched/mismatched formats, unity PCM, silence, oversized input, reset and unlock. No Windows compile/run, registry, audio devices, or V2 support. Negotiation clears output pointer on rejection. Portable Release CTest 17/17 passed (2.97 s). Added informational timing test: 12 active bands, stereo, frequent setting transitions, four sample rates and three block sizes, 500 timed blocks per configuration. A separate local Linux benchmark observed 3/500 deadline misses at 192 kHz/64 frames (333.333 us block budget, p99 326.071 us, max 441.33 us); other 11 configurations recorded zero misses in that run. Functional assertions passed; timing is not a real-time acceptance gate. Do not claim glitch-free 192 kHz/64 or production readiness. Investigate bounded filter-bank warmup cost before deployment. Microsoft SDK references: https://learn.microsoft.com/windows/win32/api/audiomediatype/nn-audiomediatype-iaudiomediatype and https://learn.microsoft.com/windows/win32/api/audioapotypes/ns-audioapotypes-apo_connection_property. Actions unchanged.

## Stage 3M — incremental filter warmup

Replaced bulk 40 ms history replay on a single callback with at most four historical frames per live frame. The backlog catches up while the old filter bank remains audible; then the existing 20 ms crossfade starts. Full history adds at most about 13.4 ms before crossfade, not audio path latency. Identical coefficients reuse existing filter states (no history replay). History ring wrap uses bounded increments. Linux Release CTest 18/18 passed (3.01 s). New test validates reference crossfade and exact block partition invariance with wrapped history at 44.1/48/96/192 kHz. Two additional timing runs each measured 6000 blocks (12 configurations × 500) with zero misses. At 192 kHz/64, p99 was 12.985 and 65.959 us, max 29.809 and 185.457 us, against 333.333 us budget. Previous stage had p99 326.071 us and 3 misses in a separate run. Different scheduling/load means these are observations, not a controlled speedup or hard real-time guarantee. Further Windows hardware and stress/soak tests required. No SDK build, deployment, tag or Actions change.

## Stage 3N — optional linked sample-peak safety limiter

Added zero-lookahead linked limiter before hard saturation, optional additive C ABI `ljeq_configure_limiter`, disabled by default. Configure only while audio/control are quiescent. Ceiling -12..0 dBFS, release 10..1000 ms; immediate attack and exponential release. Linux Release CTest 19/19 passed (2.94 s). Four sample rates verified with +12 dB EQ and -1 dBFS ceiling, stereo ratio preserved, no post-limiter clipping, release curve, disabled clipping path and invalid parameters. Eight exported C symbols including new function. Not true peak, not lookahead, no guarantee against intersample peaks or distortion; clip counter is post-limiter, not gain reduction. Configuration is not yet exposed in DirectEffect/IPC/GUI, and reset recreates default disabled limiter. Next: persistent host configuration, gain reduction meters and true-peak/quality testing. No Windows SDK run, Actions or release changes.

## Stage 3O — limiter telemetry and reset preservation

Additive C ABI meter v2 provides coherent post-DSP audio metrics and minimum/end-of-block limiter linear gain, with the previous v1 API/layout unchanged. Initial and disabled gain is 1; UI can convert to positive reduction dB outside the audio callback. DirectEffect/EffectHost forward quiescent limiter configuration and meter reads; transactional reset preserves the accepted limiter configuration but clears history and meter state. Unlock starts a fresh instance with default-disabled limiter. Linux Release CTest 20/20 passed (3.09 s), including -6 dB ceiling, stereo gain, release, v1 compatibility, reset and concurrent coherent snapshots. Nine C exports confirmed with nm. No runtime IPC/GUI wiring or Windows SDK/hardware validation yet; not True Peak. Actions unchanged.
