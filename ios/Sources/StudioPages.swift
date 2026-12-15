import SwiftUI

@MainActor
struct ProfilesPanel: View {
    @ObservedObject var audio: StudioAudio
    @Binding var reference: BandReference

    private var comparison: some View {
        let current = audio.settings.gains
        let stored = reference.gains
        let peak = (current + (stored ?? [])).map { abs($0) }.max() ?? 0
        let range: Float = peak > 12 ? 24 : (peak > 6 ? 12 : 6)
        return VStack(alignment: .leading, spacing: 10) {
            HStack {
                StudioCaption(stored == nil ? "A   SIN GUARDAR" : "A   GUARDADA", color: StudioInk.amber)
                Spacer()
                StudioCaption("B   " + audio.settings.activePresetName.uppercased(), color: StudioInk.accent)
            }
            HStack(spacing: 10) {
                VStack {
                    Text("+\(Int(range))")
                    Spacer()
                    Text("0")
                    Spacer()
                    Text("−\(Int(range))")
                }.font(.system(size: 10, design: .monospaced)).foregroundStyle(StudioInk.muted)
                ZStack {
                    GainTrace(gains: current, color: StudioInk.accent, span: range)
                    if let stored { GainTrace(gains: stored, color: StudioInk.amber, span: range, dashed: true) }
                }
            }.frame(height: 96).padding(12).background(StudioInk.inset)
            HStack(spacing: 8) {
                Button { reference.capture(audio.settings) } label: {
                    Text(stored == nil ? "Guardar A" : "Actualizar A").frame(maxWidth: .infinity)
                }
                Button {
                    if let a = reference.swap(with: audio.settings) { audio.applyGains(a) }
                } label: {
                    Label("Intercambiar", systemImage: "arrow.left.arrow.right").frame(maxWidth: .infinity)
                }.disabled(stored == nil)
            }.buttonStyle(StudioButton())
            Text("A conserva las 16 ganancias durante esta sesión. Al intercambiar, el margen automático puede ajustar el nivel.")
                .font(.footnote).foregroundStyle(StudioInk.muted)
        }
    }
    private var presets: some View {
        VStack(alignment: .leading, spacing: 1) {
            StudioCaption("PERFILES  /  16 BANDAS").padding(.bottom, 10)
            ForEach(EQSettings.presets.map { $0.0 }, id: \.self) { name in
                if let item = EQSettings.presets.first(where: { $0.0 == name }) {
                    let on = audio.settings.activePresetName == name
                    Button { audio.preset(name) } label: {
                        HStack(spacing: 12) {
                            GainTrace(gains: item.1, color: on ? StudioInk.accent : StudioInk.muted)
                                .frame(width: 82, height: 28)
                            Text(name).font(.system(size: 15, weight: .medium))
                            Spacer()
                            if on { Image(systemName: "checkmark.circle.fill") }
                        }.foregroundStyle(on ? StudioInk.accent : StudioInk.ink)
                            .padding(.horizontal, 14).frame(height: 49)
                            .background(on ? StudioInk.active : StudioInk.panel).contentShape(Rectangle())
                    }.buttonStyle(.plain).accessibilityAddTraits(on ? .isSelected : [])
                }
            }
        }
    }
    var body: some View {
        GeometryReader { proxy in
            ScrollView {
                if proxy.size.width >= 690 {
                    HStack(alignment: .top, spacing: 24) {
                        comparison.frame(maxWidth: .infinity)
                        presets.frame(maxWidth: .infinity)
                    }.padding(16)
                } else {
                    VStack(spacing: 20) { comparison; presets }.padding(14)
                }
            }
        }
    }
}

@MainActor
struct AudioPanel: View {
    @ObservedObject var audio: StudioAudio
    @Binding var importing: Bool
    let active: Bool
    private var balanceText: String {
        let value = audio.settings.balance
        if abs(value) < 0.001 { return "Centro" }
        return String(format: "%.0f %% ", abs(value) * 100) + (value < 0 ? "L" : "R")
    }
    private var source: some View {
        VStack(alignment: .leading, spacing: 12) {
            StudioCaption("FUENTE LOCAL")
            Text(audio.loaded ? audio.title : "Abrir un archivo de audio")
                .font(.headline).lineLimit(2).truncationMode(.middle)
            if audio.loaded {
                Text(audio.format).font(.subheadline.monospacedDigit()).foregroundStyle(StudioInk.muted)
                TrackPositionView(audio: audio, active: active)
            }
            HStack(spacing: 8) {
                Button { importing = true } label: { Label("Abrir", systemImage: "folder") }
                    .buttonStyle(StudioButton(tone: audio.loaded ? .normal : .primary))
                Spacer(minLength: 0)
                Button { audio.togglePlayback() } label: {
                    Image(systemName: audio.playing ? "pause.fill" : "play.fill")
                }.buttonStyle(StudioButton(tone: .primary))
                    .disabled(!audio.loaded).accessibilityLabel(audio.playing ? "Pausar" : "Reproducir")
                Button { audio.stop() } label: { Image(systemName: "stop.fill") }
                    .disabled(!audio.loaded).accessibilityLabel("Detener")
                Button { audio.close() } label: { Image(systemName: "eject") }
                    .disabled(!audio.loaded).accessibilityLabel("Cerrar archivo")
            }.buttonStyle(StudioButton())
        }.padding(14).frame(maxWidth: .infinity, alignment: .leading).background(StudioInk.panel)
    }

    private var output: some View {
        VStack(alignment: .leading, spacing: 12) {
            StudioCaption("SALIDA  /  iOS")
            Label(audio.route.isEmpty ? "Ruta sin identificar" : audio.route, systemImage: "speaker.wave.2")
                .font(.headline).lineLimit(2)
            StudioRule()
            HStack {
                Text("Balance").font(.subheadline)
                Text(balanceText).font(.system(size: 12, design: .monospaced)).foregroundStyle(StudioInk.accent)
                Spacer()
                Button("Centrar") { audio.setBalance(0) }.buttonStyle(StudioButton())
            }
            HStack {
                Text("L")
                LevelFader(value: Binding(get: { audio.settings.balance }, set: audio.setBalance),
                           label: "Balance de salida", balance: true)
                Text("R")
            }.font(.caption.monospaced())
            Text("El balance sigue activo en bypass. Los medidores leen la señal antes del balance.")
                .font(.footnote).foregroundStyle(StudioInk.muted)
            StudioRule()
            Toggle("Margen automático", isOn: Binding(get: { audio.settings.autoHeadroom }, set: audio.setAuto))
                .font(.subheadline)
            Text("El margen estima los realces de las bandas disponibles. No garantiza que se eviten todos los picos.")
                .font(.footnote).foregroundStyle(StudioInk.muted)
        }.padding(14).frame(maxWidth: .infinity, alignment: .leading).background(StudioInk.panel)
    }

    var body: some View {
        GeometryReader { proxy in
            ScrollView {
                VStack(alignment: .leading, spacing: 14) {
                    if proxy.size.width >= 700 {
                        HStack(alignment: .top, spacing: 14) { source; output }
                    } else {
                        source
                        output
                    }
                    Text("Studio solo ecualiza los archivos abiertos en esta app.")
                        .foregroundStyle(StudioInk.muted).font(.footnote)
                    if !EQSettings.supports(15, at: audio.eqSampleRate) {
                        Text("Las bandas con raya están fuera del rango de la pista. Sus ganancias siguen guardadas.")
                            .font(.footnote).foregroundStyle(StudioInk.amber)
                    }
                }.padding(14)
            }
        }
    }
}
