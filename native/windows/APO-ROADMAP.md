# Native APO development gates

Current Studio uses the LJ-EQ DSP. Third-party audio routes described in
older progress entries below have been retired. The ordinary editor installer
does not register a system effect. The optional [signed USB procedure](../../README.md#primera-instalación-del-apo-propio-en-usb-audio-20)
uses the independently returned component and extension, with device and
driver-store checks. Its automated tests simulate PnP operations. A real
signed return, recovery and measured playback still require physical validation.

## Live native profile in the lab

Use Studio and the test DLL from the same revision. The editor writes a single
endpoint-bound CAPX profile with the channel mode, both curves and 16 global
dynamic slots. An explicit empty bank clears earlier dynamics. The new DLL
also reads older static profiles and uses their separate advanced settings
at format lock. Peak protection stays fixed for the stream lifetime.

The control worker validates and prepares whole edits outside the PCM path.
The audio callback takes only the newest complete revision. Both fades start
on the same sample after filter warmup. Reset retains the latest valid edit,
clears DSP history and waits for PCM before acknowledging it. The portable
`native_apo_profile` and Windows COM fixtures exercise the signal path.
A successful property write alone cannot establish real playback.

## Local COM effect
- Explicit DLL loading and SDK PCM negotiation.
- Private in-process control interface accepts the versioned, bounded wire
  packet from one control producer. Rejects invalid/replayed messages.
- Accepted settings survive quiescent reset and unlock/relock.
- CI tests flat response, -9 dB and +6 dB live edits of a 1 kHz bell on PCM,
  stereo parity, malformed messages and lifetime. No registry writes.
- Separate accepted and PCM-processed sequence tags. A processed sequence
  means its DSP transition completed; superseded edits may be coalesced.
  Neither tag is evidence of audible device processing.

## Before system activation
- Define a separate production class and supported Windows system-effect
  initialization/format contracts; preserve OEM effects and rollback.
- Establish authenticated, endpoint-scoped control between the user editor
  and audio host without I/O or locks in APOProcess.
- Verify registration/installation with supported Windows driver deployment,
  signed packages, restricted service access and uninstall/rollback.
- Validate on physical devices, device changes, sleep/resume, exclusive/raw
  modes, clipping, CPU deadlines and Windows audio service recovery.
- Only then expose the native route in Studio or replace the existing backend.

## Release engineering
The Windows CI enables the COM engine and checks its explicit SDK export table.
The production installer must not register the local COM test class. Follow
Microsoft's componentized APO deployment model for Windows 11 and verify
endpoint compatibility, signed package requirements, rollback and audio
continuity before shipping system effects.
Reference: https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/implementing-audio-processing-objects

## Control delivery
A single-producer sender coalesces obsolete drag edits, retries bounded exchanges
on the control thread, and verifies the reply sequence and CRC. The authorized
receiver acknowledges exact duplicate accepted requests without requeueing them;
modified or older replays are rejected. The sender test measures the final +6 dB
PCM response after a full queue and lost/corrupt acknowledgements. This is a
transport-independent component, not yet an installed cross-process service.

## Windows transport integration
The Windows suite launches a separate same-logon client process, verifies the
peer process ID and logon SID, sends two profiles and one exact duplicate over
a local named pipe, and verifies the final +6 dB PCM response and revision.
This is not yet a privileged audio service or cross-session transport; no system
effect is installed or registered by the test.

## Endpoint compatibility
Read-only inventory now validates legacy and composite effect CLSID slots, including
REG_MULTI_SZ properties 13–15. It resolves machine COM registration rather than
merged per-user registration. Malformed lists remain unknown, not absent. No OEM
or system effect settings are changed. See Microsoft PKEY_CompositeFX documentation.

## Separate system-host class
A separate CLSID now exposes IAudioSystemEffects and parses the legacy and v2
system initialization records. It checks the class and size, resolves the last
IMMDevice in the collection as a render endpoint, and rejects processing locks
for discovery-only initialization. The local test interface is not exposed on
this class. No installer registers it; it starts flat and does not yet receive
profiles from the editor. Before enabling it, complete endpoint-scoped control,
nonpageable RT memory/code validation, discovery/effect state, driver installation
and physical audio validation.

## Endpoint-bound Windows IPC verification
The same-logon pipe trial now transports full endpoint-bound linked/split snapshots and checks accepted versus completed DSP revisions on the client side, before and after PCM processing. The final PCM response is -9 dB left / +6 dB right. The endpoint is a synthetic fixture, not a registered hardware endpoint. This still does not establish cross-session service authorization or install an APO.

## Windows 11 CAPX settings bridge
Prepare supported IAudioSystemEffectsPropertyStore user-context activation and a bounded, endpoint-bound single-property snapshot codec. The system context parser now recognizes APOInitSystemEffects3 and retains the endpoint reference. The new test uses an in-memory IPropertyStore and validates the decoded PCM response; it does not provision a real FX property store. Do not expose IAudioSystemEffects3 until notification subscription, lifecycle synchronization, effect discovery and actual store provisioning are implemented. No registry/driver changes, and the current audible route remains untouched.
Reference: https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/windows-11-apis-for-audio-processing-objects

## Quiescent CAPX profile startup
The experimental system class now reopens its endpoint user property store at each non-RT processing lock (v3 context only), validates endpoint and actual format, and starts the DSP with the persisted linked/split snapshot and its revision. A missing, inaccessible, corrupt or format-incompatible profile starts flat, not silent. Memory-store tests cover reload and preservation of the candidate on rejection. No notification interface is exposed yet, no physical device was provisioned, and no installation or routing changes are made.

## Live CAPX notification receiver (experimental)
The separate system class exposes IAudioProcessingObjectNotifications, requests its own user property context, validates the endpoint and key, and forwards newer snapshots to the native DSP queue. A non-RT mutex serializes lifecycle and notification producers; APOProcess does not take it. Malformed/stale notifications preserve the accepted profile. Queue-full does not advance the revision; a subsequent notification or relock retries. A guaranteed final-edit retry scheduler and real property-store provisioning/activation remain required. Memory-property regression tests now measure live -6/+3 dB response and processed revision. No system installation or changes to existing audio routing.

## Latest-only static control delivery
The experimental system APO enables an opt-in SPSC triple-buffer mailbox before its first submission. No new thread, timer, allocation, spin loop or mutex is added to the PCM path. The consumer takes only the newest complete prepared snapshot at a block boundary; superseded intermediate drag events may be discarded. The default FIFO and dynamic-slot queue remain unchanged. A concurrent stress test checks coherent slot ownership, 10,000 edits at each of four rates, final split response and reset retention. CI and physical host verification pending.

## Read-only hardware preflight
Build `ljeq_apo_preflight` with `LJEQ_WINDOWS_APO_COM_TRIAL=ON`. Run it as the normal user to inspect the default multimedia render endpoint, its name, the LJ-EQ CAPX user store availability and profile validity. It never writes properties or registry keys, and does not establish write permission or audible processing. Exit 3 means missing/inaccessible context; exit 4 means invalid/unreadable profile. Microsoft documents that legacy and CAPX FX property declarations cannot be mixed on the same endpoint; require OEM compatibility and signed reversible deployment before provisioning. The restricted audioDeviceConfiguration capability may be necessary for packaged app access. See Windows 11 APO Settings Framework documentation.

## Editor-side CAPX publisher
A single-writer non-RT publisher reads the persisted endpoint revision, validates format and profile, reserves a newer revision even on ambiguous write failure, commits the complete snapshot and checks canonical readback. It refuses to overwrite malformed or foreign endpoint properties. A fresh publisher resumes the sequence; the fixture tests split-to-linked transition and final PCM revision. The publisher is not yet connected to the public editor route; exclusive writer ownership, actual store permission/provisioning and physical audio are still gates. CI pending for this increment.

## Read-only deployment review
Preflight now reports legacy/composite FX slot CLSIDs and the shared mix format, rejects malformed or inaccessible inventories as unknown, and distinguishes the LJ-EQ system CLSID from foreign effects. Existing effects require OEM coexistence review. Even a readable native context is only a candidate, never authorization to install; CAPX effects may exist outside this legacy inventory. No writes, stream initialization, service restarts, or registration. Tests cover occupied and malformed slots. Signed, device-specific driver package and real-device rollback validation remain gates.

## Windows 11 effect-interface negotiation
The system-only class now exposes IAudioSystemEffects2 and IAudioSystemEffects3, required for CAPX v3 initialization negotiation. It reports a fixed equalizer stage using the Windows standard equalizer effect ID and does not advertise OS-level state control; bypass remains a profile setting. The local trial class still does not expose system interfaces. Smoke tests verify interface negotiation, rejection of invalid v3 initialization, and fail-closed uninitialized discovery. Actual initialized discovery, effect list semantics, hardware installation and HLK remain unverified. References: Microsoft IAudioSystemEffects3 and Audio Signal Processing Modes documentation.

## Standalone experimental engine artifact
The system effect DLL now embeds the same C ABI DSP implementation used by Studio, without importing the adjacent ljeq_native.dll. The explicit-load smoke test rejects a sibling DLL dependency. The Windows CI stages a separate, unregistered lab artifact with the exact SHA, SHA-256 checksums, the read-only preflight and local smoke executable. No registration, INF, driver signing or activation is performed. This artifact is for compatibility testing only; it is not a driver installer or proof of real playback. The standard Studio package remains unchanged.

## Device-specific driver identity
Read-only preflight now attempts to map the selected MMDevice endpoint to its software PnP devnode and walk bounded parent links to a MEDIA-class ancestor. It reports hardware IDs and the installed INF, provider and version only for that ancestor. Failure remains unknown. Actual topology/pin association and OEM INF compatibility must be reviewed before creating any device-specific extension. No device instance IDs of ancestors are printed, no driver package or registry value is modified. Windows CI compiles the diagnostic; actual hardware mapping requires the user's machine.

The PnP review now uses PKEY_Device_InstanceId directly, rejects malformed hardware ID lists before displaying them, detects cycles, and blocks candidate status if the actual MEDIA ancestor or INF is unknown. It never derives a device instance from the opaque MMDevice endpoint ID.

## Concurrent audio and memory-safety gates
A new portable test processes float PCM while a dedicated control producer publishes 5,000 full 16-band revisions per rate, alternates linked/LR/MS, injects nonfinite input, verifies bounded finite output and monotonic processed revision, and measures the final independent -6/+3 dB response. The Linux ASan/UBSan workflow builds only critical core, wire, lifecycle and concurrent-control tests with leak detection and fail-fast diagnostics. Superseded intermediate snapshots may be coalesced. Sanitizers do not prove absence of data races, nonpageable Windows code, deadline compliance or actual device playback; Windows-specific runtime and driver verification remain separate. New CI pending.

First instrumented execution: 7/8 tests passed, concurrent_audio failed an assertion (no reported sanitizer finding). The fixture's final right preamp was +3 dB, outside the existing -24..0 dB DSP contract. Keep the contract unchanged, explicitly assert rejection of the invalid profile, and measure the legal final -6/-3 dB split preamp response. Diagnostics now expose the rejected sequence/status, final processed revision and measured gains. Rerun required before acceptance.

## System-host CAPX integration fixture
The Windows SDK PCM smoke test now creates synthetic IMMDevice/IMMEndpoint/IMMDeviceCollection objects and initializes the actual system CLSID through APOInitSystemEffects3. It checks capture rejection, discovery-only lock rejection, effect/notification registration, inaccessible store flat fallback, and real PCM response after in-memory user-store notifications. Foreign endpoint and unrelated key are ignored; split -6/-3 dB becomes linked -9 dB, old revisions are ignored, reset retains accepted settings and relock falls back flat when the store is unavailable. No system registration, physical endpoint, or OS delivery guarantee is implied. Windows CI pending.

## CAPX startup and relock integration
Extend the system-host fixture with a simulated IAudioSystemEffectsPropertyStore, matching the SDK activation IID, CLSCTX and VT_CLSID context. The actual DLL reads the user store at each lock, applies persisted linked and split profiles, and starts flat for corrupt settings; the writer refuses to overwrite a corrupt snapshot. The fixture rejects destructive store operations. Tests verify gain on synthetic PCM; actual Windows permissions and INF provisioning remain unverified. CI pending.

## Automatic hardware discovery: missing instance property
Physical diagnostic showed PKEY_Device_InstanceId absent on a normal Realtek endpoint; PnP enumeration confirmed its exact SWD/MMDEVAPI child belongs to the MEDIA device. The preflight now checks that exact live software devnode, round-trips its instance ID, rejects conflicting properties, and walks verified ancestry. No user-specific hardware IDs or OEM INF contents are embedded. Existing composite effects still block automatic activation. Latest previous SHA 988d01fc passed native packages, DSP and memory-safety workflows. New change awaits CI and physical rerun.

## In-app automatic read-only preflight
The same diagnostic implementation is now a static library used by the command-line tool and MSVC x64 Studio. The editor schedules one scan in the background when a default endpoint is discovered or changes, and exposes its matching endpoint report through Audio > Motor nativo · Estado. Refresh is explicit or triggered by a new endpoint; stale reports are not displayed. No installation, driver mutation, network upload, or new audio stream. Existing external APO playback remains unchanged. The scanner is not proof of deployability; signed packaging and OEM coexistence remain separate gates. New CI pending.

## OEM component inventory in the automatic scanner
The read-only scanner now traverses direct children of the verified MEDIA devnode with Configuration Manager, checks each child's parent, rejects cycles and caps traversal at 128 nodes. It reports SWD/DRIVERENUM software component INF, provider, version and matching ID, plus base driver matching hardware ID and INF section. Missing component identity or incomplete traversal blocks deployment review. This identifies installed component packages, not necessarily all parent extension INFs or live effect order. No OEM content or machine-specific identifiers are embedded, uploaded, or modified. Windows CI and physical confirmation pending.

## Runtime stream effect discovery
Studio and preflight now query IAudioEffectsManager::GetAudioEffects on a non-persistent shared render stream which is initialized but never started. Display effect-type GUIDs, on/off state, and controllability; release the returned array with CoTaskMemFree. The API is optional (Windows 11 build 22000+), and failure is advisory, not a reason to change device configuration. A stream-specific list is not the configured CLSID list, cannot identify proprietary APOs uniquely, and cannot prove TIDAL or audible native EQ. OEM extension oem54.inf supplied in the lab uses composite endpoint, stream and mode lists; preserve them rather than overwrite or rely on an unspecified extension ordering. No machine-specific IDs included. No install/registration. Previous integrated diagnostic package run 47552448312 passed; new revision pending Windows CI.

## Ordered composite-chain safety model
Add a pure portable planner for explicitly present endpoint composite lists. A simulated append retains every OEM CLSID in original order and rejects duplicates, malformed data, unknown or absent composite lists, legacy endpoint overlap, and LJ-EQ present elsewhere. Rollback comparison requires the full proposed chain unchanged, preventing removal of later third-party changes. Duplicate native occurrences block deployment review. The preflight prints the simulation only and labels the standard Windows equalizer effect type as provider unknown; it never uses this type GUID as proof of LJ-EQ activation. No INF generation, mutation, or install. Even a candidate is not authorization: driver package, exact endpoint mapping, CAPX setup, sign/rollback and physical validation remain required. Previous exact SHA 60d3b032 passed all three workflows. New CI pending.

## Default equalizer preference and safe handoff
User requires LJ-EQ to become the primary EQ on installation when compatible. There is no universal Windows default-EQ selector. Inventory now distinguishes the known Equalizer APO pre/post class IDs from LJ-EQ and unclassified effects; known class references are not proof of loaded DLLs or all other equalizers. The portable preference policy requires one native occurrence, verified endpoint/format, signed package, preserved OEM stages, tested rollback and actual native processing evidence before selection. Competing EQs must be resolved with supported controls and authorization, not by deleting arbitrary registry entries or disabling all enhancements. Unknown effects are retained. The policy is tested as a data model, not connected to an installer or OS activation; current external route remains untouched. Equalizer APO developer documentation: https://sourceforge.net/p/equalizerapo/wiki/Developer%20documentation/ . Windows effects API: https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nn-audioclient-iaudioeffectsmanager .

## Developer package verification (not installer)
Added verify-apo-package.ps1, a read-only developer gate for a narrow flat lab package (one INF, catalog and native DLL). It checks trusted Microsoft SDK/WDK tools, rejects links and extra payloads, requires a single explicit catalog reference, runs InfVerif /w and SignTool /kp for the catalog and both members, and reports SHA-256 hashes. It does not generate, sign, stage or install a driver. A genuine package and tools are still needed to execute it; no claim of passing signature or HLK. References: https://learn.microsoft.com/en-us/windows-hardware/drivers/develop/validating-windows-drivers and https://learn.microsoft.com/en-us/windows-hardware/drivers/install/verifying-the-release-signature . Nonpageable code/data in APOProcess also remain a release requirement. Installer EXE stays last per user request.

## Endpoint-bound editor CAPX client
Added a non-copyable EndpointProfilePublisher which resolves the exact expected canonical endpoint ID, rejects disconnected/capture endpoints, opens only the user CAPX store with Windows-mediated write access, and uses the existing revision/readback publisher. The system-host PCM fixture now exercises denied writes, wrong endpoint, capture, unplugged state, startup/relock and a live editor publication with simulated notification (-9 dB), then corrupt-store refusal. No real endpoint writes or installer activation. Caller must enforce exclusive writer ownership and deployment approval; actual permissions, notification delivery and physical output remain unverified. New CI pending.

## Coalescing CAPX edit pump
Added endpoint-scoped, single-owner non-RT ApoEditQueue. A validated edit replaces the pending snapshot; the control pump limits attempts to 70 ms intervals, retries selected transient failures at 250 ms at most three times, and exposes requested/stored tickets and persisted revision separately. Invalid edits do not replace valid pending edits; permanent permission failures stop retries; cancel discards pending edits only. Synthetic system-host PCM fixture tests 500 edits coalescing to one store write, live -19 dB then split -6/-3 dB, rate limiting, denied writes, cancellation and corrupted profile refusal. Worker scheduling, exclusive writer lease and deployment authorization are still required before connecting the pump to Studio; no real device writes. CI pending.

## Cooperative native writer exclusivity
EndpointProfilePublisher now owns a nonblocking machine-wide named-object lease across cooperating LJ-EQ processes. It acquires after exact active render endpoint validation, fails closed if the object exists or access is denied, and releases on explicit handoff/destruction. ApoEditQueue exposes release_writer, which cancels pending edits before releasing. The fixture exercises contention between independent publishers, transfer to the queue, cancellation without release, and reacquisition after handoff. This conservative design serializes writers even on different endpoints; it is not a security boundary against third-party writers, and a hostile process may deny availability. CAPX permissions and deployment authorization remain mandatory. No change to current external playback; CI pending.

## Contention recovery and retry budget
ApoEditQueue now preserves retry backoff and attempt budget when a new edit supersedes a pending snapshot, and releases the cooperative writer lease after a terminal write failure. The synthetic PCM fixture verifies recovery after two busy replies, latest-edit persistence (-11 dB), bounded retries despite repeated edits, and no profile write after exhaustion. The earlier CAPX burst test revision a23eec5 passed DSP and Windows package workflows. This increment requires fresh Windows CI and remains a non-RT lab control component, not a live installed route.

## Asynchronous CAPX control worker (lab)
A dedicated non-RT thread now owns COM initialization, endpoint resolution, the coalescing queue and writer lease. UI submissions only replace a validated mailbox snapshot; no COM calls while holding the mailbox lock. Resolve the current default render endpoint before each actual attempt; the publisher still rejects identity mismatch. Expose requested/stored tickets and persisted revision, never equate them with actual PCM processing. Stop is nonblocking, with explicit join required outside GUI/audio threads; an in-flight COM write may finish. Synthetic fixture creates the endpoint/store in the worker apartment, submits 500 updates, verifies final stored ticket and shutdown. The worker is not connected to Studio or authorized to write on hardware. Previous burst revision passed CI; new tests pending. Signed deployment, real permissions, OEM coexistence and physical audio remain gates.

## Endpoint-generation invalidation
The lab control worker discards the previous endpoint reference before resolving each attempt and ends its current generation on a terminal failure, including endpoint change, denied access or exhausted retries. It discards pending snapshots and releases the writer lease; an explicit new authorized lifecycle is required. Synthetic tests verify a different endpoint and denied resolution never confirm a write or accept subsequent edits. Real device change/recovery still requires physical integration testing. New CI pending.

## Final release documentation requirement
Before the definitive 1.0 installer release, include a Spanish PDF user manual for the actual validated feature set, progressing from beginner to advanced/pro: first launch and device selection, safe listening/headroom, parametric filters and 16 bands, frequency/gain/Q, graph and phase, profiles and A/B, stereo and L/R/M/S, dynamic EQ and protection only where supported, troubleshooting, updates, backup and uninstall/restore. Include worked exercises and route-specific limitations; do not describe experimental features as shipped. User requests this PDF at the end, after functional validation, not now.

## Final Windows Studio release order (user requirement, 2026-12-05)
1. Finish functional and security verification first. Preserve the currently audible automatic TIDAL/Windows route confirmed by the user; do not represent that confirmation as activation of the experimental native APO. Gate any change to OEM or third-party effects on compatibility, authorization and tested rollback.
2. Only after functional verification, complete the final UI polish: consistent typography, spacing, accessible focus/keyboard navigation, DPI scaling, responsive graph and 16-band controls, readable profile/status/route information and clear beginner/advanced controls. Preserve all existing functions and validate real window sizes before approval.
3. Only after UI acceptance, build the final Windows x64 EXE installer. Install application binaries under Program Files, use a stable product identity, Start menu shortcut, Apps & features uninstall entry, version metadata and optional desktop shortcut. Keep user profiles/settings in per-user LocalAppData; preserve them on upgrade and by default on uninstall. Require explicit consent for removing personal settings. No runtime writes into Program Files. Elevate only installer operations as needed; normal Studio should run without elevation. Handle existing installations, updates, interrupted install, rollback and clean uninstall; never silently remove unrelated audio effects. Do not package or register the experimental APO before its separate signed driver gate passes.
4. Require a trusted publisher signature and integrity verification for released installer/update artifacts, independent of a mutable download manifest. Test on a clean supported Windows VM and a physical audio device, including install/upgrade/uninstall, preserved settings, restart, and recovery. ZIP preview remains a test distribution, not the final installer. Signatures and physical tests require actual credentials/hardware; do not claim completion without evidence.
5. Deliver the Spanish beginner-to-pro PDF for the final validated UI and features, and publish only the exact tested release artifacts.


## Professional release acceptance criteria

Owner requirement: professional quality across the complete product, not just
a visually advanced editor. Prefer measured quality, reliability and reversible
increments over feature counts. The following are acceptance targets, not claims
of completed measurements or certification.

- **Signal integrity:** float32 host PCM, double-precision filter coefficients
  and states, no unnecessary conversion or resampling. Verify flat response,
  headroom, channel isolation, frequency response against a double-precision
  reference, finite output, impulse/tail behavior, and smooth live edits across
  supported rates and block sizes. Treat hard clipping and safety processing
  as explicit design decisions; do not claim bit-perfect EQ or lossless
  processing when the signal is altered. Expand format support only after
  negotiation, numerical accuracy and deadline tests pass.
- **Advanced effects:** expose dynamic EQ, true-peak protection and any
  lookahead processing through the system APO only after versioned control,
  bypass behavior, gain accuracy, reset/relock and latency reporting are
  verified. Never silently turn a new effect on for existing profiles.
- **Realtime safety:** no locks, heap allocation, COM calls, disk/network I/O
  or unbounded work inside APOProcess; verify code/data residency under the
  Windows APO contract. Preserve host floating-point state. Report P50/P95/P99
  and worst observed callback duration against each block deadline, including
  rapid edits, silent tails and all 16 active bands. Zero observed deadline
  misses is a test target, not proof of universal glitch-free operation.
- **Device reliability:** signed device-specific integration, OEM coexistence,
  endpoint identity checks, explicit exclusive/raw limitations, recovery after
  default-device changes, unplug/replug, sleep/resume and audio service restart.
  Keep the existing working playback route until native activation and
  rollback are verified on real hardware.
- **Studio quality:** native vector rendering and per-monitor DPI; verify
  1080p, 1440p and 2160p at supported client sizes, keyboard navigation,
  accessibility, analyzer responsiveness and accurate provenance/status.
  Never label loopback measurement as evidence of native APO execution.
- **Release integrity:** reproducible exact-commit test evidence, signed
  installer and driver packages, verified update provenance, profile migration
  and preservation, rollback/uninstall, secure defaults, and documented known
  limits. Deliver the Spanish beginner-to-advanced manual after the final
  feature set is verified. No stable release based only on successful compile.
- **Change policy:** repair verified defects before expanding features; prefer
  isolated commits with regression tests and rollback paths. Do not overwrite
  OEM effects, weaken Windows security, or remove a working backend to meet
  a release date. Report hardware/signing blockers rather than treating them
  as passed.

## Native-first preference with a safe external fallback
The owner requires native APO when operational, with Equalizer APO as fallback. Runtime selection now has a tested data-only policy: require native authorization and current processing evidence; on failure select the already usable external route only once the native stage is known neutral or absent; otherwise leave playback unchanged. This prevents an unverified handoff from stacking two EQ curves. Studio continues its existing automatic external profile link/retry path, and identifies that route as its current fallback. The policy does not install the native APO, prove runtime health, or perform a live handoff. Signed native integration, endpoint-specific evidence and neutralization/readback must exist before wiring native selection to a physical endpoint. The owner builds the Studio EXE locally; automatic CI remains code validation only.

## Preparación privada de firma (desarrollo)
`Preparar-APO-privado.ps1` comprueba herramientas SDK/WDK de Microsoft, valida el motor y firma una copia DLL antes de generar y firmar el catálogo. La clave se genera en CurrentUser\My del propietario, no exportable, y puede reutilizarse con `-CertificateThumbprint`. No ejecutarlo en CI. Guarda el paquete y resultados de SignTool en LocalAppData, sin instalar certificados de confianza, modificar políticas o registrar drivers. El catálogo de desarrollo no implica PETrust ni aceptación por Windows; incluso si una comprobación local pasa, falta el INF de extensión compatible, la autorización de despliegue y la prueba física. No se incluye en el EXE de Studio. Microsoft: https://learn.microsoft.com/en-us/windows-hardware/drivers/install/test-signing y https://learn.microsoft.com/en-us/windows-hardware/drivers/install/inf-signatureattributes-section .

## Offline full OEM backup review
`python native/windows/plan_oem_apo.py <backup.zip> <exact hardware ID> --backup` reviews all matching INF files in the backup without extraction. Multiple candidate extensions, duplicate extension IDs and other references to the composite endpoint effect property block the plan. The result is always non-installable and does not prove current driver state. Windows does not guarantee the relative order of extension INFs: https://learn.microsoft.com/en-us/windows-hardware/drivers/install/using-an-extension-inf-file . No OEM files or actual hardware IDs are stored in the repo.

For an OEM source shared by several models or render references, the backup review withholds the general diff. `review_oem_live.py` can produce a private `scoped_review_patch` after checking the pinned INF, exact render endpoint, model, MEDIA link, rechecked FX slots and ordered SFX/MFX/EFX lists. It proposes redirecting just the selected model row to separate install sections and a single topology to a copy of the OEM settings. It retains the original effects, appends LJ-EQ to that copy's EFX chain and proposes its CAPX association and user and volatile stores. The proposal assumes the vendor can support a separate group. That assumption, the reference's physical scope and the device-instance coverage still require OEM validation. The diff may contain private OEM text. Keep it local. It is never supplied to Windows, and it does not resolve legacy overlap, protected audio, signing or Studio's isolated-only admission.

### Default-endpoint write admission
The isolated Studio native route checks the read-only endpoint guard before resolving the current default multimedia render endpoint. After mix-format validation it resolves the default again and verifies the exact CAPX endpoint identity and active state before passing the original verified device to the property publisher. A mismatch terminates authorization rather than writing to a previously selected output. This is a best-effort race reduction, not an atomic Windows endpoint/write transaction. No driver registration, fallback policy or production authorization is changed. Hardware validation remains required.

## 0.7 — Native band-control latency (laboratory)
Reduce the static CAPX write interval from 70 to 30 ms, keep the 250 ms
transient retry and three-attempt budget, and wait on the exact remaining
control deadline instead of periodic 10 ms polling. Coalesce static edits
that arrive while endpoint/format verification is running, before the
property write. A blocked-resolver fixture checks that the newer band edit
is the first confirmed revision. The existing 20 ms DSP crossfade and
endpoint validation are unchanged. Stored revision is not audible latency;
measure physical host delivery before any installed activation. No driver,
installer, external APO timing or stable tag changes. Windows CI pending.

## Native control latency evidence
Session-local worker counters distinguish confirmed static writes from
superseded tickets and record last/maximum accepted-submit-to-verified-store
microseconds, plus resolver and commit durations for the final successful
attempt. Coalescing may occur during a resolver call, so these durations
are not additive. No audio-callback instrumentation, timer or persistent log.
A warmed isolated DSP fixture records frames to the completed band-edit
revision at 44.1/48/96/192 kHz, bounded by history replay, existing crossfade
and block rounding. Neither measurement includes physical notification,
endpoint buffering or audible output. CI pending.

## Native resident-host adaptive history catch-up
The opt-in resident APO latest-control path budgets four to eight historical
frames per live frame by the actual linked/split cascade sizes. The bound
remains four full 16-band cascades per channel per live frame; full 16-band
stereo stays at four. Ordinary Studio/cable builds retain the default four.
The complete 40 ms history and 20 ms smooth crossfade are preserved. The
8-band linked example has a theoretical ~25.7 ms warmed PCM completion
instead of ~33.3 ms, before endpoint and notification delays. Exact-frame,
reference-waveform and block-partition tests cover 5/8/12/16 bands, linked,
L/R and M/S across four rates. This bounds stage evaluations, not actual
CPU time or physical host deadlines; CI and real device evidence required.

## Final native preflight identity and format validation
Revalidate the exact active default render endpoint after CAPX inspection,
including blocked/malformed-store outcomes. For an initially supported mix,
read the current mix again without initializing another stream; reject a
changed format or endpoint as exit 5. Perform this check after the isolated
lab guard, not before it. Reject incomplete success HRESULTs for endpoint
and mix discovery. This is best-effort read-only evidence, not an atomic
installation/authorization check. No writes, driver changes or audio-path
changes. Windows CI and physical validation pending.


## Private-use native deployment: signing decision and remaining gates (2026-12-17)

The owner needs a personal Windows equalizer, not retail Windows Update distribution. Microsoft documents that test-only attestation can process PETrust and DRM levels, requires an EV certificate for submission, and does not establish Windows Certification or hardware compatibility. HLK/WHCP remains the recommended certification route for a final certified product. Do not assume that a PETrust request in the INF, self-signed development catalog, or ordinary successful Authenticode verification proves protected-audio acceptance.

Official references:
- https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/driver-signing-offerings
- https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/code-signing-attestation
- https://learn.microsoft.com/en-us/windows-hardware/drivers/install/inf-signatureattributes-section
- https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/code-signing-validate

Acceptance order (all steps must be evidenced separately):
1. Freeze the exact tested source and build identity; validate x64 lab DLL and INF using the existing developer scripts. The current private self-signed package is development-only and not accepted as a production signing result.
2. For a personal test, obtain authorized Hardware Dev Center access and eligible EV submission identity; request the applicable signing attributes through the documented attestation path, if eligible. No credentials, key export, submission, certificate purchase or security-policy changes in CI. A returned signed package is still only a test candidate.
3. Retain independently reviewed SHA-256 pins of the returned INF, CAT and DLL, plus submission identity, signature evidence and source provenance. Run verify-apo-package.ps1 with ExpectedInfSha256, ExpectedCatalogSha256 and ExpectedDllSha256 from that retained record; do not regenerate expected pins from the candidate being checked. Review the returned Microsoft signature separately. The verifier does not authorize deployment or certify PETrust.
4. Independently review the exact active hardware, OEM extension authorization, ordered effect chains, endpoint topology and CAPX provisioning. Preparar-integracion-native.ps1 saves original and rechecked preflight reports and INF-SHA256SUMS.txt. Incomplete inventory, shared-group impact, legacy overlap and missing authorized extension remain blockers. Never modify or replace an OEM-signed INF in place.
5. Prove protected-audio loading, real PCM effect execution, neutralization, restart, reconnect, latency and rollback on the intended device with existing Windows protections intact. Only then wire native-first fallback and automate installation on supported hardware. No claim of universal support from synthetic Actions tests.

Evidence checkpoint: Actions #172 (50101059529) succeeded at 6ad7eef37ce213973e3be6d4618a92af7217d6b42e36e563ed94ae9db254cd69. It covers the accumulated native COM/PCM, CAPX, routing, OEM evidence, PDB generation, CAB round-trip/path checks, unsigned-vs-returned PE payload synthetic comparison, and PowerShell parsing including the new signing entry point. It does NOT run EV signing, real WDK packaging on the owner's machine, submit to Microsoft, install a driver or demonstrate real audible processing. The external route remains the working fallback.

### Owner handoff — stop at the first missing prerequisite

Official account requirements (checked 2026-12-17): https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/register-for-the-hardware-program and https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/code-signing-reqs . Registration currently requires organization verification, an authorized legal contact, Microsoft Entra ID and a valid EV certificate associated with the account. Individual submissions may use a registered Authenticode certificate under the signing requirements; the attestation walkthrough recommends EV signing. Do not assume the owner is eligible as an individual or use an employer's identity without authorization. No certificate purchase or account creation is authorized by this roadmap.

On the owner's Windows development PC, after verifying the prerequisites and with a clean tracked checkout of the qualified SHA:

1. Run `Preparar-envio-APO.ps1` from Developer PowerShell. It discovers existing verified WDK tools; use `-InstallMissingTools` only if the owner explicitly wants development dependencies installed. The script rebuilds/tests, generates INF/CAT and an unsigned CAB with PDB, and produces a private STATUS.txt with source and artifact hashes. Keep the original unsigned component DLL, PDB and report. Do not publish them.
2. If an eligible signing identity is available and independently reviewed, run `Firmar-envio-APO.ps1` with `-UnsignedCab`, `-ExpectedCabSha256`, `-CertificateThumbprint`, `-ExpectedCertificateSha256` and a new `-OutputDirectory`. Use retained pins, not hashes freshly calculated from an unreviewed candidate. The private key stays in the owner's provider. This is a local signature only; it does not establish EV/account eligibility.
3. The authorized account holder reviews and submits the signed CAB in Hardware Partner Center for the appropriate test signing offering. Preserve the submission record and returned files. Do not claim PETrust from submission status or the INF request alone.
4. Review the returned three-member component and run `native/windows/verify-apo-package.ps1` with trusted SignTool and InfVerif, the three independently retained returned member SHA256 pins, plus `-TestedUnsignedDll` and `-ExpectedUnsignedDllSha256` referencing the original tested binary. The PE comparison permits only checksum, security directory, terminal certificate table and zero alignment changes; any other transformation stops review. This is deliberately narrower than a general Authenticode verifier.
5. The above produces evidence, not deployment authorization. A compatible, authorized OEM extension and CAPX provisioning still need independent review. Real hardware acceptance and rollback must follow before native-first or installer integration.

If the owner cannot obtain eligible signing access, stop the Microsoft submission workstream, not all personal development. Retain the current functioning external engine. Do not generate endless helper revisions or repeated CI solely to simulate progress toward activation.

### Personal-use priority — local development before commercial signing

Luis has confirmed that LJ-EQ is exclusively for his own PC(s). No distribution, Windows Update publication, WHCP product certification or paid signing purchase is a project requirement. Keep the optional Microsoft submission tooling, but do not treat it as the first gate for private engineering tests.

- **Standalone COM/PCM lab:** use `Validar-apo-propio.ps1` and `Comprobar-APO-local.ps1` to exercise the exact native engine and inspect the device. No EV certificate, OEM changes, or Windows protected-audio policy changes are needed for the standalone COM/PCM host. Passing these tests is not evidence that audiodg loads the APO.
- **Private test-signed PnP development:** Microsoft documents local test certificates and separate test-machine trust provisioning. The existing `Preparar-APO-privado.ps1` reuses the owner's nonexportable test identity. The previous failure of production-policy SignTool checks with an untrusted self-signed root is expected and does not establish a DSP defect. This route may be investigated on an explicitly authorized disposable VM or spare test machine, with separately reviewed OEM-compatible registration and recoverable snapshot. No automatic certificate installation, security-policy changes, driver staging or registration on the owner's daily-use PC. No claims of compatibility with ordinary Windows audio until a real controlled test is completed.
- **Protected audio:** Microsoft separately requires the Protected Media Path signing policy for user-mode components. A local test certificate is not PETrust. The APO may fail to enter a protected graph; Windows can disable system effects after repeated failures. Do not assume a personal-use exception, repeatedly force loading, or disable the protected audio environment.
- **Optional no-APO engineering route:** the existing `ljeq_stream_trial` processes a specifically selected virtual-cable capture endpoint through the native DSP into a physical render endpoint, after explicit START confirmation. It does not install anything and requires an already installed compatible virtual cable. Useful for independent DSP listening tests; not a transparent system-wide replacement, not proof of protected/exclusive/offloaded audio support, and not the final product architecture. No automatic default-device change.
- **Daily-use acceptance:** preserve current Windows protections and the known-working external route. Only switch to the native system APO after its required signatures, OEM compatibility, exact endpoint registration and physical processing are confirmed. Keep the native installer last.

Microsoft references:
- https://learn.microsoft.com/en-us/windows-hardware/drivers/install/introduction-to-test-signing
- https://learn.microsoft.com/en-us/windows-hardware/drivers/install/installing-test-signed-driver-packages
- https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/implementing-audio-processing-objects

Next action with actual hardware: run the existing read-only local check; record the exact result. A disposable test environment and separately authorized deployment review are needed for an installed private test. No further synthetic CI is required solely to revisit the already-qualified signing helpers.


### USB Audio 2.0 isolated-device integration review (2026-12-17)

Actions #176 (50130367098) passed at c77bef9486f763377bc013731608d11e6361994455cc5fcfaf7203a1340c1319. The owner also compiled the local preflight, enumerated three active render devices and provided the exact USB device's PnP inventory and original inbox INF text. The standalone local COM and PCM fixtures passed (2 CTest cases, all 16 bands, 60 format/alias/block cases). These are separate from installed audio graph execution.

A USB headset using Microsoft's inbox `usbaudio2.inf` is the preferred device-specific review candidate instead of modifying the complex Realtek OEM chain. The observed headset has two legacy external EQ references, no known native CLSID, no CAPX store, no detected software components and no installed extension listed by PnPUtil. The driver uses a shared `msft_topo` interface, generic `MSEP\0` / `MSFX\0` associations and separate wave registration for both render and capture. The observed default render mix is compatible. None of this establishes that all effects are absent or that capture shares no affected configuration. The owner's audio-protection override is nonzero; existing lab admission must continue to block. Do not change it or treat it as deployment authorization.

USB review design, not a deployable INF:
- Preserve the Microsoft base INF, service, driver binary, generic USB matching rules and original endpoint properties. Do not alter the shared inbox INF or copy the Realtek-specific template.
- A future independently authorized extension must match the exact USB device/interface hardware ID, not the USB audio class. Use the existing verified KSCATEGORY_AUDIO reference string only after confirming its scope; a shared interface is not a single endpoint.
- Microsoft documents FX association matching by the hardware-side KS pin category. A specific FX store can take precedence over inbox MSFX; it is not automatically merged. Never use a wildcard association for this review. Require actual hardware-side render pin category evidence and review all render/capture siblings (including disabled endpoints); preserve the inbox properties and verify that no capture association is affected. Friendly name, default device or a headset form factor alone is insufficient.
- Review the separate component identity, EFX registration, CAPX context and user-store provisioning against the component INF and SDK documentation. Use no inferred processing mode, no unverified category GUID, no legacy slot replacement and no installable extension while evidence is missing.
- Before an installed test, require independently authorized test environment, compatible signed packages, rollback baseline for the selected device and a plan for preserving the working external EQ. Do not attempt to run both EQs in series or change the daily-use PC's protected-audio policy. Confirm real audio and capture isolation separately. Keep Realtek unchanged.

References:
- https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/usb-2-0-audio-drivers
- https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/implementing-audio-processing-objects
- https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/pin-category-property
- https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/windows-11-apis-for-audio-processing-objects
- https://learn.microsoft.com/en-us/windows-hardware/drivers/install/inf-ddinstall-interfaces-section

Retain the owner's actual endpoint, hardware ID and full INF privately, not in the repository. Do not ask for the already supplied inventory again. No source/runtime changes, package generation, deployment or CI rerun is needed for this evidence checkpoint.


### USB connector category evidence — owner local inventory

The owner built and ran `--list-topology` at 663d177; 36 of 36 endpoint identity/state rows were inspected. Some historical or unavailable endpoints did not expose parent or connector data, so this is not a complete hardware topology proof.

The two active USB headset render/capture endpoints have the same exact PnP immediate parent and connected adapter topology identifier. Their connected adapter parts have different local identifiers and different pin-category GUIDs: KSNODETYPE_SPEAKER (render) versus KSNODETYPE_HEADSET (capture). Both endpoint association property values are wildcard GUIDs; they are not suitable render-only selectors. Microsoft's documented IPart::GetSubType contract explicitly returns the driver-assigned pin category for a connector, so this evidence is stronger than a guessed endpoint name or form factor. Local IDs are not assumed to be KS pin factory indices. No direct KS property request was performed.

Design implication: review a category-specific SPEAKER association for this device's exact hardware ID and shared topology, never a generic USB class or wildcard association. Preserve existing MSFX/MSEP semantics; independently confirm the category at the hardware end of the intended path and scope to all matching pins before treating this as an installable configuration. Unavailable historical siblings, current external EQ references, absent CAPX provisioning and enabled protected-audio override remain unresolved. Do not interpret different categories as proof that capture is unaffected after installation.

No more repeated inventory or standalone DSP compilation is required solely to establish these observed categories. The next gating decision is an authorized isolated deployment environment and applicable signature/extension provisioning, not weakening the existing admission policy. Retain the detailed owner report privately. Actions #177 is pending at the inspected revision; local compilation of the new topology CLI succeeded.

References:
- https://learn.microsoft.com/en-us/windows/win32/api/devicetopology/nf-devicetopology-ipart-getsubtype
- https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/implementing-audio-processing-objects
- https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/pin-category-property


### USB extension design artifact

Actions #177 (50133354041) completed successfully. `USB-ApoExtension.inf.review` is a deliberately non-installable, entirely commented design for the two-package USB render route. It binds the existing component identity and EFX CLSID to the candidate speaker-only FX association and preserves the reviewed inbox SFX/MFX mode and display declarations, since a more specific FX store is selected rather than merged. CAPX user-store provisioning is explicitly unresolved: neither an empty key nor a fabricated static endpoint-bound profile is evidence of access. The template has no owner hardware ID, assigned extension ID or catalog and is not part of any packaging target. No code, audio configuration, trust policy, or deployment changes. References: Microsoft implementing audio processing objects, componentized installation, composite endpoint effect CLSID, and Windows 11 CAPX settings framework. A signed compatible extension and component, isolated test authorization and physical acceptance remain necessary.

### CAPX provisioning design — documented empty user store

Microsoft's Windows 11 APO settings documentation (section Reuse of the WM SFX and MFX APOs) explicitly illustrates context association plus empty User subkey creation. The USB review now records this as the candidate declaration, scoped to SPEAKER and the existing LJ-EQ context. No static profile, advanced data or arbitrary seed is necessary in the design; these packets are endpoint-bound. This resolves the proposed empty-store syntax, not successful provisioning on this USB device. The same reference moves the inbox CAPX association from the root into its context and forbids mixing legacy and CAPX custom property declarations on one endpoint. Validate actual selection and root registration metadata compatibility for this EFX extension before emitting any installable INF. The documented IMMDevice::Activate/IAudioSystemEffectsPropertyStore::OpenUserPropertyStore route already matches the editor's API; access by the installed desktop app and host, including any applicable restricted capability and app identity requirements, remains an independent acceptance gate. Do not work around it with registry/ACL changes. Source: https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/windows-11-apis-for-audio-processing-objects . This is a review-only edit, no runtime or CI change. Next concrete gate: owner-approved isolated Windows test environment and applicable signing authority; do not keep requesting the same local diagnostics or manufacture evidence of deployment.

### EFX streaming and desktop app capability decision

The reviewed USB design now proposes EFX DEFAULT streaming explicitly, only for a verified software endpoint mix. Microsoft documents DEFAULT as the sole EFX streaming mode; a hardware-side mix can make an EFX discovery-only instead. The candidate retains registration metadata at FX\\0 but follows the documented CAPX migration pattern of moving association into the context. It is still a completely commented review artifact, not an installable INF. The USB/EFX combination is not tested on a provisioned host.

A separate desktop-access prerequisite is documented by Microsoft: the app package manifest declares restricted audioDeviceConfiguration capability. The existing NSIS desktop installer and runtime have no demonstrated package identity. A candidate, if required by actual CAPX access testing, is a separately signed identity package with external location (sparse MSIX), retaining NSIS, existing executable paths and current UI. Do not install a package, claim capability entitlement, add a privileged broker, modify the stable executable manifest, or assume that package identity alone grants access. In a separately authorized lab, confirm package identity, non-admin read/write of only our context, absence of capture context and correct audio-graph execution. The CAPX access result on an unprovisioned endpoint cannot determine whether an identity package is needed for the daily-use app.

References:
- https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/pkey-efx-processingmodes-supported-for-streaming
- https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/implementing-audio-processing-objects
- https://learn.microsoft.com/en-us/windows-hardware/drivers/audio/windows-11-apis-for-audio-processing-objects
- https://learn.microsoft.com/en-us/windows/win32/api/mmdeviceapi/nn-mmdeviceapi-iaudiosystemeffectspropertystore
- https://learn.microsoft.com/en-us/windows/apps/desktop/modernize/grant-identity-to-nonpackaged-apps

Stop at the first missing deployment prerequisite. The owner needs an isolated Windows environment with usable USB passthrough or a spare test PC, plus the applicable signing/trust authority. The known nonzero protection override and self-signed production-policy failure are not resolved by further offline tests. Keep the existing working engine and do not repeat the same hardware checks. No runtime changes or CI rerun for this review.
