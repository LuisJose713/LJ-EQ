# LJ-EQ Professional — roadmap and release gates

0.4 Audio Engine: Java Sound PCM routing is experimental; 0.4.1 adds measured negotiated PCM format, calculated throughput, actual buffer capacity, genre presets and bounded HTTPS update checks. Next: native WASAPI (Windows) and Core Audio (macOS), explicit virtual routing, separate capture/render clocks, bounded queues, dropout counters and loopback latency measurement. No claim of bit-perfect or hardware DAC rate when the OS mixer is in the path.

0.5 DJ Professional: native ASIO where licensed and supported, USB audio console and separate master/cue routing; verify VirtualDJ integration and avoid feedback. Measure low latency and recover from unplug/replug.

0.6 Mastering: true peak (oversampled), LUFS per applicable BS.1770, RMS, advanced filters, optional dither only when reducing bit depth, matched A/B, per-device profiles and room correction. Validate against independent reference signals.

1.0 Professional: standalone Windows x64 and macOS arm64/x64 installers with bundled runtime, code signing/notarization, release checksums, clean-machine installation, audio hardware and soak tests. No stable label without these gates.

Security: no login, telemetry or remote audio upload. Preferences local. Update notifications via HTTPS, response limited to 256 KiB, no redirects or automatic execution/download. Future: signed artifacts, dependency review and checksums; security is not guaranteed by these controls alone.

Genre profiles are adjustable starting points, not genre detection, calibration or universal mastering settings. Conservative headroom is not a true peak limiter. Displayed PCM kbps = negotiated sample rate × sample bits × channels / 1000, not original streaming codec bitrate. Buffer duration is not end-to-end latency.

0.4.2: portable EQ profiles, safe loading with explicit audio stop, and five-platform CI packaging. Hardware validation remains a separate gate. Before a public event: test the full signal path at low volume, keep a physical mixer bypass/alternate playback path, rehearse device reconnection and verify amplifier/speaker limits. The app is not a speaker protection limiter.

0.4.4 Channel Control: stereo, mono average L/R, left duplicated, right duplicated, swap L/R. Actual PCM processing after EQ; transition crossfade over 20 ms; mode persisted in .ljeq and session; existing stereo v2 profiles remain compatible. EQ bypass does not disable channel routing. Source/device channel count unchanged. Local Linux tests: ten suites pass, 60 routing cases and 816 band cases; no physical mixers. Next: balance, phase correlation, true peak/limiting, native capture and separate DJ routes. Local packaging remains preferred if CI checkout fails. No stable release promoted.

0.4.5: balance -100..100, width 0..150% (peak-bounded matrix, attenuation above 100%), output L/R normalized correlation over 4096 samples. Persist controls in v4 profiles; prior v2/v3 profiles remain compatible. Physical mono output ignores balance/width. Stereo controls remain active with EQ bypass. Eleven local Linux suites passed, including 150 matrix configurations, 816 band cases and 60 channel routing cases; hardware mixers: 0. Native capture and hardware validation remain pending.

0.4.6 UI Professional Shell: dark palette across Swing dialogs, custom notice and window icons, decorated window chrome on Windows/Linux, native macOS window chrome retained. Specific diagnostics for malformed release tags and missing releases. Version format vX.Y.Z must match Updates.VERSION. Eleven local suites passed on Linux and a virtual-display smoke check verified dark dialog palette, icons and root-pane decorations. Windows/macOS visual verification and native audio backends remain pending. Local packaging remains available.

0.4.7 update reliability: HEAD of official GitHub latest release URL, strict same-repository HTTPS tag validation without following redirects, bounded API fallback on HTTP 200/405, persisted cooldown for API 403/429, single in-flight check and 30s per-session throttle, browser alternative; no token or automatic downloads. Java compilation and ReleaseLookupTest/SignalProfileTest passed locally. Live network path on user's Windows still requires testing. No audio hardware claims.

0.4.8 desktop navigation: shared menu and quick-access toolbar, profile save/load, unified channel controls, signal diagnostics, stop button, Cmd/Ctrl shortcuts, macOS native file dialog and screen menu/dark appearance preferences. Thirteen local Linux suites passed (no physical mixers), including 816 band cases. Actual macOS appearance and hardware still require platform verification. No native audio backend or automatic installation added. Tag source previews separately from stable hardware-qualified releases.

0.4.9 Production Foundation: no automatic demo playback/load, test WAV excluded from packaged app, clean source required and regression gate in local builders; debounced serialized profile autosave with final queued flush and error indication. See docs/PRODUCTION.md. Fourteen Linux test suites and Linux app-image build passed; no physical mixers, Windows/macOS builds and native routing remain unverified.

0.4.10: six equipment profiles across 5–12 bands, real PCM attenuation and snapshot tests; explicit virtual-cable setup guide, recognized device filtering and format support checks. Full Java source compilation and EquipmentProfileTest (48 combinations) passed in Linux. Native system-wide capture and actual cable/device playback on Windows/macOS remain unverified. Local package generation needs platform verification.

0.4.11 Global Audio: direct toolbar entry, explicit physical endpoint choice, reject recognized virtual outputs and common default aliases, enumerate common PCM formats, distinguish opening/active live route, and stop confirmation. Compilation plus GlobalAudioFormatsTest, NavigationTest and EquipmentProfileTest passed locally on Linux. This is not a native virtual driver or verified Windows/macOS system-wide playback. Native Windows render APO or independently signed virtual endpoint, and macOS Core Audio virtual device/tap routing, are separate platform work; no loopback-and-replay to the same endpoint. No automatic elevation, driver install or changes to OS defaults. Exclusive-mode apps can bypass system routing.

Native migration stage 1 (desktop version remains 0.4.11): independent C++20 DSP module and CMake test suite under native/, 32 configurations verified on Linux; separate Windows/macOS/Linux CI. No driver, installer, or runtime integration yet. See native/README.md. Keep Java working until native parity and platform acceptance gates pass.

Native product sequencing: Windows first, then Swift/SwiftUI macOS sharing C++ DSP. Mandatory baseline parity and release gates: [NATIVE-PARITY.md](NATIVE-PARITY.md). No desktop version bump for documentation-only change.

Native stage 2A: stereo/mono L/R swap, balance and peak-bounded width, 40 ms filter history warmup, bounded lock-free SPSC settings transfer and input sanitization. Linux Release and ASan/UBSan Debug 2/2 tests passed (32 DSP configurations, 125 stereo configurations and 100,000 ordered transfers). Windows/macOS CI pending, no ABI/driver/hardware validation. No desktop version/tag change. Follow NATIVE-PARITY.md.

Native stage 2B: C ABI v1 and shared library with bounded float PCM processing, validated configuration and explicit backpressure. Linux GCC 14.2 Release CTest 3/3 passed. CI for cd7ab15f: 3 native and 5 packaging jobs failed at checkout (remote ref not found; git 128), no compile stage reached. Windows/macOS integration, driver, signing and hardware remain unverified. Desktop version unchanged.

Native stage 2C: bounded PCM FIFO with silence on underrun, dropped/missing frame counters, 200,000 ordered threaded frames verified, 4/4 Linux Release CTest suites pass. No OS endpoint connection or clock drift compensation yet. CI at c548f3ad still failed. No desktop version change.

Native stage 2D: post-DSP peak/RMS/correlation and frame/clip-block counters available through C ABI, coherent bounded snapshots, 50,000 publication stress test, 5/5 Linux CTest suites. No true peak/LUFS claims. Native Windows audio backend and signed driver still pending; CI checkout unresolved. No desktop version change.

Native stage 2E: validated Windows PCM format descriptors and capture conversion, 72 configurations plus malformed descriptor tests, 6/6 Linux Release CTest suites passed. No Windows SDK/compiler or physical endpoint available locally; CI still failing. Windows endpoint discovery and render/capture integration pending. No version/tag change.

Native stage 2F: explicit endpoint route policy with 12 portable tests and 7/7 Linux CTest suites. Windows SDK-specific endpoint diagnostic work isolated on development branch; no hardware verification, no driver, no global capture claim. Per user instruction, do not spend this iteration repairing Actions. No desktop tag change.

Development/windows-audio stage 3A: portable capture/render bridge integrates the PCM converters, FIFO, native DSP and output encoder. 8/8 Linux Release CTest suites passed; verified -6 dB at 8 kHz during stream and six integer output formats. Windows SDK build and physical playback pending. No desktop tag change or Actions modification.

Development/windows-audio stage 3B: source for opt-in WASAPI shared-mode capture/render trial with native DSP, explicit confirmed VB-CABLE input and selected physical output, bounded 30-second duration, live 8 kHz cut, endpoint/error checks and PCM counters. SDK-specific code not compiled or run; no native driver, drift correction, or physical validation. Keep development branch isolated. Portable tests previously 8/8 Linux. Next: actual MSVC/Windows SDK compile, endpoint and low-volume test, then clock drift, safe long-running service and native APO/device integration. No desktop version/tag change.

Development/windows-audio stage 3C: prototype independent-clock adaptive resampler (48 taps, 256 phases, bounded ±1000 ppm), tested separately: Linux Release 9/9 CTest, 3 x 60 seconds synthetic -300/0/+300 ppm, stable final occupancy, no dropped frames, startup silence, starvation/refill and stereo isolation. Not yet connected to Windows stream; full spectral, jitter and hardware verification pending. Next: validate quality/cadence and integrate opt-in into the separate-endpoint route, not single-clock APO. No desktop version/tag or workflow changes.

Development/windows-audio stage 3D: integrated adaptive clock correction into tested PCM/DSP bridge; 10/10 Linux Release CTest, 20-second synthetic +300 ppm stream with live -6 dB at 8 kHz, final correction 294.169 ppm and zero drops, silence/refill verified. Windows trial source selects adaptive mode, not SDK-compiled. Next: device-loss lifecycle/watchdog and validated recovery, then driver integration. No desktop tag or Actions changes.

Development/windows-audio stage 3E: stream watchdog, separate capture/render stall detection, latched faults and manual restart policy; 11/11 Linux Release CTest suites pass. Experimental Windows trial source adds endpoint-state polling and scope-bound render-first stop on failures. No SDK compile or physical disconnect/reconnect validation. Next: host lifecycle improvements and native APO/virtual endpoint architecture, then limiters and platform verification. No desktop tag or Actions changes.

Development/windows-audio stage 3F: direct single-clock float effect adapter for future APO host, in-place/out-of-place processing, silent input and filter tails, bounded frames and explicit lifecycle. Linux Release 12/12 CTest passed including -6 dB at 8 kHz. No APO COM DLL, registration, Windows SDK build or physical validation yet. No Actions or desktop version changes.

Development/windows-audio stage 3G: portable APO host negotiation/packet contract with 13/13 Linux Release CTest; SDK-facing descriptor/property adapter and opt-in compile-check target written, not compiled on Windows. No COM class, class factory, registration, driver or activation. Next: real Windows SDK compile, COM lifecycle and authenticated local parameter transport; verify V2 and real-time requirements before deployment. Actions unchanged.

Development/windows-audio stage 3H: bounded versioned local settings protocol, corruption/range/replay validation and real DSP queue backpressure; Linux Release 14/14 CTest passed. Transport authentication/ACL, COM APO implementation, Windows build and physical validation pending. CRC does not authenticate. No Actions or desktop version changes.

Development/windows-audio stage 3I: versioned control acknowledgements bound to sequence; actual DSP queue backpressure tested; Linux Release 15/15 CTest passed. Peer authentication and Windows IPC transport remain separate, as do COM APO and Windows validation. No Actions/version changes.
