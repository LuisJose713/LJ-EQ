# LJ-EQ Studio — approved design reference

Approved visual direction: 2026-12-07. Both Windows and macOS must use the same professional studio-console identity. The approved conversation mockup is a design reference, not proof of implemented features or measured performance.

## Design contract

- Flat matte graphite/titanium surfaces, subtle borders, restrained green/mineral accents, readable technical typography and monospaced numerical values. Avoid ornamental glow, glass effects, large decorative cards and saturated rainbow colors by default. Retain optional multicolor preferences.
- Left navigation for EQ, Hi-Fi Multichannel, Dynamics, Spatial/Phase, Crossfeed, Analysis, A/B, Profiles and Settings. Keep existing commands accessible; no nonfunctional navigation or duplicate processing.
- Compact top status strip with real motor state, output device, actual PCM format/rate, domain and route. Display latency only when actually measured; never infer it from a mockup. Do not claim native APO activation without route evidence.
- Main view: dominant interactive parametric graph, spectrum and existing validated metering. Up to 16 active bands, no redundant band numbering on the graph. Preserve existing axis-label visibility preferences and vertical drag behavior in compact mode.
- Below graph: optional compact bank of vertical faders, one per active band, synchronized with existing parametric settings. Avoid duplicate frequency/number labels where the user's visibility settings hide them.
- Right inspector: selected filter, frequency, gain, Q or shelf slope as appropriate; existing bypass/solo and domain controls. Do not show a dB/octave slope for a bell or label a shelf-shape parameter as dB/octave. No invented phase-inversion control.
- Far-right stereo output meter when space permits: genuine L/R values with truthful units and overload state. Hide or mark unavailable when measurement is invalid. True peak must be labeled as estimated where appropriate.
- Persistent bottom master gain strip, with horizontal fader and live dB value. Reuse existing preamp range -24 to 0 dB, smoothing/publication and persistence. In L/R, M/S and Hi-Fi, explicitly identify the edited component or selected output. Master in Hi-Fi refers to the existing master EQ. Do not silently change independent channels or system volume.
- On Windows, the compact window shows only the center EQ panel. Open on Curva with the Curva/Faders tabs, undo/redo, legend, editable nodes, selected band, spectrum when available, axes and peak summary. Use the existing faders when requested. Hide the menu bar, navigation, profile, inspector, master gain and general meters. Restore the previous full view on expansion. Keep the native title bar, keyboard shortcuts, DPI scaling and vertical gain drag.
- Windows menu bar: use a 30-DIP row, 16-DIP vector glyphs, a 6-DIP icon-to-label gap, 8-DIP icon inset and 10-DIP trailing inset. Keep popup rows at 28 DIP. Center the measured icon/label group within any extra USER32 item width; Direct2D and GDI must apply identical mnemonic visibility rules. Rebuild owner-drawn menu measurements after a DPI transition, outside an active native menu loop.
- All audio editor windows share the design language. Keep Hi-Fi profiles independent, and retain device/route guards. Diagnostic and settings dialogs need not introduce an audio gain control unrelated to their purpose.
- Footer: **one unified master-gain and audio-status strip, not a second navigation menu**, as explicitly approved on 2026-12-07. Keep filter-local Solo and domain/channel controls in the inspector; preserve history, analysis and settings in the navigation/command menus. In wide mode, remove the old bottom navigation/action row. Real route/format and status only; CPU/RAM only when measured with low overhead. No hard-coded telemetry. No new analysis while minimized or when disabled. Compact and intermediate layouts must retain access to necessary controls.
- Spanish interface; retain product branding LJ-EQ Studio. The word PRO in the mockup is visual inspiration, not a paid tier.

## Implementation order

1. Validate responsive layout at existing minimum sizes and common DPI scales; preserve compact mode.
2. Refactor view hierarchy and navigation without changing audio commands, profile formats, or session state.
3. Add synchronized optional vertical band bank, inspector styling and master strip.
4. Integrate honest L/R telemetry and advanced views; preserve unavailable/disabled states.
5. Verify portable regressions, native builds and physical audio separately. Inspect actual screenshots on both operating systems before calling the design complete.

No changes to the real-time DSP, deployment, APO registration, installers or releases are authorized by this visual approval alone. No GitHub Actions runs for these design changes. The user compiles locally.
