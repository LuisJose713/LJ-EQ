# LJ-EQ Studio — Windows product milestones

Configuration/settings UI is intentionally last. Preserve existing profiles,
automatic default-output behavior and the working backend until native playback
is verified. Do not label an unregistered local test as a finished system effect.

## 0.6.6 Reliability (incremental; version metadata unchanged until acceptance)
- [x] Preserve the 0.6.5 stable reference and its 40 ms publication / 100 ms fallback notification intervals.
- [x] Add bounded, session-only external publication diagnostics: real rewrite duration and peak, coalesced submissions, unchanged readbacks, unsuccessful worker cycles, quick retries and watcher notification results. No persistent logs or new worker; Windows CI and physical acceptance required.
- [x] User reported successful physical tests of the prior increments including the bottom-row battery/CPU/RAM indicators (2026-12-16; exact installed SHA and long-run measurements not supplied).
- [x] Windows CI passed for automatic selection and subsequent rapid-switch regression tests (runs 49960169150 and 49961244907).
- [x] Owner reported a successful local Windows build, 97/97 CTest tests (49.03 s), NSIS package generation and installer completion on 2026-12-16. Exact local SHA and installer hash not supplied.
- [x] Owner reported that the installed candidate works correctly in physical use on 2026-12-16, after the 97-test build and successful installation.
- [ ] Record exact installed SHA, per-device test details, sustained-use duration and quantitative CPU/RAM samples; the general physical approval does not supply these measurements.
- [x] Explicit per-endpoint profile save/load with canonical GUID filenames, validated backup recovery and endpoint revalidation before application; Windows CI and physical acceptance required.
- [x] Prepare read-only automatic-profile preflight and a one-lookup-per-stable-endpoint policy (500 ms settling, no reapplication after a transient metadata loss, no automatic backup promotion). Tests cover missing/corrupt profiles, backup recovery, mono/split rejection and opt-out. Preflight CI passed before runtime integration.
- [x] Integrate default-off automatic device profile selection with persisted independent consent, a stable endpoint gate, manual edit priority, read-only recovery, output revalidation and current-curve fallback. Existing publication path and DSP unchanged when disabled. CI and physical device-switch acceptance required.
- [x] Runtime integration CI passed (49960169150); rapid-switch and manual-priority regression cases passed CI (49961244907). Owner gave general physical approval of the installed candidate.
- [ ] Record individual automatic-selection edge cases if not already exercised (disconnect, missing profile and disabling the feature).
- [x] Expose external recovery budget and observed outcomes; inspect already completed failures before new edits; explicit current-profile retry without stream restart or driver mutation. Windows CI and physical acceptance pending.
- [x] Skip cable-route visual snapshots, status formatting and repaint requests while minimized; preserve playback worker, timer cadence and fault handling. Expose skipped UI ticks in diagnostics; Windows CI and physical minimize/restore/continuity acceptance pending.
- [x] Add on-demand Studio-process working set, peak working set, private commit, cumulative user/kernel CPU time and monotonic sample timestamp to Copy engine diagnostic; no periodic sampler. Counters exclude the system audio engine and external APO host. Windows CI and real-device acceptance required.
- [ ] Expand resource/continuity measurements, without changing the DSP, presets or currently working external route.
- [x] Avoid redundant synchronous moves of ordinary child controls at unchanged physical geometry; preserve explicit native combo dropdown sizing. Add real Win32 child geometry/move-message regression test. CI and physical flicker acceptance pending.
- [x] Set final child visibility directly during layout, avoiding transient exposure of menu-only controls and overlapping Q/slope editors; verify hidden controls receive no show notifications on repeated layout. CI and physical acceptance pending.
- [x] Replace the old bottom-row audio/editing text with battery/AC, system CPU and RAM indicators in all full-console sizes. Preserve hidden status/hint state and expose it via Audio > Estado del audio y edición; keep compact EQ unchanged. No new timer or worker; geometry and CPU-delta tests added. CI and real-display acceptance pending.
- [ ] UI-only resize/paint regression fixes, isolated from audio behavior.
- [x] Local NSIS package creation and installer exit success reported by owner. No package published.
- [ ] Document repair/rollback and detailed long-running Windows device-change acceptance. Follow [Reliability acceptance](docs/RELIABILITY-ACCEPTANCE.md). General owner acceptance recorded; no formal rollback test or release inferred.

## 0.7 Native Audio Engine
- [x] Owner executed the private development signing flow on 16d4620 (2026-12-17). Windows x64 local build, 2/2 COM/property CTest tests, 16 CAPX band response checks, 60 COM format/alias/block cases and the SDK PCM host fixture passed. These are lab results, not physical playback or a targeted fault-injection test of the new neutral retry.
- [x] The owner's local non-exportable private signing identity was created and the DLL and catalog were signed. Inf2Cat reported zero errors/warnings. The installed Inf2Cat byte hash matched the independently verified official WDK package despite its separate Authenticode trust failure.
- [ ] All four production-policy signature checks for the private package returned 1 (untrusted self-signed root). Retain the existing certificate and signed lab artifacts; no key export, trust-store changes or weakening of security policies. Local signing is not Windows deployment acceptance or PETrust certification.
- [x] Offline archive inspection confirms 17 declared topology mappings to the numbered OEM render group; these are references, not 17 active outputs. Exact present/enabled interface evidence remains advisory. Preserve the OEM SFX/MFX/EFX order and separate capture/offload paths; the current legacy Equalizer APO overlap blocks native handoff.
- [ ] Before any isolated activation: validate the full applicable device/driver scope, actual supported signing and CAPX provisioning, exact baseline/rollback, and real playback; no generic OEM INF patch or live endpoint mutation. The new rollback baseline script is read-only and untested on Windows; it does not restore anything.
- [x] Read-only exact endpoint interface diagnostic: use documented DeviceTopology connection, match the opaque symbolic link against present interfaces of the resolved MEDIA devnode, verify enabled state, revalidate at completion. Bounded enumeration and synthetic exact-link/duplicate/malformed-list tests; unresolved mapping is advisory and never permits installation. No DSP, audio route or installer changes; physical Windows verification pending.
- [ ] LAST stage: integrate automatic per-machine preflight, compatibility selection, signed prebuilt package verification, safe fallback and rollback into the normal Studio installer. Use native Windows APIs, no user-supplied OEM reports, Python, WDK, SDK, NuGet or compilation on destination PCs. No generic INF rewriting, security-policy changes or unapproved native activation; leave stable installer unchanged until native integration and physical acceptance are complete.
- [x] Add optional read-only PnP snapshot reconciliation for matching-driver backups. Confirm installed header, exact hardware identity, published INF names, version and extension ID; exclude only explicitly superseded extensions with a unique installed replacement. No live registration or signature authorization. Owner snapshot confirms three installed extensions and one superseded HP package; two enabled output topologies still require exact endpoint binding and signed deployment. Synthetic tests added; new CI pending.
- [x] Owner's local combined review at 02b49d0: exact SHA256 match for installed Inf2Cat against verified Microsoft WDK 26100.6584 NuGet package; 2/2 COM/property tests, 16-band PCM and 60 format/alias/block cases passed; INF validation and unsigned CAT generation succeeded with zero errors/warnings. No endpoint changed. CAPX exit 3 persists, signed package and real playback pending.
- [x] Offline review of owner-supplied OEM inventory: numbered Realtek render group SysCustomizedFx_4 uses shared output topology mappings; ordered OEM Realtek/Fortemedia EFX entries match the inspected endpoint. Separate capture and offload chains must remain untouched. Two packages share an HP extension ID, so full archive review remains blocked until current applicability is verified. Recognize the numbered render group and report all mapped topologies in review-only planner; no OEM INF contents or device identifiers committed. Synthetic regression coverage, new CI pending.
- [x] Automate compatible Microsoft SDK/WDK prerequisites in explicit native development preparation. Use official 26100.6584 links for VS 2022, validate Microsoft Authenticode, install missing tools only, handle restart/error and recheck availability. Normal Studio runtime/installer unchanged; no native audio driver activation. Mocked CI policy and script parsing, physical installer verification pending.
- [x] Owner ran combined resident APO validation and read-only device review on source ff7e73f36cb357f4d09fe03f70483a0755d168d798f205db7dc4794c4bb213b2. Local COM/property tests 2/2, all 16 CAPX bands and 60 format/alias/block partition cases passed. PnP driver/interface enumeration succeeded and named INF copies completed. Preflight exit 3: CAPX context unavailable or access denied. Trusted WDK tools not located; no component generated or device modified. Real playback, OEM compatibility and production signing remain unverified.
- [x] Search both standard Windows Kits 10 bin and tools directories for trusted Microsoft WDK executables in integration and private-signing scripts. Preserve signature and architecture checks. Local WDK verification pending.
- [x] Strengthen read-only integration preflight: discard stale default-endpoint or changed supported-mix evidence, including CAPX failures; revalidate after the lab guard. Windows CI passed (49969894205). Signed device-specific deployment and physical evidence remain blockers.
- [x] Prepare resident native APO adaptive history replay: up to eight historical frames for smaller cascades, full-history/20 ms crossfade preserved, unchanged maximum full-cascade stage-evaluation budget. Ordinary Studio/cable path retains four. Exact-frame/reference PCM tests passed Windows CI (49968329700); physical CPU-deadline validation pending.
- [x] Add session-only native control timing and superseded-edit counts to diagnostics, plus a deterministic warmed-DSP band-edit completion budget across four sample rates. No change to audio processing or transition duration; Windows CI passed (49965229623).
- [x] Laboratory CAPX control responsiveness: 30 ms static write budget (was 70 ms), deadline-driven worker wait and newest-edit coalescing after endpoint verification. Preserve 250 ms failure backoff and the DSP transition. Windows CI passed (49964312639); physical host latency verification pending; no native activation.
- [x] Native DSP and sixteen live bands, +/-24 dB
- [x] Local COM PCM host, revision tracking and control transport tests
- [ ] Windows system-effect initialization and endpoint-scoped profile delivery: bounded endpoint envelope and separate accepted/processed revision snapshots implemented; same-logon Windows pipe now carries endpoint-bound snapshots and processed status; CAPX user-property store bridge and v3 context parser added; quiescent system-host startup/relock loads and validates persisted profile with flat fallback; experimental CAPX notifications submit newer validated profiles to the DSP, serialized with non-RT lifecycle; static and dynamic controls share a latest-only mailbox in the lab. Provisioned store and installed host integration pending
- [ ] RT/nonpageable validation, device/format changes, sleep/resume
- [ ] Signed installation, OEM coexistence, rollback and real playback validation

## 0.8 Precision Audio
- [x] One-click estimated Auto Preamp (CI validation required on each change)
- [ ] True peak protection (not merely sample peak): optional conservative 4x finite-kernel guard implemented in DSP/host, pending CI, performance and listening validation; not BS.1770 certified or enabled in the Windows route
- [ ] Dynamic EQ: optional 16-slot stereo-linked dynamic bell attenuation, fixed-filter blend, quiescent configuration and reset retention in native DSP/host; bounded SPSC live parameter submission with per-slot crossfades implemented; versioned dynamic profile persistence and internal StudioSession integration implemented; the editor now sends all 16 slots to the internal PCM session, WASAPI cable route and experimental system APO via a shared CAPX revision. Physical listening and installed system-host verification remain pending
- [ ] Independent L/R and Mid/Side: additive DSP API with live transitions and PCM tests implemented; direct split startup and reset in the host/SDK adapter implemented; versioned split-profile codec with CRC and legacy migration implemented; protected disk read/write and backup recovery for split documents implemented; atomic versioned stereo packets and local COM control implemented; editor mode/channel controls, advanced session restore and provisional Equalizer APO export implemented; live WASAPI cable integration and synthetic PCM checks added. Physical acceptance and authenticated native system-host integration remain pending
- [x] Static IIR phase response overlay (wrapped degrees, not hardware measurement; CI pending)
- [ ] Editable genre-independent vocal focus / reduction presets: M/S center or side attenuation -24 dB; not source separation; pending CI/listening. True vocal/instrument stem isolation requires separate source-separation engine.
- [ ] Band solo: transient filtered audition with -12 dB headroom, 30-second timeout, provisional APO route in linked stereo; native coefficient and export tests added; physical validation pending.
- [ ] Pre/post spectrum and level-matched A/B
- [ ] Performance and listening regression tests

## 0.9 Intelligent Audio
- [ ] Explainable listening recommendations with confidence, not fabricated genre labels
- [ ] Device-specific profile import and automatic selection
- [ ] Microphone measurement and bounded acoustic correction
- [ ] User approval before applying inferred corrections

## 1.0 LJ-EQ Studio Professional
- [ ] Complete configuration panel (last UI feature)
- [ ] Signed installer, safe upgrades, update channel, uninstall and recovery
- [ ] Windows physical audio acceptance matrix and release checksums
- [ ] No dependence on external APO or virtual cable for supported shared-mode devices

## Long-term maintenance (cross-cutting)
- [x] Versioned profile format, atomic writes and validated previous-version backups
- [x] Recover valid backups; preserve unreadable files, including unknown versions
- [ ] Signed releases, dependency audit, migration tests and supported Windows matrix
- [ ] Long-running device-change, memory and audio continuity tests. The accelerated 30-minute PCM regression covers the adaptive cable bridge and DSP. Physical drivers, sleep and real-time scheduling still need testing

### Audio route regression gate
- Do not prioritize new effects until band changes are heard on the physical default Windows endpoint. Check exact endpoint, APO stage and enhancements, include/write access, shared playback, and relative -18 dB diagnostic with automatic restoration. A saved profile and loopback meter alone do not establish audible processing.

### Native activation preflight
Read-only compatibility review now reports existing legacy/composite effects, current shared mix format and native context availability. This is not a driver installer or proof of audio processing; preserve OEM effects and the proven Equalizer APO route.

### Windows 11 CAPX negotiation
System class exposes the v2/v3 system effects interfaces and fixed EQ discovery; CI and initialized hardware discovery pending. No change to existing routes.


## iOS / iPadOS — planned native edition (separate track)
- [ ] SwiftUI app for iPhone and iPad, with adaptive dark Studio interface, 16 bands, live gain/preamp, bypass, genre profiles and local persistence.
- [ ] Local, user-authorized audio playback via AVAudioEngine and AVAudioUnitEQ; validate FLAC, ALAC and WAV decoding, stereo processing, clipping protection and output format negotiation.
- [ ] Evaluate reuse of the native C++ DSP through a Swift/Objective-C++ bridge; keep desktop audio routes unchanged.
- [ ] Optional AUv3 effect for compatible host apps, with explicit host-controlled routing; no system-wide audio interception.
- [ ] Validate AirPods/Bluetooth and wired USB-C DAC routes, interruptions, route changes, background playback, thermal behavior and battery consumption on physical devices.
- [ ] Xcode build, simulator tests, physical iPhone/iPad acceptance, signing and distribution. Do not advertise support as available until validated.
- Scope limitation: iOS public audio APIs do not provide an APO-style global EQ for arbitrary third-party app playback (including TIDAL, Spotify and YouTube). Do not claim system-wide processing, bit-perfect output with active EQ, or streaming integration without separate verified authorization and technical support.
