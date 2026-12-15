import SwiftUI

struct MeterStrip: View {
    let reading: SignalReading
    private func meter(_ channel: String, peak: Float, rms: Float) -> some View {
        let valid = reading.hasSamples
        let peakLabel = StudioScale.level(peak, valid: valid)
        return HStack(spacing: 6) {
            Text(channel).frame(width: 12)
            Canvas { ctx, size in
                let step = size.width / 40
                let fill = valid ? Int(ceil(min(1, max(0, (rms + 60) / 60)) * 40)) : 0
                for i in 0..<40 {
                    let color = i >= 38 ? StudioInk.warning : (i >= 34 ? StudioInk.amber : StudioInk.accent)
                    let rect = CGRect(x: CGFloat(i) * step, y: 0, width: max(1, step - 1), height: size.height)
                    ctx.fill(Path(rect), with: .color(i < fill ? color : StudioInk.edge))
                }
                if valid && peak > -60 {
                    let x = min(size.width - 1, size.width * CGFloat(peak + 60) / 60)
                    ctx.studioLine(CGPoint(x: x, y: 0), CGPoint(x: x, y: size.height),
                                   peak >= 0 ? StudioInk.warning : StudioInk.ink, 2)
                }
            }.frame(height: 8)
            Text(peakLabel).foregroundStyle(valid && peak >= 0 ? StudioInk.warning : StudioInk.ink)
                .frame(width: 44, alignment: .trailing)
        }.font(.system(size: 11, design: .monospaced)).accessibilityElement(children: .ignore)
            .accessibilityLabel(Text("Canal " + channel))
            .accessibilityValue(Text(valid ? "Pico \(peakLabel), RMS \(StudioScale.level(rms, valid: valid)) dBFS" : "Sin datos"))
    }
    var body: some View {
        VStack(spacing: 3) {
            HStack(spacing: 6) {
                Color.clear.frame(width: 12)
                Canvas { ctx, size in
                    for db in [-60, -48, -36, -24, -12, 0] {
                        let x = max(10, min(size.width - 4, size.width * CGFloat(db + 60) / 60))
                        ctx.studioText(String(db), x, 6)
                    }
                }
                Text("dBFS").font(.system(size: 10, design: .monospaced))
                    .frame(width: 44, alignment: .trailing)
            }.frame(height: 12).foregroundStyle(StudioInk.muted)
            meter("L", peak: reading.peakL, rms: reading.rmsL)
            meter("R", peak: reading.peakR, rms: reading.rmsR)
        }.padding(.horizontal, 12).frame(height: 58).background(StudioInk.rail)
    }
}

@MainActor
struct SignalPanel: View {
    @ObservedObject var audio: StudioAudio
    @Binding var selected: Int
    @State private var held: SignalReading?
    private var reading: SignalReading { held ?? audio.signal }

    private func level(_ v: Float) -> String { StudioScale.level(v, valid: reading.hasSamples) }

    private func metric(_ name: String, _ value: Float, peak: Bool) -> some View {
        VStack(spacing: 7) {
            StudioCaption(name)
            Text(level(value)).font(.system(size: 18, weight: .medium, design: .monospaced))
                .foregroundStyle(peak && value >= 0 ? StudioInk.warning : StudioInk.ink)
                .lineLimit(1).minimumScaleFactor(0.8)
        }.frame(maxWidth: .infinity, minHeight: 63).background(StudioInk.panel)
    }

    private var spectrum: some View {
        let frame = reading
        return VStack(alignment: .leading, spacing: 12) {
            HStack {
                StudioCaption(audio.sourceChannels == 1 ? "ESPECTRO MONO" : "ESPECTRO L")
                Spacer()
                Text(StudioScale.frequency(selected) + "  /  " + level(frame.bands[selected]) + " dBFS")
                    .font(.system(size: 12, design: .monospaced)).foregroundStyle(StudioInk.amber)
            }.padding(.horizontal, 14)
            Canvas { ctx, size in
                let w = max(1, size.width - 46), h = max(1, size.height - 36)
                let step = w / CGFloat(StudioScale.count)
                for db in [0, -15, -30, -45, -60, -75, -90] {
                    let y = 8 - h * CGFloat(db) / 90
                    ctx.studioLine(CGPoint(x: 32, y: y), CGPoint(x: 32 + w, y: y), StudioInk.edge)
                    ctx.studioText(String(db), 16, y)
                }
                for i in frame.bands.indices {
                    let x = 32 + step * (CGFloat(i) + 0.5)
                    let active = EQSettings.supports(i, at: audio.eqSampleRate)
                    let height = h * CGFloat(max(0, min(1, (frame.bands[i] + 90) / 90)))
                    let color = i == selected ? StudioInk.amber : StudioInk.spectrum
                    if frame.hasSamples && active && height > 0 {
                        let box = CGRect(x: x - step * 0.32, y: 8 + h - height, width: step * 0.64, height: height)
                        ctx.fill(Path(box), with: .color(color.opacity(0.48)))
                        ctx.studioLine(CGPoint(x: box.minX, y: box.minY), CGPoint(x: box.maxX, y: box.minY), color, 2)
                    }
                    if i % 3 == 0 {
                        ctx.studioText(StudioScale.frequency(i, short: true), x, h + 23, active ? StudioInk.muted : StudioInk.line)
                    }
                }
            }.frame(height: 215).contentShape(Rectangle())
                .overlay {
                    GeometryReader { proxy in
                        Color.clear.contentShape(Rectangle()).onTapGesture { p in
                            let x = (p.x - 32) / max(1, proxy.size.width - 46)
                            let i = Int(floor(x * CGFloat(StudioScale.count)))
                            if EQSettings.supports(i, at: audio.eqSampleRate) { selected = i }
                        }
                    }
                }
            HStack {
                Button { selected -= 1 } label: { Image(systemName: "chevron.left") }
                    .disabled(selected == 0).accessibilityLabel("Frecuencia anterior")
                Spacer()
                Text(frame.hasSamples ? "Amplitud estimada" : "Sin medición disponible")
                    .font(.caption).foregroundStyle(StudioInk.muted).multilineTextAlignment(.center)
                Spacer()
                Button { selected += 1 } label: { Image(systemName: "chevron.right") }
                    .disabled(!EQSettings.supports(selected + 1, at: audio.eqSampleRate))
                    .accessibilityLabel("Frecuencia siguiente")
            }.buttonStyle(StudioButton()).padding(.horizontal, 12)
        }.padding(.vertical, 12).background(StudioInk.inset)
    }

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 12) {
                HStack {
                    StudioCaption(held == nil ? "SEÑAL POST-EQ  /  dBFS" : "LECTURA FIJADA  /  dBFS")
                    Spacer()
                    Button(held == nil ? "Fijar lectura" : "En directo") {
                        held = held == nil ? audio.signal : nil
                    }.buttonStyle(StudioButton(tone: held == nil ? .normal : .active))
                        .disabled(!audio.signal.hasSamples && held == nil)
                }.padding(.horizontal, 14)
                HStack(spacing: 1) {
                    metric("PICO L", reading.peakL, peak: true)
                    metric("PICO R", reading.peakR, peak: true)
                    metric("RMS L", reading.rmsL, peak: false)
                    metric("RMS R", reading.rmsR, peak: false)
                }
                MeterStrip(reading: reading)
                if reading.clipped {
                    Label("Pico ≥ 0 dBFS o muestra inválida", systemImage: "exclamationmark.triangle")
                        .font(.footnote).foregroundStyle(StudioInk.warning).padding(.horizontal, 14)
                }
                spectrum
                Text("Señal post-EQ, antes del balance. Las barras L/R muestran RMS y la marca vertical indica el pico de muestra.")
                    .font(.footnote).foregroundStyle(StudioInk.muted).padding(.horizontal, 14)
            }.padding(.vertical, 10).frame(maxWidth: 900).frame(maxWidth: .infinity)
        }
        .onChange(of: audio.signal.hasSamples) { _, available in if !available { held = nil } }
        .onChange(of: audio.title) { _, _ in held = nil }
    }
}
