import SwiftUI
import AVFoundation
import UniformTypeIdentifiers
import Combine

@main
@MainActor
struct LJEQStudioApp: App {
    @StateObject private var audio = StudioAudio()
    var body: some Scene {
        WindowGroup {
            StudioView(audio: audio)
                .preferredColorScheme(.dark)
        }
    }
}

@MainActor
struct StudioView: View {
    @ObservedObject var audio: StudioAudio
    @Environment(\.scenePhase) private var phase
    @State private var importing = false
    private let accent = Color(red: 0.35, green: 0.83, blue: 0.87)
    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 20) {
                HStack {
                    VStack(alignment: .leading, spacing: 4) {
                        Text("LJ-EQ Studio").font(.title2.bold())
                        Text("MOTOR ESTÉREO · iOS").font(.caption.monospaced()).foregroundStyle(.secondary)
                    }
                    Spacer()
                    Button { audio.setBypass(!audio.settings.bypass) } label: {
                        Label(audio.settings.bypass ? "Bypass" : "EQ activo", systemImage: "power")
                    }.buttonStyle(.bordered).tint(audio.settings.bypass ? .orange : accent)
                }
                VStack(alignment: .leading, spacing: 10) {
                    Text(audio.title).font(.headline).lineLimit(2)
                    Text([audio.format, audio.route].filter { !$0.isEmpty }.joined(separator: " · "))
                        .font(.caption).foregroundStyle(.secondary)
                    TrackPositionView(audio: audio, active: phase == .active)
                    HStack {
                        Button { importing = true } label: { Label("Abrir", systemImage: "folder") }
                        Spacer()
                        Button { audio.togglePlayback() } label: {
                            Image(systemName: audio.playing ? "pause.fill" : "play.fill")
                                .frame(minWidth: 32, minHeight: 32)
                        }.disabled(!audio.loaded).accessibilityLabel(audio.playing ? "Pausar" : "Reproducir")
                        Button { audio.stop() } label: { Image(systemName: "stop.fill").frame(minWidth: 32, minHeight: 32) }
                            .disabled(!audio.loaded).accessibilityLabel("Detener")
                        Button { audio.close() } label: { Image(systemName: "eject").frame(minWidth: 32, minHeight: 32) }
                            .disabled(!audio.loaded).accessibilityLabel("Cerrar archivo")
                    }.buttonStyle(.bordered)
                }.padding().background(.thinMaterial, in: RoundedRectangle(cornerRadius: 16))
                SignalPanel(reading: audio.signal, accent: accent)
                VStack(alignment: .leading, spacing: 8) {
                    HStack {
                        Text("Balance estéreo").font(.headline)
                        Spacer()
                        Button("Centrar") { audio.setBalance(0) }.font(.caption)
                    }
                    HStack {
                        Text("L").font(.caption.monospaced())
                        Slider(value: Binding(get: { audio.settings.balance },
                                              set: { audio.setBalance($0) }),
                               in: -1...1, step: 0.05)
                            .accessibilityLabel("Balance estéreo")
                        Text("R").font(.caption.monospaced())
                    }
                    Text("Ajuste de salida independiente del bypass. Los medidores post-EQ se toman antes del balance.")
                        .font(.caption2).foregroundStyle(.secondary)
                }.padding().background(.thinMaterial, in: RoundedRectangle(cornerRadius: 16))
                HStack {
                    Text("16 BANDAS").font(.caption.monospaced().bold())
                    Spacer()
                    Menu {
                        ForEach(EQSettings.presets.map { $0.0 }, id: \.self) { name in
                            Button(name) { audio.preset(name) }
                        }
                    } label: { Label("Perfiles", systemImage: "slider.horizontal.3") }
                }
                ScrollView(.horizontal) {
                    HStack(spacing: 8) {
                        ForEach(EQSettings.frequencies.indices, id: \.self) { index in
                            VStack(spacing: 9) {
                                Text(String(format: "%+.0f", audio.settings.gains[index]))
                                    .font(.caption2.monospacedDigit())
                                Slider(value: Binding(get: { audio.settings.gains[index] },
                                                      set: { audio.setBand(index, $0) }),
                                       in: -24...24, step: 0.5)
                                    .tint(accent)
                                    .frame(width: 170)
                                    .rotationEffect(.degrees(-90))
                                    .frame(width: 44, height: 174)
                                    .accessibilityLabel("Banda \(Int(EQSettings.frequencies[index])) hercios")
                                    .accessibilityValue("\(audio.settings.gains[index]) decibelios")
                                Text(frequencyLabel(EQSettings.frequencies[index]))
                                    .font(.caption2.monospaced())
                            }.frame(width: 46)
                        }
                    }.padding(.vertical, 12)
                }.background(.thinMaterial, in: RoundedRectangle(cornerRadius: 16))
                VStack(alignment: .leading, spacing: 12) {
                    HStack {
                        Text("Preamplificación").font(.headline)
                        Spacer()
                        Text(String(format: "%.1f dB", audio.settings.preamp)).monospacedDigit()
                    }
                    Slider(value: Binding(get: { audio.settings.preamp }, set: { audio.setPreamp($0) }),
                           in: -24...0, step: 0.5).tint(accent)
                    Toggle("Margen automático (estimado)", isOn: Binding(get: { audio.settings.autoHeadroom }, set: { audio.setAuto($0) }))
                    Text(String(format: "Ganancia efectiva: %.1f dB", audio.settings.effectivePreamp))
                        .font(.caption.monospaced()).foregroundStyle(.secondary)
                    Button("Restablecer bandas") { audio.preset("Plano") }.buttonStyle(.bordered)
                }.padding().background(.thinMaterial, in: RoundedRectangle(cornerRadius: 16))
                Text("Procesa archivos abiertos en Studio. No modifica el audio de otras aplicaciones. El margen automático no es un limitador true peak.")
                    .font(.footnote).foregroundStyle(.secondary)
            }.padding(16).frame(maxWidth: 1100)
        }
        .background(Color(red: 0.045, green: 0.06, blue: 0.08).ignoresSafeArea())
        .tint(accent)
        .fileImporter(isPresented: $importing, allowedContentTypes: [.audio]) { result in
            switch result {
            case .success(let url): audio.open(url)
            case .failure(let error): audio.error = error.localizedDescription
            }
        }
        .alert("Audio", isPresented: Binding(get: { audio.error != nil }, set: { if !$0 { audio.error = nil } })) {
            Button("Aceptar", role: .cancel) { audio.error = nil }
        } message: { Text(audio.error ?? "") }
        .onReceive(NotificationCenter.default.publisher(for: AVAudioSession.routeChangeNotification).receive(on: RunLoop.main)) { audio.routeChanged($0) }
        .onReceive(NotificationCenter.default.publisher(for: AVAudioSession.interruptionNotification).receive(on: RunLoop.main)) { audio.interruption($0) }
        .onReceive(NotificationCenter.default.publisher(for: .AVAudioEngineConfigurationChange).receive(on: RunLoop.main)) { audio.engineConfigurationChanged($0) }
        .onReceive(NotificationCenter.default.publisher(for: AVAudioSession.mediaServicesWereResetNotification).receive(on: RunLoop.main)) { _ in audio.close() }
        .onAppear { audio.setAnalysisVisible(phase == .active) }
        .onDisappear { audio.setAnalysisVisible(false) }
        .onChange(of: phase) { _, next in
            audio.setAnalysisVisible(next == .active)
            if next != .active { audio.flushSettings() }
        }
    }
    private func frequencyLabel(_ value: Float) -> String {
        value < 1000 ? "\(Int(value))" : String(format: "%gk", value / 1000)
    }
}
