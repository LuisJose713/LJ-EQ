# Native engine — Stage 2F

Independent C++20 DSP module. This DSP module does not itself capture or route system audio; the Windows host and installer are separate native components. Build with a C++20 compiler and CMake 3.20+:

    cmake -S native -B native-build -DCMAKE_BUILD_TYPE=Release
    cmake --build native-build --config Release
    ctest --test-dir native-build -C Release --output-on-failure

Float interleaved mono/stereo PCM, internal double precision, 5–12 RBJ filters, preamp, bypass, 20 ms crossfade. The callback owns the engine; prepare settings off the audio thread and deliver validated snapshots at block boundaries. No allocation, locking or I/O in process. New banks are warmed with up to 40 ms of bounded input history before crossfading. Output saturation is not a limiter. Stereo routing, balance and width now match the established stereo matrix semantics for mono/stereo output. A bounded SPSC control queue transfers prepared settings to the audio callback. No cross-process IPC, independent reference verification for shelves, measured realtime deadlines, or hardware tests yet.

Verified locally: GCC 14.2 Linux, 32 configurations (4 sample rates × 8 band counts), unity, bell -6 dB, channel isolation, transition, bypass, invalid settings. Cross-platform CI added, results pending.

Next stages:
1. DSP parity, control mailbox and bounded realtime tests, then native UI integration.
2. Windows user-mode render APO integration following Microsoft WDK documentation, preserving existing effects and providing uninstall/recovery. Test shared-mode audio first. No guaranteed support for exclusive or raw streams. Only use a signed virtual endpoint if the APO route is insufficient.
3. macOS Core Audio AudioServerPlugIn virtual device, host routing, signing and notarization. Test real devices.
4. Linux PipeWire integration; separate DJ master/cue and measured latency, dropout and 8-hour soak tests before event use.

References:
- https://learn.microsoft.com/windows-hardware/drivers/audio/audio-processing-object-architecture
- https://learn.microsoft.com/windows-hardware/drivers/audio/implementing-audio-processing-objects
- https://developer.apple.com/documentation/coreaudio/creating-an-audio-server-driver-plug-in

Stage 2A verification: Linux Release and Debug AddressSanitizer/UndefinedBehaviorSanitizer both passed 2/2 CTest suites: 32 prior DSP configurations, 125 stereo configurations (9 sample pairs each), 100,000 ordered SPSC transfers with separate producer/consumer, full queue behavior, mono transition and nonfinite input. Not a ThreadSanitizer run, driver test or realtime benchmark. ControlQueue has one producer and one consumer, usable capacity seven; producer handles rejected submissions. RealtimeControl coalesces queued snapshots at block boundaries. Prepare settings at the negotiated sample rate outside the audio callback; reset only while quiescent. Next: endpoint integration and measured callback performance. Desktop remains 0.4.11.

Stage 2B: versioned C ABI v1, shared library `ljeq_native`, opaque engine handles, fixed-size validated settings, one control producer and one audio consumer. Allocation/destruction off callback, caller-owned interleaved mono/stereo float buffer, maximum 8192 frames per call, explicit queue-full status and clipping/invalid-sample status. No cross-process transport yet; Swift/C++ UI can call this API in-process. Linux GCC 14.2 Release: 3/3 CTest suites passed; nm confirmed six public C symbols. No Windows/macOS build or hardware test performed. Current CI for parent cd7ab15f failed all eight jobs at checkout (remote ref not found, git 128) before compilation; runs 47481492607 and 47481492609. Do not bypass SHA verification. Windows and macOS builds remain blocked until checkout is resolved or independently verified locally. No release/tag/version bump.

Stage 2C: fixed-capacity mono/stereo float PCM SPSC FIFO for separate capture/render callbacks. No allocations or locks in push/render; overflow drops newest frames, underrun fills silence, atomic counters expose missing/dropped frames. Linux Release 4/4 CTest suites passed, including wraparound and 200,000 ordered frames between two threads. The FIFO is not yet wired into an OS backend, does not compensate device clock drift, and does not prove dropout-free playback or physical latency. Desktop version remains 0.4.11.

Stage 2D: post-DSP per-block sample peak, RMS and normalized L/R correlation, total frames and clipped/invalid-input block count via additive C ABI v1 function `ljeq_meter_read`. Coherent bounded snapshot reads, single audio writer; no allocations in metering. Linux GCC 14.2 Release 5/5 CTest suites passed, including 50,000 meter publications and C API access; seven C symbols verified with nm. Block RMS and sample peak are not LUFS, true peak or hardware-level metering. No OS endpoint or physical tests yet. Next: Windows endpoint discovery and integration with verified platform SDK; drift compensation and hardware latency remain pending. Desktop version unchanged.

Stage 2E: bounded parser for Windows WAVEFORMATEX/WAVEFORMATEXTENSIBLE and capture-side PCM-to-float conversion for mono/stereo, 44.1–192 kHz, integer 16/24/32-bit containers and 32-bit float. Valid bits, subtype GUID, channel mask, byte rate, frame alignment and buffer sizes validated. Nonfinite float samples converted to silence. Conversion to float can round 32-bit integer PCM; no bit-perfect or physical DAC claim. Linux Release CTest 6/6 passed, including 72 extensible format combinations and malformed/truncated descriptors. Microsoft reference: https://learn.microsoft.com/en-us/windows/win32/coreaudio/device-formats. No Windows SDK or cross compiler in current Linux environment; no actual WASAPI stream yet. CI for 7ef740e1 reported failure. Next: endpoint discovery using IMMDeviceEnumerator and IAudioClient::GetMixFormat in a Windows SDK environment, then explicit capture/render and route safety. Desktop version unchanged.

Stage 2F: platform-neutral endpoint route validation based on opaque device IDs, explicit source/destination confirmations, active state, direction and matching negotiated rate/channel count. Different sample depths can be converted in a later adapter. Linux Release 7/7 CTest suites passed (12 route checks). Explicit confirmations and endpoint IDs alone cannot prove physical topology or eliminate feedback. No capture, render or driver activation. Experimental Windows endpoint probe belongs in a separate development branch until built with the SDK. User requested to leave Actions alone and continue the implementation; keep workflows unchanged. Desktop version unchanged.
