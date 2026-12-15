import SwiftUI
import AppKit
import UniformTypeIdentifiers
import Combine
import ServiceManagement
import Carbon

@MainActor final class StudioModel: ObservableObject {
    @Published private(set) var bands: [LJBand] = []
    @Published private(set) var curve: [Double] = []
    @Published private(set) var bandCurve: [Double] = []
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
                rebuildBandCurve()
                if soloActive, let route { ljroute_stop(route) }
            }
        }
    }
    @Published private(set) var editEpoch: UInt64 = 1
    @Published private(set) var profileTitle = "Personalizado"
    static let musicNames = ["Plano","Rock","Metal","Salsa","Hip-Hop","Jazz","Clásica","Electrónica","Reguetón","Blues","Voces / acústica","Contorno suave","Detalle de guitarra"]
    static let equipmentNames = ["Portátil","Altavoces de escritorio","Audífonos Hi-Fi","Sistema 2.1 · solo EQ","Exterior / PA","Referencia Hi-Fi"]
    @Published var status = "Editor paramétrico"
    @Published private(set) var routeState: UInt32 = 0
    @Published private(set) var routeStatus = "Audio del sistema · desconectado"
    @Published private(set) var routeTelemetry = ""
    private var lastEngineReading = LJRouteReading()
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
            recoveryCount = recovered; clearSpectrum("Espectro esperando datos")
        }
        var reading = LJRouteReading()
        let hasReading = ljroute_read(route, &reading) != 0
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
            if reading.limited_samples > 0 { telemetry += " · Reduce preamp" }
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
                let message = dropped > 0 || gaps > 0 ? "Espectro de salida · pérdidas de análisis" : "Espectro de salida · L/R · dBFS"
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
    @Published private(set) var signalRevision: UInt64 = 0
    func signalSnapshot() -> Data? {
        guard route == nil else { return nil }
        return try? encoded()
    }
    func refresh() {
        signalRevision &+= 1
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
        rebuildBandCurve()
    }
    private func rebuildBandCurve() {
        guard graphVisible, !graphCompact, let engine, !curve.isEmpty,
              bands.indices.contains(selection), !bypass, bands[selection].enabled != 0 else {
            if !bandCurve.isEmpty { bandCurve = [] }
            return
        }
        var next = [Double](repeating:0,count:curveSampleCount)
        let ok = ljstudio_band_curve(engine,responseRate,UInt32(selection),&next,UInt32(curveSampleCount)) != 0
        bandCurve = ok ? next : []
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
        guard token == editEpoch, let engine, bands.indices.contains(selection) else { return false }
        let old = bands[selection]
        var band = old; update(&band)
        guard band.hz != old.hz || band.gain != old.gain || band.q != old.q ||
              band.slope != old.slope || band.kind != old.kind || band.enabled != old.enabled else { return false }
        if ljstudio_set_grouped(engine, UInt32(selection), band, record ? 1 : 0) != 0 {
            if profileTitle != "Personalizado" { profileTitle = "Personalizado" }
            refresh(); saveSession(); return true
        } else { status = "Parámetro fuera de rango"; return false }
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
    func savedResponse() -> (scope:String,curve:[Double])? {
        guard hasReference, let engine else { return nil }
        var domain: UInt32 = 0, active: UInt32 = 0
        var db = [Double](repeating:0,count:601)
        guard ljstudio_reference_curve(engine,responseRate,&db,601,&domain,&active) != 0 else { return nil }
        let scope: String
        switch domain {
        case 1: scope = active == 0 ? "L / R · L" : "L / R · R"
        case 2: scope = active == 0 ? "M / S · Mid" : "M / S · Side"
        default: scope = "Estéreo"
        }
        return (scope,db)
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
    func resizeBands(_ count: Int) {
        guard route == nil, let engine, (5...16).contains(count), count != bands.count,
              ljstudio_resize_bands(engine,UInt32(count)) != 0 else { return }
        editEpoch &+= 1
        profileTitle = "Personalizado"
        refresh()
        saveSession()
        status = "Curva de \(count) bandas · Deshacer recupera el ajuste anterior"
    }
    func stereoDraft() -> StereoDraft? {
        var draft = StereoDraft(epoch:editEpoch)
        guard let engine, domain == 0,
              ljstudio_stereo_get(engine,&draft.mode,&draft.balance,&draft.width) != 0 else { return nil }
        return draft
    }
    func saveStereo(_ draft: StereoDraft) -> Bool {
        guard let engine, domain == 0, draft.epoch == editEpoch,
              ljstudio_stereo_set(engine,draft.mode,draft.balance,draft.width) != 0 else { return false }
        profileTitle = "Personalizado"
        refresh()
        saveSession()
        return true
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
    func dynamicDraft() -> DynamicDraft? {
        var band = LJDynamicBand()
        guard route == nil, let engine, bands.indices.contains(selection),
              ljstudio_dynamic_get(engine,UInt32(selection),&band) != 0 else { return nil }
        return DynamicDraft(epoch:editEpoch,index:selection,band:band)
    }
    func saveDynamic(_ draft: DynamicDraft) -> Bool {
        guard route == nil, let engine, draft.epoch == editEpoch, draft.index == selection,
              ljstudio_dynamic_set(engine,UInt32(draft.index),draft.band) != 0 else { return false }
        refresh()
        saveSession()
        status = "Filtro dinámico guardado · se aplicará en la próxima ruta"
        return true
    }
    private func encoded() throws -> Data {
        guard let engine else { throw CocoaError(.fileWriteUnknown) }
        var buffer = [CChar](repeating: 0, count: 16384)
        let size = ljstudio_export(engine, &buffer, UInt32(buffer.count))
        guard size > 0 else { throw CocoaError(.fileWriteUnknown) }
        return buffer.withUnsafeBytes { Data($0.prefix(Int(size))) }
    }
    private func importData(_ data: Data) throws {
        guard let engine, !data.isEmpty, data.count <= 16384 else { throw CocoaError(.fileReadCorruptFile) }
        let success = data.withUnsafeBytes { bytes in
            ljstudio_import(engine, bytes.bindMemory(to: CChar.self).baseAddress, UInt32(data.count))
        }
        guard success != 0 else { throw CocoaError(.fileReadCorruptFile) }
    }
    private func readBounded(_ url: URL) throws -> Data {
        let info = try url.resourceValues(forKeys: [.isRegularFileKey, .isSymbolicLinkKey, .fileSizeKey])
        guard info.isRegularFile == true, info.isSymbolicLink != true,
              let size = info.fileSize, size > 0, size <= 16384 else {
            throw CocoaError(.fileReadCorruptFile)
        }
        let handle = try FileHandle(forReadingFrom: url)
        defer { try? handle.close() }
        let data = try handle.read(upToCount: 16385) ?? Data()
        guard data.count == size, !data.isEmpty, data.count <= 16384 else { throw CocoaError(.fileReadCorruptFile) }
        return data
    }
    private func validated(_ data: Data) -> Bool {
        guard !data.isEmpty, data.count <= 16384, let probe = ljstudio_create() else { return false }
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
    @Published private(set) var response: [Double] = []
    private var displaySamples = 0
    private var displayVisible = true
    func setDisplayVisible(_ visible: Bool) {
        guard visible != displayVisible else { return }
        displayVisible = visible
        refreshDisplay()
    }
    func setDisplaySamples(_ count: Int) {
        guard count != displaySamples else { return }
        displaySamples = count
        refreshDisplay()
    }
    private func refreshDisplay() {
        guard displayVisible, displaySamples >= 2, displaySamples <= 4096, let handle else {
            if let handle { ljhifi_release_curve_cache(handle) }
            if !response.isEmpty { response = [] }
            return
        }
        var db = [Double](repeating:0,count:displaySamples)
        let ok = ljhifi_render_curve(handle,&db,UInt32(displaySamples)) != 0
        response = ok ? db : []
    }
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
        let editing = continuousHiFi && ljroute_hifi_edit_ready(route) != 0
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
        refreshDisplay()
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
// The adjacent numeric fields retain finer values than the 1000 dial positions.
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
                let radius=max(1,min(size.width,size.height)/2-7)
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
                for i in 0...24 {
                    let f = Double(i)/24
                    let major = i % 4 == 0
                    var tickMark = Path()
                    tickMark.move(to:point(f,radius+2))
                    tickMark.addLine(to:point(f,radius+(major ? 6 : 4)))
                    let color = i == 12 ? StudioPalette.ink : major ? StudioPalette.muted : StudioPalette.outline
                    context.stroke(tickMark,with:.color(color),lineWidth:major ? 1.25 : 0.8)
                }
                context.stroke(arc(1),with:.color(StudioPalette.outline),lineWidth:2.5)
                if fraction>0 { context.stroke(arc(fraction),with:.color(accent),lineWidth:2) }
                let inner=max(1,radius-5)
                let circle=Path(ellipseIn:CGRect(x:center.x-inner,y:center.y-inner,width:2*inner,height:2*inner))
                context.fill(circle,with:.linearGradient(Gradient(colors:[StudioPalette.raised,StudioPalette.canvas]),
                             startPoint:CGPoint(x:center.x,y:0),endPoint:CGPoint(x:center.x,y:size.height)))
                context.stroke(Path(ellipseIn:circle.boundingRect.insetBy(dx:2,dy:2)),with:.color(StudioPalette.edge),lineWidth:1)
                context.stroke(circle,with:.color(StudioPalette.outline),lineWidth:1)
                var pointer=Path()
                pointer.move(to:point(fraction,inner*0.38))
                pointer.addLine(to:point(fraction,max(1,inner-3)))
                context.stroke(pointer,with:.color(StudioPalette.ink),lineWidth:1.5)
            }
            .frame(width:82,height:82)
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
        }
        .frame(width:82)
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

// Shared by the full console, compact view and Hi-Fi.
struct StudioGainFader: View {
    let scope: String
    @Binding var value: Double
    var onEditingChanged: (Bool) -> Void = { _ in }
    var compact: Bool = false
    var body: some View {
        HStack(spacing:7) {
            Text(scope).font(.caption).foregroundStyle(StudioPalette.muted).lineLimit(1)
            StudioFader(value:$value,vertical:false,label:"Preamp " + scope,
                        tint:StudioPalette.accent,onEditingChanged:onEditingChanged)
                .frame(minWidth:52).frame(height:26)
            TextField("Preamp",value:Binding(get:{value},set:{ v in
                if v.isFinite { value = min(0,max(-24,v)) }
            }),format:.number.grouping(.never).precision(.fractionLength(1...2)))
                .textFieldStyle(.plain).font(.system(size:12,design:.monospaced))
                .multilineTextAlignment(.trailing).foregroundStyle(StudioPalette.accent)
                .padding(.bottom,4).frame(width:51)
                .overlay(alignment:.bottom) { Rectangle().fill(StudioPalette.outline).frame(height:1) }
                .accessibilityLabel("Preamp de " + scope + " en dB")
            Text("dB").font(.caption).foregroundStyle(StudioPalette.muted)
        }
        .padding(.horizontal,4).frame(maxWidth:compact ? 210 : .infinity)
    }
}

// MARK: - Main console
struct StudioView: View {
    @AppStorage("LJEQ.UniformBandColors.v1") private var uniformBands = true
    @AppStorage("LJEQ.ShowSpectrum.v1") private var showSpectrum = true
    @AppStorage("LJEQ.ShowMeters.v1") private var showMeters = true
    @AppStorage("LJEQ.ShowFrequencyScale.v1") private var showFrequencyScale = true
    @AppStorage("LJEQ.ShowGainScale.v1") private var showGainScale = true
    @AppStorage("LJEQ.ShowAdvisor.v1") private var advisorVisible = true
    @AppStorage("LJEQ.SavedWorkspace.v1") private var savedWorkspace = -1
    @StateObject private var model = StudioModel()
    @StateObject private var hifi = HiFiWorkspaceModel()
    @State private var showHiFi = false
    @AppStorage("LJEQ.ShowFaders.v1") private var showFaders = true
    @State private var signalEnabled = false
    @State private var signal: StudioSignal?
    @State private var signalRevision: UInt64?
    @State private var hoveringBand: Int?
    @State private var compactWorkspace = false
    @State private var panel: StudioPanel? = nil
    @State private var abDisplay: (scope:String,curve:[Double])?
    @State private var report = ""
    @StateObject private var startup = StudioStartup.shared
    @StateObject private var updates = StudioUpdates()
    @State private var minimized = false
    @State private var applicationHidden = false
    @Environment(\.displayScale) private var displayScale
    @State private var graphDrag: GraphDrag? = nil
    @State private var graphGestureActive = false
    @GestureState private var graphTracking = false
    @State private var activeDial: UInt32? = nil
    @State private var consoleDragIndex: Int? = nil
    @State private var consoleDragToken: UInt64 = 0
    @State private var consoleDragRecorded = false
    @State private var gainDragToken: UInt64? = nil
    @State private var gainDragRecorded = false
    private var editingControl: Bool {
        graphGestureActive || activeDial != nil || consoleDragIndex != nil || gainDragToken != nil
    }
    private struct GraphDrag {
        let token: UInt64
        let bandIndex: Int
        let originalGain: Double
        let size: CGSize
        let fine: Bool
        var moved = false
        var recorded = false
    }
    private let accent = StudioPalette.accent
    private func plot(_ size: CGSize, compact: Bool) -> LJGraphPlot {
        var p = ljstudio_graph_plot(Double(size.width),Double(size.height))
        // La curva, la selección y los gestos comparten el espacio libre entre ejes.
        if !compact && size.width >= 300 && size.height >= 100 {
            if showGainScale { p.left = 42; if showSpectrum || model.showPhase { p.right -= 23 } }
            if showFrequencyScale { p.bottom -= 12; p.right -= 6 }
        }
        return p
    }
    private func nodePosition(_ band: LJBand, plot p: LJGraphPlot) -> CGPoint {
        return CGPoint(x:CGFloat(ljstudio_graph_x(p,band.hz)),y:CGFloat(ljstudio_graph_y(p,band.gain)))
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
            graphDrag = GraphDrag(token:model.editEpoch,bandIndex:i,originalGain:model.bands[i].gain,
                                  size:size,fine:NSEvent.modifierFlags.contains(.shift))
        }
        guard var drag = graphDrag, drag.size == size, drag.token == model.editEpoch,
              size.height > 28, size.width > 28, model.selection == drag.bandIndex,
              model.bands.indices.contains(drag.bandIndex), model.bands[drag.bandIndex].enabled != 0,
              !model.bypass, !model.soloActive, model.domain == 0 || model.routeState == 0 else { return }
        // Ignore click jitter only until the gesture actually begins.
        // Once moving, returning to the starting point restores the exact
        // original gain, even for imported values with fractional precision.
        if !drag.moved {
            guard abs(value.translation.height) >= 2 else { return }
            drag.moved = true
            graphDrag = drag
        }
        let gain = ljstudio_graph_drag_gain(bounds,drag.originalGain,Double(value.translation.height),drag.fine ? 1 : 0)
        guard abs(model.bands[drag.bandIndex].gain-gain) > 0.000001 else { return }
        if model.change(drag.token,record:!drag.recorded,{$0.gain = gain}) {
            if !drag.recorded { drag.recorded = true; graphDrag = drag }
        }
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
    private func drawBandReadout(_ context: GraphicsContext, _ size: CGSize, _ plot: LJGraphPlot, compact: Bool) {
        let index: Int
        if let drag = graphDrag, drag.moved, drag.size == size, drag.token == model.editEpoch,
           drag.bandIndex == model.selection { index = drag.bandIndex }
        else if !compact, let hoveringBand { index = hoveringBand }
        else if !compact && !showFaders { index = model.selection }
        else { return }
        guard model.bands.indices.contains(index), model.bands[index].enabled != 0, !model.bypass else { return }
        let band = model.bands[index]
        let point = nodePosition(band,plot:plot)
        let value = String(format:"%.1f Hz    %+.1f dB",band.hz,band.gain)
        let text = context.resolve(Text(value).font(.system(size:12,weight:.medium,design:.monospaced))
            .foregroundColor(StudioPalette.ink))
        let measured = text.measure(in:size)
        let width = measured.width + 16, height = measured.height + 10
        guard width + 8 <= size.width, height + 8 <= size.height else { return }
        let x = max(4,min(size.width-width-4,point.x-width/2))
        let y = point.y >= height+18 ? point.y-height-14 : min(size.height-height-4,point.y+14)
        let frame = CGRect(x:x,y:y,width:width,height:height)
        let bubble = Path(roundedRect:frame,cornerRadius:6)
        context.fill(bubble,with:.color(StudioPalette.panel))
        context.stroke(bubble,with:.color(bandColor(index)),lineWidth:1)
        context.draw(text,at:CGPoint(x:frame.midX,y:frame.midY))
    }
    private func bandColor(_ i: Int) -> Color {
        guard !model.bypass, model.bands.indices.contains(i), model.bands[i].enabled != 0 else { return .secondary }
        if uniformBands { return i == model.selection ? StudioPalette.amber : accent }
        return StudioPalette.bandColors[i % StudioPalette.bandColors.count]
    }
    private func drawNode(_ context: GraphicsContext, _ plot: LJGraphPlot, _ i: Int) {
        let selected = i == model.selection
        let color = bandColor(i)
        let p = nodePosition(model.bands[i],plot:plot)
        let radius: CGFloat = selected ? 6.5 : 4
        if selected {
            context.fill(Path(ellipseIn:CGRect(x:p.x-9.5,y:p.y-9.5,width:19,height:19)),with:.color(color.opacity(0.20)))
        }
        let circle = Path(ellipseIn:CGRect(x:p.x-radius,y:p.y-radius,width:radius*2,height:radius*2))
        context.fill(circle,with:.color(StudioPalette.canvas))
        context.stroke(circle,with:.color(color),lineWidth:selected ? 3 : 1.5)
        if selected {
            context.fill(Path(ellipseIn:CGRect(x:p.x-2,y:p.y-2,width:4,height:4)),with:.color(color))
        }
    }
    private var canEditConsoleBand: Bool {
        !model.bypass && !model.soloActive && !graphGestureActive &&
        (model.domain == 0 || model.routeState == 0)
    }
    private func endConsoleDrag() {
        consoleDragIndex = nil; consoleDragToken = 0; consoleDragRecorded = false
    }
    // MARK: - Band bank and navigation
    private func bandFader(_ i:Int, _ b:LJBand, travel:CGFloat) -> some View {
        StudioFader(value:Binding(get:{
            model.bands.indices.contains(i) ? model.bands[i].gain : 0
        },set:{ value in
            guard canEditConsoleBand, model.bands.indices.contains(i),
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
        }),vertical:true,label:String(format:"Ganancia del filtro %.0f Hz",b.hz),
            tint:bandColor(i),onEditingChanged:{ editing in
            if editing {
                guard canEditConsoleBand, model.bands.indices.contains(i) else { return }
                model.selection=i; consoleDragIndex=i
                consoleDragToken=model.editEpoch; consoleDragRecorded=false
            } else { endConsoleDrag() }
        })
        .frame(maxWidth:42).frame(height:travel)
        .disabled(!canEditConsoleBand || b.enabled == 0 || (consoleDragIndex != nil && consoleDragIndex != i))
    }
    private func bandLabel(_ i:Int, _ b:LJBand) -> some View {
        let selected = i == model.selection
        return Button { model.selection = i } label: {
            VStack(spacing:4) {
                Text(showFrequencyScale ? studioFrequency(b.hz) : String(format:"%02d",i+1))
                    .foregroundStyle(selected || b.enabled == 0 ? bandColor(i) : StudioPalette.ink)
                if !showFaders {
                    if showGainScale { Text(b.enabled == 0 ? "OFF" : String(format:"%+.1f",b.gain)) }
                    Canvas { ctx,size in
                        let half = size.width / 2
                        let delta = half * CGFloat(b.gain/24)
                        ctx.fill(Path(CGRect(x:0,y:2,width:size.width,height:1)),with:.color(StudioPalette.outline))
                        ctx.fill(Path(CGRect(x:half+min(0,delta),y:1,width:max(1,abs(delta)),height:3)),with:.color(bandColor(i)))
                        ctx.fill(Path(CGRect(x:half-0.5,y:0,width:1,height:5)),with:.color(bandColor(i)))
                    }.frame(height:5).padding(.horizontal,4)
                }
            }
            .frame(maxWidth:.infinity).contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .help(String(format:"Banda %02d · %.1f Hz · %+.2f dB",i+1,b.hz,b.gain))
        .accessibilityLabel(Text(String(format:"Banda %02d, %.1f Hz, %+.2f dB",i+1,b.hz,b.gain)))
        .accessibilityAddTraits(selected ? .isSelected : [])
        .disabled(editingControl)
    }
    private func consoleBandBank(travel: CGFloat) -> some View {
        HStack(spacing:1) {
            if showGainScale || showFrequencyScale {
                VStack(spacing:4) {
                    Text(showFrequencyScale ? "Hz" : " ")
                    if showFaders {
                        VStack(spacing:0) {
                            if showGainScale {
                                Text("+24"); Spacer(); Text("0"); Spacer(); Text("−24")
                            }
                        }.frame(height:travel)
                    }
                    if showGainScale { Text("dB") }
                    if !showFaders { Color.clear.frame(height:5) }
                }.frame(width:33).font(.system(size:10,design:.monospaced))
                    .foregroundStyle(StudioPalette.muted)
            }
            ForEach(model.bands.indices,id:\.self) { i in
                let b = model.bands[i]
                let selected = model.selection == i
                VStack(spacing:4) {
                    bandLabel(i,b)
                    if showFaders {
                        bandFader(i,b,travel:travel)
                        if showGainScale {
                            Text(b.enabled == 0 ? "OFF" : String(format:"%+.1f",b.gain))
                        }
                    }
                }
                .font(.system(size:12,design:.monospaced)).minimumScaleFactor(0.68).lineLimit(1)
                .foregroundStyle(selected ? bandColor(i) : StudioPalette.muted)
                .frame(maxWidth:.infinity).padding(.vertical,8)
                .background(selected ? StudioPalette.selection : StudioPalette.panel)
                .overlay(alignment:.leading) {
                    if i != 0 && !selected { Rectangle().fill(StudioPalette.edge).frame(width:1).padding(.vertical,7) }
                }
                .overlay(alignment:.top) {
                    if selected { Rectangle().fill(bandColor(i)).frame(height:2) }
                }
            }
        }
        .padding(.horizontal,5).background(StudioPalette.panel)
        .onChange(of:showFaders) { _,_ in endConsoleDrag() }
        .onDisappear { endConsoleDrag() }
    }
    private func railButton(_ label:String,_ symbol:String,selected:Bool = false,action:@escaping ()->Void) -> some View {
        Button(action:action) {
            VStack(spacing:5) {
                Image(systemName:symbol).font(.system(size:17,weight:.medium)).frame(height:20)
                Text(label).font(.system(size:11,weight:.medium))
            }.frame(maxWidth:.infinity,maxHeight:.infinity).contentShape(Rectangle())
        }.buttonStyle(StudioKey(style:selected ? .selectedRail : .rail))
            .accessibilityLabel(label).accessibilityAddTraits(selected ? .isSelected : [])
    }
    private var consoleNavigation: some View {
        VStack(spacing:5) {
            StudioMark().frame(height:60)
            railButton("EQ","slider.horizontal.3",selected:true) { showFaders.toggle() }
                .help(showFaders ? "Mostrar curva ampliada" : "Mostrar faders")
            railButton(hifi.continuousHiFi ? "Hi-Fi activo" : "Hi-Fi","hifispeaker.2") { showHiFi = true }
                .help("Hi-Fi multicanal")
            railButton("Dinámica","waveform.path") { panel = .dynamics }.disabled(model.routeState != 0)
            railButton("Fase","waveform.path.ecg",selected:model.showPhase,action:model.togglePhase)
                .accessibilityValue(model.showPhase ? "Visible" : "Oculta")
            Divider().padding(.horizontal,8)
            railButton("A/B","square.on.square") { panel = .comparison }
            railButton("Perfiles","folder") { panel = .profiles }
            railButton("Audio","speaker.wave.2",selected:model.routeState != 0) { panel = .audio }
            railButton("Análisis","chart.bar.xaxis") { panel = .analysis }
        }
        .padding(.horizontal,6).padding(.bottom,8)
        .frame(width:84).background(StudioPalette.rail)
        .disabled(editingControl)
    }
    private var domainName: String {
        switch model.domain {
        case 1: return model.activeDomain == 0 ? "L / R · L" : "L / R · R"
        case 2: return model.activeDomain == 0 ? "M / S · Mid" : "M / S · Side"
        default: return "Estéreo"
        }
    }
    private func header(small: Bool) -> some View {
        HStack(spacing:8) {
            VStack(alignment:.leading,spacing:4) {
                Text("LJ-EQ Studio").font(.system(size:21,weight:.semibold))
                Text(domainName + String(format:" · %.1f kHz",Double(model.responseRate)/1000))
                    .font(.caption.monospacedDigit()).foregroundStyle(StudioPalette.muted)
                    .help("Frecuencia de cálculo de la curva. Sin ruta activa se usan 48 kHz de referencia.")
            }.fixedSize().padding(.trailing,8)
            if !small {
                HStack(spacing:7) {
                    Circle().fill(sourceColor).frame(width:6,height:6)
                    Text(sourceTitle).font(.system(size:12,weight:.medium)).foregroundStyle(sourceColor)
                }.frame(maxWidth:156,alignment:.leading)
            }
            Spacer(minLength:0)
            if !small { StudioCaption("PERFIL") }
            profileMenu().frame(minWidth:105,maxWidth:268)
            Menu {
                ForEach(5...16,id:\.self) { n in
                    Button("\(n) bandas") { model.resizeBands(n) }
                        .disabled(model.bands.count == n)
                }
            } label: {
                StudioMenuLabel(title:"\(model.bands.count) bandas")
            }.menuStyle(.borderlessButton).menuIndicator(.hidden).frame(width:103).disabled(model.routeState != 0)
                .help("Cambia solo la curva seleccionada. Deshacer recupera las bandas retiradas.")
            Button("Guardar",action:model.saveProfile).buttonStyle(StudioKey(style:.primary)).keyboardShortcut("s")
            Button("Guardar A",action:model.storeReference).buttonStyle(StudioKey())
            Button("Estéreo") { panel = .stereo }.buttonStyle(StudioKey()).disabled(model.domain != 0)
            Button(model.bypass ? "Bypass ON" : "Bypass OFF") { model.setBypass(!model.bypass) }
                .buttonStyle(StudioKey(style:model.bypass ? .active : .normal))
            configurationMenu
        }.lineLimit(1).padding(.horizontal,14).frame(height:64)
            .background(StudioPalette.panel).disabled(editingControl)
    }
    // MARK: - Inspector
    private func editPrecisionDial(_ token: UInt64,_ index: Int,_ kind: UInt32,_ value: Double,record: Bool) -> Bool {
        guard token==model.editEpoch, model.selection==index,model.bands.indices.contains(index),
              canEditConsoleBand,consoleDragIndex==nil,model.bands[index].enabled != 0,value.isFinite else { return false }
        let b=model.bands[index]
        switch kind {
        case 0:
            guard (20.0...20000.0).contains(value),value != b.hz else { return false }
            return model.change(token,record:record){$0.hz=value}
        case 1:
            guard (-24.0...24.0).contains(value),value != b.gain else { return false }
            return model.change(token,record:record){$0.gain=value}
        case 2:
            guard b.kind==1,(0.25...10.0).contains(value),value != b.q else { return false }
            return model.change(token,record:record){$0.q=value}
        case 3:
            guard b.kind != 1,(0.1...1.0).contains(value),value != b.slope else { return false }
            return model.change(token,record:record){$0.slope=value}
        default:return false
        }
    }
    private func controlRow(_ label:String,kind:UInt32,value:Double,token:UInt64,index:Int) -> some View {
        let number = Binding<Double>(get:{value},set:{ v in
            _ = editPrecisionDial(token,index,kind,v,record:true)
        })
        return HStack(spacing:14) {
            StudioPrecisionDial(name:label,kind:kind,value:value,valueText:String(format:"%.4g",value),activeDial:$activeDial) { next,record in
                editPrecisionDial(token,index,kind,next,record:record)
            }
            VStack(alignment:.leading,spacing:6) {
                Text(label).font(.system(size:11)).foregroundStyle(StudioPalette.muted)
                TextField(label,value:number,format:.number.grouping(.never).precision(.fractionLength(0...4)))
                    .textFieldStyle(.plain).font(.system(size:15,design:.monospaced))
                    .padding(.bottom,4)
                    .overlay(alignment:.bottom) { Rectangle().fill(StudioPalette.outline).frame(height:1) }
            }
        }
    }
    private var domainControls: some View {
        VStack(spacing:10) {
            StudioTabs(options:["Estéreo","L / R","M / S"],index:Binding(
                get:{ Int(model.domain) },set:{ model.setDomain(UInt32($0)) }))
                .accessibilityLabel("Dominio")
            if model.domain != 0 {
                StudioTabs(options:model.domain == 1 ? ["Izquierda","Derecha"] : ["Mid","Side"],
                           index:Binding(get:{ Int(model.activeDomain) },set:{ model.selectDomain(UInt32($0)) }))
                    .accessibilityLabel("Canal en edición")
            }
        }.disabled(editingControl || model.routeState != 0)
    }
    private func inspectorKeys(_ b:LJBand,token:UInt64) -> some View {
        HStack {
            Button { _ = model.change(token) { $0.enabled = b.enabled == 0 ? 1 : 0 } } label: {
                Text(b.enabled == 0 ? "Inactiva" : "Activa").frame(maxWidth:.infinity)
            }.buttonStyle(StudioKey(style:b.enabled == 0 ? .normal : .active))
                .accessibilityLabel("Banda activa").accessibilityValue(b.enabled == 0 ? "No" : "Sí")
                .disabled(!canEditConsoleBand)
            Button {
                if model.soloActive { model.stopAudio() } else { model.startSolo() }
            } label: {
                Text(model.soloActive ? "Salir de Solo" : "Solo").frame(maxWidth:.infinity)
            }.buttonStyle(StudioKey(style:model.soloActive ? .stop : .normal))
                .disabled(model.soloActive ? model.routeState == 4 : (model.routeState != 0 || model.domain != 0 || hifi.checking))
        }
    }
    private func inspector(_ b:LJBand,index:Int,token:UInt64,small:Bool) -> some View {
        let range = b.hz < 60 ? "Subgraves" : b.hz < 250 ? "Graves" : b.hz < 2000 ? "Medios" : b.hz < 6000 ? "Presencia" : "Agudos"
        return VStack(alignment:.leading,spacing:small ? 7 : 11) {
            VStack(alignment:.leading,spacing:5) {
                HStack(spacing:7) {
                    Rectangle().fill(StudioPalette.amber).frame(width:3,height:14)
                    Text(String(format:"BANDA %02d  /  ",index+1) + range)
                    .font(.system(size:11,weight:.medium)).foregroundStyle(StudioPalette.amber)
                }
                Text(String(format:"%.1f Hz",b.hz)).font(.system(size:25,weight:.medium)).monospacedDigit()
            }
            Menu {
                ForEach(0..<3,id:\.self) { kind in
                    Button(StudioMenuLabel.filters[kind]) {
                        _ = model.change(token) { $0.kind = UInt32(kind) }
                    }
                }
            } label: {
                StudioMenuLabel(title:StudioMenuLabel.filters[Int(b.kind)],filter:b.kind)
            }.menuStyle(.borderlessButton).menuIndicator(.hidden).disabled(!canEditConsoleBand)
                .accessibilityLabel("Tipo de filtro")
            VStack(spacing:small ? 4 : 10) {
                controlRow("Frecuencia (Hz)",kind:0,value:b.hz,token:token,index:index)
                Divider()
                controlRow("Ganancia (dB)",kind:1,value:b.gain,token:token,index:index)
                Divider()
                controlRow(b.kind == 1 ? "Q" : "Pendiente",kind:b.kind == 1 ? 2 : 3,
                           value:b.kind == 1 ? b.q : b.slope,token:token,index:index)
            }
            .id("\(token)-\(index)-\(b.kind)").disabled(!canEditConsoleBand || b.enabled == 0)
            if !small { StudioCaption("CONTROL DE BANDA") }
            inspectorKeys(b,token:token)
            Divider()
            domainControls
            HStack {
                Button(action:model.autoHeadroom) { Text("Auto Preamp").frame(maxWidth:.infinity) }
                    .disabled(editingControl || !canEditConsoleBand)
                    .help("Reduce el preamp de esta curva para buscar 1 dB de margen estimado.")
                Button(action:model.reset) { Text("Restablecer").frame(maxWidth:.infinity) }
                    .disabled(editingControl || model.routeState != 0)
                    .help("Restablece el perfil completo. Puedes deshacer este cambio.")
            }.buttonStyle(StudioKey())
        }.padding(14).disabled(graphGestureActive || consoleDragIndex != nil)
    }
    private func consoleInspector(small:Bool) -> some View {
        ScrollView {
            if model.bands.indices.contains(model.selection) {
                inspector(model.bands[model.selection],index:model.selection,token:model.editEpoch,small:small)
            }
        }
        .frame(width:small ? 244 : 274).background(StudioPalette.panel)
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
        .disabled(hifi.continuousHiFi || (model.domain != 0 && model.routeState != 0) || model.bypass || model.soloActive || graphGestureActive || consoleDragIndex != nil)
        .onDisappear { gainDragToken = nil; gainDragRecorded = false }
    }
    private func profileMenu(compact: Bool = false) -> some View {
        Menu {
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
                if compactWorkspace { Button("Volver a la consola") { compactWorkspace = false } }
                Picker("Banda",selection:$model.selection) {
                    ForEach(model.bands.indices,id:\.self) { i in
                        Text(String(format:"%02d · %.1f Hz",i+1,model.bands[i].hz)).tag(i)
                    }
                }
                Button("Guardar perfil",action:model.saveProfile)
                Divider()
                if model.routeState == 0 {
                    Button("Activar EQ continuo",action:model.startContinuousAudio).disabled(hifi.checking)
                    Button("Probar audio del sistema",action:model.startAudioLab).disabled(hifi.checking)
                } else {
                    Button("Detener prueba de audio",action:model.stopAudio).disabled(model.routeState == 4)
                }
                Text(model.routeStatus)
                if hifi.continuousHiFi { Button("Detener Hi-Fi",action:hifi.stopCheck) }
            }
        } label: {
            StudioMenuLabel(title:model.profileTitle)
        }.menuStyle(.borderlessButton).menuIndicator(.hidden)
            .accessibilityLabel("Perfil " + model.profileTitle)
            .disabled(model.routeState == 4)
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
    private var configurationMenu: some View {
        Menu {
            Picker("Color de las bandas", selection: $uniformBands) {
                Text("Multicolor").tag(false)
                Text("Color uniforme").tag(true)
            }
            Button("Modo compacto") { compactWorkspace = true }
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
        } label: {
            Label("Configuración",systemImage:"gearshape").labelStyle(.iconOnly)
        }.menuStyle(.borderlessButton).menuIndicator(.hidden).fixedSize().help("Configuración")
    }
    // MARK: - Response plot
    private func legend(_ name:String,_ color:Color) -> some View {
        HStack(spacing:5) {
            Capsule().fill(color).frame(width:15,height:2)
            Text(name).font(.system(size:11)).foregroundStyle(StudioPalette.muted)
        }
    }
    private var responseHeader: some View {
        HStack(spacing:10) {
            StudioTabs(options:["Curva","Faders"],index:Binding(get:{showFaders ? 1 : 0},set:{showFaders = $0 == 1}))
                .frame(width:160).accessibilityLabel("Vista del ecualizador")
            Spacer(minLength:0)
            ViewThatFits(in:.horizontal) {
                HStack(spacing:14) {
                    legend("EQ + preamp",accent)
                    if !model.bandCurve.isEmpty { legend("Banda",bandColor(model.selection)) }
                    if showSpectrum && !model.showPhase { legend("Espectro",StudioPalette.spectrum) }
                    if model.showPhase { legend("Fase ±180°",StudioPalette.phase) }
                }.fixedSize()
                legend(model.showPhase ? "Fase ±180°" : "EQ + preamp",model.showPhase ? StudioPalette.phase : accent)
            }
            Spacer(minLength:0)
            Button { model.historyStep(true) } label: { Image(systemName:"arrow.uturn.backward") }
                .help("Deshacer").accessibilityLabel("Deshacer").disabled(!model.canUndo || model.routeState != 0)
            Button { model.historyStep(false) } label: { Image(systemName:"arrow.uturn.forward") }
                .help("Rehacer").accessibilityLabel("Rehacer").disabled(!model.canRedo || model.routeState != 0)
        }.buttonStyle(StudioKey()).frame(height:47).padding(.horizontal,14)
            .background(StudioPalette.canvas).disabled(editingControl)
    }
    private var responseLegend: some View {
        let r = model.curveReadout
        let color = r.valid == 0 ? StudioPalette.muted : r.limited != 0 ? StudioPalette.warning : r.boost != 0 ? StudioPalette.amber : accent
        return HStack {
            if model.showPhase {
                Text("EQ · dB     /     Fase · ±180°").foregroundStyle(StudioPalette.muted)
            } else if showSpectrum {
                Text(testing ? "EQ · dB     /     FFT · dBFS" : model.spectrumStatus)
                    .foregroundStyle(StudioPalette.muted).help(testing ? "Señal de referencia en memoria" : model.spectrumStatus)
            }
            Spacer(minLength:4)
            Text(responseText(r)).monospacedDigit().foregroundStyle(color)
                .help("Máximo calculado entre 20 Hz y 20 kHz con preamp. El nivel de salida se mide por separado.")
                .layoutPriority(1)
        }.font(.caption).lineLimit(1).padding(.horizontal,14).frame(height:26)
    }
    private func drawSpectrum(_ context:GraphicsContext,_ p:LJGraphPlot) {
        let left = CGFloat(p.left), width = CGFloat(p.right-p.left), height = CGFloat(p.bottom-p.top)
        if model.showPhase {
            if showGainScale {
                for angle in [180,0,-180] {
                    let y = CGFloat(p.top)+height*CGFloat(180-angle)/360
                    context.draw(Text("\(angle)°").font(.system(size:9)).foregroundColor(StudioPalette.phase),
                                 at:CGPoint(x:CGFloat(p.right)+3,y:y),anchor:.leading)
                }
            }
            return
        }
        guard showSpectrum else { return }
        func trace(_ bins:[Float], centered:Bool, alpha:Double) {
            guard bins.count >= 2 else { return }
            var path = Path()
            for (i,db) in bins.enumerated() {
                let f = centered ? (CGFloat(i)+0.5)/CGFloat(bins.count) : CGFloat(i)/CGFloat(bins.count-1)
                let x = left+width*f
                let y = CGFloat(p.top)+height*CGFloat(-max(-100,min(0,db)))/100
                if i == 0 { path.move(to:CGPoint(x:x,y:y)) } else { path.addLine(to:CGPoint(x:x,y:y)) }
            }
            let color = StudioPalette.spectrum.opacity(alpha)
            context.stroke(path,with:.color(color),lineWidth:1.25)
            path.addLine(to:CGPoint(x:left+width,y:CGFloat(p.bottom)))
            path.addLine(to:CGPoint(x:left,y:CGFloat(p.bottom)))
            path.closeSubpath()
            context.fill(path,with:.color(color.opacity(centered ? 0.12 : 0.2)))
        }
        if let measured {
            trace(measured.bins,centered:false,alpha:0.95)
        } else if model.routeState == 3 && model.spectrumLeft.count == 96 && model.spectrumRight.count == 96 {
            trace(model.spectrumLeft,centered:true,alpha:0.95)
            trace(model.spectrumRight,centered:true,alpha:0.65)
        } else { return }
        if showGainScale {
            for db in [0,-50,-100] {
                context.draw(Text(String(db)).font(.system(size:9)).foregroundColor(StudioPalette.spectrum),
                             at:CGPoint(x:CGFloat(p.right)+4,y:CGFloat(p.top)+height*CGFloat(-db)/100),anchor:.leading)
            }
        }
    }
    private func drawSelectedCurve(_ context:GraphicsContext,_ p:LJGraphPlot) {
        guard model.bandCurve.count > 1 else { return }
        var path = Path()
        for (i,db) in model.bandCurve.enumerated() {
            let x = p.left + (p.right-p.left)*Double(i)/Double(model.bandCurve.count-1)
            let point = CGPoint(x:CGFloat(x),y:CGFloat(ljstudio_graph_y(p,db)))
            if i == 0 { path.move(to:point) } else { path.addLine(to:point) }
        }
        context.stroke(path,with:.color(bandColor(model.selection).opacity(0.9)),lineWidth:1.2)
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
            if !compact { responseLegend }
        }
        .background(StudioPalette.inset,in:RoundedRectangle(cornerRadius:6))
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
                    if !compact && showGainScale && (size.height > 295 || db % 12 == 0) {
                        let label = String(format:"%+d",db)
                        context.draw(Text(label).font(.system(size:10)).foregroundColor(StudioPalette.muted),
                            at:CGPoint(x:max(16,left-18),y:max(7,min(size.height-7,y(Double(db))))))
                    }
                }
                for hz in [20.0,50,100,200,500,1000,2000,5000,10000,20000] {
                    let x = CGFloat(ljstudio_graph_x(p,hz))
                    var line = Path(); line.move(to: CGPoint(x:x,y:top)); line.addLine(to:CGPoint(x:x,y:bottom))
                    context.stroke(line,with:.color(.white.opacity(0.09)),lineWidth:1)
                    if !compact && showFrequencyScale {
                        let label = hz >= 1000 ? String(format:"%.0fk",hz/1000) : String(format:"%.0f",hz)
                        context.draw(Text(label).font(.system(size:10)).foregroundColor(StudioPalette.muted),
                            at:CGPoint(x:max(16,min(size.width-16,x)),y:min(size.height-8,bottom+10)))
                    }
                }
                if !compact {
                    drawSpectrum(context,p)
                    drawSelectedCurve(context,p)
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
                    context.stroke(phase,with:.color(StudioPalette.phase.opacity(0.9)),style:StrokeStyle(lineWidth:1.5,dash:[5,3]))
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
                drawBandReadout(context,size,p,compact:compact)
            }.frame(minHeight:compact ? 150 : 166)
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
                            .onContinuousHover { phase in
                                switch phase {
                                case .active(let point):
                                    guard !compact, !graphGestureActive else { return }
                                    let next = nearestNode(at:point,plot:plot(proxy.size,compact:false))
                                    if hoveringBand != next { hoveringBand = next }
                                case .ended: hoveringBand = nil
                                }
                            }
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
                            .onDisappear { hoveringBand = nil; finishGraphGesture() }
                    }
                }
                .accessibilityLabel("Respuesta en frecuencia")
                .accessibilityHint("Arrastra un punto verticalmente para ajustar la ganancia. Pulsa Mayús al empezar para un ajuste fino.")
    }
    // MARK: - Sheets
    private var analysisPanel: some View {
        VStack(alignment:.leading,spacing:14) {
            if showSpectrum && report.isEmpty {
                if let measured {
                    StudioSpectrumProbe(left:measured.bins,right:[],reference:true)
                } else if model.routeState == 3 && model.spectrumLeft.count == 96 && model.spectrumRight.count == 96 {
                    StudioSpectrumProbe(left:model.spectrumLeft,right:model.spectrumRight,reference:false)
                }
            }
            metrics
            StudioMeter(peaks:displayedPeaks,segment:model.metricSegment,reference:testing)
                .padding(12).background(StudioPalette.inset,in:RoundedRectangle(cornerRadius:4))
            Text(testing ? "Señal PCM interna · 4,4 s · 48 kHz · LRA provisional" : model.spectrumStatus)
                .font(.caption).foregroundStyle(StudioPalette.muted)
            Text(statusText).font(.caption).lineLimit(2)
            if advisorVisible {
                HStack {
                    Button("Analizar perfil") { report = model.audioAdviceReport() }
                    Button("Analizar espectro") { report = model.spectrumAdviceReport() }
                        .disabled(model.routeState != 3 || model.soloActive || model.spectrumLeft.isEmpty)
                }
            }
            HStack {
                Button("Copiar diagnóstico del motor") { copyEngineDiagnostic() }
                if !report.isEmpty {
                    Button("Cerrar informe") { report = "" }
                } else if model.routeState == 0 && !hifi.checking {
                    testButton
                }
            }
        }
    }
    private var audioPanel: some View {
        HStack(alignment:.top,spacing:20) {
            VStack(alignment:.leading,spacing:14) {
                StudioCaption("AUDIO DEL SISTEMA  /  CORE AUDIO")
                if hifi.continuousHiFi {
                    Text("Hi-Fi multicanal")
                    Text(hifi.checkStatus)
                    Button("Detener Hi-Fi",action:hifi.stopCheck).buttonStyle(StudioKey(style:.stop))
                } else {
                    Text(model.routeStatus).fixedSize(horizontal:false,vertical:true)
                    if !model.routeTelemetry.isEmpty {
                        Text(model.routeTelemetry).font(.caption.monospacedDigit()).foregroundStyle(StudioPalette.muted)
                    }
                    if model.routeState == 0 {
                        Button(action:model.startContinuousAudio) {
                            Text("Activar EQ continuo").frame(maxWidth:.infinity)
                        }.buttonStyle(StudioKey(style:.primary)).disabled(hifi.checking)
                        Divider()
                        Toggle("Extender la prueba a 5 minutos",isOn:$model.extendedTest).disabled(hifi.checking)
                        Button(action:model.startAudioLab) {
                            Text("Probar audio del sistema").frame(maxWidth:.infinity)
                        }.disabled(hifi.checking)
                    } else {
                        Button("Detener audio",action:model.stopAudio)
                            .buttonStyle(StudioKey(style:.stop)).disabled(model.routeState == 4)
                    }
                }
                Text(model.status).font(.caption).foregroundStyle(StudioPalette.muted)
            }.frame(maxWidth:.infinity,alignment:.leading)
            Divider().frame(height:232)
            VStack(alignment:.leading,spacing:14) {
                StudioCaption("SEÑAL DE PRUEBA  /  PCM INTERNO")
                Text("4,4 s a 48 kHz sin captura ni salida física.").fixedSize(horizontal:false,vertical:true)
                HStack {
                    ForEach(["80 Hz","997 Hz","6 kHz"],id:\.self) { tone in
                        Text(tone).font(.system(size:12,design:.monospaced))
                            .frame(maxWidth:.infinity,minHeight:30)
                            .foregroundStyle(StudioPalette.phase)
                            .background(StudioPalette.inset,in:RoundedRectangle(cornerRadius:4))
                    }
                }
                testButton
                if testing {
                    StudioMeter(peaks:displayedPeaks,segment:false,reference:true)
                } else if model.routeState != 0 || hifi.checking {
                    Text("Detén la ruta activa para medir la señal interna.").font(.caption).foregroundStyle(StudioPalette.muted)
                } else if !showMeters && !showSpectrum {
                    Text("Activa el espectro o los medidores en Configuración.").font(.caption).foregroundStyle(StudioPalette.muted)
                }
                Divider()
                Button("Copiar diagnóstico del motor") { copyEngineDiagnostic() }
            }.frame(maxWidth:.infinity,alignment:.leading)
        }
    }
    private var comparisonPanel: some View {
        VStack(alignment:.leading,spacing:14) {
            HStack {
                legend("A   /   " + (abDisplay?.scope ?? "Sin referencia"),StudioPalette.amber)
                legend("B   /   " + domainName,accent)
                Spacer()
                Text(String(format:"EQ + preamp  ·  %.1f kHz",Double(model.responseRate)/1000))
                    .font(.caption).foregroundStyle(StudioPalette.muted)
            }
            StudioComparisonPlot(saved:abDisplay?.curve ?? [],current:model.curve)
            HStack {
                Button("Guardar A") {
                    model.storeReference()
                    abDisplay = model.savedResponse()
                    report = ""
                }
                Button("Intercambiar A/B") {
                    model.compareReference()
                    panel = nil
                }.disabled(!model.hasReference || model.routeState != 0)
                Button("Estimar nivel") { report = model.abLevelReport() }.disabled(!model.hasReference)
                Spacer()
                Text(model.hasReference ? "A guardada en la sesión" : "Guarda A antes de ajustar B")
                    .font(.caption).foregroundStyle(StudioPalette.muted)
            }
            if model.routeState != 0 { Text("Detén la ruta para intercambiar perfiles completos.").font(.caption) }
        }
        .onChange(of:model.responseRate,initial:true) { _,_ in abDisplay = model.savedResponse() }
    }
    private func presetGrid(_ names:[String], family:UInt32) -> some View {
        LazyVGrid(columns:Array(repeating:GridItem(.flexible(),spacing:6),count:3),spacing:6) {
            ForEach(names.indices,id:\.self) { i in
                Button { model.applyPreset(family,UInt32(i)) } label: {
                    Text(names[i]).frame(maxWidth:.infinity,minHeight:32)
                }.buttonStyle(StudioKey(style:model.profileTitle == names[i] ? .active : .normal))
            }
        }.disabled(model.routeState == 4)
    }
    private var profilePanel: some View {
        VStack(alignment:.leading,spacing:12) {
            HStack {
                StudioCaption("PERFIL ACTUAL")
                profileMenu()
                Button("Abrir perfil…",action:model.openProfile).disabled(model.routeState != 0)
                Button("Guardar perfil…",action:model.saveProfile).buttonStyle(StudioKey(style:.primary))
            }
            Divider()
            StudioCaption("MÚSICA")
            presetGrid(StudioModel.musicNames,family:0)
            StudioCaption("EQUIPOS")
            presetGrid(StudioModel.equipmentNames,family:1)
            Text("Voz y Crossfeed están disponibles en el menú del perfil actual.")
                .font(.caption).foregroundStyle(StudioPalette.muted)
            Text(model.status).font(.caption)
        }
    }
    @ViewBuilder private func panelContent(_ page: StudioPanel) -> some View {
        switch page {
        case .stereo:
            if let draft = model.stereoDraft() {
                StudioParameters(model:model,stereo:draft,parameters:nil)
            } else { Text("Selecciona la curva estéreo enlazada.") }
        case .dynamics:
            if let draft = model.dynamicDraft() {
                StudioParameters(model:model,stereo:nil,parameters:draft)
            } else { Text("Detén la ruta para editar la dinámica.") }
        case .audio: audioPanel
        case .analysis: analysisPanel
        case .comparison: comparisonPanel
        case .profiles: profilePanel
        }
    }
    private func panelView(_ page:StudioPanel) -> some View {
        VStack(alignment:.leading,spacing:0) {
            HStack {
                Rectangle().fill(accent).frame(width:4,height:22)
                Text(page.rawValue).font(.system(size:21,weight:.semibold))
                Spacer()
                Button { panel = nil } label: { Image(systemName:"xmark") }
                    .accessibilityLabel("Cerrar").buttonStyle(.plain)
            }.padding(20).background(StudioPalette.panel)
            panelContent(page).padding(20)
            if !report.isEmpty {
                ScrollView {
                    Text(report).textSelection(.enabled).frame(maxWidth:.infinity,alignment:.leading)
                        .padding(16)
                }.frame(height:170).background(StudioPalette.inset)
            }
        }
        .buttonStyle(StudioKey()).frame(width:730,alignment:.leading)
        .background(StudioPalette.canvas).foregroundStyle(StudioPalette.ink)
        .tint(accent).preferredColorScheme(.dark)
    }
    // MARK: - On-demand diagnostic for the current profile
    private var testing: Bool {
        signalEnabled && model.routeState == 0 && !hifi.checking
    }
    private var signalJob: UInt64? {
        guard testing, !minimized, !applicationHidden, !showHiFi, showSpectrum || showMeters else { return nil }
        return model.signalRevision
    }
    private var measured: StudioSignal? {
        guard let job = signalJob, job == signalRevision else { return nil }
        return signal
    }
    private func runSignal() async {
        guard let job = signalJob else { return }
        // Coalesce continuous edits before encoding the immutable copy.
        do { try await Task.sleep(nanoseconds:150_000_000) } catch { return }
        guard !Task.isCancelled, job == signalJob else { return }
        let next: StudioSignal?
        if let profile = model.signalSnapshot() {
            next = await StudioSignal.measure(profile)
        } else { next = nil }
        guard !Task.isCancelled, job == signalJob else { return }
        signal = next
        signalRevision = job
    }
    private var sourceTitle: String {
        if hifi.continuousHiFi { return "Hi-Fi multicanal" }
        if model.routeState != 0 { return model.routeState == 3 ? "Core Audio" : model.routeStatus }
        if testing {
            if signalJob == nil { return "Señal en pausa" }
            if signalRevision != signalJob { return "Midiendo señal…" }
            return measured == nil ? "Prueba no disponible" : "Señal de prueba"
        }
        return "Edición local"
    }
    private var sourceColor: Color {
        if testing { return StudioPalette.phase }
        return model.routeState == 3 || hifi.continuousHiFi ? accent : StudioPalette.muted
    }
    private var testButton: some View {
        Button(testing ? "Cerrar prueba" : "Probar señal") {
            signal = nil
            signalRevision = nil
            signalEnabled.toggle()
        }.buttonStyle(StudioKey(style:testing ? .active : .normal))
            .disabled(hifi.checking || model.routeState != 0 || (!testing && !showSpectrum && !showMeters))
            .help("Mide la respuesta a 80, 997 y 6000 Hz en memoria. Sin captura ni salida física.")
    }
    private var displayedPeaks: [Double] {
        if testing { return measured?.peaks ?? [] }
        return model.routeState == 3 ? model.sessionStereoPeaks : []
    }
    private var metricNames: [String] {
        if testing { return ["PICO dBFS","RMS dBFS","M LUFS","S LUFS","I LUFS","LRA* LU"] }
        return ["M LUFS","S LUFS","I LUFS","PICO 4× · dBTP est."]
    }
    private func metric(_ i:Int) -> String {
        if testing { return measured?.values[i] ?? "—" }
        if model.routeState != 3 || !model.metricLabels.indices.contains(i) { return "—" }
        if i == 3 && model.sessionStereoPeaks.isEmpty { return "—" }
        return model.metricLabels[i]
    }
    private var metrics: some View {
        let names = metricNames
        return HStack(spacing:0) {
            ForEach(names.indices,id:\.self) { i in
                if i > 0 { Divider().frame(height:30) }
                VStack(spacing:3) {
                    StudioCaption(names[i])
                    Text(metric(i))
                        .font(.system(size:17,weight:.medium,design:.monospaced))
                        .foregroundStyle(i == (testing ? 0 : 3) && overloaded ? StudioPalette.warning : StudioPalette.ink)
                }.frame(maxWidth:.infinity)
            }
        }.frame(height:53).background(StudioPalette.rail)
            .help(testing ? "Medición de referencia de 4,4 s. LRA* es provisional." : "Máximos reconstruidos del tramo o sesión de Core Audio.")
    }
    private var overloaded: Bool { displayedPeaks.contains { $0 >= 0 } }
    private var routeControls: some View {
        VStack(alignment:.leading,spacing:5) {
            Text(testing ? "PCM interno · sin salida física" : (hifi.continuousHiFi ? "Hi-Fi multicanal" : model.routeStatus))
                .font(.system(size:11)).foregroundStyle(StudioPalette.muted).lineLimit(1).truncationMode(.tail)
            HStack(spacing:7) {
                if hifi.continuousHiFi {
                    Button("Hi-Fi activo") { showHiFi = true }.buttonStyle(StudioKey(style:.active))
                    Button("Detener Hi-Fi",action:hifi.stopCheck).buttonStyle(StudioKey(style:.stop))
                } else {
                    Button { panel = .audio } label: { Label("Audio",systemImage:"speaker.wave.2") }
                        .buttonStyle(StudioKey())
                    if model.routeState == 0 {
                        testButton
                    } else {
                        Button("Detener audio",action:model.stopAudio).buttonStyle(StudioKey(style:.stop))
                            .disabled(model.routeState == 4)
                    }
                }
            }
        }.frame(width:222,alignment:.leading)
    }
    private var statusText: String {
        if testing { return measured == nil ? sourceTitle : "80 Hz   ·   997 Hz   ·   6 kHz" }
        if hifi.continuousHiFi { return hifi.checkStatus }
        if model.metricLoss { return "Medición incompleta · pérdidas de análisis" }
        if model.metricOverflow { return "LUFS integrado al límite de historial" }
        if model.metricSegment { return "LUFS I y pico desde la última reanudación" }
        return model.status
    }
    private var masterStrip: some View {
        VStack(spacing:0) {
            HStack(spacing:16) {
                routeControls
                if (showMeters || overloaded) && !hifi.continuousHiFi {
                    Divider().frame(height:40)
                    StudioMeter(peaks:displayedPeaks,segment:model.metricSegment,reference:testing)
                } else { Spacer() }
                Divider().frame(height:40)
                VStack(alignment:.leading,spacing:0) {
                    StudioCaption(hifi.continuousHiFi ? "PREAMP · EDITOR ESTÉREO" : "PREAMP / GANANCIA DE SALIDA")
                    masterGainSlider()
                }.frame(width:282)
            }.padding(.horizontal,14).frame(height:65).background(StudioPalette.panel)
            HStack(spacing:12) {
                let route = testing ? "Señal de prueba   /   48 kHz estéreo   /   Sin salida física" :
                    (hifi.continuousHiFi ? "Hi-Fi multicanal" : model.routeStatus)
                Circle().fill(sourceColor).frame(width:6,height:6)
                Text(route).help(route)
                if !model.routeTelemetry.isEmpty {
                    Text(model.routeTelemetry).help(model.routeTelemetry)
                }
                Spacer(minLength:0)
                Text(statusText).help(statusText).foregroundStyle(model.metricLoss || model.metricOverflow ? StudioPalette.amber : StudioPalette.muted)
            }.padding(.horizontal,14).frame(height:26).font(.caption).lineLimit(1)
                .foregroundStyle(StudioPalette.muted).background(StudioPalette.rail)
        }
    }
    private func console(_ size:CGSize) -> some View {
        let small = size.width < 1160 || size.height < 764
        return HStack(spacing:1) {
            consoleNavigation
            VStack(spacing:1) {
                header(small:small)
                HStack(spacing:1) {
                    VStack(spacing:0) {
                        responseGraph(compact:false)
                        consoleBandBank(travel:min(184,max(85,(size.height-500)*0.55)))
                        if showMeters { metrics }
                    }.frame(maxWidth:.infinity,maxHeight:.infinity).background(StudioPalette.canvas)
                    consoleInspector(small:small)
                }
                masterStrip
            }
        }
        .background(StudioPalette.edge)
        .foregroundStyle(StudioPalette.ink)
        .task(id:signalJob) { await runSignal() }
        .onChange(of:model.routeState != 0 || hifi.checking) { _,busy in
            if busy { signalEnabled = false; signal = nil; signalRevision = nil }
        }
        .onDisappear { signalEnabled = false; signal = nil; signalRevision = nil }
    }
    var body: some View {
        GeometryReader { geometry in
            let compact = compactWorkspace || geometry.size.width < 940 || geometry.size.height < 620
            if compact {
                VStack(alignment:.leading,spacing:8) {
                    HStack(spacing:8) {
                        profileMenu(compact:true)
                        Spacer(minLength:4)
                        masterGainSlider(compact:true)
                    }
                    responseGraph(compact:true)
                }.padding(12)
            } else {
                console(geometry.size)
            }
        }.frame(minWidth:420,minHeight:240).background(StudioPalette.canvas).tint(StudioPalette.accent).preferredColorScheme(.dark)
            .sheet(isPresented:$showHiFi) { HiFiWorkspaceView(model:hifi,stereoBusy:model.routeState != 0) }
            .sheet(item:$panel,onDismiss:{ report = ""; abDisplay = nil }) { page in panelView(page) }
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
                hifi.setDisplayVisible(!hidden)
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
            .defaultSize(width:1380,height:790)
            .windowResizability(.contentMinSize)
    }
}
