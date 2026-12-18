import SwiftUI

@MainActor
struct EqualizerPanel: View {
    @ObservedObject var audio: StudioAudio
    let accent: Color

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                VStack(alignment: .leading, spacing: 3) {
                    Text("ECUALIZADOR").font(.caption.monospaced().bold())
                    Text("16 bandas · ±24 dB").font(.caption2).foregroundStyle(.secondary)
                }
                Spacer()
                Menu {
                    ForEach(EQSettings.presets.map { $0.0 }, id: \.self) { name in
                        Button {
                            audio.preset(name)
                        } label: {
                            if name == audio.settings.activePresetName {
                                Label(name, systemImage: "checkmark")
                            } else {
                                Text(name)
                            }
                        }
                    }
                } label: {
                    Label(audio.settings.activePresetName, systemImage: "slider.horizontal.3")
                        .font(.subheadline)
                }.accessibilityLabel("Perfil de ecualización")
                 .accessibilityValue(audio.settings.activePresetName)
            }
            // En iPad caben 16 bandas; iPhone usa dos filas de ocho.
            // En ventanas estrechas se mantiene un ancho táctil suficiente con desplazamiento.
            ViewThatFits(in: .horizontal) {
                bandRow(0..<16).fixedSize(horizontal: true, vertical: false)
                compactRows.fixedSize(horizontal: true, vertical: false)
                ScrollView(.horizontal) { compactRows }
            }
            .frame(maxWidth: .infinity)
            Button("Restablecer bandas") { audio.preset("Plano") }
                .font(.caption)
        }
        .padding(12)
        .background(.thinMaterial, in: RoundedRectangle(cornerRadius: 16))
    }

    private var compactRows: some View {
        VStack(spacing: 10) {
            bandRow(0..<8)
            Divider()
            bandRow(8..<16)
        }
    }

    private func bandRow(_ indices: Range<Int>) -> some View {
        HStack(spacing: 2) {
            ForEach(indices, id: \.self) { index in
                VStack(spacing: 6) {
                    Text(String(format: "%+.0f", audio.settings.gains[index]))
                        .font(.caption2.monospacedDigit())
                    Slider(value: Binding(get: { audio.settings.gains[index] },
                                          set: { audio.setBand(index, $0) }),
                           in: -24...24, step: 0.5)
                        .tint(accent)
                        .frame(width: 116)
                        .rotationEffect(.degrees(-90))
                        .frame(width: 44, height: 120)
                        .accessibilityLabel("Banda \(Int(EQSettings.frequencies[index])) hercios")
                        .accessibilityValue("\(audio.settings.gains[index]) decibelios")
                    Text(frequencyLabel(EQSettings.frequencies[index]))
                        .font(.caption2.monospaced())
                        .lineLimit(1)
                        .minimumScaleFactor(0.75)
                }.frame(width: 44)
            }
        }
    }

    private func frequencyLabel(_ value: Float) -> String {
        value < 1000 ? "\(Int(value))" : String(format: "%gk", value / 1000)
    }
}
