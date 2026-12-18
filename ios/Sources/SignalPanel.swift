import SwiftUI

struct SignalPanel: View {
    let reading: SignalReading
    let accent: Color

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                Text("SEÑAL POST-EQ").font(.caption.monospaced().bold())
                Spacer()
                Text(reading.clipped ? "PICO ≥ 0 dBFS" : "PCM")
                    .font(.caption2.monospaced())
                    .foregroundStyle(reading.clipped ? Color.orange : Color.secondary)
            }
            meter("L", peak: reading.peakL, rms: reading.rmsL)
            meter("R", peak: reading.peakR, rms: reading.rmsR)
            HStack {
                Text("ESPECTRO L / MONO").font(.caption2.monospaced())
                Spacer()
                Text("-90 … 0 dBFS").font(.caption2.monospaced())
            }.foregroundStyle(.secondary)
            Canvas { context, size in
                let gap: CGFloat = 3
                let width = max(1, (size.width - gap * CGFloat(reading.bands.count - 1)) / CGFloat(reading.bands.count))
                for (i, db) in reading.bands.enumerated() {
                    let fraction = CGFloat(min(1, max(0, (db + 90) / 90)))
                    let height = max(1, size.height * fraction)
                    let rect = CGRect(x: CGFloat(i) * (width + gap), y: size.height - height, width: width, height: height)
                    context.fill(Path(roundedRect: rect, cornerRadius: 2), with: .color(accent))
                }
            }.frame(height: 90).accessibilityLabel("Espectro aproximado del canal izquierdo")
            Text("25 Hz–16 kHz · estimación de amplitud · pico de muestra, no true peak")
                .font(.caption2).foregroundStyle(.secondary)
        }.padding().background(.thinMaterial, in: RoundedRectangle(cornerRadius: 16))
    }

    private func meter(_ label: String, peak: Float, rms: Float) -> some View {
        HStack(spacing: 8) {
            Text(label).font(.caption.monospaced()).frame(width: 12)
            GeometryReader { geometry in
                let p = CGFloat(min(1, max(0, (peak + 60) / 60)))
                let r = CGFloat(min(1, max(0, (rms + 60) / 60)))
                ZStack(alignment: .leading) {
                    Capsule().fill(.secondary.opacity(0.2))
                    Capsule().fill(accent).frame(width: geometry.size.width * r)
                    Rectangle().fill(peak >= 0 ? Color.orange : Color.primary)
                        .frame(width: 2).offset(x: max(0, geometry.size.width * p - 2))
                }
            }.frame(height: 7)
            Text(String(format: "%+.1f", peak)).font(.caption2.monospacedDigit()).frame(width: 46, alignment: .trailing)
        }.accessibilityLabel("Canal " + label)
            .accessibilityValue(String(format: "Pico %.1f, RMS %.1f dBFS", peak, rms))
    }
}
