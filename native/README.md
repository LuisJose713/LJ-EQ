# Native engine — Stage 1

Independent C++20 DSP module. Does not replace Java yet, and does not capture or route system audio. No driver or installer is included. Build with a C++20 compiler and CMake 3.20+:

    cmake -S native -B native-build -DCMAKE_BUILD_TYPE=Release
    cmake --build native-build --config Release
    ctest --test-dir native-build -C Release --output-on-failure

Float interleaved mono/stereo PCM, internal double precision, 5–12 RBJ filters, preamp, bypass, 20 ms crossfade. The callback owns the engine; prepare settings off the audio thread and deliver validated snapshots at block boundaries. No allocation, locking or I/O in process. Transition currently starts a new filter bank from zero state. Output saturation is not a limiter. No ABI, IPC, stereo width/balance parity, warmup, independent reference verification for shelves, or hardware tests yet.

Verified locally: GCC 14.2 Linux, 32 configurations (4 sample rates × 8 band counts), unity, bell -6 dB, channel isolation, transition, bypass, invalid settings. Cross-platform CI added, results pending.

Next stages:
1. DSP parity, control mailbox and bounded realtime tests, then Java/native UI bridge.
2. Windows user-mode render APO integration following Microsoft WDK documentation, preserving existing effects and providing uninstall/recovery. Test shared-mode audio first. No guaranteed support for exclusive or raw streams. Only use a signed virtual endpoint if the APO route is insufficient.
3. macOS Core Audio AudioServerPlugIn virtual device, host routing, signing and notarization. Test real devices.
4. Linux PipeWire integration; separate DJ master/cue and measured latency, dropout and 8-hour soak tests before event use.

References:
- https://learn.microsoft.com/windows-hardware/drivers/audio/audio-processing-object-architecture
- https://learn.microsoft.com/windows-hardware/drivers/audio/implementing-audio-processing-objects
- https://developer.apple.com/documentation/coreaudio/creating-an-audio-server-driver-plug-in
