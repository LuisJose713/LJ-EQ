import SwiftUI
import AppKit
import UniformTypeIdentifiers
import Combine
import ServiceManagement
import Carbon

private enum StudioPalette {
    static let canvas = Color(red:16/255.0,green:18/255.0,blue:22/255.0)
    static let panel = Color(red:25/255.0,green:28/255.0,blue:33/255.0)
    static let edge = Color(red:48/255.0,green:53/255.0,blue:59/255.0)
    static let accent = Color(red:128/255.0,green:203/255.0,blue:183/255.0)
    static let spectrum = Color(red:111/255.0,green:138/255.0,blue:164/255.0)
}

private extension LJBand {
    // Identifiers follow the shared filter ABI. A cut uses Q, never gain.
    static var filterNames: [String] {
        ["Graves","Campana","Agudos","HPF · 12 dB/oct","LPF · 12 dB/oct",
         "Notch","HPF · 24 dB/oct","LPF · 24 dB/oct"]
    }
    var usesQ: Bool { kind != 0 && kind != 2 }
    var fixedGain: Bool { (3...7).contains(kind) }
    var nodeGain: Double { fixedGain ? 0 : gain }
    var shortFilter: String {
        switch kind {
        case 3: return "HP12"
        case 4: return "LP12"
        case 5: return "Notch"
        case 6: return "HP24"
        case 7: return "LP24"
        default: return ""
        }
    }
    var frequencyText: String {
        String(format:hz.rounded() == hz ? "%.0f Hz" : "%.1f Hz",hz)
    }
}

@MainActor final class StudioModel: ObservableObject {
    @Published private(set) var bands: [LJBand] = []
    @Published private(set) var curve: [Double] = []
    private(set) var curveReadout = LJCurveReadout()
    @Published private(set) var phaseCurve: [Double] = []
    @Published private(set) var showPhase = false
    @Published private(set) var hasReference = false
    private var curveSampleCount = 601
    private var graphCompact = false
    private var graphVisible = true
    @Published private(set) var responseRate: UInt32 = 48000
    @Published private(set) var preamp = 0.0
    @Published private(set) var canUndo = false
    @Published private(set) var canRedo = false
    @Published private(set) var bypass = false
    @Published private(set) var domain: UInt32 = 0
    @Published private(set) var activeDomain: UInt32 = 0
    @Published var selection = 0 {
        didSet {
            if oldValue != selection {
                if let engine, bands.indices.contains(selection),
                   ljstudio_selected(engine) != UInt32(selection),
                   ljstudio_select_band(engine,UInt32(selection)) != 0 {
                    saveSession()
                }
                editEpoch &+= 1
                if soloActive, let route { ljroute_stop(route) }
            }
        }
    }
    @Published private(set) var editEpoch: UInt64 = 1
    @Published private(set) var profileTitle = "Personalizado"
    static let musicNames = ["Plano","Rock","Metal","Salsa","Hip-Hop","Jazz","Clásica","Electrónica","Reguetón","Blues","Voces / acústica","Contorno suave","Detalle de guitarra"]
    static let equipmentNames = ["Portátil","Altavoces de escritorio","Audífonos Hi-Fi","Sistema 2.1 · solo EQ","Exterior / PA","Referencia Hi-Fi"]
    @Published var status = "Editor · sin reproducción conectada"
    @Published private(set) var routeState: UInt32 = 0
    @Published private(set) var routeStatus = "Audio del sistema · desconectado"
    @Published private(set) var routeTelemetry = ""
    private var lastEngineReading = LJRouteReading()
    private var lastReductionFrame: UInt64?
    private var lastEngineState: UInt32 = 0
    private var lastEngineRevision: UInt64 = 0
    private var lastEngineRecovery: UInt32 = 0
    func engineReport() -> String {
        let r = lastEngineReading
        return "Stereo: state \(lastEngineState), failure \(r.failure), PCM Hz \(r.sample_rate), frames \(r.frames), limited samples \(r.limited_samples), requested/processed \(lastEngineRevision)/\(r.processed), recoveries \(lastEngineRecovery)"
    }
    @Published var extendedTest = false
    @Published private(set) var continuousAudio = false
    @Published private(set) var soloActive = false
    @Published private(set) var spectrumLeft: [Float] = []
    @Published private(set) var spectrumRight: [Float] = []
    @Published private(set) var spectrumStatus = "Espectro sin señal"
    private var spectrumFrame: UInt64 = 0
    private var recoveryCount: UInt32 = 0
    @Published private(set) var metricLabels = ["—","—","—","—"]
    @Published private(set) var sessionStereoPeaks: [Double] = []
    @Published private(set) var metricLoss = false
    @Published private(set) var metricSegment = false
    @Published private(set) var metricOverflow = false
    private var route: OpaquePointer?
    private var requestedRevision: UInt64 = 0
    private let engine: OpaquePointer?
    private let profileCapacity = Int(ljstudio_profile_capacity())
    private var sessionWritable = true
    private var pendingSave: Task<Void, Never>?
    private var sessionDirty = false
    private let sessionURL: URL?
    private var backupURL: URL? { sessionURL?.appendingPathExtension("bak") }
    init() {
        engine = ljstudio_create()
        let directory = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first?.appendingPathComponent("LJ-EQ", isDirectory: true)
        sessionURL = directory?.appendingPathComponent("LastSession.ljeq")
        if let directory {
            do { try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true) }
            catch { sessionWritable = false; status = "No se pudo preparar el almacenamiento local" }
        }
        restoreSession()
        if let engine { ljstudio_clear_history(engine) }
        refresh()
    }
    deinit { if let route { ljroute_destroy(route) }; if let engine { ljstudio_destroy(engine) } }
    func startAudioLab() { startRoute(solo:false,continuous:false) }
    func startContinuousAudio() { startRoute(solo:false,continuous:true) }
    func startSolo() { startRoute(solo:true,continuous:false) }
    private func startRoute(solo: Bool,continuous: Bool) {
        guard route == nil, !solo || (domain == 0 && bands.indices.contains(selection)) else { return }
        let selected = UInt32(selection)
        let token = editEpoch
        let alert = NSAlert()
        alert.messageText = solo ? "Escuchar banda aislada" : continuous ? "Activar EQ continuo · prueba de estabilidad" : "Prueba de audio nativo"
        let seconds: UInt32 = solo ? 30 : (extendedTest ? 300 : 30)
        alert.informativeText = "Baja el volumen. Tras una comprobación silenciosa, LJ-EQ procesará el audio durante un máximo de \(seconds) segundos. Es una prueba: un fallo puede interrumpir temporalmente el sonido. macOS puede pedir permiso de captura."
        if solo { alert.informativeText += " Escucha aislada a −12 dB; no modifica el perfil guardado." }
        if continuous { alert.informativeText = "Baja el volumen. Tras una comprobación silenciosa, LJ-EQ procesará el audio estéreo sin límite de tiempo hasta que lo detengas o se detecte un fallo. Es una ruta en validación; un fallo puede interrumpir temporalmente el sonido. macOS puede pedir permiso de captura." }
        if continuous {
            alert.informativeText += " Puedes autorizar hasta dos reconexiones al mismo dispositivo, con una nueva comprobación silenciosa. Nunca cambiaremos automáticamente a otro dispositivo ni reanudaremos la captura después del reposo."
            alert.addButton(withTitle:"Activar y reconectar")
            alert.addButton(withTitle:"Activar sin reconexión")
        } else { alert.addButton(withTitle:"Iniciar prueba") }
        alert.addButton(withTitle: "Cancelar")
        let choice = alert.runModal()
        let reconnect = continuous && choice == .alertFirstButtonReturn
        guard (choice == .alertFirstButtonReturn || (continuous && choice == .alertSecondButtonReturn)), route == nil,
              !solo || (token == editEpoch && domain == 0) else { return }
        do {
            let data = try encoded()
            route = data.withUnsafeBytes { bytes in
                let base = bytes.bindMemory(to: CChar.self).baseAddress
                if continuous { return reconnect ? ljroute_start_continuous_recovering(base, UInt32(data.count)) : ljroute_start_continuous(base, UInt32(data.count)) }
                return solo ? ljroute_start_solo(base, UInt32(data.count), selected) : ljroute_start(base, UInt32(data.count), seconds)
            }
            guard route != nil else { routeStatus = "Ruta no disponible · perfil incompatible o limpieza pendiente"; return }
            soloActive = solo; continuousAudio = continuous
            requestedRevision = 1
            spectrumFrame = 0; recoveryCount = 0
            lastReductionFrame = nil
            lastEngineReading = LJRouteReading()
            pollAudio()
        } catch { routeStatus = "No se pudo preparar el perfil" }
    }
    func stopAudio() {
        if let route { ljroute_stop(route); pollAudio() }
    }
    private func clearSpectrum(_ message: String) {
        if !spectrumLeft.isEmpty { spectrumLeft = [] }
        if !spectrumRight.isEmpty { spectrumRight = [] }
        spectrumFrame = 0
        if spectrumStatus != message { spectrumStatus = message }
    }
    func pollAudio(visual: Bool = true) {
        guard let route else { if !sessionStereoPeaks.isEmpty { sessionStereoPeaks=[] }; return }
        ljroute_set_analysis(route,visual ? 1 : 0)
        let state = ljroute_status(route)
        if routeState != state { routeState = state }
        let recovered = ljroute_recoveries(route)
        if recovered != recoveryCount {
            lastReductionFrame = nil
            lastEngineReading = LJRouteReading()
            recoveryCount = recovered; clearSpectrum("Espectro esperando datos")
        }
        var reading = LJRouteReading()
        let hasReading = ljroute_read(route, &reading) != 0
        // The bridge returns a cumulative counter. Keep the warning visible
        // for one second of rendered audio after the last increase.
        if hasReading && routeState == 3 && reading.limited_samples > lastEngineReading.limited_samples {
            lastReductionFrame = reading.frames
        }
        if hasReading { lastEngineReading = reading; lastEngineState = routeState; lastEngineRevision = requestedRevision; lastEngineRecovery = recovered }
        let liveRate: UInt32 = hasReading && routeState == 3 && !soloActive && reading.sample_rate >= 44100 && reading.sample_rate <= 192000 ? reading.sample_rate : 48000
        // A hidden window may consume the final route event before it is shown again.
        // Restore the offline response rate even if visual analysis is suspended.
        if (visual || state == 5 || state == 6) && responseRate != liveRate { responseRate = liveRate; rebuildCurve() }
        var telemetry = ""
        if visual && hasReading && reading.sample_rate > 0 && routeState <= 4 {
            telemetry = String(format: "Ruta PCM Float32 · %.1f kHz · %llu cuadros · %u s restantes",
                Double(reading.sample_rate) / 1000, reading.frames, reading.remaining_seconds)
            if continuousAudio { telemetry = String(format:"PCM Float32 · %.1f kHz · %llu cuadros · continuo",Double(reading.sample_rate)/1000,reading.frames) }
            if routeState == 3, let frame = lastReductionFrame, reading.frames >= frame,
               reading.frames - frame < UInt64(reading.sample_rate) {
                telemetry += " · Limitación reciente · Reduce preamp"
            }
        }
        if routeTelemetry != telemetry { routeTelemetry = telemetry }
        if visual && routeState == 3 {
            var left = [Float](repeating: -100, count: 96), right = left
            var frame: UInt64 = 0, dropped: UInt64 = 0, gaps: UInt64 = 0
            if ljroute_spectrum(route, &left, &right, 96, &frame, &dropped, &gaps) != 0 {
                if frame != spectrumFrame {
                    spectrumFrame = frame
                    if spectrumLeft != left { spectrumLeft = left }
                    if spectrumRight != right { spectrumRight = right }
                }
                let message = dropped > 0 ? "Espectro de salida · pérdidas de análisis" :
                    (gaps > 0 ? "Espectro de salida · L/R · dBFS · reanudado" : "Espectro de salida · L/R · dBFS")
                if spectrumStatus != message { spectrumStatus = message }
            } else { clearSpectrum("Espectro esperando datos") }
        } else { clearSpectrum("Espectro sin señal") }
        var metrics = LJRouteMetrics()
        if visual && routeState == 3 && ljroute_metrics(route, &metrics) != 0 {
            func reading(_ flag: UInt32, _ value: Double) -> String {
                guard metrics.flags & flag != 0 else { return "—" }
                return value.isFinite ? String(format: "%.1f", value) : "−∞"
            }
            let labels = [reading(1, metrics.momentary), reading(2, metrics.short_term),
                reading(4, metrics.integrated), reading(8, max(metrics.peak_l, metrics.peak_r))]
            if metricLabels != labels { metricLabels = labels }
            let loss = metrics.flags & 16 != 0
            if metricLoss != loss { metricLoss = loss }
            let segment = metrics.flags & 64 != 0
            if metricSegment != segment { metricSegment = segment }
            let overflow = metrics.flags & 32 != 0
            if metricOverflow != overflow { metricOverflow = overflow }
            // The bridge reports reconstructed session peaks in dBTP, not
            // instantaneous sample peaks. Never label them as a live meter.
            let peaks = [metrics.peak_l,metrics.peak_r]
            let valid = metrics.flags & 8 != 0 && !metricLoss && peaks.allSatisfy { !$0.isNaN && $0 != .infinity }
            let next = valid ? peaks : []
            if sessionStereoPeaks != next { sessionStereoPeaks=next }
        } else {
            let labels = ["—","—","—","—"]
            if metricLabels != labels { metricLabels = labels }
            if metricLoss { metricLoss = false }
            if metricSegment { metricSegment = false }
            if metricOverflow { metricOverflow = false }
            if !sessionStereoPeaks.isEmpty { sessionStereoPeaks=[] }
        }
        var nextStatus = routeStatus
        switch routeState {
        case 1: nextStatus = recoveryCount > 0 ? "Reconectando al mismo dispositivo · intento \(recoveryCount)/2 · audio original" : "Comprobando salida · música original intacta"
        case 2: nextStatus = "Iniciando DSP · esperando PCM"
        case 3:
            let rev = ljroute_processed(route)
            nextStatus = soloActive ? "Solo de banda · −12 dB · prueba" : (continuousAudio ? "DSP continuo · " : "DSP de prueba · ") + (rev == requestedRevision ? "revisión procesada " + String(rev) : "actualizando filtros")
        case 4: nextStatus = "Deteniendo ruta · restaurando audio"
        case 5, 6:
            let reasons: [UInt32: String] = [
                1: "Permiso, formato o inicio no disponible",
                2: "Captura interrumpida", 3: "Dispositivo o frecuencia cambiaron",
                4: "PCM incompatible", 5: "Reloj de audio inconsistente",
                6: "Perfil rechazado o DSP sin aplicar cambios",
                7: "Limpieza incompleta · reinicia LJ-EQ",
                8: "Sin señal de audio"
            ]
            nextStatus = routeState == 5 ? "Prueba finalizada · confirma audio original" :
                "Ruta detenida · " + (reasons[reading.failure] ?? "Diagnóstico no disponible")
            ljroute_destroy(route); self.route = nil; routeState = 0; soloActive = false; continuousAudio = false
        default: break
        }
        if routeStatus != nextStatus { routeStatus = nextStatus }
    }
    private func submitAudioProfile() {
        guard let route, routeState <= 3 else { return }
        if soloActive { ljroute_stop(route); routeStatus = "Edición detectada · finalizando solo"; return }
        do {
            let data = try encoded()
            let revision = data.withUnsafeBytes { bytes in
                ljroute_submit(route, bytes.bindMemory(to: CChar.self).baseAddress, UInt32(data.count))
            }
            guard revision != 0 else {
                ljroute_stop(route); routeStatus = "Perfil no admitido; deteniendo ruta"; return
            }
            requestedRevision = revision
        } catch { ljroute_stop(route); routeStatus = "No se pudo enviar el perfil; deteniendo ruta" }
    }
    func refresh() {
        guard let engine else { status = "Motor de edición no disponible"; return }
        bands = (0..<ljstudio_count(engine)).compactMap { index in
            var band = LJBand()
            return ljstudio_get(engine, index, &band) != 0 ? band : nil
        }
        let selected = Int(ljstudio_selected(engine))
        if selection != selected { selection = selected }
        let gain = ljstudio_preamp(engine), bypassed = ljstudio_bypass(engine) != 0
        let undo = ljstudio_can_undo(engine) != 0, redo = ljstudio_can_redo(engine) != 0
        let mode = ljstudio_domain(engine), channel = ljstudio_active(engine)
        if preamp != gain { preamp = gain }
        if bypass != bypassed { bypass = bypassed }
        if canUndo != undo { canUndo = undo }
        if canRedo != redo { canRedo = redo }
        if domain != mode { domain = mode }
        if activeDomain != channel { activeDomain = channel }
        rebuildCurve()
        submitAudioProfile()
    }
    private func rebuildCurve() {
        guard graphVisible, let engine else { return }
        let count = UInt32(curveSampleCount)
        var next = [Double](repeating:0,count:curveSampleCount)
        let ok: Bool
        if showPhase && !graphCompact {
            var phase = [Double](repeating:0,count:curveSampleCount)
            ok = ljstudio_render_curve(engine,responseRate,&next,&phase,count) != 0
            phaseCurve = ok ? phase : []
        } else {
            ok = ljstudio_render_curve(engine,responseRate,&next,nil,count) != 0
            if !phaseCurve.isEmpty { phaseCurve = [] }
        }
        curveReadout = ok ? ljstudio_curve_readout(engine,next,count) : LJCurveReadout()
        curve = ok ? next : []
    }
    // Tanto la visibilidad como la escala Retina afectan solo al dibujo.
    func setGraphVisible(_ visible: Bool) {
        guard graphVisible != visible else { return }
        graphVisible = visible
        if visible { rebuildCurve() }
        else if let engine { ljstudio_release_curve_cache(engine) }
    }
    func graphResolution(_ physicalWidth: Double,compact: Bool) {
        let count = Int(ljstudio_curve_samples(physicalWidth))
        guard count != curveSampleCount || compact != graphCompact else { return }
        curveSampleCount = count
        graphCompact = compact
        rebuildCurve()
    }
    @discardableResult
    func change(_ token: UInt64, record: Bool = true, _ update: (inout LJBand) -> Void) -> Bool {
        guard token == editEpoch, let engine, bands.indices.contains(selection), !locked(selection) else { return false }
        let old = bands[selection]
        var band = old; update(&band)
        guard band.hz != old.hz || band.gain != old.gain || band.q != old.q ||
              band.slope != old.slope || band.kind != old.kind || band.enabled != old.enabled else { return false }
        if ljstudio_set_grouped(engine, UInt32(selection), band, record ? 1 : 0) != 0 {
            if profileTitle != "Personalizado" { profileTitle = "Personalizado" }
            refresh(); saveSession(); return true
        } else { status = "Parámetro fuera de rango"; return false }
    }
    func locked(_ index: Int) -> Bool {
        guard let engine, bands.indices.contains(index) else { return false }
        return ljstudio_locked(engine,UInt32(index)) != 0
    }
    func toggleLock() {
        guard route == nil, let engine, bands.indices.contains(selection) else { return }
        let next = !locked(selection)
        guard ljstudio_set_locked(engine,UInt32(selection),next ? 1 : 0) != 0 else {
            status = "No se pudo cambiar el bloqueo de la banda"
            return
        }
        editEpoch &+= 1
        refresh(); saveSession()
        status = next ? "Banda \(selection+1) bloqueada" : "Banda \(selection+1) desbloqueada"
    }
    func changeFilter(_ token: UInt64,_ kind: UInt32) {
        guard kind <= 7, bands.indices.contains(selection), bands[selection].kind != kind else { return }
        change(token) { b in
            let wasCut = b.fixedGain && b.kind != 5
            b.kind = kind
            if b.fixedGain {
                b.gain = 0
                if kind == 5 { b.q = 4 }
                else if !wasCut { b.q = sqrt(0.5) }
            }
        }
    }
    static let layouts = [12,16,20,24,31]
    func resizeBands(_ count: Int) {
        guard let engine, route == nil, Self.layouts.contains(count) else { return }
        if domain == 0 && bands.count == count { return }
        guard ljstudio_resize(engine,UInt32(count)) != 0 else {
            status = "No se pudo adaptar la curva · se conserva el perfil"
            return
        }
        editEpoch &+= 1
        profileTitle = "Personalizado"; refresh(); saveSession()
        status = "\(count) bandas · puedes recuperar la curva anterior con Deshacer"
    }
    func historyStep(_ undo: Bool) {
        // Full snapshots may contain a different dynamic bank. Do not
        // attempt to change that bank while a physical generation is active.
        guard route == nil, let engine else { return }
        guard (undo ? ljstudio_undo(engine) : ljstudio_redo(engine)) != 0 else { return }
        editEpoch &+= 1; profileTitle = "Personalizado"; refresh(); saveSession()
    }
    func togglePhase() { showPhase.toggle(); rebuildCurve() }
    func storeReference() {
        guard let engine, ljstudio_store_reference(engine) != 0 else { return }
        hasReference = ljstudio_has_reference(engine) != 0
        status = "Referencia A guardada en esta sesión"
    }
    func compareReference() {
        // Complete snapshots may alter immutable dynamic settings; switch offline.
        guard route == nil, let engine, ljstudio_compare_reference(engine) != 0 else { return }
        editEpoch &+= 1; profileTitle = "Personalizado"; refresh(); saveSession()
        status = "Referencias A/B intercambiadas"
    }
    func abLevelReport() -> String {
        var report = LJABLevel()
        guard let engine, ljstudio_estimate_ab(engine,responseRate,&report) != 0 else {
            return "Requiere dos perfiles estéreo enlazados, EQ activo, controles estéreo neutros y sin dinámica activa. No se cambió ningún ajuste."
        }
        var text = String(format:"Diferencia B - A: %+.2f dB\nPreamp sugerido A: %+.2f dB\nPreamp sugerido B: %+.2f dB\n",report.difference_db,report.reference_preamp,report.current_preamp)
        if report.feasible == 0 { text += "\nFuera del rango de preamp: no aplicar estos valores." }
        text += "\nEstimación de energía con ruido rosa (20 Hz–20 kHz), no medición LUFS. No cambia el volumen ni las referencias."
        return text
    }
    func spectrumAdviceReport() -> String {
        guard let route, routeState == 3, !soloActive else {
            return "No hay una captura válida de música. Utiliza una ruta de medición existente. Audio sin cambios."
        }
        var left = [Float](repeating:-100,count:96), right = left
        var frame: UInt64 = 0, dropped: UInt64 = 0, gaps: UInt64 = 0
        var report = LJSpectrumAdvice()
        guard ljroute_spectrum(route,&left,&right,96,&frame,&dropped,&gaps) != 0,
              frame != 0, dropped == 0, gaps == 0,
              ljstudio_spectrum_advice(left,right,96,&report) != 0 else {
            return "No hay una captura válida sin pérdidas. Audio sin cambios."
        }
        guard report.signal != 0 else { return "Señal demasiado débil para describir esta captura. Audio sin cambios." }
        return String(format:"Máximo espectral L: %.1f dBFS\nMáximo espectral R: %.1f dBFS\nIntervalo visual más destacado: %.0f–%.0f Hz\n\nÚltima captura disponible, no una medición de toda la canción. Los intervalos visuales pueden compartir bins, especialmente en graves. No es potencia integrada, pico real ni diagnóstico de balance. Ningún ajuste aplicado.",report.left_db,report.right_db,report.lo_hz,report.hi_hz)
    }
    func audioAdviceReport() -> String {
        var report = LJAudioAdvice()
        guard let engine, ljstudio_advisor(engine,responseRate,&report) != 0 else {
            return "El análisis inicial requiere EQ activo, estéreo enlazado, controles estéreo neutros y una respuesta válida. No se ha cambiado tu configuración."
        }
        var text = String(format:"Pico teórico del EQ: %+.1f dB\nPreamp actual: %+.1f dB\nPreamp sugerido: %+.1f dB\n",report.eq_peak_db,report.current_preamp_db,report.recommended_preamp_db)
        if report.strongest_boost_db > 0 {
            text += String(format:"\nMayor realce configurado: %.0f Hz (%+.1f dB).\n",report.strongest_boost_hz,report.strongest_boost_db)
        }
        if report.margin_limited != 0 { text += "\nMargen estimado insuficiente incluso a -24 dB; reduce los realces." }
        text += "\n\nAnálisis estático del perfil, no de la canción ni del pico real. No incluye dinámica, acústica ni nivel de salida. No se aplicó ningún cambio."
        return text
    }
    func autoHeadroom() {
        guard !bypass else { status = "Desactiva Bypass para calcular el margen"; return }
        guard !soloActive, domain == 0 || route == nil else {
            status = "Detén la escucha de prueba antes de ajustar esta curva"; return
        }
        var result = LJPreampResult()
        guard let engine, ljstudio_auto_preamp(engine,responseRate,&result) != 0 else {
            status = "No se pudo estimar el margen de esta curva"; return
        }
        if result.changed != 0 {
            editEpoch &+= 1
            profileTitle = "Personalizado"; refresh(); saveSession()
        }
        if result.limited != 0 {
            status = "Margen insuficiente incluso a −24 dB · reduce los realces"
        } else {
            let action = result.changed != 0 ? "ajustado" : "sin cambios"
            status = String(format:"Preamp %@ · %+.1f dB · margen estimado",action,result.preamp_db)
        }
    }
    func editStereo() {
        guard let engine, domain == 0 else { return }
        var mode: UInt32 = 0, width: UInt32 = 100
        var balance: Int32 = 0
        guard ljstudio_stereo_get(engine,&mode,&balance,&width) != 0 else { return }
        let alert = NSAlert()
        alert.messageText = "Estéreo"
        alert.informativeText = "Balance: −100 a 100 · Ancho: 0 a 150 %"
        let stack = NSStackView(); stack.orientation = .vertical; stack.alignment = .leading; stack.spacing = 8
        let menu = NSPopUpButton(frame:.zero,pullsDown:false)
        menu.addItems(withTitles:["Estéreo","Mono","Solo izquierda","Solo derecha","Intercambiar L/R"])
        menu.selectItem(at:Int(mode))
        let balanceInput = NSTextField(string:String(balance)), widthInput = NSTextField(string:String(width))
        for (name,control) in [("Modo",menu as NSView),("Balance",balanceInput as NSView),("Ancho (%)",widthInput as NSView)] {
            let row = NSStackView(); row.orientation = .horizontal; row.spacing = 10
            let label = NSTextField(labelWithString:name); label.widthAnchor.constraint(equalToConstant:100).isActive = true
            control.widthAnchor.constraint(equalToConstant:160).isActive = true
            row.addArrangedSubview(label); row.addArrangedSubview(control); stack.addArrangedSubview(row)
        }
        stack.frame = NSRect(x:0,y:0,width:290,height:95); alert.accessoryView = stack
        alert.addButton(withTitle:"Guardar"); alert.addButton(withTitle:"Cancelar")
        let token = editEpoch
        guard alert.runModal() == .alertFirstButtonReturn, token == editEpoch else { return }
        guard let b = Int32(balanceInput.stringValue.trimmingCharacters(in:.whitespacesAndNewlines)),
              let w = UInt32(widthInput.stringValue.trimmingCharacters(in:.whitespacesAndNewlines)),
              (-100...100).contains(b), w <= 150,
              menu.indexOfSelectedItem >= 0,
              ljstudio_stereo_set(engine,UInt32(menu.indexOfSelectedItem),b,w) != 0 else {
            status = "Estéreo sin cambios · balance de −100 a 100 y ancho de 0 a 150 %"
            return
        }
        profileTitle = "Personalizado"; refresh(); saveSession(); status = "Ajustes estéreo aplicados"
    }
    func editPreamp(_ token: UInt64, _ gain: Double) {
        guard token == editEpoch else { return }
        setPreamp(gain)
    }
    @discardableResult
    func editMasterGain(_ token: UInt64, _ gain: Double, record: Bool) -> Bool {
        guard token == editEpoch, (domain == 0 || route == nil), !bypass, !soloActive, let engine,
              gain.isFinite, (-24.0...0.0).contains(gain), gain != preamp,
              ljstudio_set_preamp_grouped(engine,gain,record ? 1 : 0) != 0 else { return false }
        profileTitle = "Personalizado"; refresh(); saveSession()
        return true
    }
    func setPreamp(_ gain: Double) {
        guard let engine, ljstudio_set_preamp(engine, gain) != 0 else { return }
        profileTitle = "Personalizado"; refresh(); saveSession()
    }
    func setBypass(_ value: Bool) {
        guard let engine, ljstudio_set_bypass(engine, value ? 1 : 0) != 0 else { return }
        refresh(); saveSession()
    }
    func setDomain(_ value: UInt32) {
        guard let engine, value != domain else { return }
        if domain != 0 && value == 0 {
            let alert = NSAlert()
            alert.messageText = "Vincular curvas estéreo"
            alert.informativeText = "Se conservará la curva primaria (Izquierda o Mid). Guarda un perfil antes si quieres mantener ambas."
            alert.addButton(withTitle: "Cambiar"); alert.addButton(withTitle: "Cancelar")
            guard alert.runModal() == .alertFirstButtonReturn else { return }
        }
        guard ljstudio_set_domain(engine, value) != 0 else { return }
        editEpoch &+= 1; profileTitle = "Personalizado"; refresh(); saveSession()
    }
    func selectDomain(_ value: UInt32) {
        guard value != activeDomain, let engine, ljstudio_select_domain(engine, value) != 0 else { return }
        editEpoch &+= 1; profileTitle = "Personalizado"; refresh(); saveSession()
    }
    func applyPreset(_ family: UInt32, _ index: UInt32) {
        let names = family == 0 ? Self.musicNames : Self.equipmentNames
        guard family <= 1, names.indices.contains(Int(index)), let engine,
              ljstudio_preset(engine, family, index) != 0 else {
            status = "Perfil no disponible"; return
        }
        editEpoch &+= 1; profileTitle = names[Int(index)]
        // refresh submits the current profile exactly once.
        refresh(); saveSession()
        status = "Perfil aplicado a la curva seleccionada"
    }
    func applyCrossfeed(_ level: UInt32) {
        guard route == nil, let engine, domain == 0, !bypass, bands.indices.contains(selection) else { return }
        var slot: UInt32 = 0
        guard ljstudio_crossfeed(engine,level,UInt32(selection),&slot) != 0 else {
            status = "Crossfeed requiere estéreo enlazado activo, sin dinámica y una banda libre o neutra · EQ sin cambios"
            return
        }
        editEpoch &+= 1; profileTitle = "Crossfeed"
        refresh(); selection = Int(slot); saveSession()
        status = "Crossfeed · Perfil M/S preparado · EQ conservado · Deshacer antes de cambiar intensidad"
    }
    func applyVocalPreset(_ mode: UInt32, intensity: UInt32 = 100) {
        guard route == nil, let engine, bands.indices.contains(selection), mode <= 3, (1...100).contains(intensity), mode >= 2 || intensity == 100 else { return }
        let natural = mode >= 2
        let focus = mode == 1 || mode == 3
        let name = (focus ? "Enfocar voz" : "Atenuar voz") + (natural ? " · natural \(intensity) %" : " (centro)")
        let alert = NSAlert()
        alert.messageText = name
        alert.informativeText = natural
            ? "Crea un perfil Mid/Side con atenuación suave de medios y conserva margen de preamp. Reemplaza el perfil y la dinámica actuales. No separa voces; Deshacer recupera el perfil anterior."
            : "Cambia a Mid/Side y reemplaza el perfil actual, incluida la dinámica. No separa voces con IA; Deshacer recupera el perfil anterior."
        alert.addButton(withTitle:"Aplicar"); alert.addButton(withTitle:"Cancelar")
        guard alert.runModal() == .alertFirstButtonReturn, route == nil, bands.indices.contains(selection) else { return }
        let ok = natural ? ljstudio_vocal_intensity(engine,mode,UInt32(selection),intensity) : ljstudio_vocal_preset(engine,mode,UInt32(selection))
        guard ok != 0 else { return }
        editEpoch &+= 1; profileTitle = natural ? name : (focus ? "Enfocar voz" : "Atenuar voz")
        refresh(); saveSession(); status = natural ? "Perfil natural Mid/Side · medios suavizados · no separa instrumentos" : "Perfil Mid/Side aplicado · aislamiento aproximado del centro"
    }
    func reset() {
        guard route == nil else { status = "Detén la prueba antes de restablecer el perfil completo"; return }
        guard let engine, ljstudio_reset(engine) != 0 else { return }
        editEpoch &+= 1; profileTitle = "Plano"; refresh(); saveSession()
    }
    func dynamicLabel(_ slot: UInt32) -> String? {
        var band = LJDynamicBand()
        guard let engine, ljstudio_dynamic_get(engine,slot,&band) != 0 else { return nil }
        let name = String(format:"%02u · %.1f Hz",slot+1,band.hz)
        return band.enabled != 0 ? name + " · Activa" : name
    }
    func editDynamic(_ slot: UInt32) {
        guard route == nil, let engine else { status = "Detén la prueba para modificar el banco dinámico"; return }
        var band = LJDynamicBand()
        guard ljstudio_dynamic_get(engine,slot,&band) != 0 else { return }
        let token = editEpoch
        let alert = NSAlert()
        alert.messageText = "Banda dinámica \(slot+1) · estéreo enlazado"
        alert.informativeText = "La atenuación depende del nivel de señal. Los cambios se aplican al iniciar una nueva ruta."
        let stack = NSStackView(); stack.orientation = .vertical; stack.alignment = .leading; stack.spacing = 8
        let active = NSButton(checkboxWithTitle: "Filtro dinámico activo", target: nil, action: nil)
        active.state = band.enabled != 0 ? .on : .off
        stack.addArrangedSubview(active)
        let fields = [("Frecuencia · 20 a 20 000 Hz",band.hz),("Q · 0,25 a 10",band.q),("Umbral · −80 a −6 dBFS",band.threshold),("Rango · −24 a 0 dB",band.range),("Ataque · 1 a 200 ms",band.attack),("Liberación · 10 a 2000 ms",band.release)]
        var inputs: [NSTextField] = []
        for (name,value) in fields {
            let row = NSStackView(); row.orientation = .horizontal; row.spacing = 10
            let label = NSTextField(labelWithString: name)
            label.widthAnchor.constraint(equalToConstant: 185).isActive = true
            let input = NSTextField(string: String(value))
            input.setAccessibilityLabel(name)
            input.widthAnchor.constraint(equalToConstant: 110).isActive = true
            row.addArrangedSubview(label); row.addArrangedSubview(input)
            stack.addArrangedSubview(row); inputs.append(input)
        }
        stack.frame = NSRect(x:0,y:0,width:310,height:210)
        alert.accessoryView = stack
        alert.addButton(withTitle: "Guardar"); alert.addButton(withTitle: "Cancelar")
        guard alert.runModal() == .alertFirstButtonReturn, token == editEpoch, route == nil else { return }
        let values = inputs.compactMap { Double($0.stringValue.trimmingCharacters(in:.whitespacesAndNewlines).replacingOccurrences(of: ",", with: ".")) }
        guard values.count == 6, values.allSatisfy({ $0.isFinite }) else { status = "Valores dinámicos no válidos"; return }
        band.hz = values[0]; band.q = values[1]; band.threshold = values[2]; band.range = values[3]
        band.attack = values[4]; band.release = values[5]; band.enabled = active.state == .on ? 1 : 0
        guard ljstudio_dynamic_set(engine,slot,band) != 0 else {
            status = "Dinámica fuera de rango · ajustes anteriores conservados"; return
        }
        profileTitle = "Personalizado"
        refresh(); saveSession(); status = "Filtro dinámico guardado · se aplicará en la próxima ruta"
    }
    private func encoded() throws -> Data {
        guard let engine else { throw CocoaError(.fileWriteUnknown) }
        var buffer = [CChar](repeating: 0, count: profileCapacity)
        let size = ljstudio_export(engine, &buffer, UInt32(buffer.count))
        guard size > 0 else { throw CocoaError(.fileWriteUnknown) }
        return buffer.withUnsafeBytes { Data($0.prefix(Int(size))) }
    }
    private func importData(_ data: Data) throws {
        guard let engine, !data.isEmpty, data.count <= profileCapacity else { throw CocoaError(.fileReadCorruptFile) }
        let success = data.withUnsafeBytes { bytes in
            ljstudio_import(engine, bytes.bindMemory(to: CChar.self).baseAddress, UInt32(data.count))
        }
        guard success != 0 else { throw CocoaError(.fileReadCorruptFile) }
    }
    private func readBounded(_ url: URL) throws -> Data {
        let info = try url.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey])
        guard info.isRegularFile == true, info.isSymbolicLink != true,
              let size = info.fileSize, size > 0, size <= profileCapacity else {
            throw CocoaError(.fileReadCorruptFile)
        }
        let handle = try FileHandle(forReadingFrom: url)
        defer { try? handle.close() }
        let data = try handle.read(upToCount: profileCapacity + 1) ?? Data()
        guard data.count == size, !data.isEmpty, data.count <= profileCapacity else { throw CocoaError(.fileReadCorruptFile) }
        return data
    }
    private func validated(_ data: Data) -> Bool {
        guard !data.isEmpty, data.count <= profileCapacity, let probe = ljstudio_create() else { return false }
        defer { ljstudio_destroy(probe) }
        return data.withUnsafeBytes { bytes in
            ljstudio_import(probe, bytes.bindMemory(to: CChar.self).baseAddress, UInt32(data.count)) != 0
        }
    }
    private func exists(_ url: URL) -> Bool {
        // Include dangling symbolic links rather than treating them as missing.
        if FileManager.default.fileExists(atPath: url.path) { return true }
        return (try? FileManager.default.destinationOfSymbolicLink(atPath: url.path)) != nil
    }
    private func restoreSession() {
        guard sessionWritable, let url = sessionURL, let backup = backupURL else { return }
        if exists(url), let data = try? readBounded(url), validated(data) {
            do { try importData(data); status = "Sesión recuperada · audio no conectado"; return }
            catch { sessionWritable = false; status = "No se pudo restaurar la sesión"; return }
        }
        if !exists(url) && !exists(backup) { return }
        guard let recovered = try? readBounded(backup), validated(recovered) else {
            sessionWritable = false
            status = "Sesión sin copia válida · originales conservados. Guarda un perfil aparte."
            return
        }
        do {
            try importData(recovered)
            if exists(url) {
                // Archive only a bounded regular file, never a link or an
                // oversized file. Preserve the original if archiving fails.
                let damaged = try readBounded(url)
                let archive = url.appendingPathExtension("damaged-" + UUID().uuidString)
                try damaged.write(to: archive, options: .withoutOverwriting)
            }
            try recovered.write(to: url, options: .atomic)
            status = "Sesión reparada desde copia válida · audio no conectado"
        } catch {
            sessionWritable = false
            status = "Copia recuperada en memoria · original conservado. Guarda un perfil aparte."
        }
    }
    private func saveSession() {
        guard sessionWritable, sessionURL != nil else { return }
        sessionDirty = true
        pendingSave?.cancel()
        // Keep filesystem writes away from each individual slider update.
        pendingSave = Task { @MainActor [weak self] in
            do { try await Task.sleep(nanoseconds: 350_000_000) }
            catch { return }
            self?.flushSession()
        }
    }
    func flushSession() {
        pendingSave?.cancel(); pendingSave = nil
        guard sessionDirty, sessionWritable, let url = sessionURL, let backup = backupURL else { return }
        do {
            let next = try encoded()
            guard validated(next) else { throw CocoaError(.fileWriteUnknown) }
            if exists(url) {
                let previous = try readBounded(url)
                guard validated(previous) else { throw CocoaError(.fileReadCorruptFile) }
                if previous == next {
                    if !exists(backup) { try previous.write(to: backup, options: .atomic) }
                    sessionDirty = false; return
                }
                if exists(backup) {
                    let prior = try readBounded(backup)
                    guard validated(prior) else { throw CocoaError(.fileReadCorruptFile) }
                }
                try previous.write(to: backup, options: .atomic)
            } else if !exists(backup) {
                try next.write(to: backup, options: .atomic)
            } else {
                guard validated(try readBounded(backup)) else { throw CocoaError(.fileReadCorruptFile) }
            }
            try next.write(to: url, options: .atomic)
            sessionDirty = false
        } catch { status = "No se pudo guardar la sesión · datos originales conservados" }
    }
    func openProfile() {
        guard route == nil else { status = "Detén la prueba antes de abrir un perfil completo"; return }
        let panel = NSOpenPanel(); panel.allowedContentTypes = [UTType(filenameExtension: "ljeq") ?? .data]
        panel.allowsMultipleSelection = false
        guard panel.runModal() == .OK, let url = panel.url else { return }
        do { try importData(readBounded(url)); editEpoch &+= 1; profileTitle = "Personalizado"; refresh(); saveSession(); status = "Perfil cargado · audio no conectado" }
        catch { status = "Perfil inválido; ajustes actuales conservados" }
    }
    func saveProfile() {
        let panel = NSSavePanel(); panel.allowedContentTypes = [UTType(filenameExtension: "ljeq") ?? .data]
        panel.nameFieldStringValue = "Mi sonido.ljeq"
        guard panel.runModal() == .OK, let url = panel.url else { return }
        do { try encoded().write(to: url, options: .atomic); status = "Perfil guardado" }
        catch { status = "No se pudo guardar el perfil" }
    }
}

@MainActor final class HiFiWorkspaceModel: ObservableObject {
    private let handle = ljhifi_create()
    @Published private(set) var mode: UInt32 = 0
    @Published private(set) var role: UInt32 = 6
    @Published private(set) var roles: UInt32 = 3
    @Published private(set) var band: UInt32 = 0
    @Published private(set) var epoch: UInt64 = 0
    @Published private(set) var preamp = 0.0
    @Published private(set) var bypass = false
    @Published private(set) var bands: [LJBand] = []
    @Published var status = "Editor de perfiles · audio físico desconectado"
    @Published private(set) var checking = false
    @Published private(set) var checkStatus = "Comprueba la salida antes de usar Hi-Fi"
    private var lastHiFiReading = LJRouteReading()
    private var lastHiFiState: UInt32 = 0
    private var lastHiFiRevision: UInt64 = 0
    private var lastHiFiOutputs = 0
    func engineReport() -> String {
        let r = lastHiFiReading
        return "Hi-Fi: state \(lastHiFiState), failure \(r.failure), PCM Hz \(r.sample_rate), frames \(r.frames), outputs \(lastHiFiOutputs), requested/processed \(lastHiFiRevision)/\(r.processed)"
    }
    private var checkRoute: OpaquePointer?
    private var checkCancelled = false
    private var toneRole: Int?
    @Published private(set) var audibleTrial = false
    @Published private(set) var continuousHiFi = false
    @Published private(set) var liveEditing = false
    private var requestedHiFiRevision: UInt64 = 0
    private var restoredWorkspace = false
    private var observedIdentity: Data?
    var canPlayAudible: Bool { !checking && observedIdentity != nil && confirmedRoles.count == outputCount && pendingListeningRole == nil }
    @Published private(set) var pendingListeningRole: Int?
    @Published private(set) var confirmedRoles: Set<Int> = []
    @Published private(set) var channelMap: [UInt32] = [0,1,255,255,255,255]
    @Published private(set) var checkPeaks: [Float] = []
    var outputCount: Int { [2,3,4,4,5,6][Int(mode)] }
    private func resetMap() {
        let active = (0..<6).filter { roles & (UInt32(1) << UInt32($0)) != 0 }
        channelMap = Array(repeating:255,count:6)
        for (slot,role) in active.enumerated() { channelMap[role] = UInt32(slot) }
        invalidateCheck()
    }
    private func invalidateCheck() {
        pendingListeningRole = nil; confirmedRoles = []; observedIdentity = nil
        checkPeaks = []
        checkStatus = "Comprueba la salida para esta configuración"
    }
    func assignChannel(_ role: Int,_ slot: UInt32) {
        guard !checking,channelMap.indices.contains(role),channelMap[role] != 255,slot < UInt32(outputCount),
              let other = channelMap.firstIndex(of:slot) else { return }
        channelMap.swapAt(role,other)
        invalidateCheck()
    }
    init() { refresh(); resetMap() }
    deinit { if let checkRoute { ljroute_destroy(checkRoute) }; if let handle { ljhifi_destroy(handle) } }
    func startCheck() {
        guard checkRoute == nil else { return }
        pendingListeningRole = nil; toneRole = nil
        let alert = NSAlert()
        alert.messageText = "Comprobar salida Hi-Fi"
        alert.informativeText = "La prueba procesa audio durante cinco segundos, sin enviar la señal procesada a los altavoces ni silenciar la reproducción original. macOS puede solicitar permiso de captura. El resultado no confirma la asignación física de altavoces."
        alert.addButton(withTitle: "Comprobar")
        alert.addButton(withTitle: "Cancelar")
        guard alert.runModal() == .alertFirstButtonReturn, checkRoute == nil else { return }
        guard let handle else { return }
        var profile = [CChar](repeating:0,count:32768)
        let length = ljhifi_export(handle,&profile,UInt32(profile.count))
        guard length > 0 else { checkStatus = "Perfil Hi-Fi no válido"; return }
        let route = profile.withUnsafeBufferPointer { bytes in
            channelMap.withUnsafeBufferPointer { slots in
                ljroute_start_hifi_profile_check(bytes.baseAddress,length,slots.baseAddress,UInt32(slots.count))
            }
        }
        guard let route else { checkStatus = "Ruta ocupada, perfil o asignación no disponible"; return }
        checkPeaks = []
        checkRoute = route; checkCancelled = false; checking = true
        checkStatus = "Comprobando dispositivo y formato…"
    }
    func startAudibleTrial(continuous: Bool = false) {
        guard canPlayAudible,let identity = observedIdentity,let handle else { return }
        let map = channelMap, selectedMode = mode
        let alert = NSAlert()
        alert.messageText = continuous ? "Hi-Fi · activar continuo" : "Hi-Fi · comprobación audible"
        alert.informativeText = "Baja el volumen y reproduce una fuente estéreo en los canales 1 y 2. Tras cinco segundos de comprobación silenciosa, LJ-EQ redistribuirá el audio a tus altavoces confirmados durante 30 segundos. El audio original se silencia temporalmente; la ruta termina si cambia el dispositivo o aparecen canales adicionales activos. Los ajustes permanecen fijos durante esta prueba."
        if continuous { alert.informativeText = "Baja el volumen. Tras cinco segundos de comprobación silenciosa, se activará Hi-Fi sin límite de tiempo. Podrás editar las bandas, preamp y bypass en vivo. Para cambiar el dispositivo o mapa, detén el motor primero. La ruta está en validación física." }
        alert.addButton(withTitle:continuous ? "Activar" : "Iniciar prueba")
        alert.addButton(withTitle:"Cancelar")
        guard alert.runModal() == .alertFirstButtonReturn,canPlayAudible,mode == selectedMode,channelMap == map,observedIdentity == identity else { return }
        var profile = [CChar](repeating:0,count:32768)
        let length = ljhifi_export(handle,&profile,UInt32(profile.count))
        guard length > 0 else { checkStatus = "Perfil Hi-Fi no válido"; return }
        let mask = confirmedRoles.reduce(UInt32(0)) { $0 | (UInt32(1) << UInt32($1)) }
        let route = profile.withUnsafeBufferPointer { bytes in
            map.withUnsafeBufferPointer { slots in
                identity.withUnsafeBytes { key in
                    if continuous { return ljroute_start_hifi_continuous(bytes.baseAddress,length,slots.baseAddress,UInt32(slots.count),key.bindMemory(to:CChar.self).baseAddress,UInt32(identity.count),mask) }
                    return ljroute_start_hifi_audible(bytes.baseAddress,length,slots.baseAddress,UInt32(slots.count),
                        key.bindMemory(to:CChar.self).baseAddress,UInt32(identity.count),mask)
                }
            }
        }
        guard let route else { checkStatus = "Ruta ocupada o confirmación incompatible"; return }
        checkRoute = route; checkCancelled = false; checking = true; audibleTrial = true
        continuousHiFi = continuous; liveEditing = false; requestedHiFiRevision = 0
        toneRole = nil; checkPeaks = []; checkStatus = "Comprobando Hi-Fi antes de activar el sonido…"
    }
    func playChannel(_ role: Int) {
        guard checkRoute == nil, channelMap.indices.contains(role), channelMap[role] < UInt32(outputCount) else { return }
        let selectedMode = mode, slot = channelMap[role]
        let alert = NSAlert()
        alert.messageText = "Identificar altavoz"
        alert.informativeText = "Reduce primero el volumen de tus altavoces. Se emitirá un tono de un segundo a nivel digital de -40 dBFS, únicamente por el canal seleccionado. No cambia el volumen ni captura música. Comprueba qué altavoz suena."
        alert.addButton(withTitle:"Reproducir tono")
        alert.addButton(withTitle:"Cancelar")
        guard alert.runModal() == .alertFirstButtonReturn,checkRoute == nil,mode == selectedMode,channelMap[role] == slot else { return }
        guard let route = ljroute_start_channel_tone(UInt32(outputCount),slot,role >= 4 ? 1 : 0) else { checkStatus = "Salida ocupada o no disponible"; return }
        pendingListeningRole = nil; confirmedRoles.remove(role)
        checkRoute = route; toneRole = role; checkCancelled = false; checking = true
        checkPeaks = []; checkStatus = "Preparando tono del canal \(slot+1)…"
    }
    func confirmListening(_ role: Int,_ heard: Bool) {
        guard !checking,pendingListeningRole == role,observedIdentity != nil else { return }
        pendingListeningRole = nil
        if heard {
            confirmedRoles.insert(role)
            checkStatus = "Confirmados por ti: \(confirmedRoles.count)/\(outputCount) · última salida comprobada"
        } else {
            confirmedRoles.remove(role)
            checkStatus = "Canal no confirmado · revisa el cableado o cambia la asignación"
        }
    }
    func stopCheck() {
        if let checkRoute { checkCancelled = true; liveEditing = false; ljroute_stop(checkRoute); checkStatus = "Cerrando ruta…" }
    }
    func pollCheck(visual: Bool = true) {
        guard let route = checkRoute else { return }
        let state = ljroute_status(route)
        let editing = !checkCancelled && continuousHiFi && ljroute_hifi_edit_ready(route) != 0
        if liveEditing != editing { liveEditing = editing }
        var reading = LJRouteReading()
        if ljroute_read(route,&reading) != 0 { lastHiFiReading = reading; lastHiFiState = state; lastHiFiRevision = requestedHiFiRevision; lastHiFiOutputs = outputCount }
        var peaks = [Float](repeating:0,count:6)
        var channels: UInt32 = 0
        if ((visual && state == 3) || (state == 5 && reading.processed == 1 && !checkCancelled)),
           ljroute_hifi_peaks(route,&peaks,6,&channels) != 0 && channels >= 2 && channels <= 6 {
            let next = Array(peaks.prefix(Int(channels)))
            if checkPeaks != next { checkPeaks = next }
        } else if !checkPeaks.isEmpty { checkPeaks = [] }
        // Publish only changed status strings, preserving terminal events.
        var nextStatus = checkStatus
        switch state {
        case 1: nextStatus = audibleTrial ? "Hi-Fi · preparando ruta verificada…" : toneRole == nil ? "Comprobando dispositivo y formato…" : "Preparando tono…"
        case 2,3:
            if let role = toneRole {
                nextStatus = "Identificando canal \(channelMap[role]+1)…"
            } else {
                if continuousHiFi && liveEditing {
                    nextStatus = String(format:"Hi-Fi continuo · %.1f kHz · %@",Double(reading.sample_rate)/1000,reading.processed == requestedHiFiRevision ? "EQ aplicado" : "Actualizando EQ")
                } else { nextStatus = String(format:audibleTrial ? "Hi-Fi · validación en curso · %.1f kHz · %llu cuadros · %u s" : "Diagnóstico silencioso · %.1f kHz · %llu cuadros · %u s",
                    Double(reading.sample_rate)/1000,reading.frames,reading.remaining_seconds) }
            }
        case 4: nextStatus = "Cerrando diagnóstico…"
        case 5,6:
            if state == 5 && reading.processed == 1 && !checkCancelled {
                var identity = [CChar](repeating:0,count:4096)
                let count = ljroute_checked_identity(route,&identity,4096)
                if count > 0 {
                    let next = identity.withUnsafeBytes { Data($0.prefix(Int(count))) }
                    if observedIdentity != next { confirmedRoles = []; observedIdentity = next }
                    pendingListeningRole = toneRole
                    nextStatus = audibleTrial ? "Prueba terminada · verifica sonido y retorno del audio original" : toneRole == nil ? "Formato compatible · confirmados por ti: \(confirmedRoles.count)/\(outputCount)" : "¿Sonó únicamente el altavoz indicado?"
                } else {
                    invalidateCheck(); nextStatus = "No se pudo comprobar la identidad de la salida"
                }
            } else if state == 5 {
                pendingListeningRole = nil; nextStatus = "Diagnóstico cancelado"
            } else {
                let reasons: [UInt32:String] = [1:"Permiso, formato o dispositivo incompatible",2:"Captura detenida",3:"Salida modificada",4:"Búfer PCM incompatible",5:"Reloj inconsistente",6:"El DSP no confirmó el cambio de EQ",7:"Limpieza incompleta · reinicia LJ-EQ",8:"No se recibieron cuadros PCM",9:"La entrada contiene canales adicionales activos o PCM inválido; usa una fuente estéreo en canales 1 y 2"]
                invalidateCheck(); nextStatus = "Diagnóstico no superado · " + (reasons[reading.failure] ?? "Error de ruta")
            }
            ljroute_destroy(route); checkRoute = nil; checking = false; toneRole = nil; audibleTrial = false; continuousHiFi = false; liveEditing = false
        default: break
        }
        if checkStatus != nextStatus { checkStatus = nextStatus }
    }
    private func refresh() {
        guard let handle else { status = "Editor no disponible"; return }
        mode = ljhifi_mode(handle); role = ljhifi_role(handle); roles = ljhifi_roles(handle); band = ljhifi_band(handle)
        epoch = ljhifi_epoch(handle); preamp = ljhifi_preamp(handle); bypass = ljhifi_bypass(handle) != 0
        bands = (0..<16).compactMap { i in var b = LJBand(); return ljhifi_get(handle, UInt32(i), &b) != 0 ? b : nil }
    }
    func selectMode(_ i: UInt32) { guard !checking else { return }; if let handle, ljhifi_select_mode(handle,i) != 0 { refresh(); resetMap() } }
    func selectRole(_ i: UInt32) { if let handle, ljhifi_select_role(handle,i) != 0 { refresh() } }
    func selectBand(_ i: UInt32) { if let handle, ljhifi_select_band(handle,i) != 0 { refresh() } }
    func edit(_ token: UInt64,_ field: UInt32,_ value: Double) {
        guard !checking || liveEditing else { return }; if let handle, ljhifi_edit(handle,token,field,value) != 0 { refresh(); if liveEditing { submitLiveEQ() } else { invalidateCheck() } }
    }
    func reset() { guard !checking || liveEditing else { return }; if let handle, ljhifi_reset(handle,mode,role) != 0 { refresh(); if liveEditing { submitLiveEQ() } else { invalidateCheck() } } }
    private func submitLiveEQ() {
        guard let handle,let route = checkRoute,liveEditing else { return }
        var profile = [CChar](repeating:0,count:32768)
        let length = ljhifi_export(handle,&profile,UInt32(profile.count))
        let rev = length > 0 ? ljroute_hifi_submit(route,&profile,length) : 0
        if rev == 0 { stopCheck(); checkStatus = "Cambio no admitido · ruta detenida; borrador conservado" }
        else { requestedHiFiRevision = rev }
    }
    func restore() {
        guard !restoredWorkspace, !checking else { return }
        restoredWorkspace = true
        guard let handle, let base = FileManager.default.urls(for:.applicationSupportDirectory,in:.userDomainMask).first else { return }
        let directory = base.appendingPathComponent("LJ-EQ/HiFi",isDirectory:true)
        do {
            try FileManager.default.createDirectory(at:directory,withIntermediateDirectories:true)
            if directory.path.withCString({ljhifi_restore(handle,$0)}) == 0 { status = "Revisa el almacenamiento · perfiles válidos recuperados" }
            refresh(); resetMap()
        } catch { status = "Almacenamiento no disponible" }
    }
    @discardableResult func flush() -> Bool {
        guard let handle else { return true }
        let directory = FileManager.default.urls(for:.applicationSupportDirectory,in:.userDomainMask).first?.appendingPathComponent("LJ-EQ/HiFi",isDirectory:true)
        let result: Int32
        if let directory {
            try? FileManager.default.createDirectory(at:directory,withIntermediateDirectories:true)
            result = directory.path.withCString { ljhifi_flush(handle,$0) }
        } else { result = ljhifi_flush(handle,nil) }
        if result == 0 { status = "No se pudieron guardar los cambios · borrador conservado" }
        return result != 0
    }
    func file(_ save: Bool) {
        guard !checking else { return }
        guard let handle, let base = FileManager.default.urls(for:.applicationSupportDirectory,in:.userDomainMask).first else { return }
        let directory = base.appendingPathComponent("LJ-EQ/HiFi",isDirectory:true)
        if !save && ljhifi_dirty(handle) != 0 { status = "Hay cambios sin guardar · Guarda antes de recuperar"; return }
        do { try FileManager.default.createDirectory(at:directory,withIntermediateDirectories:true)
            let result = directory.path.withCString { save ? ljhifi_save(handle,$0) : ljhifi_load(handle,$0) }
            status = result == 0 ? "No se pudo completar · ajustes conservados" : result == 2 ? "Copia de seguridad recuperada" : save ? "Perfil guardado · audio sin cambios" : "Perfil recuperado · audio sin cambios"
            refresh(); if !save { resetMap() }
        } catch { status = "Almacenamiento no disponible" }
    }
}
// Same labeled fader in main, compact and Hi-Fi. Native Slider retains
// accessibility, keyboard input and normal interaction; only style is shared.
// A flat studio dial, not a separate DSP parameter. Numeric fields
// below it remain available for values finer than the 1000-position scale.
private struct StudioPrecisionDial: View {
    let name: String
    let kind: UInt32
    let value: Double
    let valueText: String
    @Binding var activeDial: UInt32?
    let apply: (Double,Bool) -> Bool
    private struct DialDrag {
        let origin: Int32
        let originalValue: Double
        let fine: Bool
        var last: Int32
        var recorded = false
    }
    @State private var drag: DialDrag? = nil
    @GestureState private var tracking = false
    @Environment(\.isEnabled) private var enabled
    private var tick: Int32 { max(0,ljstudio_dial_position(kind,value)) }
    private func edit(_ target: Int32,record: Bool) -> Bool {
        guard enabled,target != tick else { return false }
        let next=ljstudio_dial_value(kind,max(0,min(1000,target)))
        return next.isFinite && apply(next,record)
    }
    private func moveDial(_ gesture: DragGesture.Value) {
        guard enabled, var current = drag, activeDial == kind else { return }
        let dy = Double(gesture.translation.height)
        guard current.recorded || abs(dy) >= 2 else { return }
        let target = ljstudio_dial_drag(current.origin,dy,current.fine ? 1 : 0)
        guard target >= 0, target != current.last else { return }
        let next = target == current.origin ? current.originalValue : ljstudio_dial_value(kind,target)
        if next.isFinite && apply(next,!current.recorded) {
            current.recorded = true
            current.last = target
            drag = current
        }
    }
    private func endDial() {
        if activeDial == kind { activeDial = nil }
        drag = nil
    }
    var body: some View {
        VStack(spacing:3) {
            Canvas { context,size in
                let center=CGPoint(x:size.width/2,y:size.height/2)
                let radius=max(1,min(size.width,size.height)/2-5)
                let fraction=Double(tick)/1000
                let accent=enabled ? StudioPalette.accent : Color.secondary
                func point(_ f: Double,_ r: CGFloat) -> CGPoint {
                    let a=(135+270*f)*Double.pi/180
                    return CGPoint(x:center.x+r*CGFloat(cos(a)),y:center.y+r*CGFloat(sin(a)))
                }
                func arc(_ end: Double) -> Path {
                    var p=Path();p.move(to:point(0,radius))
                    for i in 1...48 { p.addLine(to:point(end*Double(i)/48,radius)) }
                    return p
                }
                context.stroke(arc(1),with:.color(StudioPalette.edge),lineWidth:2)
                if fraction>0 { context.stroke(arc(fraction),with:.color(accent),lineWidth:2) }
                let inner=max(1,radius-5)
                let circle=Path(ellipseIn:CGRect(x:center.x-inner,y:center.y-inner,width:2*inner,height:2*inner))
                context.fill(circle,with:.color(Color(red:39/255,green:43/255,blue:48/255)))
                context.stroke(circle,with:.color(StudioPalette.edge),lineWidth:1)
                var pointer=Path()
                pointer.move(to:point(fraction,inner/3))
                pointer.addLine(to:point(fraction,max(1,inner-3)))
                context.stroke(pointer,with:.color(accent),lineWidth:2)
            }
            .frame(width:54,height:54)
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance:0)
                .updating($tracking) { _,state,_ in state = true }
                .onChanged { gesture in
                    guard enabled else { return }
                    if drag == nil && activeDial == nil {
                        activeDial = kind
                        drag = DialDrag(origin:tick,originalValue:value,
                                        fine:NSEvent.modifierFlags.contains(.shift),last:tick)
                    }
                    moveDial(gesture)
                }
                .onEnded { gesture in moveDial(gesture); endDial() })
            .onChange(of:tracking) { _,active in if !active { endDial() } }
            .help("Arrastra verticalmente. Mantén Mayús al empezar para ajustar con precisión.")
            Text(name).font(.system(size:10)).foregroundStyle(.secondary).lineLimit(1)
        }
        .frame(maxWidth:.infinity)
        .accessibilityElement(children:.ignore)
        .accessibilityLabel(Text(name))
        .accessibilityValue(Text(valueText))
        .accessibilityAdjustableAction { direction in
            switch direction {
            case .increment: _=edit(min(1000,tick+1),record:true)
            case .decrement: _=edit(max(0,tick-1),record:true)
            @unknown default: break
            }
        }
        .onDisappear { endDial() }
    }
}
private struct StudioGainFader: View {
    let scope: String
    @Binding var value: Double
    var onEditingChanged: (Bool) -> Void = { _ in }
    var compact: Bool = false
    private let accent = StudioPalette.accent
    var body: some View {
        HStack(spacing:6) {
            Text(scope).font(.caption).foregroundStyle(.secondary).lineLimit(1)
            Slider(value:$value,in:-24...0,step:0.1,onEditingChanged:onEditingChanged)
                .tint(accent)
                .controlSize(.small)
                .accessibilityLabel(Text("Ganancia · " + scope))
            Text(String(format:"%+.1f dB",value))
                .font(.system(.caption,design:.monospaced))
                .foregroundStyle(accent).lineLimit(1)
                .fixedSize(horizontal:true,vertical:false)
        }
        .padding(.horizontal,8).padding(.vertical,5)
        .background(StudioPalette.panel,in:RoundedRectangle(cornerRadius:7))
        .frame(maxWidth:compact ? 210 : .infinity)
    }
}
struct HiFiWorkspaceView: View {
    @AppStorage("LJEQ.UniformBandColors.v1") private var uniformBands = true
    @ObservedObject var model: HiFiWorkspaceModel
    let stereoBusy: Bool
    @Environment(\.dismiss) private var dismiss
    private let accent = StudioPalette.accent
    private let names = ["Frontal L","Frontal R","Trasero L","Trasero R","Sub 1","Sub 2","Master"]
    // Match Windows' established band palette. Labels are reserved for editing.
    private let bandColors: [Color] = [
        Color(red:242/255.0,green:151/255.0,blue:112/255.0),
        Color(red:235/255.0,green:184/255.0,blue:104/255.0),
        Color(red:190/255.0,green:209/255.0,blue:112/255.0),
        Color(red:111/255.0,green:209/255.0,blue:155/255.0),
        Color(red:68/255.0,green:222/255.0,blue:194/255.0),
        Color(red:83/255.0,green:196/255.0,blue:230/255.0),
        Color(red:110/255.0,green:162/255.0,blue:247/255.0),
        Color(red:157/255.0,green:145/255.0,blue:248/255.0),
        Color(red:204/255.0,green:145/255.0,blue:240/255.0),
        Color(red:241/255.0,green:144/255.0,blue:191/255.0),
        Color(red:239/255.0,green:139/255.0,blue:143/255.0),
        Color(red:219/255.0,green:192/255.0,blue:131/255.0),
        Color(red:255/255.0,green:127/255.0,blue:181/255.0),
        Color(red:139/255.0,green:218/255.0,blue:243/255.0),
        Color(red:160/255.0,green:225/255.0,blue:113/255.0),
        Color(red:184/255.0,green:163/255.0,blue:255/255.0)
    ]
    var body: some View {
        VStack(alignment:.leading,spacing:16) {
            HStack { VStack(alignment:.leading,spacing:4) {
                Text("Hi-Fi Multichannel").font(.system(size:25,weight:.semibold))
                Text(model.continuousHiFi ? "Hi-Fi continuo · validación" : model.audibleTrial ? "Validación física · perfil fijo" : "Perfiles independientes · audio físico desconectado").foregroundStyle(.secondary)
            }; Spacer(); Button("Cerrar") { if model.flush() { if !model.continuousHiFi { model.stopCheck() }; dismiss() } } }
            Picker("Sistema",selection:Binding(get:{model.mode},set:model.selectMode)) {
                ForEach(0..<6,id:\.self) { i in Text(["2.0","2.1","2.2","4.0","4.1","4.2"][i]).tag(UInt32(i)) }
            }.pickerStyle(.segmented).disabled(model.checking)
            HStack(spacing:8) { ForEach(0..<7,id:\.self) { i in
                Button(names[i]) { model.selectRole(UInt32(i)) }
                    .buttonStyle(.plain).padding(8)
                    .background(model.role == UInt32(i) ? accent.opacity(0.15) : Color.white.opacity(0.04),in:RoundedRectangle(cornerRadius:7))
                    .disabled(i<6 && (model.roles & (UInt32(1) << UInt32(i))) == 0)
            }}
            LazyVGrid(columns:Array(repeating:GridItem(.flexible(),spacing:8),count:4),spacing:8) {
                ForEach(model.bands.indices,id:\.self) { i in
                    let b = model.bands[i]
                    let color = b.enabled != 0 ? (uniformBands ? StudioPalette.accent : bandColors[i]) : Color.secondary
                    let selected = model.band == UInt32(i)
                    let label = "Banda \(i+1) · \(b.frequencyText) · " + String(format:"%+.1f dB",b.gain)
                    Button { model.selectBand(UInt32(i)) } label: {
                        ZStack(alignment:.leading) {
                            Capsule().fill(color).frame(width:3,height:12)
                            HStack {
                                Text(b.frequencyText).font(.caption.monospacedDigit()).lineLimit(1).minimumScaleFactor(0.8)
                                Spacer(minLength:4)
                                if abs(b.gain) >= 0.05 {
                                    Text(String(format:"%+.1f dB",b.gain))
                                        .font(.system(.caption,design:.monospaced))
                                        .foregroundStyle(color)
                                } else {
                                    Capsule().fill(color).frame(width:22,height:2)
                                }
                            }.padding(.leading,10)
                        }.padding(.horizontal,12).frame(maxWidth:.infinity,minHeight:34)
                        .background(selected ? accent.opacity(0.15) : Color.white.opacity(0.04),in:RoundedRectangle(cornerRadius:8))
                        .overlay(alignment:.bottom) {
                            if selected {
                                Capsule().fill(color).frame(height:2).padding(.horizontal,6)
                            }
                        }
                        .contentShape(Rectangle())
                    }.buttonStyle(.plain)
                        .accessibilityLabel(Text(label))
                        .accessibilityAddTraits(selected ? .isSelected : [])
                        .help(label)
                }
            }
            if model.bands.indices.contains(Int(model.band)) {
                let token = model.epoch, b = model.bands[Int(model.band)]
                HStack(spacing: 16) {
                    VStack(alignment:.leading) {
                        Text(String(format:"Ganancia · %+.1f dB",b.gain))
                        Slider(value:Binding(get:{b.gain},set:{model.edit(token,0,$0)}),in:-24...24,step:0.5)
                            .accessibilityLabel("Ganancia")
                    }.disabled(b.enabled == 0 || model.bypass)
                    VStack(alignment:.leading) {
                        Text("Frecuencia · \(b.frequencyText)")
                        Slider(value:Binding(get:{log10(b.hz)},set:{model.edit(token,1,min(20000,max(20,pow(10,$0))))}),in:log10(20.0)...log10(20000.0))
                            .accessibilityLabel("Frecuencia")
                            .accessibilityValue(Text(b.frequencyText))
                    }.disabled(b.enabled == 0 || model.bypass)
                    VStack(alignment:.leading) {
                        if b.usesQ {
                            Text(String(format:"Q · %.2f",b.q))
                            Slider(value:Binding(get:{b.q},set:{model.edit(token,2,$0)}),in:0.25...10)
                                .accessibilityLabel("Q")
                        } else {
                            Text(String(format:"Pendiente · %.2f",b.slope))
                            Slider(value:Binding(get:{b.slope},set:{model.edit(token,7,$0)}),in:0.1...1)
                                .accessibilityLabel("Pendiente")
                        }
                    }.disabled(b.enabled == 0 || model.bypass)
                    VStack(alignment:.leading) {
                        Text("Ganancia · Preamp")
                        StudioGainFader(scope:names[Int(model.role)],value:Binding(get:{model.preamp},set:{ value in
                            guard !model.bypass, model.epoch == token, value != model.preamp else { return }
                            model.edit(token,5,value)
                        })).disabled(model.bypass || (model.checking && !model.liveEditing))
                        .id(token)
                    }
                }.disabled(model.checking && !model.liveEditing)
                HStack {
                    Picker("Filtro",selection:Binding(get:{b.kind},set:{model.edit(token,3,Double($0))})) {
                        Text("Graves").tag(UInt32(0)); Text("Campana").tag(UInt32(1)); Text("Agudos").tag(UInt32(2))
                    }.frame(maxWidth:220)
                    Toggle("Banda activa",isOn:Binding(get:{b.enabled != 0},set:{model.edit(token,4,$0 ? 1 : 0)}))
                    Spacer()
                    Toggle("Bypass",isOn:Binding(get:{model.bypass},set:{model.edit(token,6,$0 ? 1 : 0)}))
                }.id(token).disabled(model.checking && !model.liveEditing)
            }
            HStack {
                Button("Plano · canal",action:model.reset).disabled(model.checking && !model.liveEditing)
                Spacer()
                Button("Recuperar"){model.file(false)}.disabled(model.checking)
                Button("Guardar perfil"){model.file(true)}.disabled(model.checking)
            }
            if stereoBusy { Text("Detén el audio estéreo para comprobar o activar Hi-Fi.").font(.caption).foregroundStyle(.secondary) }
            DisclosureGroup("Asignación de salidas · comprobación interna") {
                VStack(alignment:.leading,spacing:6) {
                    Text("Selecciona el canal candidato de cada altavoz. No confirma el cableado físico.").font(.caption).foregroundStyle(.secondary)
                    ForEach(0..<6,id:\.self) { role in
                        if model.channelMap[role] != 255 {
                            HStack {
                                Text(names[role]).frame(width:100,alignment:.leading)
                                Picker("",selection:Binding(get:{model.channelMap[role]},set:{model.assignChannel(role,$0)})) {
                                    ForEach(0..<model.outputCount,id:\.self) { slot in
                                        Text("Canal \(slot+1)").tag(UInt32(slot))
                                    }
                                }.labelsHidden().frame(width:110).disabled(model.checking)
                                Button("Probar") { model.playChannel(role) }.disabled(model.checking || stereoBusy)
                                if model.pendingListeningRole == role {
                                    Button("Sí") { model.confirmListening(role,true) }
                                    Button("No") { model.confirmListening(role,false) }
                                } else if model.confirmedRoles.contains(role) {
                                    Label("Confirmado",systemImage:"checkmark.circle").font(.caption).foregroundStyle(accent)
                                }
                                let slot = Int(model.channelMap[role])
                                if model.checkPeaks.indices.contains(slot) {
                                    ProgressView(value:Double(min(1,max(0,model.checkPeaks[slot])))).tint(accent)
                                    Text("DSP").font(.caption2).foregroundStyle(.secondary)
                                }
                            }
                        }
                    }
                }.padding(.top,8)
            }
            HStack {
                Button("Activar Hi-Fi continuo") { model.startAudibleTrial(continuous:true) }.disabled(stereoBusy || !model.canPlayAudible)
                Button("Probar Hi-Fi audible") { model.startAudibleTrial() }.disabled(stereoBusy || !model.canPlayAudible)
                Button(model.checking ? "Detener" : "Comprobar salida") {
                    if model.checking { model.stopCheck() } else { model.startCheck() }
                }.disabled(!model.checking && stereoBusy)
                Text(model.checkStatus).font(.caption).foregroundStyle(.secondary)
            }
            Text(model.status).font(.caption).foregroundStyle(.secondary)
        }.padding(24).frame(minWidth:650).preferredColorScheme(.dark)
            .onAppear { model.restore() }
            .onDisappear { if !model.continuousHiFi { model.stopCheck() }; model.flush() }
            .interactiveDismissDisabled(true)
    }
}
struct StudioView: View {
    @AppStorage("LJEQ.UniformBandColors.v1") private var uniformBands = true
    @AppStorage("LJEQ.ShowSpectrum.v1") private var showSpectrum = true
    @AppStorage("LJEQ.ShowMeters.v1") private var showMeters = true
    @AppStorage("LJEQ.ShowFrequencyScale.v1") private var showFrequencyScale = false
    @AppStorage("LJEQ.ShowGainScale.v1") private var showGainScale = false
    @AppStorage("LJEQ.ShowAdvisor.v1") private var advisorVisible = true
    @AppStorage("LJEQ.SavedWorkspace.v1") private var savedWorkspace = -1
    @StateObject private var model = StudioModel()
    @StateObject private var hifi = HiFiWorkspaceModel()
    @State private var showHiFi = false
    @State private var showAdvisor = false
    @State private var showABLevel = false
    @State private var abLevelText = ""
    @State private var advisorReport = ""
    @StateObject private var startup = StudioStartup.shared
    @StateObject private var updates = StudioUpdates()
    @State private var minimized = false
    @State private var applicationHidden = false
    @Environment(\.displayScale) private var displayScale
    @State private var graphDrag: GraphDrag? = nil
    @State private var graphGestureActive = false
    @GestureState private var graphTracking = false
    @State private var activeDial: UInt32? = nil
    @State private var sliderToken: UInt64? = nil
    @State private var sliderRecorded = false
    @State private var consoleDragIndex: Int? = nil
    @State private var consoleDragToken: UInt64 = 0
    @State private var consoleDragRecorded = false
    @State private var gainDragToken: UInt64? = nil
    @State private var gainDragRecorded = false
    private var editingControl: Bool {
        graphGestureActive || activeDial != nil || sliderToken != nil || consoleDragIndex != nil || gainDragToken != nil
    }
    private struct GraphDrag {
        let token: UInt64
        let bandIndex: Int
        let originalGain: Double
        let originalFrequency: Double
        let size: CGSize
        let fine: Bool
        var moved = false
        var recorded = false
    }
    private let accent = StudioPalette.accent
    private let bandColors: [Color] = [
        Color(red:242/255.0,green:151/255.0,blue:112/255.0),
        Color(red:235/255.0,green:184/255.0,blue:104/255.0),
        Color(red:190/255.0,green:209/255.0,blue:112/255.0),
        Color(red:111/255.0,green:209/255.0,blue:155/255.0),
        Color(red:68/255.0,green:222/255.0,blue:194/255.0),
        Color(red:83/255.0,green:196/255.0,blue:230/255.0),
        Color(red:110/255.0,green:162/255.0,blue:247/255.0),
        Color(red:157/255.0,green:145/255.0,blue:248/255.0),
        Color(red:204/255.0,green:145/255.0,blue:240/255.0),
        Color(red:241/255.0,green:144/255.0,blue:191/255.0),
        Color(red:239/255.0,green:139/255.0,blue:143/255.0),
        Color(red:219/255.0,green:192/255.0,blue:131/255.0),
        Color(red:255/255.0,green:127/255.0,blue:181/255.0),
        Color(red:139/255.0,green:218/255.0,blue:243/255.0),
        Color(red:160/255.0,green:225/255.0,blue:113/255.0),
        Color(red:184/255.0,green:163/255.0,blue:255/255.0)
    ]
    private func plot(_ size: CGSize, compact: Bool) -> LJGraphPlot {
        var p = ljstudio_graph_plot(Double(size.width),Double(size.height))
        // La curva, la selección y los gestos comparten el espacio libre entre ejes.
        if !compact && size.width >= 300 && size.height >= 100 {
            if showGainScale { p.left = 42 }
            if showFrequencyScale { p.bottom -= 12; p.right -= 6 }
        }
        return p
    }
    private func nodePosition(_ band: LJBand, plot p: LJGraphPlot) -> CGPoint {
        return CGPoint(x:CGFloat(ljstudio_graph_x(p,band.hz)),y:CGFloat(ljstudio_graph_y(p,band.nodeGain)))
    }
    private func nearestNode(at location: CGPoint, plot: LJGraphPlot) -> Int? {
        var closest: Int? = nil
        var distance: CGFloat = 18 * 18
        for i in model.bands.indices {
            let p = nodePosition(model.bands[i],plot:plot)
            let dx = p.x-location.x, dy = p.y-location.y
            let d = dx*dx+dy*dy
            if d < distance || (d == distance && i == model.selection) {
                closest = i; distance = d
            }
        }
        return closest
    }
    private func dragNode(_ value: DragGesture.Value, in size: CGSize,compact: Bool) {
        let bounds = plot(size,compact:compact)
        if !graphGestureActive {
            guard !editingControl else { return }
            graphGestureActive = true
            guard let i = nearestNode(at:value.startLocation,plot:bounds) else { return }
            model.selection = i
            graphDrag = GraphDrag(token:model.editEpoch,bandIndex:i,originalGain:model.bands[i].nodeGain,
                                  originalFrequency:model.bands[i].hz,
                                  size:size,fine:NSEvent.modifierFlags.contains(.shift))
        }
        guard var drag = graphDrag, drag.size == size, drag.token == model.editEpoch,
              size.height > 28, size.width > 28, model.selection == drag.bandIndex,
              model.bands.indices.contains(drag.bandIndex), model.bands[drag.bandIndex].enabled != 0,
              !model.locked(drag.bandIndex), !model.bypass, !model.soloActive,
              model.domain == 0 || model.routeState == 0 else { return }
        let band = model.bands[drag.bandIndex]
        let delta = Double(band.fixedGain ? value.translation.width : value.translation.height)
        // Ignore click jitter only until the gesture actually begins.
        // Once moving, returning to the starting point restores the exact
        // original gain, even for imported values with fractional precision.
        if !drag.moved {
            guard abs(delta) >= 2 else { return }
            drag.moved = true
            graphDrag = drag
        }
        let changed: Bool
        if band.fixedGain {
            guard bounds.right > bounds.left, delta.isFinite else { return }
            let shift = delta * (drag.fine ? 0.1 : 1) / (bounds.right-bounds.left)
            let hz = min(20000,max(20,drag.originalFrequency * pow(1000,shift)))
            changed = model.change(drag.token,record:!drag.recorded) { $0.hz = hz }
        } else {
            let gain = ljstudio_graph_drag_gain(bounds,drag.originalGain,delta,drag.fine ? 1 : 0)
            guard abs(band.gain-gain) > 0.000001 else { return }
            changed = model.change(drag.token,record:!drag.recorded) { $0.gain = gain }
        }
        if changed && !drag.recorded { drag.recorded = true; graphDrag = drag }
    }
    private func copyEngineDiagnostic() {
        let version = Bundle.main.object(forInfoDictionaryKey:"CFBundleShortVersionString") as? String ?? "unknown"
        let report = "LJ-EQ Studio \(version) | macOS\n" + model.engineReport() + "\n" + hifi.engineReport() + "\nCleanup failed: \(ljroute_cleanup_failed())\nCounters do not confirm physical listening. No device IDs, audio samples or profile values.\n"
        NSPasteboard.general.clearContents()
        let ok = NSPasteboard.general.setString(report,forType:.string)
        let alert = NSAlert(); alert.messageText = ok ? "Diagnóstico técnico copiado" : "No se pudo copiar el diagnóstico"
        alert.informativeText = "Incluye el último estado del DSP, frecuencia, revisiones y fallos. No contiene grabaciones ni identificadores de dispositivos."
        alert.addButton(withTitle:"Entendido"); alert.runModal()
    }
    private func finishGraphGesture() { graphDrag = nil; graphGestureActive = false }
    private func drawBandReadout(_ context: GraphicsContext, _ size: CGSize, _ plot: LJGraphPlot) {
        guard let drag = graphDrag, drag.moved, drag.size == size, drag.token == model.editEpoch,
              drag.bandIndex == model.selection, model.bands.indices.contains(drag.bandIndex) else { return }
        let band = model.bands[drag.bandIndex]
        let point = nodePosition(band,plot:plot)
        let value = band.fixedGain ? "\(band.frequencyText)  \(band.shortFilter)" : String(format:"%.1f Hz  %+.1f dB",band.hz,band.gain)
        let text = context.resolve(Text(value).font(.system(size:12,weight:.medium,design:.monospaced))
            .foregroundColor(StudioPalette.accent))
        let measured = text.measure(in:size)
        let width = measured.width + 16, height = measured.height + 10
        guard width + 8 <= size.width, height + 8 <= size.height else { return }
        let x = max(4,min(size.width-width-4,point.x-width/2))
        let y = point.y >= height+18 ? point.y-height-14 : min(size.height-height-4,point.y+14)
        let frame = CGRect(x:x,y:y,width:width,height:height)
        let bubble = Path(roundedRect:frame,cornerRadius:6)
        context.fill(bubble,with:.color(StudioPalette.panel))
        context.stroke(bubble,with:.color(StudioPalette.edge),lineWidth:1)
        context.draw(text,at:CGPoint(x:frame.midX,y:frame.midY))
    }
    private func bandColor(_ i: Int) -> Color {
        guard !model.bypass, model.bands.indices.contains(i), model.bands[i].enabled != 0 else { return .secondary }
        return uniformBands ? accent : bandColors[i % bandColors.count]
    }
    private func drawNode(_ context: GraphicsContext, _ plot: LJGraphPlot, _ i: Int) {
        let selected = i == model.selection
        let color = bandColor(i)
        let p = nodePosition(model.bands[i],plot:plot)
        let radius: CGFloat = selected ? 6.5 : 4
        if selected {
            context.fill(Path(ellipseIn:CGRect(x:p.x-9.5,y:p.y-9.5,width:19,height:19)),with:.color(color.opacity(0.10)))
        }
        let circle = Path(ellipseIn:CGRect(x:p.x-radius,y:p.y-radius,width:radius*2,height:radius*2))
        context.fill(circle,with:.color(StudioPalette.canvas))
        context.stroke(circle,with:.color(color),lineWidth:selected ? 2.5 : 1.5)
    }
    private var canEditConsoleBand: Bool {
        !model.bypass && !model.soloActive && !graphGestureActive &&
        (model.domain == 0 || model.routeState == 0)
    }
    private func endConsoleDrag() {
        consoleDragIndex = nil; consoleDragToken = 0; consoleDragRecorded = false
    }
    private func consoleFader(_ i: Int, _ b: LJBand) -> some View {
        Slider(value:Binding(get:{
            model.bands.indices.contains(i) ? model.bands[i].gain : 0
        },set:{ value in
            guard canEditConsoleBand, model.bands.indices.contains(i),
                  !model.bands[i].fixedGain, !model.locked(i),
                  model.bands[i].enabled != 0, value.isFinite,
                  (-24.0...24.0).contains(value) else { return }
            if let index = consoleDragIndex {
                guard index == i, consoleDragToken == model.editEpoch,
                      model.selection == i else { return }
            } else {
                model.selection = i
            }
            guard value != model.bands[i].gain else { return }
            let recorded = model.change(model.editEpoch,record:consoleDragIndex == nil || !consoleDragRecorded) { $0.gain=value }
            if recorded && consoleDragIndex != nil { consoleDragRecorded = true }
        }),in:-24...24,step:0.1,onEditingChanged:{ editing in
            if editing {
                guard canEditConsoleBand, model.bands.indices.contains(i) else { return }
                model.selection=i; consoleDragIndex=i
                consoleDragToken=model.editEpoch; consoleDragRecorded=false
            } else { endConsoleDrag() }
        })
        .controlSize(.small)
        .tint(bandColor(i))
        .frame(width:78,height:24)
        .rotationEffect(.degrees(-90))
        .frame(width:28,height:78)
        .accessibilityLabel(Text("Banda \(i+1) · Ganancia a \(b.frequencyText)"))
        .accessibilityValue(Text(String(format:"%+.1f dB",b.gain)))
        .disabled(!canEditConsoleBand || model.locked(i) || b.enabled == 0 || (consoleDragIndex != nil && consoleDragIndex != i))
    }
    private func consoleBandBank() -> some View {
        HStack(spacing:model.bands.count > 24 ? 2 : 4) {
            ForEach(model.bands.indices,id:\.self) { i in
                let b = model.bands[i]
                let selected = model.selection == i
                VStack(spacing:4) {
                    if b.fixedGain {
                        Button { model.selection = i } label: {
                            Text(b.shortFilter).font(.caption2.monospaced())
                                .fixedSize().rotationEffect(.degrees(-90)).frame(width:28,height:78)
                                .foregroundStyle(bandColor(i))
                                .contentShape(Rectangle())
                        }.buttonStyle(.plain)
                            .accessibilityLabel(Text("Banda \(i+1) · \(b.shortFilter) · \(b.frequencyText)"))
                    } else {
                        consoleFader(i,b)
                    }
                    if showGainScale {
                        Text(b.fixedGain ? "—" : String(format:"%+.1f",b.gain))
                            .font(.system(size:10,design:.monospaced))
                            .foregroundStyle(selected ? bandColor(i) : .secondary)
                            .lineLimit(1).minimumScaleFactor(0.8)
                    }
                }
                .help("Banda \(i+1) · \(b.frequencyText)" + (model.locked(i) ? " · Bloqueada" : ""))
                .frame(maxWidth:.infinity)
                .padding(.vertical,4)
                .background(selected ? bandColor(i).opacity(0.08) : Color.clear,in:RoundedRectangle(cornerRadius:3))
                .overlay(alignment:.top) {
                    Capsule().fill(bandColor(i).opacity(selected ? 1 : 0.65))
                        .frame(maxWidth:selected ? .infinity : 14).frame(height:selected ? 3 : 2)
                        .allowsHitTesting(false)
                }
            }
        }
        .padding(6)
        .background(StudioPalette.panel,in:RoundedRectangle(cornerRadius:5))
        .overlay(RoundedRectangle(cornerRadius:5).strokeBorder(StudioPalette.edge,lineWidth:1).allowsHitTesting(false))
        .onDisappear { endConsoleDrag() }
    }
    private var dynamicMenu: some View {
        // Dynamic slots are linked across the output and independent of the
        // number of static filters. A 31-band curve still has 16 slots.
        Menu {
            ForEach(0..<16,id:\.self) { i in
                if let title = model.dynamicLabel(UInt32(i)) {
                    Button(title) { model.editDynamic(UInt32(i)) }
                }
            }
        } label: { Label("Dinámica",systemImage:"waveform.path") }
        .disabled(model.routeState != 0 || editingControl)
    }
    @ViewBuilder private var startAudioButtons: some View {
        Button("Activar EQ continuo",action:model.startContinuousAudio).disabled(hifi.checking)
        Button("Probar audio del sistema",action:model.startAudioLab).disabled(hifi.checking)
    }
    private var soloButton: some View {
        Button(model.soloActive ? "Salir de Solo" : "Solo") {
            if model.soloActive { model.stopAudio() } else { model.startSolo() }
        }.disabled(model.soloActive ? model.routeState == 4 :
            (model.routeState != 0 || model.domain != 0 || hifi.checking || editingControl))
    }
    private func consoleNavigation() -> some View {
        ScrollView(.horizontal,showsIndicators:false) {
        HStack(spacing:14) {
            Label("Ecualizador",systemImage:"waveform")
                .foregroundStyle(StudioPalette.accent)
                .padding(.horizontal,9).padding(.vertical,6)
                .background(StudioPalette.accent.opacity(0.08),in:RoundedRectangle(cornerRadius:3))
                .overlay(alignment:.bottom) {
                    Rectangle().fill(StudioPalette.accent).frame(height:1.5).padding(.horizontal,6)
                }
            Button { showHiFi=true } label: { Label("Hi-Fi",systemImage:"speaker.2") }
            dynamicMenu
            Button(action:model.togglePhase) { Label("Fase",systemImage:"waveform.path.ecg") }
                .foregroundStyle(model.showPhase ? Color.purple : Color.primary)
                .accessibilityValue(model.showPhase ? "Visible" : "Oculta")
            Divider().frame(height:18)
            Button(action:model.compareReference) { Label("Comparar A/B",systemImage:"square.on.square") }
                .disabled(!model.hasReference || model.routeState != 0)
            Button(action:model.openProfile) { Label("Perfiles",systemImage:"folder") }.disabled(model.routeState != 0)
            Divider().frame(height:18)
            Menu {
                Toggle("Prueba 5 min",isOn:$model.extendedTest).disabled(model.routeState != 0)
                if model.routeState == 0 {
                    startAudioButtons
                } else {
                    Button("Detener audio",action:model.stopAudio).disabled(model.routeState == 4)
                }
            } label: {
                Label("Audio",systemImage:"speaker.wave.2")
            }
            if model.routeState != 0 {
                Button("Detener audio",action:model.stopAudio).disabled(model.routeState == 4)
            }
            if advisorVisible {
                Button {
                    advisorReport=model.spectrumAdviceReport(); showAdvisor=true
                } label: { Label("Análisis",systemImage:"chart.bar.xaxis") }
            }
        }
        .font(.system(size:13))
        .buttonStyle(.plain)
        .fixedSize(horizontal:true,vertical:false)
        .padding(.horizontal,8)
        }.frame(height:34)
        .frame(maxWidth:.infinity,alignment:.leading)
        .background(StudioPalette.panel)
        .overlay(alignment:.bottom) { Rectangle().fill(StudioPalette.edge).frame(height:1) }
        .disabled(graphGestureActive || consoleDragIndex != nil)
    }
    private func consoleStereoMeter() -> some View {
        let peaks = model.routeState == 3 ? model.sessionStereoPeaks : []
        return VStack(spacing:5) {
            Text("PICO dBTP").font(.caption2.weight(.medium)).foregroundStyle(.secondary)
            Text(model.metricSegment ? "Tramo · est." : "Sesión · est.").font(.caption2).foregroundStyle(.secondary)
            HStack(spacing:6) {
                Text("L").frame(width:23)
                Text("R").frame(width:23)
                Spacer(minLength:0)
            }.font(.caption)
            Canvas { context,size in
                let top: CGFloat = 8, bottom = max(top+1,size.height-8), height = bottom-top
                for channel in 0..<2 {
                    let x = CGFloat(channel)*29
                    let lit = peaks.count == 2 ? Int(ceil(min(1,max(0,(peaks[channel]+60)/60))*40)) : 0
                    for segment in 0..<40 {
                        let lo = bottom-height*CGFloat(segment+1)/40
                        let hi = bottom-height*CGFloat(segment)/40
                        let color: Color = segment >= lit ? StudioPalette.edge : segment >= 38 ? Color(red:0.86,green:0.41,blue:0.39) : segment >= 34 ? Color(red:0.83,green:0.72,blue:0.37) : StudioPalette.accent
                        context.fill(Path(CGRect(x:x,y:lo,width:23,height:max(0.5,hi-lo-1))),with:.color(color))
                    }
                }
                for db in [0,-6,-12,-24,-36,-48,-60] {
                    context.draw(Text(String(db)).font(.system(size:9,design:.monospaced)).foregroundColor(.secondary),
                                 at:CGPoint(x:64,y:top+height*CGFloat(-db)/60),anchor:.leading)
                }
            }.frame(minHeight:200,maxHeight:.infinity)
            HStack(spacing:5) {
                ForEach(0..<2,id:\.self) { i in
                    let value = peaks.count == 2 ? (peaks[i].isFinite ? String(format:"%.1f",peaks[i]) : "−∞") : "—"
                    Text(value).font(.system(size:10,design:.monospaced))
                        .foregroundStyle(peaks.count == 2 && peaks[i] >= 0 ? .red : .secondary)
                        .frame(maxWidth:.infinity)
                }
            }
            Text(peaks.count == 2 ? "Máx. de sesión" : "Sin datos").font(.caption2).foregroundStyle(.secondary)
        }
        .padding(8).frame(width:104)
        .background(StudioPalette.panel,in:RoundedRectangle(cornerRadius:5))
        .overlay(RoundedRectangle(cornerRadius:5).strokeBorder(StudioPalette.edge,lineWidth:1).allowsHitTesting(false))
        .accessibilityLabel("Picos máximos reconstruidos de sesión izquierda y derecha")
    }
    private func editPrecisionDial(_ token: UInt64,_ index: Int,_ kind: UInt32,_ value: Double,record: Bool) -> Bool {
        guard token==model.editEpoch, model.selection==index,model.bands.indices.contains(index),
              canEditConsoleBand,consoleDragIndex==nil,model.bands[index].enabled != 0,value.isFinite else { return false }
        let b=model.bands[index]
        switch kind {
        case 0:
            guard (20.0...20000.0).contains(value),value != b.hz else { return false }
            return model.change(token,record:record){$0.hz=value}
        case 1:
            guard !b.fixedGain,(-24.0...24.0).contains(value),value != b.gain else { return false }
            return model.change(token,record:record){$0.gain=value}
        case 2:
            guard b.usesQ,(0.25...10.0).contains(value),value != b.q else { return false }
            return model.change(token,record:record){$0.q=value}
        case 3:
            guard !b.usesQ,(0.1...1.0).contains(value),value != b.slope else { return false }
            return model.change(token,record:record){$0.slope=value}
        default:return false
        }
    }
    private var bandPicker: some View {
        Picker("Editar",selection:$model.selection) {
            ForEach(model.bands.indices,id:\.self) { index in
                let suffix = model.locked(index) ? " · Bloqueada" : ""
                Text("\(index+1) · \(model.bands[index].frequencyText)\(suffix)").tag(index)
            }
        }.disabled(editingControl)
    }
    private func filterPicker(_ band: LJBand, _ token: UInt64) -> some View {
        let names = LJBand.filterNames
        return Picker("Filtro",selection:Binding(get:{band.kind},set:{model.changeFilter(token,$0)})) {
            ForEach(names.indices,id:\.self) { index in
                Text(names[index]).tag(UInt32(index))
            }
        }.disabled(!canEditConsoleBand || model.locked(model.selection) || editingControl)
    }
    private func bandSwitch(_ band: LJBand, _ token: UInt64) -> some View {
        Toggle("Banda activa",isOn:Binding(get:{band.enabled != 0},set:{value in
            _ = model.change(token) { $0.enabled = value ? 1 : 0 }
        })).disabled(!canEditConsoleBand || model.locked(model.selection) || editingControl)
    }
    private func consoleInspector() -> some View {
        VStack(alignment:.leading,spacing:12) {
            Text("FILTRO SELECCIONADO").font(.caption.weight(.medium)).foregroundStyle(.secondary)
            if model.bands.indices.contains(model.selection) {
                let b=model.bands[model.selection], token=model.editEpoch
                // Preserve explicit selection even when filters overlap or are disabled.
                bandPicker
                Text(b.frequencyText).font(.system(size:20,weight:.medium,design:.monospaced))
                    .foregroundStyle(bandColor(model.selection))
                filterPicker(b,token)
                let index=model.selection
                let thirdKind: UInt32=b.usesQ ? 2 : 3
                let thirdValue=b.usesQ ? b.q : b.slope
                HStack(spacing:4) {
                    StudioPrecisionDial(name:"Frecuencia",kind:0,value:b.hz,valueText:String(format:"%.1f Hz",b.hz),activeDial:$activeDial) { value,record in
                        editPrecisionDial(token,index,0,value,record:record)
                    }
                    StudioPrecisionDial(name:b.fixedGain ? "Fija" : "Ganancia",kind:1,value:b.nodeGain,valueText:b.fixedGain ? "No aplicable" : String(format:"%+.2f dB",b.gain),activeDial:$activeDial) { value,record in
                        editPrecisionDial(token,index,1,value,record:record)
                    }.disabled(b.fixedGain)
                    StudioPrecisionDial(name:b.usesQ ? "Q" : "Pendiente",kind:thirdKind,value:thirdValue,valueText:String(format:"%.3f",thirdValue),activeDial:$activeDial) { value,record in
                        editPrecisionDial(token,index,thirdKind,value,record:record)
                    }
                }
                .id("\(token)-\(index)-\(b.kind)")
                .disabled(!canEditConsoleBand || b.enabled==0 || model.locked(index))
                VStack(spacing:6) {
                    HStack {
                        Text("Hz").font(.caption).foregroundStyle(.secondary)
                        TextField("Frecuencia",value:Binding(get:{b.hz},set:{v in _=editPrecisionDial(token,index,0,v,record:true)}),format:.number.precision(.fractionLength(0...3)))
                    }
                    HStack {
                        Text("dB").font(.caption).foregroundStyle(.secondary)
                        if b.fixedGain {
                            Text("No aplicable").foregroundStyle(.secondary)
                            Spacer()
                        } else {
                            TextField("Ganancia",value:Binding(get:{b.gain},set:{v in _=editPrecisionDial(token,index,1,v,record:true)}),format:.number.precision(.fractionLength(0...3)))
                        }
                    }
                    HStack {
                        Text(b.usesQ ? "Q" : "Pendiente").font(.caption).foregroundStyle(.secondary)
                        TextField("Forma",value:Binding(get:{thirdValue},set:{v in _=editPrecisionDial(token,index,thirdKind,v,record:true)}),format:.number.precision(.fractionLength(0...4)))
                    }
                }
                .font(.system(.caption,design:.monospaced))
                .textFieldStyle(.roundedBorder)
                .id("numeric-\(token)-\(index)-\(b.kind)")
                .disabled(!canEditConsoleBand || b.enabled==0 || model.locked(index))
                bandSwitch(b,token)
                soloButton
            }
            Spacer(minLength:0)
        }
        .padding(12).frame(width:220,alignment:.leading)
        .background(StudioPalette.panel,in:RoundedRectangle(cornerRadius:5))
        .disabled(graphGestureActive || consoleDragIndex != nil)
    }
    private func masterGainSlider(compact: Bool = false) -> some View {
        let scope = model.domain == 2 ? (model.activeDomain == 0 ? "Mid" : "Side") : model.domain == 1 ? (model.activeDomain == 0 ? "L" : "R") : "Master"
        return StudioGainFader(scope:scope,value:Binding(get:{model.preamp},set:{ value in
            let token = gainDragToken ?? model.editEpoch
            guard !graphGestureActive else { return }
            if model.editMasterGain(token,value,record:gainDragToken == nil || !gainDragRecorded),
               gainDragToken != nil { gainDragRecorded = true }
        }),onEditingChanged:{ editing in
            gainDragToken = editing ? model.editEpoch : nil
            gainDragRecorded = false
        },compact:compact)
        .disabled((model.domain != 0 && model.routeState != 0) || model.bypass || model.soloActive || graphGestureActive || consoleDragIndex != nil)
        .onDisappear { gainDragToken = nil; gainDragRecorded = false }
    }
    private func profileMenu(compact: Bool = false) -> some View {
        Menu("Perfil: " + model.profileTitle) {
                    Menu("Música") {
                        ForEach(StudioModel.musicNames.indices,id:\.self) { index in
                            Button(StudioModel.musicNames[index]) { model.applyPreset(0, UInt32(index)) }
                        }
                    }
                    Menu("Voz · Mid/Side") {
                        Button("Atenuar voz") { model.applyVocalPreset(0) }
                        Button("Enfocar voz") { model.applyVocalPreset(1) }
                        Divider()
                        Menu("Atenuar voz · natural") {
                            ForEach([25,50,75,100],id:\.self) { percent in
                                Button("\(percent) %") { model.applyVocalPreset(2,intensity:UInt32(percent)) }
                            }
                        }
                        Menu("Enfocar voz · natural") {
                            ForEach([25,50,75,100],id:\.self) { percent in
                                Button("\(percent) %") { model.applyVocalPreset(3,intensity:UInt32(percent)) }
                            }
                        }
                    }.disabled(model.routeState != 0)
                    Menu("Crossfeed · Audífonos") {
                        Button("Suave") { model.applyCrossfeed(1) }
                        Button("Moderado") { model.applyCrossfeed(2) }
                        Button("Intenso") { model.applyCrossfeed(3) }
                    }.disabled(model.routeState != 0 || model.domain != 0 || model.bypass || graphGestureActive)
                    Menu("Equipos") {
                        ForEach(StudioModel.equipmentNames.indices,id:\.self) { index in
                            Button(StudioModel.equipmentNames[index]) { model.applyPreset(1, UInt32(index)) }
                        }
                    }
                    Divider()
                    Button("Abrir perfil guardado…", action:model.openProfile).disabled(model.routeState != 0)
                    if compact {
                        Divider()
                        if model.routeState == 0 {
                            startAudioButtons
                        } else {
                            Button("Detener prueba de audio",action:model.stopAudio).disabled(model.routeState == 4)
                        }
                        Text(model.routeStatus)
                        if hifi.continuousHiFi { Button("Detener Hi-Fi",action:hifi.stopCheck) }
                    }
                }.disabled(model.routeState == 4)
    }
    // Visual state only; no audio or route model mutations.
    private var workspaceMask: Int {
        (showSpectrum ? 1 : 0) | (showMeters ? 2 : 0) |
        (showFrequencyScale ? 4 : 0) | (showGainScale ? 8 : 0)
    }
    private func applyWorkspace(_ mask: Int) {
        guard (0...15).contains(mask), !graphGestureActive else { return }
        showSpectrum = (mask & 1) != 0
        showMeters = (mask & 2) != 0
        showFrequencyScale = (mask & 4) != 0
        showGainScale = (mask & 8) != 0
    }
    private var responseHeader: some View {
        let r = model.curveReadout
        let color: Color = r.valid == 0 ? .secondary : r.limited != 0 ? .red : r.boost != 0 ? .orange : accent
        return HStack(spacing:10) {
            Text("Respuesta en frecuencia").font(.system(size:13,weight:.medium))
            if model.showPhase {
                Label("Fase ±180°",systemImage:"waveform.path.ecg").foregroundStyle(.purple)
            }
            Spacer(minLength:8)
            Text(responseText(r)).foregroundStyle(color).monospacedDigit()
                .help("Máximo estimado de la curva visible con preamp entre 20 Hz y 20 kHz. Los medidores indican el nivel de la señal.")
            Button("Auto Preamp",action:model.autoHeadroom)
                .controlSize(.small)
                .disabled(editingControl || model.bypass || model.soloActive || (model.domain != 0 && model.routeState != 0))
                .help("Reduce el preamp de esta curva para buscar 1 dB de margen estimado. Nunca sube la ganancia.")
        }
        .font(.caption).lineLimit(1)
        .padding(.horizontal,12).frame(height:32)
        .background(StudioPalette.panel)
    }
    private func responseText(_ r: LJCurveReadout) -> String {
        if model.bypass { return "BYPASS · EQ omitido" }
        guard r.valid != 0 else { return "Curva no disponible" }
        if r.limited != 0 { return String(format:"Máx. EQ %+.1f dB · Reduce realces",r.peak_db) }
        if r.hz == 0 { return String(format:"Curva plana · %+.1f dB",r.peak_db) }
        let hz = r.hz >= 1000 ? String(format:"%.2f kHz",r.hz/1000) : String(format:"%.0f Hz",r.hz)
        return String(format:"Máx. EQ %+.1f dB · %@",r.peak_db,hz)
    }
    private func responseGraph(compact: Bool) -> some View {
        VStack(spacing:0) {
            if !compact { responseHeader }
            responsePlot(compact:compact)
        }
        .background(Color(red:13/255,green:16/255,blue:20/255),in:RoundedRectangle(cornerRadius:6))
        .clipShape(RoundedRectangle(cornerRadius:6))
        .overlay(RoundedRectangle(cornerRadius:6).strokeBorder(StudioPalette.edge,lineWidth:1).allowsHitTesting(false))
    }
    private func responsePlot(compact: Bool) -> some View {
        Canvas { context, size in
                let p = plot(size,compact:compact)
                guard p.right > p.left, p.bottom > p.top else { return }
                let left = CGFloat(p.left), right = CGFloat(p.right), top = CGFloat(p.top), bottom = CGFloat(p.bottom)
                func y(_ db: Double) -> CGFloat { CGFloat(ljstudio_graph_y(p,db)) }
                for db in stride(from: -36, through: 36, by: 6) {
                    var line = Path(); line.move(to: CGPoint(x:left,y:y(Double(db)))); line.addLine(to: CGPoint(x:right,y:y(Double(db))))
                    context.stroke(line, with: .color(.white.opacity(db == 0 ? 0.28 : 0.09)), lineWidth: 1)
                    if !compact && showGainScale && db % 12 == 0 {
                        let label = String(format:"%+d",db)
                        context.draw(Text(label).font(.system(size:10)).foregroundColor(.secondary),
                            at:CGPoint(x:max(16,left-18),y:max(7,min(size.height-7,y(Double(db))))))
                    }
                }
                for hz in [20.0,50,100,200,500,1000,2000,5000,10000,20000] {
                    let x = CGFloat(ljstudio_graph_x(p,hz))
                    var line = Path(); line.move(to: CGPoint(x:x,y:top)); line.addLine(to:CGPoint(x:x,y:bottom))
                    context.stroke(line,with:.color(.white.opacity(0.09)),lineWidth:1)
                    if !compact && showFrequencyScale {
                        let label = hz >= 1000 ? String(format:"%.0fk",hz/1000) : String(format:"%.0f",hz)
                        context.draw(Text(label).font(.system(size:10)).foregroundColor(.secondary),
                            at:CGPoint(x:max(16,min(size.width-16,x)),y:min(size.height-8,bottom+10)))
                    }
                }
                if model.curve.count > 1 {
                    var line = Path()
                    for (i,db) in model.curve.enumerated() {
                        let point = CGPoint(x:left+(right-left)*CGFloat(i)/CGFloat(model.curve.count-1),y:y(db))
                        if i == 0 {line.move(to:point)} else {line.addLine(to:point)}
                    }
                    if !model.bypass {
                        var area = line
                        area.addLine(to:CGPoint(x:right,y:y(0)))
                        area.addLine(to:CGPoint(x:left,y:y(0)))
                        area.closeSubpath()
                        context.fill(area,with:.color(accent.opacity(0.09)))
                    }
                    context.stroke(line,with:.color(model.bypass ? .secondary : accent),
                                   style:StrokeStyle(lineWidth:2.2,lineCap:.round,lineJoin:.round))
                }
                if !compact && model.showPhase && model.phaseCurve.count > 1 {
                    var phase = Path()
                    for (i,angle) in model.phaseCurve.enumerated() {
                        let x = left+(right-left)*CGFloat(i)/CGFloat(model.phaseCurve.count-1)
                        let y = top+(bottom-top)*CGFloat((180-angle)/360)
                        let point = CGPoint(x:x,y:y)
                        if i == 0 || abs(angle-model.phaseCurve[i-1]) > 180 { phase.move(to:point) }
                        else { phase.addLine(to:point) }
                    }
                    context.stroke(phase,with:.color(.purple.opacity(0.9)),style:StrokeStyle(lineWidth:1.5,dash:[5,3]))
                }
                if model.bands.indices.contains(model.selection) {
                    let x = nodePosition(model.bands[model.selection],plot:p).x
                    var guide = Path()
                    guide.move(to:CGPoint(x:x,y:top))
                    guide.addLine(to:CGPoint(x:x,y:bottom))
                    context.stroke(guide,with:.color(bandColor(model.selection).opacity(0.38)),lineWidth:1)
                }
                for i in model.bands.indices where i != model.selection { drawNode(context,p,i) }
                if model.bands.indices.contains(model.selection) { drawNode(context,p,model.selection) }
                drawBandReadout(context,size,p)
            }.frame(minHeight:compact ? 126 : 250)
                .overlay {
                    GeometryReader { proxy in
                        Color.clear.contentShape(Rectangle())
                            .gesture(DragGesture(minimumDistance:0)
                                .updating($graphTracking) { _,state,_ in state = true }
                                .onChanged { value in dragNode(value,in:proxy.size,compact:compact) }
                                .onEnded { value in
                                    if graphGestureActive { dragNode(value,in:proxy.size,compact:compact) }
                                    finishGraphGesture()
                                })
                            .onChange(of:graphTracking) { _,active in if !active { finishGraphGesture() } }
                            .onAppear { model.graphResolution(Double(proxy.size.width * displayScale),compact:compact) }
                            .onChange(of:proxy.size) { _,size in
                                graphDrag = nil
                                model.graphResolution(Double(size.width * displayScale),compact:compact)
                            }
                            .onChange(of:displayScale) { _,scale in
                                graphDrag = nil
                                model.graphResolution(Double(proxy.size.width * scale),compact:compact)
                            }
                            .onDisappear { finishGraphGesture() }
                    }
                }
                .accessibilityLabel("Respuesta en frecuencia")
                .accessibilityHint("Arrastra verticalmente para cambiar la ganancia u horizontalmente en filtros de corte o notch para cambiar la frecuencia. Pulsa Mayús para un ajuste fino.")
    }
    var body: some View {
        GeometryReader { geometry in
            let compact = geometry.size.width < 940 || geometry.size.height < 700
            if compact {
                VStack(alignment:.leading,spacing:8) {
                    HStack(spacing:8) {
                        profileMenu(compact:true)
                        Spacer(minLength:4)
                        masterGainSlider(compact:true)
                    }
                    responseGraph(compact:true)
                    if model.routeState != 0 || hifi.continuousHiFi {
                        HStack {
                            Text(hifi.continuousHiFi ? hifi.checkStatus : model.routeStatus)
                                .font(.caption).foregroundStyle(.secondary).lineLimit(1)
                            Spacer(minLength:4)
                            if hifi.continuousHiFi { Button("Detener Hi-Fi",action:hifi.stopCheck) }
                            else { Button("Detener audio",action:model.stopAudio).disabled(model.routeState == 4) }
                        }.controlSize(.small)
                    }
                }.padding(12)
            } else if geometry.size.width >= 1360 && geometry.size.height >= 760 {
                VStack(spacing:0) {
                    consoleNavigation()
                    ScrollView {
                        fullEditor(availableHeight:geometry.size.height-82,console:true)
                    }
                    Divider()
                    masterStrip(console:true).padding(.horizontal,8).padding(.vertical,3)
                }
            } else {
                // Keep every existing control reachable at smaller sizes.
                ScrollView {
                    fullEditor(availableHeight:geometry.size.height)
                        .frame(minHeight:geometry.size.height,alignment:.top)
                }
            }
        }.frame(minWidth:420,minHeight:240).background(StudioPalette.canvas).tint(StudioPalette.accent).preferredColorScheme(.dark)
            .sheet(isPresented:$showHiFi) { HiFiWorkspaceView(model:hifi,stereoBusy:model.routeState != 0) }
            .alert("A/B · Nivel estimado", isPresented:$showABLevel) {
                Button("Cerrar",role:.cancel) {}
            } message: {
                Text(abLevelText)
            }
            .alert("LJ Intelligence", isPresented:$showAdvisor) {
                Button("Cerrar",role:.cancel) {}
            } message: {
                Text(advisorReport)
            }
            .task(id: model.routeState != 0 || hifi.checking) {
                // No periodic wakeups at all when no route is active.
                guard model.routeState != 0 || hifi.checking else { return }
                while !Task.isCancelled {
                    let hidden = minimized || applicationHidden || NSApp.isHidden
                    model.pollAudio(visual:!hidden)
                    hifi.pollCheck(visual:!hidden)
                    do { try await Task.sleep(nanoseconds:hidden ? 1_000_000_000 : 200_000_000) }
                    catch { return }
                }
            }
            .onChange(of:minimized || applicationHidden,initial:true) { _,hidden in
                if hidden { finishGraphGesture() }
                model.setGraphVisible(!hidden)
            }
            .onReceive(NotificationCenter.default.publisher(for:NSWindow.didMiniaturizeNotification)) { note in
                if (note.object as? NSWindow)?.title == "LJ-EQ Studio" {
                    minimized = true; model.pollAudio(visual:false); hifi.pollCheck(visual:false); model.flushSession(); hifi.flush()
                }
            }
            .onReceive(NotificationCenter.default.publisher(for:NSWindow.didDeminiaturizeNotification)) { note in
                if (note.object as? NSWindow)?.title == "LJ-EQ Studio" { minimized = false; model.pollAudio(); hifi.pollCheck() }
            }
            .onReceive(NotificationCenter.default.publisher(for:NSApplication.didBecomeActiveNotification)) { _ in
                startup.refresh()
            }
            .onReceive(NotificationCenter.default.publisher(for:NSApplication.didHideNotification)) { _ in
                applicationHidden = true; model.pollAudio(visual:false); hifi.pollCheck(visual:false)
            }
            .onReceive(NotificationCenter.default.publisher(for:NSApplication.didUnhideNotification)) { _ in
                applicationHidden = false
                model.pollAudio(visual:!minimized); hifi.pollCheck(visual:!minimized)
            }
            .onAppear { hifi.restore(); startup.refresh(); applicationHidden = NSApp.isHidden }
            .task(id: !minimized && !applicationHidden && updates.automatic) {
                guard !minimized, !applicationHidden, updates.automatic else { return }
                await updates.automaticLoop()
            }
            .onDisappear { model.setGraphVisible(false); model.stopAudio(); hifi.stopCheck(); model.flushSession(); hifi.flush() }
            .onReceive(NotificationCenter.default.publisher(for:Notification.Name("LJEQSystemWillSleep"))) { _ in
                model.stopAudio(); hifi.stopCheck(); model.flushSession(); hifi.flush()
            }
            .onReceive(NotificationCenter.default.publisher(for: NSApplication.willTerminateNotification)) { _ in
                model.stopAudio(); model.flushSession(); hifi.flush()
            }
    }
    private func masterStrip(console: Bool = false) -> some View {
        HStack(spacing:16) {
            Text("GANANCIA DE SALIDA").font(.caption.weight(.medium)).foregroundStyle(.secondary)
            masterGainSlider().frame(maxWidth:360)
            if console {
                Divider().frame(height:34)
                VStack(alignment:.leading,spacing:3) {
                    Label(model.routeStatus,systemImage:model.routeState == 3 ? "waveform" : "speaker.wave.2")
                        .font(.caption).foregroundStyle(.secondary)
                        .lineLimit(1).help(model.routeStatus)
                    if !model.routeTelemetry.isEmpty {
                        Text(model.routeTelemetry).font(.caption2.monospacedDigit()).foregroundStyle(.secondary)
                            .lineLimit(1).help(model.routeTelemetry)
                    }
                    Text(model.status).font(.caption2).foregroundStyle(.secondary)
                        .lineLimit(1).help(model.status)
                }.frame(maxWidth:.infinity,alignment:.leading)
            } else { Spacer(minLength:8) }
        }
        .padding(console ? 4 : 8)
        .background(StudioPalette.panel,in:RoundedRectangle(cornerRadius:3))
    }
    private func bandSlider(_ band: LJBand, _ key: WritableKeyPath<LJBand,Double>,
                            _ range: ClosedRange<Double>, token: UInt64, logScale: Bool = false) -> some View {
        Slider(value:Binding(get:{
            let value = band[keyPath:key]
            return logScale ? log10(value) : value
        },set:{ position in
            guard token == model.editEpoch, sliderToken == nil || sliderToken == token,
                  !(key == \LJBand.gain && band.fixedGain),
                  position.isFinite, canEditConsoleBand else { return }
            let value = logScale ? min(20000,max(20,pow(10,position))) : position
            let changed = model.change(token,record:sliderToken == nil || !sliderRecorded) {
                $0[keyPath:key] = value
            }
            if changed && sliderToken != nil { sliderRecorded = true }
        }),in:range,onEditingChanged:{ editing in
            sliderToken = editing ? token : nil
            sliderRecorded = false
        })
    }
    private func fullEditor(availableHeight: CGFloat, console: Bool = false) -> some View {
        VStack(alignment: .leading, spacing: console ? 10 : 16) {
            HStack {
                VStack(alignment: .leading, spacing: 4) {
                    Text("LJ-EQ Studio").font(.system(size: 23, weight: .semibold))
                    Text("Editor paramétrico · DSP nativo").font(.caption).foregroundStyle(.secondary)
                }
                Spacer()
                Button("Abrir perfil", action: model.openProfile).disabled(model.routeState != 0)
                Button("Guardar", action: model.saveProfile)
                profileMenu()
                Button("Plano", action: model.reset).disabled(model.routeState != 0)
                Toggle("Bypass", isOn: Binding(get: {model.bypass}, set: model.setBypass)).toggleStyle(.switch)
            }
            HStack {
                Picker("Dominio", selection: Binding(get: { model.domain }, set: model.setDomain)) {
                    Text("Estéreo").tag(UInt32(0))
                    Text("L / R").tag(UInt32(1))
                    Text("M / S").tag(UInt32(2))
                }.pickerStyle(.segmented).frame(maxWidth:300)
                if model.domain != 0 {
                    Picker("Editar", selection: Binding(get: { model.activeDomain }, set: model.selectDomain)) {
                        Text(model.domain == 1 ? "Izquierdo" : "Mid").tag(UInt32(0))
                        Text(model.domain == 1 ? "Derecho" : "Side").tag(UInt32(1))
                    }.pickerStyle(.segmented).frame(maxWidth:240)
                }
                Spacer()
                Button("Estéreo",action:model.editStereo).disabled(model.domain != 0)
                Menu("Edición") {
                    Button("Deshacer") { model.historyStep(true) }.disabled(editingControl || !model.canUndo || model.routeState != 0)
                    Button("Rehacer") { model.historyStep(false) }.disabled(editingControl || !model.canRedo || model.routeState != 0)
                    Menu("Número de bandas") {
                        ForEach(StudioModel.layouts,id:\.self) { count in
                            Button { model.resizeBands(count) } label: {
                                if model.bands.count == count { Label("\(count) bandas",systemImage:"checkmark") }
                                else { Text("\(count) bandas") }
                            }
                        }
                    }.disabled(editingControl || model.routeState != 0)
                    Button(model.locked(model.selection) ? "Desbloquear banda" : "Bloquear banda",action:model.toggleLock)
                        .disabled(editingControl || model.routeState != 0 || model.bands.isEmpty)
                    Button("Preamp automático",action:model.autoHeadroom)
                        .disabled(editingControl || model.bypass || model.soloActive || (model.domain != 0 && model.routeState != 0))
                    if advisorVisible {
                        Button("LJ Intelligence · Analizar perfil") {
                            guard !graphGestureActive else { return }
                            advisorReport = model.audioAdviceReport()
                            showAdvisor = true
                        }
                        Button("LJ Intelligence · Analizar espectro") {
                            guard !graphGestureActive else { return }
                            advisorReport = model.spectrumAdviceReport()
                            showAdvisor = true
                        }
                    }
                    Divider()
                    Button("Guardar referencia A",action:model.storeReference)
                    Button("Comparar A/B",action:model.compareReference).disabled(!model.hasReference || model.routeState != 0)
                    Button("A/B · Estimar compensación de nivel") {
                        guard !graphGestureActive else { return }
                        abLevelText = model.abLevelReport()
                        showABLevel = true
                    }.disabled(!model.hasReference)
                    Button(model.showPhase ? "Ocultar fase" : "Mostrar fase",action:model.togglePhase)
                }
                Menu("Configuración") {
                    Picker("Color de las bandas", selection: $uniformBands) {
                        Text("Multicolor").tag(false)
                        Text("Color uniforme").tag(true)
                    }
                    Menu("Personalizar espacio de trabajo") {
                        Toggle("Mostrar espectro", isOn: $showSpectrum)
                        Toggle("Mostrar medidores", isOn: $showMeters)
                        Toggle("Mostrar escala de frecuencias", isOn: $showFrequencyScale)
                        Toggle("Mostrar escala de ganancia (dB)", isOn: $showGainScale)
                        Toggle("Mostrar LJ Intelligence", isOn: $advisorVisible)
                        Divider()
                        Button { applyWorkspace(0) } label: {
                            if workspaceMask == 0 { Label("Minimalista", systemImage: "checkmark") }
                            else { Text("Minimalista") }
                        }
                        Button { applyWorkspace(1) } label: {
                            if workspaceMask == 1 { Label("Equilibrado", systemImage: "checkmark") }
                            else { Text("Equilibrado") }
                        }
                        Button { applyWorkspace(15) } label: {
                            if workspaceMask == 15 { Label("Profesional", systemImage: "checkmark") }
                            else { Text("Profesional") }
                        }
                        Button("Guardar mi espacio") { if !graphGestureActive { savedWorkspace = workspaceMask } }
                        Button("Restaurar mi espacio") { applyWorkspace(savedWorkspace) }
                            .disabled(!(0...15).contains(savedWorkspace))
                    }
                    Divider()
                    Button(startup.enabled ? "Desactivar inicio con macOS" : "Iniciar con macOS · minimizado") { startup.setEnabled(!startup.enabled) }
                    if startup.approvalRequired { Button("Autorizar en Ajustes del Sistema") { SMAppService.openSystemSettingsLoginItems() } }
                    Text(startup.status)
                    Divider()
                    Toggle("Buscar actualizaciones automáticamente",isOn:$updates.automatic)
                    Button(updates.available == nil ? "Buscar actualizaciones" : "Descargar nueva versión") {
                        if let release = updates.available {
                            let alert = NSAlert(); alert.messageText = "LJ-EQ Studio " + release.version
                            alert.informativeText = release.notes + "\n\nSe abrirá la descarga del ZIP para Mac. Después verifica el archivo desde este menú y confirma la firma de distribución de Apple. Tus perfiles permanecen en Application Support."
                            alert.addButton(withTitle:"Abrir descarga"); alert.addButton(withTitle:"Cancelar")
                            if alert.runModal() == .alertFirstButtonReturn { model.flushSession(); if hifi.flush() { updates.openDownload() } }
                        } else { updates.start() }
                    }.disabled(updates.checking)
                    if updates.available != nil {
                        Button("Verificar ZIP descargado") { updates.verifyDownloadedArchive() }.disabled(updates.checking)
                    }
                    Text(updates.status)
                    Divider()
                    Button("Copiar diagnóstico del motor") { copyEngineDiagnostic() }
                }
                if !console { Button(hifi.continuousHiFi ? "Hi-Fi activo" : "Hi-Fi") { showHiFi = true } }
                if hifi.continuousHiFi { Button("Detener Hi-Fi",action:hifi.stopCheck) }
                Text(String(format:"Respuesta calculada · %.1f kHz",Double(model.responseRate)/1000)).font(.caption).foregroundStyle(.secondary)
            }
            if !console { masterStrip() }
            if console {
                HStack(alignment:.top,spacing:6) {
                    VStack(spacing:6) {
                        responseGraph(compact:false)
                            .frame(height:max(290,availableHeight-570))
                        consoleBandBank()
                    }
                    consoleInspector()
                    if showMeters || model.sessionStereoPeaks.contains(where:{$0 >= 0}) {
                        consoleStereoMeter().frame(height:max(395,availableHeight-465))
                    }
                }
            } else {
                responseGraph(compact:false)
                    .frame(height:max(290,availableHeight-490))
            }
            if showSpectrum {
                HStack {
                    Text(model.spectrumStatus).font(.caption).foregroundStyle(.secondary)
                    Spacer()
                    Text("−100 a 0 dBFS").font(.caption.monospacedDigit()).foregroundStyle(.secondary)
                }
                Canvas { context, size in
                    guard model.spectrumLeft.count == 96, model.spectrumRight.count == 96 else { return }
                    let width = size.width / 96
                    for i in 0..<96 {
                        let l = size.height * CGFloat((min(0,max(-100,model.spectrumLeft[i]))+100)/100)
                        let r = size.height * CGFloat((min(0,max(-100,model.spectrumRight[i]))+100)/100)
                        context.fill(Path(CGRect(x:CGFloat(i)*width,y:size.height-l,width:width*0.43,height:l)),with:.color(accent.opacity(0.85)))
                        context.fill(Path(CGRect(x:CGFloat(i)*width+width*0.45,y:size.height-r,width:width*0.43,height:r)),with:.color(StudioPalette.spectrum.opacity(0.75)))
                    }
                }.frame(height:64).background(.black.opacity(0.3),in:RoundedRectangle(cornerRadius:8))
            }
            if showMeters {
                HStack(spacing:12) {
                    ForEach(0..<4, id: \.self) { i in
                        VStack(alignment:.leading,spacing:3) {
                            Text(["LUFS M","LUFS S","LUFS I","Pico 4× · dBTP est."][i])
                                .font(.caption2).foregroundStyle(.secondary)
                            Text(model.metricLabels[i]).font(.system(.headline,design:.monospaced))
                        }.frame(maxWidth:.infinity,alignment:.leading)
                            .padding(8).background(.white.opacity(0.04),in:RoundedRectangle(cornerRadius:8))
                    }
                }
            }
            if model.metricLoss {
                Text("Medición incompleta · pérdidas de análisis").font(.caption).foregroundStyle(.orange)
            } else if model.metricSegment {
                Text("LUFS integrado y pico estimados desde la última reanudación del análisis").font(.caption).foregroundStyle(.secondary)
            }
            if model.metricOverflow {
                Text("LUFS integrado alcanzó su límite de historial; el pico sigue disponible si no hubo pérdidas").font(.caption).foregroundStyle(.orange)
            }
            if !console && model.bands.indices.contains(model.selection) {
                let band = model.bands[model.selection], token = model.editEpoch
                HStack {
                    // A single compact selector preserves keyboard/VoiceOver access
                    // to all filters, including overlapping graph points.
                    bandPicker.frame(maxWidth:210)
                    filterPicker(band,token).frame(maxWidth:220)
                    bandSwitch(band,token)
                    Spacer()
                    soloButton
                    dynamicMenu
                }
                HStack(spacing: 20) {
                    VStack(alignment:.leading) {
                        Text("Frecuencia · \(band.frequencyText)")
                        bandSlider(band,\.hz,log10(20.0)...log10(20000.0),token:token,logScale:true)
                            .accessibilityLabel("Frecuencia")
                            .accessibilityValue(Text(band.frequencyText))
                    }
                    VStack(alignment:.leading) {
                        if band.fixedGain {
                            Text(band.shortFilter)
                            Text("Ganancia fija").foregroundStyle(.secondary)
                        } else {
                            Text(String(format:"Ganancia · %+.1f dB",band.gain))
                            bandSlider(band,\.gain,-24...24,token:token)
                                .accessibilityLabel("Ganancia")
                                .accessibilityValue(Text(String(format:"%+.1f dB",band.gain)))
                        }
                    }
                    VStack(alignment:.leading) {
                        if band.usesQ {
                            Text(String(format:"Q · %.2f",band.q))
                            bandSlider(band,\.q,0.25...10,token:token)
                                .accessibilityLabel("Q")
                        } else {
                            Text(String(format:"Pendiente · %.2f",band.slope))
                            bandSlider(band,\.slope,0.1...1,token:token)
                                .accessibilityLabel("Pendiente")
                        }
                    }
                }
                .disabled(!canEditConsoleBand || band.enabled == 0 || model.locked(model.selection))
                .onDisappear { sliderToken = nil; sliderRecorded = false }
            }
            if !console {
                HStack {
                    Label(model.routeStatus, systemImage: model.routeState == 3 ? "waveform" : "speaker.wave.2")
                        .font(.caption).foregroundStyle(.secondary)
                    Spacer()
                    Toggle("Prueba 5 min", isOn: $model.extendedTest).toggleStyle(.checkbox)
                        .disabled(model.routeState != 0)
                    if model.routeState == 0 { startAudioButtons }
                    else { Button("Detener audio",action:model.stopAudio).disabled(model.routeState == 4) }
                }
                if !model.routeTelemetry.isEmpty {
                    Text(model.routeTelemetry).font(.caption.monospacedDigit()).foregroundStyle(.secondary)
                }
                Text(model.status).font(.caption).foregroundStyle(.secondary)
            }
        }.padding(20)
    }
}
@MainActor final class StudioStartup: ObservableObject {
    static let shared = StudioStartup()
    @Published private(set) var enabled = false
    @Published private(set) var approvalRequired = false
    @Published private(set) var status = "Inicio con macOS"
    private let configured = "LJEQ.LoginItemConfigured.v1"
    func refresh() {
        let state = SMAppService.mainApp.status
        enabled = state == .enabled
        approvalRequired = state == .requiresApproval
        status = enabled ? "Inicio automático activado" : approvalRequired ? "Pendiente de autorización en macOS" : "Inicio automático desactivado"
    }
    func setEnabled(_ on: Bool) {
        do {
            if on {
                if SMAppService.mainApp.status == .notRegistered { try SMAppService.mainApp.register() }
                else if SMAppService.mainApp.status == .requiresApproval { SMAppService.openSystemSettingsLoginItems() }
            } else if SMAppService.mainApp.status == .enabled || SMAppService.mainApp.status == .requiresApproval {
                try SMAppService.mainApp.unregister()
            }
            UserDefaults.standard.set(true,forKey:configured)
            refresh()
        } catch { refresh(); status = "No se pudo cambiar el inicio automático" }
    }
    func initializeOnce() {
        refresh()
        guard !UserDefaults.standard.bool(forKey:configured) else { return }
        // Do not override later approval/disable choices in System Settings.
        UserDefaults.standard.set(true,forKey:configured)
        if SMAppService.mainApp.status == .notRegistered { setEnabled(true) }
    }
}
@MainActor final class StudioAppDelegate: NSObject, NSApplicationDelegate {
    private var waitingForAudio = false
    private var launchedAtLogin = false
    private func inspectLaunchEvent() {
        guard let event = NSAppleEventManager.shared().currentAppleEvent else { return }
        if event.paramDescriptor(forKeyword:AEKeyword(keyAEPropData))?.enumCodeValue == OSType(keyAELaunchedAsLogInItem) ||
            event.attributeDescriptor(forKeyword:AEKeyword(keyAELaunchedAsLogInItem)) != nil {
            launchedAtLogin = true
        }
    }
    func applicationWillFinishLaunching(_ notification:Notification) { inspectLaunchEvent() }
    func applicationDidFinishLaunching(_ notification:Notification) {
        // Never keep a muted replacement route alive across system sleep.
        // A fresh manual activation runs a new unmuted preflight.
        NSWorkspace.shared.notificationCenter.addObserver(self,selector:#selector(systemWillSleep(_:)),name:NSWorkspace.willSleepNotification,object:nil)
        inspectLaunchEvent()
        if launchedAtLogin {
            StudioStartup.shared.refresh()
            // SwiftUI may create the main window after this delegate callback.
            // Minimize once, not on subsequent manual Dock activation.
            Task { @MainActor in
                for _ in 0..<20 {
                    if let window = NSApp.windows.first(where: { $0.title == "LJ-EQ Studio" && $0.isVisible }) {
                        if !window.isMiniaturized { window.miniaturize(nil) }
                        return
                    }
                    try? await Task.sleep(nanoseconds:100_000_000)
                }
            }
        } else { StudioStartup.shared.initializeOnce() }
    }
    @objc private func systemWillSleep(_ notification:Notification) {
        ljroute_request_shutdown()
        NotificationCenter.default.post(name:Notification.Name("LJEQSystemWillSleep"),object:nil)
    }
    func applicationShouldTerminate(_ sender: NSApplication) -> NSApplication.TerminateReply {
        if waitingForAudio { return .terminateLater }
        ljroute_request_shutdown()
        if ljroute_shutdown_pending() == 0 { return .terminateNow }
        waitingForAudio = true
        Task { @MainActor in
            let deadline = ProcessInfo.processInfo.systemUptime + 5
            while ljroute_shutdown_pending() != 0 && ProcessInfo.processInfo.systemUptime < deadline {
                try? await Task.sleep(nanoseconds: 100_000_000)
            }
            waitingForAudio = false
            let ready = ljroute_shutdown_pending() == 0
            sender.reply(toApplicationShouldTerminate: ready)
            if !ready {
                let alert = NSAlert()
                alert.messageText = "Core Audio todavía está cerrando la ruta"
                alert.informativeText = "El cierre normal se canceló para evitar interrumpir la limpieza. Vuelve a cerrar LJ-EQ cuando termine."
                alert.addButton(withTitle: "Entendido")
                alert.runModal()
            }
        }
        return .terminateLater
    }
}
@main struct LJStudioApp: App {
    @NSApplicationDelegateAdaptor(StudioAppDelegate.self) private var delegate
    var body: some Scene {
        Window("LJ-EQ Studio", id: "studio") { StudioView() }
            .defaultSize(width:1100,height:820)
            .windowResizability(.contentMinSize)
    }
}
