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

enum StudioPage: String, CaseIterable {
    case eq = "EQ", signal = "Análisis", profiles = "Perfiles", audio = "Audio"
    var symbol: String {
        switch self {
        case .eq: return "slider.horizontal.3"
        case .signal: return "waveform"
        case .profiles: return "square.stack"
        case .audio: return "speaker.wave.2"
        }
    }
}

@MainActor
struct BypassButton: View {
    @ObservedObject var audio: StudioAudio
    var iconOnly = false
    var body: some View {
        let off = audio.settings.bypass
        Button { audio.setBypass(!off) } label: {
            HStack(spacing: 6) {
                Image(systemName: "power").font(.system(size: 15, weight: .semibold))
                if !iconOnly { Text(off ? "Bypass" : "EQ activo") }
            }
        }.buttonStyle(StudioButton(tone: off ? .amber : .active))
            .accessibilityLabel(off ? "Activar ecualizador" : "Omitir ecualizador")
            .accessibilityValue(off ? "Bypass" : "EQ activo")
    }
}

@MainActor
struct StudioView: View {
    @ObservedObject var audio: StudioAudio
    @Environment(\.scenePhase) private var phase
    @State private var importing = false
    @State private var page: StudioPage = .eq
    @State private var selected = 3
    @State private var reference = BandReference()

    private var subtitle: String {
        guard let rate = audio.eqSampleRate else { return "Edición local · 16 bandas" }
        let channels = audio.sourceChannels == 1 ? "Mono" : "Estéreo"
        return channels + String(format: " · %g kHz", rate / 1000)
    }
    private var header: some View {
        HStack(spacing: 10) {
            StudioMark()
            VStack(alignment: .leading, spacing: 2) {
                Text("LJ-EQ Studio").font(.system(size: 19, weight: .semibold))
                HStack(spacing: 5) {
                    Circle().fill(audio.playing ? StudioInk.accent : StudioInk.muted).frame(width: 5, height: 5)
                    Text(subtitle).font(.system(size: 11)).foregroundStyle(StudioInk.muted)
                }
            }.lineLimit(1).minimumScaleFactor(0.72)
            Spacer(minLength: 0)
            Button { importing = true } label: { Image(systemName: "folder").font(.system(size: 18)) }
                .buttonStyle(StudioButton(tone: .bare)).accessibilityLabel("Abrir archivo de audio")
            BypassButton(audio: audio)
        }.padding(.horizontal, 12).frame(height: 58).background(StudioInk.panel)
    }

    private func tab(_ item: StudioPage, rail: Bool) -> some View {
        let on = item == page
        return Button { page = item } label: {
            VStack(spacing: 4) {
                Image(systemName: item.symbol).font(.system(size: 18, weight: .medium)).frame(height: 21)
                Text(item.rawValue).font(.system(size: 11, weight: .medium))
            }
            .lineLimit(1).minimumScaleFactor(0.8)
            .frame(maxWidth: .infinity, minHeight: 44, maxHeight: .infinity)
            .foregroundStyle(on ? StudioInk.accent : StudioInk.muted)
            .background(on ? StudioInk.active : StudioInk.rail)
            .overlay(alignment: rail ? .leading : .top) {
                if on {
                    if rail { Rectangle().fill(StudioInk.accent).frame(width: 3, height: 25) }
                    else { Rectangle().fill(StudioInk.accent).frame(height: 2).padding(.horizontal, 12) }
                }
            }.contentShape(Rectangle())
        }.buttonStyle(.plain).accessibilityAddTraits(on ? .isSelected : [])
    }
    private var playback: some View {
        Button { audio.togglePlayback() } label: {
            Image(systemName: audio.playing ? "pause.fill" : "play.fill")
                .font(.system(size: 14, weight: .semibold)).foregroundStyle(StudioInk.inset)
                .frame(width: 34, height: 34).background(StudioInk.accent, in: Circle())
                .frame(width: 48, height: 48).contentShape(Rectangle())
        }.buttonStyle(.plain).accessibilityLabel(audio.playing ? "Pausar" : "Reproducir")
            .accessibilityValue(Text(audio.title))
    }
    private func navigation(rail: Bool, short: Bool) -> some View {
        let layout = rail ? AnyLayout(VStackLayout(spacing: 1)) : AnyLayout(HStackLayout(spacing: 1))
        return layout {
            if rail && !short { StudioCaption("STUDIO").frame(height: 58) }
            ForEach(StudioPage.allCases, id: \.self) { item in tab(item, rail: rail) }
            if audio.loaded && page != .audio { playback }
        }.background(StudioInk.rail)
    }

    @ViewBuilder private func workspace(short: Bool) -> some View {
        switch page {
        case .eq:
            EqualizerPanel(audio: audio, selected: $selected, compactHeight: short)
        case .signal:
            SignalPanel(audio: audio, selected: $selected)
        case .profiles:
            ProfilesPanel(audio: audio, reference: $reference)
        case .audio:
            AudioPanel(audio: audio, importing: $importing, active: phase == .active)
        }
    }
    private func console(_ size: CGSize) -> some View {
        let short = size.height < 575 && size.width >= 660
        let rail = short || size.width >= 910
        return HStack(spacing: 1) {
            if rail { navigation(rail: true, short: short).frame(width: short ? 66 : 80) }
            VStack(spacing: 0) {
                if !short { header; StudioRule() }
                workspace(short: short).frame(maxWidth: .infinity, maxHeight: .infinity)
                    .background(StudioInk.canvas)
                StudioRule()
                MasterStrip(audio: audio)
                if !rail {
                    StudioRule()
                    navigation(rail: false, short: false).frame(height: 56)
                }
            }
        }.background(StudioInk.edge)
    }

    var body: some View {
        GeometryReader { proxy in
            if page == .eq && proxy.size.height < 550 && proxy.size.width < 660 {
                ScrollView { console(CGSize(width: proxy.size.width, height: 560)).frame(height: 560) }
            } else {
                console(proxy.size)
            }
        }
        .background(StudioInk.rail.ignoresSafeArea())
        .foregroundStyle(StudioInk.ink).tint(StudioInk.accent)
        .fileImporter(isPresented: $importing, allowedContentTypes: [.audio]) { result in
            switch result {
            case .success(let url):
                audio.open(url)
                if audio.error == nil { page = .audio }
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
        .onChange(of: audio.eqSampleRate, initial: true) { _, rate in
            selected = min(selected, StudioScale.lastIndex(rate: rate) ?? 0)
        }
        .onChange(of: phase) { _, next in
            audio.setAnalysisVisible(next == .active)
            if next != .active { audio.flushSettings() }
        }
    }
}
