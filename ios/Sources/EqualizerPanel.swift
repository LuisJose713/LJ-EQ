import SwiftUI

struct BandFader: View {
    let index: Int
    let available: Bool
    let selected: Bool
    let gain: Float
    let select: () -> Void
    let change: (Float) -> Void
    @State private var start: Float?
    @GestureState private var tracking = false

    private var tint: Color { selected ? StudioInk.amber : StudioInk.accent }
    private func draw(_ ctx: GraphicsContext, size: CGSize) {
        let x = size.width / 2, travel = max(1, size.height - 20)
        let mid = size.height / 2, y = mid - CGFloat(gain) * travel / 48
        for step in 0...16 {
            let row = 10 + travel * CGFloat(step) / 16
            let width: CGFloat = step == 8 ? 16 : (step % 4 == 0 ? 12 : 8)
            let color = step == 8 ? StudioInk.muted : (step % 4 == 0 ? StudioInk.line : StudioInk.edge)
            ctx.studioLine(CGPoint(x: x - width, y: row), CGPoint(x: x + width, y: row), color)
        }
        let slot = Path(roundedRect: CGRect(x: x - 3.5, y: 8, width: 7, height: travel + 4), cornerRadius: 3)
        ctx.fill(slot, with: .color(StudioInk.inset))
        ctx.stroke(slot, with: .color(StudioInk.edge), lineWidth: 1)
        guard available else { return }
        ctx.studioLine(CGPoint(x: x, y: mid), CGPoint(x: x, y: y), tint, 3)
        let cap = Path(roundedRect: CGRect(x: x - 13, y: y - 6, width: 26, height: 12), cornerRadius: 3)
        ctx.fill(cap, with: .color(selected ? StudioInk.amber : StudioInk.ink))
        ctx.stroke(cap, with: .color(StudioInk.inset), lineWidth: 1)
        ctx.studioLine(CGPoint(x: x - 9, y: y), CGPoint(x: x + 9, y: y), StudioInk.inset, 2)
    }

    var body: some View {
        GeometryReader { proxy in
            VStack(spacing: 0) {
                Text(StudioScale.frequency(index, short: true)).foregroundStyle(selected ? tint : StudioInk.ink)
                    .frame(height: 23)
                Canvas { ctx, size in draw(ctx, size: size) }
                Text(available ? StudioScale.db(gain) : "—").foregroundStyle(selected ? tint : StudioInk.muted)
                    .frame(height: 23)
            }
            .font(.system(size: 11, weight: .medium, design: .monospaced)).minimumScaleFactor(0.8).lineLimit(1)
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(selected ? StudioInk.selection : StudioInk.panel)
            .overlay(alignment: .leading) { Rectangle().fill(StudioInk.edge).frame(width: 0.7).padding(.vertical, 6) }
            .overlay(alignment: .top) { if selected { Rectangle().fill(tint).frame(height: 2) } }
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 0)
                .updating($tracking) { _, state, _ in state = true }
                .onChanged { gesture in
                    guard available else { return }
                    if start == nil { start = gain; select() }
                    guard let start else { return }
                    let delta = -Double(gesture.translation.height)
                    guard abs(delta) >= 2 || start != gain else { return }
                    change(StudioScale.gain(start: start, upward: delta, height: Double(proxy.size.height - 66), span: 24))
                }.onEnded { _ in start = nil })
        }
        .onChange(of: tracking) { _, active in if !active { start = nil } }
        .onChange(of: available) { _, _ in start = nil }
        .opacity(available ? 1 : 0.42).disabled(!available)
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(Text("Banda " + StudioScale.frequency(index)))
        .accessibilityValue(Text(available ? StudioScale.db(gain) + " dB" : "Fuera de rango"))
        .accessibilityAddTraits(selected ? .isSelected : [])
        .accessibilityAction { if available { select() } }
        .accessibilityAdjustableAction { direction in
            guard available else { return }
            select()
            switch direction {
            case .increment: change(min(24, gain + 0.5))
            case .decrement: change(max(-24, gain - 0.5))
            @unknown default: break
            }
        }
    }
}

@MainActor
struct EqualizerPanel: View {
    @ObservedObject var audio: StudioAudio
    @Binding var selected: Int
    let compactHeight: Bool
    @AppStorage("studio.ios.plotSpan") private var minimumSpan = 12
    @State private var expanded = false
    private var span: Float {
        StudioScale.plotSpan(minimum: minimumSpan, gains: audio.settings.gains, rate: audio.eqSampleRate)
    }
    private func change(_ index: Int, _ gain: Float) {
        guard EQSettings.supports(index, at: audio.eqSampleRate) else { return }
        audio.setBand(index, gain)
    }
    private func toolbar(small: Bool) -> some View {
        HStack(spacing: 6) {
            Menu {
                ForEach(EQSettings.presets.map { $0.0 }, id: \.self) { name in
                    Button { audio.preset(name) } label: {
                        if name == audio.settings.activePresetName { Label(name, systemImage: "checkmark") }
                        else { Text(name) }
                    }
                }
            } label: {
                HStack(spacing: 8) {
                    Image(systemName: "slider.horizontal.3").foregroundStyle(StudioInk.accent)
                    Text(audio.settings.activePresetName).font(.system(size: 14, weight: .medium))
                        .lineLimit(1).minimumScaleFactor(0.72)
                    Spacer(minLength: 0)
                    Image(systemName: "chevron.down").font(.caption2).foregroundStyle(StudioInk.muted)
                }.padding(.horizontal, 10).frame(maxWidth: 288, minHeight: 34)
                    .background(StudioInk.inset, in: RoundedRectangle(cornerRadius: 6))
                    .overlay(RoundedRectangle(cornerRadius: 6).strokeBorder(StudioInk.edge))
                    .foregroundStyle(StudioInk.ink).frame(minHeight: 44).contentShape(Rectangle())
            }.accessibilityLabel("Perfil de ecualización").accessibilityValue(audio.settings.activePresetName)
            Spacer(minLength: 0)
            Menu {
                Picker("Escala de ganancias", selection: $minimumSpan) {
                    Text("Automática · ±12 o ±24 dB").tag(12)
                    Text("Fija · ±24 dB").tag(24)
                }
            } label: {
                HStack(spacing: 5) {
                    Text("±\(Int(span)) dB").font(.system(size: 12, design: .monospaced))
                    Image(systemName: "chevron.down").font(.caption2)
                }.foregroundStyle(StudioInk.muted).frame(width: 78, height: 44).contentShape(Rectangle())
            }.accessibilityLabel("Escala de la gráfica").accessibilityValue("Más o menos \(Int(span)) dB")
            if !small {
                Button { expanded.toggle() } label: {
                    Image(systemName: expanded ? "arrow.down.right.and.arrow.up.left" : "arrow.up.left.and.arrow.down.right")
                }.buttonStyle(StudioButton()).accessibilityLabel(expanded ? "Mostrar faders" : "Ampliar gráfica")
            } else {
                BypassButton(audio: audio, iconOnly: true)
            }
        }.padding(.horizontal, 10).frame(height: 48).background(StudioInk.rail)
    }
    private var plot: some View {
        VStack(spacing: 0) {
            HStack(spacing: 6) {
                Capsule().fill(audio.settings.bypass ? StudioInk.muted : StudioInk.accent).frame(width: 15, height: 2)
                Text(audio.settings.bypass ? "Bypass · ajustes" : "Ganancias · dB")
                Spacer(minLength: 3)
                if audio.signal.hasSamples {
                    Capsule().fill(StudioInk.spectrum).frame(width: 15, height: 2)
                    Text(audio.sourceChannels == 1 ? "Espectro mono · dBFS" : "Espectro L · dBFS")
                } else {
                    let count = (StudioScale.lastIndex(rate: audio.eqSampleRate) ?? -1) + 1
                    Text("\(count) de 16 bandas")
                }
            }.padding(.horizontal, 14).frame(height: 25).font(.system(size: 11))
                .lineLimit(1).minimumScaleFactor(0.76).foregroundStyle(StudioInk.muted)
            StudioPlot(gains: audio.settings.gains, rate: audio.eqSampleRate, reading: audio.signal,
                       bypass: audio.settings.bypass, span: span, selected: $selected, change: change)
        }.background(StudioInk.inset)
    }

    private var adjustment: some View {
        let value = audio.settings.gains[selected]
        return HStack(spacing: 3) {
            Rectangle().fill(StudioInk.amber).frame(width: 3, height: 30).padding(.trailing, 6)
            VStack(alignment: .leading, spacing: 2) {
                StudioCaption(String(format: "BANDA %02d", selected + 1), color: StudioInk.amber)
                Text(StudioScale.frequency(selected)).font(.system(size: 17, weight: .semibold)).monospacedDigit()
            }.lineLimit(1).minimumScaleFactor(0.7)
            Spacer(minLength: 0)
            Button { change(selected, value - 0.5) } label: { Image(systemName: "minus") }
                .disabled(value <= -24).accessibilityLabel("Bajar medio decibelio")
            Text(StudioScale.db(value) + " dB").font(.system(size: 14, weight: .medium, design: .monospaced))
                .lineLimit(1).minimumScaleFactor(0.76).frame(width: 75).foregroundStyle(StudioInk.amber)
            Button { change(selected, value + 0.5) } label: { Image(systemName: "plus") }
                .disabled(value >= 24).accessibilityLabel("Subir medio decibelio")
            Button { change(selected, 0) } label: { Image(systemName: "arrow.counterclockwise") }
                .buttonStyle(StudioButton(tone: .bare)).disabled(value == 0)
                .accessibilityLabel("Restablecer esta banda a cero")
        }.padding(.leading, 12).padding(.trailing, 4).frame(height: 54)
            .buttonStyle(StudioButton()).background(StudioInk.panel)
            .disabled(!EQSettings.supports(selected, at: audio.eqSampleRate))
    }

    private func bank(width: CGFloat) -> some View {
        let indices = StudioScale.bank(for: selected, width: Double(width))
        let n = indices.count
        let starts = Array(stride(from: 0, to: StudioScale.count, by: n))
        let last = StudioScale.lastIndex(rate: audio.eqSampleRate) ?? -1
        return VStack(spacing: 0) {
            if n < StudioScale.count {
                HStack(spacing: 1) {
                    ForEach(starts, id: \.self) { first in
                        let on = first == indices.lowerBound
                        Button { selected = min(last, first + selected % n) } label: {
                            Text(n == 4 ? String(format: "%02d–%02d", first + 1, first + n)
                                 : (first == 0 ? "25 – 630 Hz" : "1 – 16 kHz"))
                                .font(.system(size: 12, weight: .semibold)).lineLimit(1)
                                .frame(maxWidth: .infinity, minHeight: 44)
                                .foregroundStyle(on ? StudioInk.accent : StudioInk.muted)
                                .background(on ? StudioInk.active : StudioInk.rail)
                                .overlay(alignment: .bottom) {
                                    if on { Rectangle().fill(StudioInk.accent).frame(height: 2).padding(.horizontal, 14) }
                                }.contentShape(Rectangle())
                        }.buttonStyle(.plain).disabled(first > last)
                            .accessibilityLabel("Bandas \(first + 1) a \(first + n)")
                            .accessibilityAddTraits(on ? .isSelected : [])
                    }
                }.frame(height: 44)
            }
            HStack(spacing: 0) {
                ForEach(indices, id: \.self) { i in
                    BandFader(index: i, available: EQSettings.supports(i, at: audio.eqSampleRate),
                              selected: selected == i, gain: audio.settings.gains[i],
                              select: { selected = i }, change: { change(i, $0) })
                }
            }
        }.background(StudioInk.panel)
    }

    private func stack(width: CGFloat, height: CGFloat, inspector: Bool) -> some View {
        let meter = height >= 457
        let selector: CGFloat = width >= 704 ? 0 : 44
        let row: CGFloat = inspector ? 0 : 54
        let available = height - 48 - row - selector - (meter ? 58 : 0)
        let faderHeight = min(270, max(122, available * 0.46))
        return VStack(spacing: 0) {
            toolbar(small: false)
            plot
            if !inspector { adjustment }
            if !expanded { bank(width: width).frame(height: faderHeight + selector) }
            if meter || expanded { MeterStrip(reading: audio.signal) }
        }
    }

    private var inspector: some View {
        let balance = audio.settings.balance
        return VStack(spacing: 0) {
            adjustment
            StudioRule()
            BandDial(index: selected, value: audio.settings.gains[selected]) { change(selected, $0) }
                .id(selected).padding(.vertical, 10)
            StudioRule()
            VStack(alignment: .leading, spacing: 10) {
                HStack {
                    StudioCaption("BALANCE")
                    Spacer()
                    Button("Centrar") { audio.setBalance(0) }.buttonStyle(StudioButton())
                }
                HStack {
                    Text("L")
                    LevelFader(value: Binding(get: { audio.settings.balance }, set: audio.setBalance),
                               label: "Balance de salida", balance: true)
                    Text("R")
                }.font(.caption.monospaced())
                Text(abs(balance) < 0.001 ? "Centro" : String(format: "%.0f %% ", abs(balance) * 100) + (balance < 0 ? "L" : "R"))
                    .font(.system(size: 12, design: .monospaced)).foregroundStyle(StudioInk.accent)
            }.padding(14)
            StudioRule()
            VStack(alignment: .leading, spacing: 9) {
                StudioCaption("FUENTE LOCAL")
                Text(audio.title).lineLimit(2).truncationMode(.middle).font(.subheadline.weight(.medium))
                if audio.loaded {
                    Text(audio.format).font(.caption.monospacedDigit()).foregroundStyle(StudioInk.muted)
                }
                StudioRule().padding(.vertical, 4)
                StudioCaption("SALIDA")
                Label(audio.route.isEmpty ? "Ruta sin identificar" : audio.route, systemImage: "speaker.wave.2")
                    .font(.subheadline).lineLimit(2)
            }.padding(14).frame(maxWidth: .infinity, alignment: .leading)
            Spacer(minLength: 0)
        }.background(StudioInk.panel)
    }

    var body: some View {
        GeometryReader { proxy in
            let w = proxy.size.width, h = proxy.size.height
            if compactHeight {
                let bankWidth = min(w * 0.56, max(300, w - 290))
                HStack(spacing: 1) {
                    VStack(spacing: 0) {
                        toolbar(small: true)
                        plot
                        if h > 270 { MeterStrip(reading: audio.signal) }
                    }
                    VStack(spacing: 0) {
                        adjustment
                        bank(width: bankWidth)
                    }.frame(width: bankWidth)
                }.background(StudioInk.edge)
            } else if w >= 1005 && h >= 550 {
                HStack(spacing: 1) {
                    stack(width: w - 301, height: h, inspector: true)
                    inspector.frame(width: 300)
                }.background(StudioInk.edge)
            } else {
                stack(width: w, height: h, inspector: false)
            }
        }
    }
}

// The large dial is an alternative gain editor on wide iPads. Frequency and
// bandwidth stay fixed, just as they are in the underlying iOS audio unit.
private struct BandDial: View {
    let index: Int
    let value: Float
    let change: (Float) -> Void
    @State private var original: Float?
    @GestureState private var tracking = false

    private func draw(_ ctx: GraphicsContext, _ size: CGSize) {
        let cx = size.width / 2, cy = size.height / 2
        func point(_ gain: Float, _ radius: CGFloat) -> CGPoint {
            let angle = (270 + Double(gain) * 135 / 24) * Double.pi / 180
            return CGPoint(x: cx + radius * CGFloat(cos(angle)), y: cy + radius * CGFloat(sin(angle)))
        }
        for i in -24...24 {
            let major = i % 6 == 0
            let color = i == 0 ? StudioInk.ink : (major ? StudioInk.muted : StudioInk.line)
            ctx.studioLine(point(Float(i), 66), point(Float(i), major ? 73 : 69), color, major ? 1.5 : 1)
        }
        func arc(_ a: Float, _ b: Float, _ color: Color) {
            var path = Path()
            path.move(to: point(a, 61))
            for i in 1...96 { path.addLine(to: point(a + (b - a) * Float(i) / 96, 61)) }
            ctx.stroke(path, with: .color(color), lineWidth: 3)
        }
        arc(-24, 24, StudioInk.line)
        arc(0, value, StudioInk.accent)
        let circle = Path(ellipseIn: CGRect(x: cx - 54, y: cy - 54, width: 108, height: 108))
        ctx.fill(circle, with: .linearGradient(Gradient(colors: [StudioInk.raised, StudioInk.canvas]),
                                             startPoint: CGPoint(x: cx, y: 0), endPoint: CGPoint(x: cx, y: size.height)))
        ctx.stroke(circle, with: .color(StudioInk.line), lineWidth: 1)
        ctx.studioLine(point(value, 41), point(value, 52), StudioInk.amber, 3)
        ctx.studioText("−24", cx - 50, cy + 63)
        ctx.studioText("+24", cx + 50, cy + 63)
    }
    var body: some View {
        ZStack {
            Canvas { ctx, size in draw(ctx, size) }
            VStack(spacing: 3) {
                Text(StudioScale.db(value)).font(.system(size: 20, weight: .medium, design: .monospaced))
                StudioCaption("dB")
            }
        }.frame(width: 154, height: 154).contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 2)
                .updating($tracking) { _, state, _ in state = true }
                .onChanged { event in
                    if original == nil { original = value }
                    guard let original else { return }
                    change(StudioScale.gain(start: original, upward: -Double(event.translation.height), height: 288, span: 24))
                }.onEnded { _ in original = nil })
            .onChange(of: tracking) { _, active in if !active { original = nil } }
            .accessibilityElement(children: .ignore)
            .accessibilityLabel(Text("Ganancia de " + StudioScale.frequency(index)))
            .accessibilityValue(Text(StudioScale.db(value) + " dB"))
            .accessibilityAdjustableAction { direction in
                switch direction {
                case .increment: change(min(24, value + 0.5))
                case .decrement: change(max(-24, value - 0.5))
                @unknown default: break
                }
            }
    }
}
