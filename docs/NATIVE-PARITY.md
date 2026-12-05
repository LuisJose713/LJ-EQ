# Native product requirements and parity gates

Decision: Windows first (C++20 DSP, Windows native audio, Qt/C++ UI candidate subject to license review). After Windows native integration and parity acceptance, macOS Swift/SwiftUI application, sharing the exact C++ DSP through a narrow versioned C ABI or a verified Swift C++ bridge. Core Audio integration and virtual device may require C/C++/Objective-C++ rather than pure Swift. Target Apple Silicon and Intel where supported. Linux remains on the roadmap. Java source and build instructions are preserved on archive/java-0.4.11, not main. The existing native audio fallback and user profiles remain intact. No forced migration or lost settings.

## Existing 0.4.11 feature baseline — all required in both native editions

| Feature | Acceptance requirement |
|---|---|
| Parametric equalizer | 5 through 12 selectable bands; low/high shelves, bell, frequency, gain, Q/slope, enable, bypass; interactive frequency curve and numeric editing |
| DSP | double precision, real PCM processing, preamp/headroom, safe curve transitions; compare against Java and independent vectors |
| Stereo | mono L+R, L-only/R-only, swap, balance, width, independent channels |
| Profiles | musical and equipment presets, custom named .ljeq import/export; read existing schemas v1–v4 as applicable, lossless migration and roundtrip; automatic local persistence and recovery |
| Signal | peak, RMS, FFT, phase correlation, clipping, actual negotiated PCM rate, depth, channel count and calculated kbps; buffer/processing diagnostics |
| Sources | local PCM WAV 16/24-bit and live input, physical DAC/console selection, explicit global virtual routing and format validation; no auto-start capture |
| UI | professional dark appearance, shortcuts, keyboard accessibility, native windows/dialogs, resizable HiDPI layouts, profile and audio tools, stop |
| Distribution | autonomous executable/app, no Java required in native edition, clean-machine install and uninstall, version detection and local settings retained |
| Privacy | no login, no remote audio upload, local profiles; bounded HTTPS update checks and safe redirects |

## Required new product capabilities — not yet delivered

- System-wide playback effect for shared-mode TIDAL, Qobuz, Apple Music, browser, games and received call audio where routed through selected endpoint. Expose exclusive/raw-mode limitations; never capture microphone by default. Windows APO or signed virtual endpoint as appropriate; macOS Core Audio routing and own virtual audio device if required. No loopback/replay into the same endpoint. Explicit enable, emergency bypass, safe stop, reconnection, restore previous routing.
- Hi-Fi: validate negotiated format, no false bit-perfect or source bitrate claims, per-device profiles. Live/DJ: ASIO where licensing allows, VirtualDJ integration, independent master/cue, crossover and limiter, safe low-volume setup. Mastering: True Peak, LUFS, dither, matched A/B and advanced filters validated against references.
- Signed artifacts, integrity-verified updates, opt-in auto-start/background mode, safe update rollback, no unsigned driver installation or protection bypass.
- Native real-time control bridge, no allocations/locks/I/O in callback where feasible, bounded queues, dropout metrics and measured end-to-end latency; 8-hour physical soak test, unplug/replug, device changes, recovery. Independent physical audio path at events.

## Release sequencing

1. Native DSP parity and versioned interface; keep Java tests green.
2. Windows shared-mode integration and UI; validate live audio, settings migration and packages on actual Windows, then signed install and rollback. If unavailable, report the blocker, do not claim complete.
3. SwiftUI macOS app with same core, parity tests and Core Audio integration; native menus, Cmd shortcuts, Retina, app signing/notarization and physical tests on supported Macs.
4. Remaining platform and DJ/mastering gates before 1.0 stable; see PRODUCTION.md.

A feature is done only with implementation and relevant passing tests tied to an exact commit. Documentation is a requirement, not proof of implementation. Do not publish new desktop tags for native-only source work; user creates release tags via GitHub web.
