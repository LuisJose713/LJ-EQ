# LJ-EQ Professional roadmap

1. DSP verification: independently measure every band on PCM at all six supported sample rates; regression test neutral, bypass, L/R isolation, gain and session persistence. Never ship decorative controls.
2. System routing: native Windows WASAPI and macOS Core Audio with explicit input/output, format negotiation, bounded buffers, clock-drift and dropout monitoring. Virtual cable routing is experimental.
3. Home Hi-Fi: profile per DAC/headphones/speakers, A/B matched listening, peak/RMS/LUFS metering, true-peak limiting (optional), dither on bit-depth reduction, import/export parametric presets and room-correction filters. EQ is not bit-perfect.
4. DJ: ASIO/Core Audio master and separate cue routing, physical console line/USB input, low-latency tests with real hardware. VirtualDJ plug-in integration to be evaluated, not claimed.
5. Distribution: Windows x64 and macOS ARM64/x64 app images with bundled Java runtime, signed releases and hashes; default public GitHub release notification (no silent executable downloads).
6. Release gate: test native routes and actual DAC/consoles, no clipping in specified test cases, measure round-trip latency, long playback soak test, device unplug/reconnect, and verify release artifacts on clean OS installations. No stable label before these pass.
