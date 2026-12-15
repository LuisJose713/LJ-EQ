import SwiftUI

enum StudioInk {
    private static func rgb(_ n: Int) -> Color {
        Color(.sRGB, red: Double(n >> 16) / 255, green: Double((n >> 8) & 255) / 255,
              blue: Double(n & 255) / 255, opacity: 1)
    }
    static let canvas = rgb(0x0C111A)
    static let rail = rgb(0x0F1520)
    static let panel = rgb(0x141B28)
    static let inset = rgb(0x0A0F18)
    static let raised = rgb(0x1D2738)
    static let edge = rgb(0x283448)
    static let line = rgb(0x41516A)
    static let muted = rgb(0xA0B2C9)
    static let ink = rgb(0xEEF4FC)
    static let accent = rgb(0x55E1D5)
    static let active = rgb(0x163942)
    static let amber = rgb(0xFFB769)
    static let selection = rgb(0x3A2C25)
    static let spectrum = rgb(0x83A4FF)
    static let warning = rgb(0xFF8188)
}

struct StudioMark: View {
    var body: some View {
        HStack(spacing: 2.5) {
            ForEach(0..<6, id: \.self) { i in
                Capsule().fill(i == 4 ? StudioInk.amber : StudioInk.accent)
                    .frame(width: 2.5, height: CGFloat([9, 20, 30, 16, 24, 10][i]))
            }
        }.accessibilityHidden(true)
    }
}

struct StudioCaption: View {
    let text: String
    var color = StudioInk.muted
    init(_ text: String, color: Color = StudioInk.muted) {
        self.text = text
        self.color = color
    }
    var body: some View {
        Text(text).font(.system(size: 10, weight: .semibold)).tracking(0.6)
            .lineLimit(1).minimumScaleFactor(0.8).foregroundStyle(color)
    }
}

struct StudioButton: ButtonStyle {
    enum Tone { case normal, active, amber, primary, bare }
    var tone: Tone = .normal
    @Environment(\.isEnabled) private var enabled
    private var colors: (Color, Color) {
        switch tone {
        case .normal: return (StudioInk.raised, StudioInk.ink)
        case .active: return (StudioInk.active, StudioInk.accent)
        case .amber: return (StudioInk.selection, StudioInk.amber)
        case .primary: return (StudioInk.accent, StudioInk.inset)
        case .bare: return (.clear, StudioInk.muted)
        }
    }
    func makeBody(configuration: Configuration) -> some View {
        configuration.label.font(.system(size: 13, weight: .semibold))
            .lineLimit(1).minimumScaleFactor(0.76)
            .foregroundStyle(colors.1)
            .padding(.horizontal, 10).frame(minWidth: 40, minHeight: 34)
            .background(colors.0, in: RoundedRectangle(cornerRadius: 7))
            .frame(minWidth: 44, minHeight: 44).contentShape(Rectangle())
            .opacity(enabled ? (configuration.isPressed ? 0.6 : 1) : 0.38)
    }
}

struct StudioRule: View {
    var body: some View { Rectangle().fill(StudioInk.edge).frame(height: 1) }
}

extension GraphicsContext {
    func studioLine(_ a: CGPoint, _ b: CGPoint, _ color: Color, _ thickness: CGFloat = 1) {
        var path = Path()
        path.move(to: a)
        path.addLine(to: b)
        stroke(path, with: .color(color), lineWidth: thickness)
    }

    func studioText(_ value: String, _ x: CGFloat, _ y: CGFloat, _ color: Color = StudioInk.muted) {
        draw(Text(value).font(.system(size: 10, design: .monospaced)).foregroundColor(color),
             at: CGPoint(x: x, y: y))
    }
}

struct LevelFader: View {
    @Binding var value: Float
    let label: String
    var balance = false
    @State private var origin: Float?
    @GestureState private var tracking = false
    private var step: Float { balance ? 0.05 : 0.5 }
    private var lower: Float { balance ? -1 : -24 }
    private var upper: Float { balance ? 1 : 0 }
    private func set(_ raw: Float) {
        let next = max(lower, min(upper, (raw / step).rounded() * step))
        if abs(next - value) > 0.0001 { value = next }
    }
    var body: some View {
        GeometryReader { proxy in
            let w = max(1, proxy.size.width - 24)
            let x = 12 + w * CGFloat((value - lower) / (upper - lower))
            Canvas { ctx, size in
                let mid = size.height / 2
                let anchor = balance ? size.width / 2 : 12
                for i in 0...8 {
                    let tick = 12 + w * CGFloat(i) / 8
                    ctx.studioLine(CGPoint(x: tick, y: mid + 6),
                                   CGPoint(x: tick, y: mid + (i % 2 == 0 ? 10 : 8)), StudioInk.line)
                }
                ctx.studioLine(CGPoint(x: 12, y: mid), CGPoint(x: 12 + w, y: mid), StudioInk.inset, 5)
                ctx.studioLine(CGPoint(x: anchor, y: mid), CGPoint(x: x, y: mid), StudioInk.accent, 4)
                if balance {
                    ctx.studioLine(CGPoint(x: anchor, y: mid - 7), CGPoint(x: anchor, y: mid + 7), StudioInk.muted)
                }
                let thumb = CGRect(x: x - 6, y: mid - 10, width: 12, height: 20)
                ctx.fill(Path(roundedRect: thumb, cornerRadius: 3), with: .color(StudioInk.accent))
                ctx.studioLine(CGPoint(x: x, y: mid - 6), CGPoint(x: x, y: mid + 6), StudioInk.inset, 2)
            }
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance: 0)
                .updating($tracking) { _, state, _ in state = true }
                .onChanged { drag in
                    if origin == nil { origin = value }
                    guard let origin else { return }
                    set(origin + Float(drag.translation.width / w) * (upper - lower))
                }.onEnded { _ in origin = nil })
        }
        .frame(minWidth: 60, minHeight: 44, maxHeight: 44)
        .onChange(of: tracking) { _, active in if !active { origin = nil } }
        .accessibilityElement(children: .ignore).accessibilityLabel(Text(label))
        .accessibilityValue(Text(balance ? String(format: "%.0f %%", value * 100) : String(format: "%.1f dB", value)))
        .accessibilityAdjustableAction { direction in
            switch direction {
            case .increment: set(value + step)
            case .decrement: set(value - step)
            @unknown default: break
            }
        }
    }
}

@MainActor
struct MasterStrip: View {
    @ObservedObject var audio: StudioAudio
    var body: some View {
        let settings = audio.settings
        let gain = settings.effectivePreamp(at: audio.eqSampleRate)
        HStack(spacing: 6) {
            VStack(alignment: .leading, spacing: 3) {
                StudioCaption("PREAMP")
                Text(String(format: "%.1f dB", settings.preamp))
                    .font(.system(size: 13, weight: .medium, design: .monospaced))
            }.frame(width: 72, alignment: .leading)
            LevelFader(value: Binding(get: { audio.settings.preamp }, set: audio.setPreamp),
                       label: "Preamplificación")
            Button { audio.setAuto(!settings.autoHeadroom) } label: {
                VStack(spacing: 3) {
                    StudioCaption(settings.autoHeadroom ? "AUTO" : "MANUAL",
                                  color: settings.autoHeadroom ? StudioInk.accent : StudioInk.muted)
                    Text(String(format: "%.1f dB", gain)).font(.system(size: 12, design: .monospaced))
                        .foregroundStyle(settings.bypass ? StudioInk.amber : StudioInk.ink)
                }.frame(width: 86, height: 44)
                    .background(settings.autoHeadroom ? StudioInk.active : StudioInk.raised,
                                in: RoundedRectangle(cornerRadius: 7))
            }.buttonStyle(.plain)
                .accessibilityLabel("Margen automático")
                .accessibilityValue(Text((settings.autoHeadroom ? "Activado. " : "Desactivado. ") +
                    String(format: "Ganancia efectiva %.1f dB", gain)))
        }.padding(.horizontal, 14).frame(height: 58).background(StudioInk.panel)
    }
}
