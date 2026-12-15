import SwiftUI

// The path only joins the controls. Its monotone handles stay between the
// two adjacent values even when neighboring frequencies are very close.
func studioCurve(_ points: [CGPoint]) -> Path {
    var path = Path()
    guard let first = points.first else { return path }
    path.move(to: first)
    func slope(_ i: Int) -> CGFloat {
        let a = points[i], b = points[i + 1]
        return (b.y - a.y) / max(0.001, b.x - a.x)
    }
    func tangent(_ i: Int) -> CGFloat {
        if i == 0 { return slope(0) }
        if i + 1 == points.count { return slope(i - 1) }
        let a = slope(i - 1), b = slope(i)
        return a * b <= 0 ? 0 : 2 * a * b / (a + b)
    }
    for i in points.indices.dropFirst() {
        let a = points[i - 1], b = points[i], dx = (b.x - a.x) / 3
        path.addCurve(to: b, control1: CGPoint(x: a.x + dx, y: a.y + dx * tangent(i - 1)),
                      control2: CGPoint(x: b.x - dx, y: b.y - dx * tangent(i)))
    }
    return path
}

struct StudioPlot: View {
    let gains: [Float]
    let rate: Double?
    let reading: SignalReading
    let bypass: Bool
    let span: Float
    @Binding var selected: Int
    let change: (Int, Float) -> Void
    @State private var drag: BandDrag?
    @GestureState private var tracking = false

    private struct BandDrag {
        let index: Int
        let gain: Float
        let span: Float
        let size: CGSize
        let rate: Double?
    }

    private func draw(_ ctx: GraphicsContext, size: CGSize) {
        let width = max(1, size.width - 67), height = max(1, size.height - 38)
        let top: CGFloat = 13, left: CGFloat = 34
        let base = top + height / 2, bottom = top + height
        func x(_ i: Int) -> CGFloat { left + width * CGFloat(StudioScale.fraction(i)) }
        func y(_ gain: Float) -> CGFloat { base - CGFloat(gain / span) * height / 2 }
        let live = reading.hasSamples && reading.bands.count == gains.count
        let active = gains.indices.filter { EQSettings.supports($0, at: rate) }
        let color = bypass ? StudioInk.muted : StudioInk.accent
        for i in -4...4 {
            let value = Float(i) * span / 4
            let row = y(value)
            ctx.studioLine(CGPoint(x: left, y: row), CGPoint(x: left + width, y: row),
                           i == 0 ? StudioInk.line : StudioInk.edge.opacity(0.64))
            if i.isMultiple(of: 2) {
                ctx.studioText(value > 0 ? "+\(Int(value))" : "\(Int(value))", 16, row)
            }
        }
        let ticks = width < 280 ? [0, 4, 8, 12, 15] : [0, 3, 6, 9, 12, 15]
        for i in ticks {
            ctx.studioLine(CGPoint(x: x(i), y: top), CGPoint(x: x(i), y: bottom), StudioInk.edge.opacity(0.7))
            ctx.studioText(StudioScale.frequency(i, short: true), x(i), bottom + 13)
        }
        if let last = active.last, last < gains.count - 1 {
            let start = (x(last) + x(last + 1)) / 2
            let end = left + width
            ctx.fill(Path(CGRect(x: start, y: top, width: end - start, height: height)),
                     with: .color(StudioInk.raised.opacity(0.6)))
        }
        if live, let start = active.first, let end = active.last {
            for db in [0, -45, -90] {
                ctx.studioText(String(db), size.width - 16, top - height * CGFloat(db) / 90, StudioInk.spectrum)
            }
            let envelope = active.map { i in
                CGPoint(x: x(i), y: top + height * CGFloat(max(0, min(90, -reading.bands[i]))) / 90)
            }
            var line = studioCurve(envelope)
            ctx.stroke(line, with: .color(StudioInk.spectrum.opacity(0.9)), lineWidth: 1.3)
            line.addLine(to: CGPoint(x: x(end), y: bottom))
            line.addLine(to: CGPoint(x: x(start), y: bottom))
            line.closeSubpath()
            ctx.fill(line, with: .color(StudioInk.spectrum.opacity(0.18)))
        }
        guard let start = active.first, let end = active.last else { return }
        var curve = studioCurve(active.map { CGPoint(x: x($0), y: y(gains[$0])) })
        ctx.stroke(curve, with: .color(color), style: StrokeStyle(lineWidth: 2.2, dash: bypass ? [5, 4] : []))
        curve.addLine(to: CGPoint(x: x(end), y: base))
        curve.addLine(to: CGPoint(x: x(start), y: base))
        curve.closeSubpath()
        ctx.fill(curve, with: .color(color.opacity(0.09)))
        ctx.studioLine(CGPoint(x: x(selected), y: top), CGPoint(x: x(selected), y: bottom), StudioInk.amber.opacity(0.58))
        func dot(_ i: Int, selected: Bool) {
            let radius: CGFloat = selected ? 6.5 : 3.4
            let rect = CGRect(x: x(i) - radius, y: y(gains[i]) - radius, width: radius * 2, height: radius * 2)
            let path = Path(ellipseIn: rect)
            if selected {
                ctx.fill(Path(ellipseIn: rect.insetBy(dx: -4, dy: -4)), with: .color(StudioInk.amber.opacity(0.2)))
            }
            ctx.fill(path, with: .color(StudioInk.inset))
            ctx.stroke(path, with: .color(selected ? StudioInk.amber : color), lineWidth: selected ? 2.6 : 1.5)
            if selected {
                ctx.fill(Path(ellipseIn: rect.insetBy(dx: 4.5, dy: 4.5)), with: .color(StudioInk.amber))
            }
        }
        for i in active where i != selected { dot(i, selected: false) }
        if active.contains(selected) { dot(selected, selected: true) }
    }

    private func update(_ value: DragGesture.Value, size: CGSize) {
        if drag == nil {
            let fraction = Double((value.startLocation.x - 34) / max(1, size.width - 67))
            guard let index = StudioScale.nearest(fraction, rate: rate) else { return }
            selected = index
            drag = BandDrag(index: index, gain: gains[index], span: span, size: size, rate: rate)
        }
        guard let drag, drag.size == size, drag.rate == rate, selected == drag.index,
              abs(value.translation.height) >= 2 || gains[drag.index] != drag.gain else { return }
        let next = StudioScale.gain(start: drag.gain, upward: -Double(value.translation.height),
                                    height: Double(size.height - 38), span: drag.span)
        change(drag.index, next)
    }

    var body: some View {
        GeometryReader { proxy in
            Canvas { ctx, size in draw(ctx, size: size) }
                .contentShape(Rectangle())
                .gesture(DragGesture(minimumDistance: 0)
                    .updating($tracking) { _, state, _ in state = true }
                    .onChanged { update($0, size: proxy.size) }
                    .onEnded { _ in drag = nil })
        }
        .onChange(of: tracking) { _, isTracking in if !isTracking { drag = nil } }
        .onDisappear { drag = nil }
        .accessibilityElement(children: .ignore)
        .accessibilityLabel("Seleccionar banda en la gráfica")
        .accessibilityValue(Text(StudioScale.frequency(selected) + " · " + StudioScale.db(gains[selected]) + " dB"))
        .accessibilityAdjustableAction { direction in
            switch direction {
            case .increment: selected = min(StudioScale.lastIndex(rate: rate) ?? 0, selected + 1)
            case .decrement: selected = max(0, selected - 1)
            @unknown default: break
            }
        }
    }
}

struct GainTrace: View {
    let gains: [Float]
    let color: Color
    var span: Float = 5
    var dashed = false
    var body: some View {
        Canvas { ctx, size in
            let mid = size.height / 2
            let points = gains.indices.map { i -> CGPoint in
                let x = size.width * CGFloat(StudioScale.fraction(i))
                let y = mid - CGFloat(gains[i] / span) * max(1, mid - 2)
                return CGPoint(x: x, y: y)
            }
            ctx.studioLine(CGPoint(x: 0, y: mid), CGPoint(x: size.width, y: mid), StudioInk.line.opacity(0.7))
            ctx.stroke(studioCurve(points), with: .color(color),
                       style: StrokeStyle(lineWidth: 1.8, lineCap: .round, dash: dashed ? [5, 4] : []))
        }.accessibilityHidden(true)
    }
}
