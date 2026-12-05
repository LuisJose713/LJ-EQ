# LJ-EQ Professional — roadmap and release gates

0.4 Audio Engine: Java Sound PCM routing is experimental; 0.4.1 adds measured negotiated PCM format, calculated throughput, actual buffer capacity, genre presets and bounded HTTPS update checks. Next: native WASAPI (Windows) and Core Audio (macOS), explicit virtual routing, separate capture/render clocks, bounded queues, dropout counters and loopback latency measurement. No claim of bit-perfect or hardware DAC rate when the OS mixer is in the path.

0.5 DJ Professional: native ASIO where licensed and supported, USB audio console and separate master/cue routing; verify VirtualDJ integration and avoid feedback. Measure low latency and recover from unplug/replug.

0.6 Mastering: true peak (oversampled), LUFS per applicable BS.1770, RMS, advanced filters, optional dither only when reducing bit depth, matched A/B, per-device profiles and room correction. Validate against independent reference signals.

1.0 Professional: standalone Windows x64 and macOS arm64/x64 installers with bundled runtime, code signing/notarization, release checksums, clean-machine installation, audio hardware and soak tests. No stable label without these gates.

Security: no login, telemetry or remote audio upload. Preferences local. Update notifications via HTTPS, response limited to 256 KiB, no redirects or automatic execution/download. Future: signed artifacts, dependency review and checksums; security is not guaranteed by these controls alone.

Genre profiles are adjustable starting points, not genre detection, calibration or universal mastering settings. Conservative headroom is not a true peak limiter. Displayed PCM kbps = negotiated sample rate × sample bits × channels / 1000, not original streaming codec bitrate. Buffer duration is not end-to-end latency.

0.4.2: portable EQ profiles, safe loading with explicit audio stop, and five-platform CI packaging. Hardware validation remains a separate gate. Before a public event: test the full signal path at low volume, keep a physical mixer bypass/alternate playback path, rehearse device reconnection and verify amplifier/speaker limits. The app is not a speaker protection limiter.

Audio Engine development after 0.4.2: measure DSP block processing time, average processing load, worst block duration and deadline overruns for WAV and live PCM. These are not measured hardware latency or underrun counts. Eight test suites passed locally on Linux with zero hardware mixers. CI run 47476227253 failed at source checkout (remote ref not found) across all five targets; rerun requested. CI now explicitly checks HEAD equals GITHUB_SHA and disables persisted checkout credentials. Native backends and hardware gates remain open; no release promoted.

0.4.3: output RMS per stereo channel over 4096 samples, displayed with sample peak in Signal Lab. RMS is not LUFS, nor true peak. Nine local suites passed (Linux, no physical mixers). Linux local app image generated; Windows and macOS local source generators now compile the JAR before packaging with JDK 21, not yet executed on those platforms. Local packaging is the fallback while CI checkout fails; keep native engine work ahead of cosmetic changes. No stable release or physical latency claim.

0.4.4 Channel Control: stereo, mono average L/R, left duplicated, right duplicated, swap L/R. Actual PCM processing after EQ; transition crossfade over 20 ms; mode persisted in .ljeq and session; existing stereo v2 profiles remain compatible. EQ bypass does not disable channel routing. Source/device channel count unchanged. Local Linux tests: ten suites pass, 60 routing cases and 816 band cases; no physical mixers. Next: balance, phase correlation, true peak/limiting, native capture and separate DJ routes. Local packaging remains preferred if CI checkout fails. No stable release promoted.
