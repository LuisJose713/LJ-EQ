import AVFoundation
import Combine
import Foundation
import MediaPlayer

@MainActor
final class StudioAudio: ObservableObject {
    @Published private(set) var settings = EQSettings.load()
    @Published private(set) var title = "Ningún archivo"
    @Published private(set) var format = ""
    @Published private(set) var playing = false
    @Published private(set) var paused = false
    @Published private(set) var loaded = false
    @Published private(set) var route = ""
    @Published var error: String?
    @Published private(set) var signal = SignalReading()
    @Published private(set) var duration: Double = 0
    @Published private(set) var progress: Double = 0
    var eqSampleRate: Double? { file?.processingFormat.sampleRate }
    var sourceChannels: Int? { file.map { Int($0.processingFormat.channelCount) } }
    private var file: AVAudioFile?
    private var scopedURL: URL?
    private var engine: AVAudioEngine?
    private var player: AVAudioPlayerNode?
    private var eq: AVAudioUnitEQ?
    private var balanceMixer: AVAudioMixerNode?
    private var generation = UUID()
    private var pendingSave: Task<Void, Never>?
    private var sessionActive = false
    private var remoteTargets: [(MPRemoteCommand, Any)] = []
    private var pausedPosition: Double = 0
    private var segmentStart: AVAudioFramePosition = 0
    private var lastObservedPosition: Double = 0
    private var analysisVisible = true
    private var analysisTask: Task<Void, Never>?
    private var analysisTapInstalled = false

    init() { refreshRoute() }

    func open(_ url: URL) {
        let scoped = url.startAccessingSecurityScopedResource()
        do {
            let candidate = try AVAudioFile(forReading: url)
            guard candidate.length > 0, candidate.length <= Int64(UInt32.max), (1...2).contains(candidate.processingFormat.channelCount),
                  candidate.processingFormat.sampleRate.isFinite,
                  (8000...192000).contains(candidate.processingFormat.sampleRate) else {
                throw StudioError.unsupported
            }
            stop()
            file = nil
            scopedURL?.stopAccessingSecurityScopedResource()
            scopedURL = scoped ? url : nil
            file = candidate
            loaded = true
            duration = Double(candidate.length) / candidate.processingFormat.sampleRate
            progress = 0
            title = url.lastPathComponent
            let fmt = candidate.fileFormat
            format = "\(Int(fmt.sampleRate)) Hz · " + (fmt.channelCount == 1 ? "Mono" : "Estéreo")
            error = nil
        } catch {
            if scoped { url.stopAccessingSecurityScopedResource() }
            self.error = error.localizedDescription
        }
    }

    func togglePlayback() {
        if playing { pause(); return }
        guard let file else { return }
        do {
            let session = AVAudioSession.sharedInstance()
            try session.setCategory(.playback, mode: .default)
            try session.setActive(true)
            sessionActive = true
            let resumeAt = paused ? pausedPosition : 0
            do {
                let engine = AVAudioEngine()
                let player = AVAudioPlayerNode()
                let eq = AVAudioUnitEQ(numberOfBands: EQSettings.frequencies.count)
                let balanceMixer = AVAudioMixerNode()
                engine.attach(player)
                engine.attach(eq)
                engine.attach(balanceMixer)
                engine.connect(player, to: eq, format: file.processingFormat)
                engine.connect(eq, to: balanceMixer, format: file.processingFormat)
                // Mezclador estéreo explícito: la fuente mono también permite balance.
                let stereoFormat = AVAudioFormat(standardFormatWithSampleRate: file.processingFormat.sampleRate, channels: 2)
                guard let stereoFormat else { throw StudioError.unsupported }
                engine.connect(balanceMixer, to: engine.mainMixerNode, format: stereoFormat)
                self.engine = engine
                self.player = player
                self.eq = eq
                self.balanceMixer = balanceMixer
                applyEQ()
                balanceMixer.pan = settings.balance
                engine.prepare()
                try engine.start()
                let ticket = UUID()
                generation = ticket
                let start = PlaybackPosition.startFrame(seconds: resumeAt, rate: file.processingFormat.sampleRate, length: file.length)
                segmentStart = start
                lastObservedPosition = Double(start) / file.processingFormat.sampleRate
                pausedPosition = lastObservedPosition
                player.scheduleSegment(file, startingFrame: start,
                                       frameCount: AVAudioFrameCount(file.length - start), at: nil,
                                       completionCallbackType: .dataPlayedBack) { [weak self] _ in
                    Task { @MainActor in
                        guard let self, self.generation == ticket else { return }
                        self.stop()
                    }
                }
                player.play()
            }
            playing = true
            paused = false
            startAnalysisIfNeeded()
            installRemoteCommands()
            progress = lastObservedPosition
            publishNowPlaying(elapsed: lastObservedPosition, rate: 1)
            error = nil
            refreshRoute()
        } catch {
            if loaded { suspendPlayback(at: lastObservedPosition) } else { stop() }
            self.error = error.localizedDescription
        }
    }

    func pause() {
        guard playing else { return }
        suspendPlayback(at: elapsedPosition())
    }
    private func suspendPlayback(at position: Double) {
        guard loaded else { stop(); return }
        tearDownGraph()
        pausedPosition = position
        lastObservedPosition = position
        progress = position
        playing = false
        paused = true
        deactivateSession()
        installRemoteCommands()
        publishNowPlaying(elapsed: position, rate: 0)
    }
    private func tearDownGraph() {
        // Invalida los callbacks de segmentos cancelados antes de detener el nodo.
        generation = UUID()
        stopAnalysis()
        player?.stop()
        engine?.stop()
        player = nil
        eq = nil
        balanceMixer = nil
        engine = nil
    }
    func stop() {
        tearDownGraph()
        playing = false
        paused = false
        pausedPosition = 0
        segmentStart = 0
        lastObservedPosition = 0
        progress = 0
        deactivateSession()
        removeRemoteCommands()
        MPNowPlayingInfoCenter.default().nowPlayingInfo = nil
    }
    private func deactivateSession() {
        guard sessionActive else { return }
        do {
            try AVAudioSession.sharedInstance().setActive(false, options: .notifyOthersOnDeactivation)
            sessionActive = false
        } catch {
            // Conservar el estado para reintentar al detener.
        }
    }
    func refreshProgress() {
        if playing { progress = elapsedPosition() }
    }
    func seek(to seconds: Double) {
        guard let file, seconds.isFinite else { return }
        let frame = PlaybackPosition.seekFrame(seconds: seconds,
                                               rate: file.processingFormat.sampleRate, length: file.length)
        let target = Double(frame) / file.processingFormat.sampleRate
        let wasPlaying = playing
        // Cancela la antigua programación sin aceptar sus callbacks tardíos.
        // Si estaba sonando, conserva la sesión activa al reconstruir el grafo.
        tearDownGraph()
        playing = false
        paused = true
        pausedPosition = target
        lastObservedPosition = target
        progress = target
        if wasPlaying {
            togglePlayback()
        } else {
            deactivateSession()
            installRemoteCommands()
            publishNowPlaying(elapsed: target, rate: 0)
        }
    }
    private func elapsedPosition() -> Double {
        guard let player, let file, let time = player.lastRenderTime,
              let position = player.playerTime(forNodeTime: time),
              position.sampleRate > 0 else { return lastObservedPosition }
        let observed = PlaybackPosition.elapsed(start: segmentStart,
                                                renderedSeconds: Double(position.sampleTime) / position.sampleRate,
                                                rate: file.processingFormat.sampleRate, length: file.length)
        lastObservedPosition = max(lastObservedPosition, observed)
        return lastObservedPosition
    }
    private func publishNowPlaying(elapsed: Double, rate: Double) {
        guard let file else { return }
        MPNowPlayingInfoCenter.default().nowPlayingInfo = [
            MPMediaItemPropertyTitle: title,
            MPMediaItemPropertyArtist: "LJ-EQ Studio",
            MPMediaItemPropertyPlaybackDuration: Double(file.length) / file.processingFormat.sampleRate,
            MPNowPlayingInfoPropertyElapsedPlaybackTime: elapsed,
            MPNowPlayingInfoPropertyPlaybackRate: rate,
            MPNowPlayingInfoPropertyDefaultPlaybackRate: 1.0
        ]
        let commands = MPRemoteCommandCenter.shared()
        commands.playCommand.isEnabled = paused
        commands.pauseCommand.isEnabled = playing
        commands.togglePlayPauseCommand.isEnabled = playing || paused
        commands.changePlaybackPositionCommand.isEnabled = playing || paused
    }
    private func installRemoteCommands() {
        guard remoteTargets.isEmpty else { return }
        let commands = MPRemoteCommandCenter.shared()
        let play = commands.playCommand.addTarget { [weak self] _ in
            Task { @MainActor in
                guard let self, self.paused else { return }
                self.togglePlayback()
            }
            return .success
        }
        let pause = commands.pauseCommand.addTarget { [weak self] _ in
            Task { @MainActor in self?.pause() }
            return .success
        }
        let toggle = commands.togglePlayPauseCommand.addTarget { [weak self] _ in
            Task { @MainActor in
                guard let self, self.playing || self.paused else { return }
                self.togglePlayback()
            }
            return .success
        }
        let seek = commands.changePlaybackPositionCommand.addTarget { [weak self] event in
            guard let event = event as? MPChangePlaybackPositionCommandEvent,
                  event.positionTime.isFinite else { return .commandFailed }
            let seconds = event.positionTime
            Task { @MainActor in
                guard let self, self.playing || self.paused else { return }
                self.seek(to: seconds)
            }
            return .success
        }
        remoteTargets = [(commands.playCommand, play), (commands.pauseCommand, pause),
                         (commands.togglePlayPauseCommand, toggle),
                         (commands.changePlaybackPositionCommand, seek)]
    }
    private func removeRemoteCommands() {
        for (command, target) in remoteTargets {
            command.removeTarget(target)
            command.isEnabled = false
        }
        remoteTargets.removeAll()
    }
    func close() {
        stop()
        file = nil
        scopedURL?.stopAccessingSecurityScopedResource()
        scopedURL = nil
        loaded = false
        duration = 0
        progress = 0
        title = "Ningún archivo"
        format = ""
    }
    func setAnalysisVisible(_ visible: Bool) {
        analysisVisible = visible
        if visible { refreshProgress(); startAnalysisIfNeeded() } else { refreshProgress(); stopAnalysis() }
    }
    private func startAnalysisIfNeeded() {
        guard analysisVisible, playing, !analysisTapInstalled, let eq else { return }
        let format = eq.outputFormat(forBus: 0)
        guard format.sampleRate > 0, (1...2).contains(format.channelCount),
              format.commonFormat == .pcmFormatFloat32, !format.isInterleaved else { return }
        let mailbox = SignalMailbox()
        eq.installTap(onBus: 0, bufferSize: 1024, format: nil) { buffer, _ in
            mailbox.ingest(buffer)
        }
        analysisTapInstalled = true
        analysisTask = Task { @MainActor [weak self] in
            while !Task.isCancelled {
                do { try await Task.sleep(nanoseconds: 100_000_000) } catch { return }
                guard let self else { return }
                _ = self.elapsedPosition()
                if let reading = mailbox.consume() { self.signal = reading }
            }
        }
    }
    private func stopAnalysis() {
        analysisTask?.cancel()
        analysisTask = nil
        if analysisTapInstalled { eq?.removeTap(onBus: 0) }
        analysisTapInstalled = false
        signal = SignalReading()
    }
    func refreshRoute() {
        route = AVAudioSession.sharedInstance().currentRoute.outputs.map(\.portName).joined(separator: ", ")
    }
    func routeChanged(_ notification: Notification) {
        refreshRoute()
        let reason = notification.userInfo?[AVAudioSessionRouteChangeReasonKey] as? UInt
        if reason == AVAudioSession.RouteChangeReason.oldDeviceUnavailable.rawValue {
            // No reanudar automáticamente por el altavoz al desconectar auriculares.
            if playing { suspendPlayback(at: elapsedPosition()) }
        }
    }
    func interruption(_ notification: Notification) {
        if notification.userInfo?[AVAudioSessionInterruptionTypeKey] as? UInt ==
            AVAudioSession.InterruptionType.began.rawValue {
            // iOS ya desactivó la sesión. No reanudar sin orden del usuario.
            sessionActive = false
            if playing { suspendPlayback(at: elapsedPosition()) }
        }
    }
    func setBand(_ index: Int, _ value: Float) {
        guard settings.gains.indices.contains(index), value.isFinite else { return }
        let gain = min(24, max(-24, value))
        guard settings.gains[index] != gain else { return }
        settings.gains[index] = gain
        // No reconfigurar los otros quince filtros al arrastrar una banda.
        if let eq, let rate = eqSampleRate {
            Self.updateBand(eq, settings: settings, index: index, sampleRate: rate)
        }
        scheduleSave()
    }
    func setBalance(_ value: Float) {
        guard value.isFinite else { return }
        let next = min(1, max(-1, value))
        guard settings.balance != next else { return }
        settings.stereoBalance = next
        balanceMixer?.pan = next
        scheduleSave()
    }
    func engineConfigurationChanged(_ notification: Notification) {
        guard let changedEngine = notification.object as? AVAudioEngine,
              let engine, changedEngine === engine, playing || paused else { return }
        // No conservar un grafo potencialmente inválido tras renegociar el hardware.
        suspendPlayback(at: elapsedPosition())
        refreshRoute()
    }
    func setPreamp(_ value: Float) {
        guard value.isFinite else { return }
        settings.preamp = min(0, max(-24, value))
        changed()
    }
    func setAuto(_ value: Bool) { settings.autoHeadroom = value; changed() }
    func setBypass(_ value: Bool) { settings.bypass = value; changed() }
    func preset(_ name: String) {
        guard let values = EQSettings.presets.first(where: { $0.0 == name })?.1 else { return }
        applyGains(values)
    }
    func applyGains(_ values: [Float]) {
        var next = settings
        next.gains = values
        guard next.isValid, next.gains != settings.gains else { return }
        settings = next
        changed()
    }
    func flushSettings() { pendingSave?.cancel(); settings.save() }
    private func changed() {
        applyEQ()
        scheduleSave()
    }
    private func scheduleSave() {
        pendingSave?.cancel()
        pendingSave = Task { @MainActor [weak self] in
            do { try await Task.sleep(nanoseconds: 250_000_000) } catch { return }
            self?.settings.save()
        }
    }
    private func applyEQ() {
        guard let eq, let file else { return }
        Self.configure(eq, settings: settings, sampleRate: file.processingFormat.sampleRate)
    }
    // Comparte la ruta de edición en vivo con las pruebas de regresión.
    static func updateBand(_ eq: AVAudioUnitEQ, settings: EQSettings, index: Int, sampleRate: Double) {
        guard sampleRate.isFinite, sampleRate > 0, settings.isValid, settings.gains.indices.contains(index),
              eq.bands.indices.contains(index) else { return }
        let target = settings.effectivePreamp(at: sampleRate)
        if target < eq.globalGain { eq.globalGain = target }
        eq.bands[index].gain = settings.gains[index]
        if target > eq.globalGain { eq.globalGain = target }
    }
    static func configure(_ eq: AVAudioUnitEQ, settings: EQSettings, sampleRate: Double) {
        guard settings.isValid, sampleRate.isFinite, sampleRate > 0 else { return }
        let target = settings.effectivePreamp(at: sampleRate)
        if target < eq.globalGain { eq.globalGain = target }
        for (i, band) in eq.bands.enumerated() where EQSettings.frequencies.indices.contains(i) {
            band.filterType = .parametric
            let frequency = EQSettings.frequencies[i]
            band.frequency = min(frequency, Float(sampleRate * 0.45))
            band.bandwidth = 0.67
            band.gain = settings.gains[i]
            band.bypass = settings.bypass || !EQSettings.supports(i, at: sampleRate)
        }
        eq.globalGain = target
    }
    enum StudioError: LocalizedError {
        case unsupported
        var errorDescription: String? { "Archivo vacío, demasiado largo o formato no compatible con el reproductor estéreo." }
    }
}
