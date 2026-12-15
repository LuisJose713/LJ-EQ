import SwiftUI
import AppKit

// A bounded offline measurement, using only immutable bytes from the editor.
// Every value in the UI comes from the same snapshot and the same profile.
struct StudioSignal: Sendable {
    let bins: [Float]
    let peaks: [Double]
    let values: [String]

    static func measure(_ profile: Data) async -> StudioSignal? {
        guard !Task.isCancelled, !profile.isEmpty else { return nil }
        var bins = [Float](repeating: -100, count: 301)
        var m = LJReferenceMeters()
        let ok = profile.withUnsafeBytes { bytes in
            ljstudio_reference_pcm(bytes.bindMemory(to:CChar.self).baseAddress,
                                   UInt32(bytes.count),&m,&bins,301)
        }
        guard ok != 0, !Task.isCancelled else { return nil }
        func label(_ db:Double, flag:UInt32 = 0) -> String {
            if flag != 0 && (m.flags & flag) == 0 { return "—" }
            return db.isFinite ? String(format:"%.1f",db) : "−∞"
        }
        return StudioSignal(bins:bins, peaks:[m.peak_l,m.peak_r], values:[
            label(max(m.peak_l,m.peak_r)),label(m.rms),label(m.momentary,flag:1),
            label(m.short_term,flag:2),label(m.integrated,flag:4),label(m.range,flag:8)
        ])
    }
}

struct StudioTabs: View {
    let options: [String]
    @Binding var index: Int
    var body: some View {
        HStack(spacing:1) {
            ForEach(options.indices,id:\.self) { i in
                let on = index == i
                Button { index = i } label: {
                    Text(options[i]).font(.system(size:12,weight:.medium))
                        .foregroundStyle(on ? StudioPalette.accent : StudioPalette.muted)
                        .lineLimit(1).minimumScaleFactor(0.8)
                        .frame(maxWidth:.infinity,minHeight:30)
                        .background(on ? StudioPalette.active : StudioPalette.rail)
                        .overlay(alignment:.bottom) {
                            if on { Rectangle().fill(StudioPalette.accent).frame(height:2).padding(.horizontal,9) }
                        }.contentShape(Rectangle())
                }.buttonStyle(.plain).accessibilityAddTraits(on ? .isSelected : [])
            }
        }.clipShape(RoundedRectangle(cornerRadius:5))
    }
}

struct StudioMenuLabel: View {
    static let filters = ["Graves · Low shelf","Campana","Agudos · High shelf"]
    let title: String
    var filter: UInt32? = nil
    var body: some View {
        HStack(spacing:8) {
            if let filter {
                Canvas { context,size in
                    var shape = Path()
                    let left: CGFloat = filter == 0 ? 3 : 12
                    let right: CGFloat = filter == 2 ? 3 : 12
                    shape.move(to:CGPoint(x:0,y:left))
                    if filter == 1 {
                        shape.addCurve(to:CGPoint(x:12,y:2),control1:CGPoint(x:8,y:12),control2:CGPoint(x:7,y:2))
                        shape.addCurve(to:CGPoint(x:24,y:12),control1:CGPoint(x:17,y:2),control2:CGPoint(x:16,y:12))
                    } else {
                        shape.addCurve(to:CGPoint(x:24,y:right),control1:CGPoint(x:17,y:left),control2:CGPoint(x:7,y:right))
                    }
                    context.stroke(shape,with:.color(StudioPalette.amber),lineWidth:1.5)
                }.frame(width:24,height:15)
            }
            Text(title).lineLimit(1).truncationMode(.tail).foregroundStyle(StudioPalette.ink)
            Spacer(minLength:0)
            Image(systemName:"chevron.down").font(.system(size:10,weight:.medium)).foregroundStyle(StudioPalette.muted)
        }.font(.system(size:12)).padding(.horizontal,10).frame(height:30)
            .background(StudioPalette.inset,in:RoundedRectangle(cornerRadius:5))
            .overlay(RoundedRectangle(cornerRadius:5).strokeBorder(StudioPalette.edge))
            .contentShape(Rectangle())
    }
}

// Bipolar band faders and the unipolar preamp share the same gesture and
// accessibility model. All coordinates and the 8 pt cap inset are logical points.
struct StudioFader: View {
    @Binding var value: Double
    let vertical: Bool
    let label: String
    let tint: Color
    let onEditingChanged: (Bool) -> Void
    @Environment(\.isEnabled) private var enabled
    @State private var origin: Double?
    @State private var fine = false
    @GestureState private var tracking = false
    @FocusState private var focused: Bool
    private let limits: ClosedRange<Double>
    private let step: Double
    private let logarithmic: Bool
    private let unit: String
    private let anchor: Double?

    init(value:Binding<Double>,vertical:Bool,label:String,tint:Color,
         limits:ClosedRange<Double>? = nil,step:Double = 0.1,logarithmic:Bool = false,
         unit:String = "dB",anchor:Double? = nil,onEditingChanged:@escaping (Bool) -> Void = { _ in }) {
        _value = value
        self.vertical = vertical
        self.label = label
        self.tint = tint
        self.limits = limits ?? (vertical ? -24.0...24.0 : -24.0...0.0)
        self.step = step
        self.logarithmic = logarithmic
        self.unit = unit
        self.anchor = anchor
        self.onEditingChanged = onEditingChanged
    }
    private func position(_ v:Double) -> Double {
        let low = limits.lowerBound, high = limits.upperBound
        let bounded = max(low,min(high,v))
        if logarithmic { return log(bounded/low)/log(high/low) }
        return (bounded-low)/(high-low)
    }
    private func parameter(_ f:Double) -> Double {
        let low = limits.lowerBound, high = limits.upperBound
        let bounded = max(0,min(1,f))
        if logarithmic { return low*pow(high/low,bounded) }
        return low+bounded*(high-low)
    }
    private var fraction: CGFloat { CGFloat(position(value)) }
    private func set(_ newValue: Double) {
        guard enabled, newValue.isFinite else { return }
        let rounded = (newValue/step).rounded()*step
        let next = min(limits.upperBound,max(limits.lowerBound,rounded))
        if abs(next-value) > 1e-9 { value = next }
    }
    private func update(_ drag:DragGesture.Value,size:CGSize) {
        guard enabled else { return }
        let travel = max(1,(vertical ? size.height : size.width)-16)
        let offset = vertical ? -drag.translation.height : drag.translation.width
        if origin == nil {
            focused = true
            fine = NSEvent.modifierFlags.contains(.shift)
            let hit = vertical ? size.height-drag.startLocation.y : drag.startLocation.x
            let relative = fine || abs(hit-(8+fraction*travel)) <= 8
            origin = relative ? position(value) : Double((hit-8)/travel)
            onEditingChanged(true)
        }
        guard let start = origin else { return }
        if offset == 0 && start == position(value) { return }
        set(parameter(start+Double(offset/travel)/(fine ? 5 : 1)))
    }
    private func finish() {
        guard origin != nil else { return }
        origin = nil
        onEditingChanged(false)
    }
    private func verticalTrack(_ context:GraphicsContext,_ size:CGSize) {
        let x = size.width/2, range = size.height-16
        let y = 8+range*(1-fraction), half = size.height/2
        let cap = max(4,min(12,x-2))
        let accent = enabled ? tint : StudioPalette.outline
        for i in 0...16 {
            let level = 8+CGFloat(i)*range/16
            let length: CGFloat = i == 8 ? 15 : i % 4 == 0 ? 10 : i % 2 == 0 ? 8 : 6
            let ink = i == 8 ? StudioPalette.muted : i % 4 == 0 ? StudioPalette.outline : StudioPalette.edge
            var tick = Path()
            for sign: CGFloat in [-1,1] {
                tick.move(to:CGPoint(x:x+sign*4,y:level))
                tick.addLine(to:CGPoint(x:x+sign*min(x-1,length),y:level))
            }
            context.stroke(tick,with:.color(ink),lineWidth:1)
        }
        let slot = Path(roundedRect:CGRect(x:x-3,y:6,width:6,height:range+4),cornerRadius:3)
        context.fill(slot,with:.color(StudioPalette.inset))
        context.stroke(slot,with:.color(StudioPalette.edge),lineWidth:0.8)
        context.fill(Path(CGRect(x:x-1,y:min(y,half),width:2,height:abs(y-half))),with:.color(accent))
        let grip = Path(roundedRect:CGRect(x:x-cap,y:y-5,width:2*cap,height:10),cornerRadius:3)
        let face = tint == StudioPalette.accent ? StudioPalette.ink : tint
        context.fill(grip,with:.color(enabled ? face : StudioPalette.outline))
        context.stroke(grip,with:.color(StudioPalette.inset),lineWidth:1)
        context.fill(Path(CGRect(x:x-cap+3,y:y-1,width:2*cap-6,height:2)),with:.color(StudioPalette.inset))
    }
    private func horizontalTrack(_ context:GraphicsContext,_ size:CGSize) {
        let travel = max(1,size.width-16), y = size.height/2, x = 8+fraction*travel
        for i in 0...8 {
            let height:CGFloat = i % 2 == 0 ? 5 : 3
            let tick = CGRect(x:8+travel*CGFloat(i)/8,y:y+5,width:1,height:height)
            context.fill(Path(tick),with:.color(StudioPalette.outline))
        }
        context.fill(Path(CGRect(x:8,y:y-2,width:travel,height:4)),with:.color(StudioPalette.inset))
        let base = 8+CGFloat(position(anchor ?? limits.lowerBound))*travel
        context.fill(Path(CGRect(x:min(x,base),y:y-2,width:abs(x-base),height:4)),with:.color(tint))
        if anchor != nil {
            context.fill(Path(CGRect(x:base-0.5,y:y-6,width:1,height:12)),with:.color(StudioPalette.muted))
        }
        context.fill(Path(roundedRect:CGRect(x:x-5,y:y-8,width:10,height:16),cornerRadius:2),with:.color(tint))
        context.fill(Path(CGRect(x:x-1,y:y-5,width:2,height:10)),with:.color(StudioPalette.inset))
    }
    var body: some View {
        GeometryReader { proxy in
            Canvas { context,size in
                if vertical { verticalTrack(context,size) } else { horizontalTrack(context,size) }
            }
            .contentShape(Rectangle())
            .gesture(DragGesture(minimumDistance:0)
                .updating($tracking) { _,state,_ in state = true }
                .onChanged { update($0,size:proxy.size) }
                .onEnded { _ in finish() })
        }
        .onChange(of:tracking) { _,active in if !active { finish() } }
        .onDisappear { finish() }
        .opacity(enabled ? 1 : 0.55)
        .focusable(enabled).focused($focused)
        .onMoveCommand { direction in
            switch direction {
            case .up,.right: set(value+step)
            case .down,.left: set(value-step)
            default: break
            }
        }
        .accessibilityElement(children:.ignore)
        .accessibilityLabel(Text(label))
        .accessibilityValue(Text(String(format:"%.6g",value)+" "+unit))
        .accessibilityAdjustableAction { direction in
            switch direction {
            case .increment: set(value+step)
            case .decrement: set(value-step)
            @unknown default: break
            }
        }
        .help("Arrastra con Mayús para afinar. Usa las flechas para ajustar por pasos.")
    }
}

// This plot is the steady-state response at the centre of the dynamic bell.
// DynamicEq interpolates dry and filtered amplitudes, not decibel values.
struct StudioReductionPlot: View {
    let threshold: Double
    let range: Double
    private func gain(_ input:Double) -> Double {
        let mix = min(1,max(0,(pow(10,(input-threshold)/10)-1)/3))
        return 20*log10(1+mix*(pow(10,range/20)-1))
    }
    var body: some View {
        Canvas { ctx,size in
            let w = size.width-56, h = size.height-36
            func x(_ level:Double) -> CGFloat { 36+w*CGFloat((level+80)/80) }
            func y(_ db:Double) -> CGFloat { 12-h*CGFloat(db/24) }
            func grid(_ a:CGPoint,_ b:CGPoint,_ color:Color) {
                var path = Path()
                path.move(to:a); path.addLine(to:b)
                ctx.stroke(path,with:.color(color),lineWidth:1)
            }
            for db in stride(from:0,through:-24,by:-6) {
                let row = y(Double(db))
                grid(CGPoint(x:36,y:row),CGPoint(x:36+w,y:row),StudioPalette.edge)
                ctx.draw(Text(String(db)).font(.system(size:10)).foregroundColor(StudioPalette.muted),
                         at:CGPoint(x:17,y:row))
            }
            for db in stride(from:-80,through:0,by:10) {
                let col = x(Double(db))
                grid(CGPoint(x:col,y:12),CGPoint(x:col,y:12+h),StudioPalette.edge)
                ctx.draw(Text(String(db)).font(.system(size:10)).foregroundColor(StudioPalette.muted),
                         at:CGPoint(x:col,y:h+24))
            }
            var path = Path()
            path.move(to:CGPoint(x:36,y:12))
            for i in 0...400 {
                let input = -80+Double(i)/5
                path.addLine(to:CGPoint(x:x(input),y:y(gain(input))))
            }
            ctx.stroke(path,with:.color(StudioPalette.accent),lineWidth:2)
            path.addLine(to:CGPoint(x:36+w,y:12)); path.closeSubpath()
            ctx.fill(path,with:.color(StudioPalette.accent.opacity(0.11)))
            grid(CGPoint(x:x(threshold),y:12),CGPoint(x:x(threshold),y:12+h),StudioPalette.amber)
            ctx.fill(Path(ellipseIn:CGRect(x:x(threshold)-4,y:8,width:8,height:8)),with:.color(StudioPalette.amber))
        }.frame(height:132).background(StudioPalette.inset,in:RoundedRectangle(cornerRadius:5))
            .accessibilityLabel(Text(String(format:"Umbral %.1f dBFS, atenuación máxima %.1f dB",threshold,range)))
    }
}

// Use the actual routing coefficients for the pending draft, without publishing it.
struct StudioRoutingDiagram: View {
    let mode: UInt32
    let balance: Int32
    let width: UInt32
    private var coefficients: [Double] {
        var matrix = [Double](repeating:0,count:4)
        return ljstudio_stereo_matrix(mode,balance,width,&matrix,4) != 0 ? matrix : []
    }
    var body: some View {
        let gains = coefficients
        return HStack(spacing:18) {
            Canvas { context,size in
                guard gains.count == 4 else { return }
                let w = size.width
                func row(_ i:Int) -> CGFloat { i == 0 ? 17 : size.height-17 }
                for i in gains.indices where abs(gains[i]) > 0.0001 {
                    let source = row(i%2), dest = row(i/2)
                    var path = Path()
                    path.move(to:CGPoint(x:23,y:source))
                    path.addCurve(to:CGPoint(x:w-23,y:dest),
                                  control1:CGPoint(x:w*0.49,y:source),control2:CGPoint(x:w*0.51,y:dest))
                    let ink = gains[i] < 0 ? StudioPalette.amber : StudioPalette.accent
                    context.stroke(path,with:.color(ink),lineWidth:1+2*CGFloat(abs(gains[i])))
                }
                for i in 0...1 {
                    for x in [CGFloat(12),w-12] {
                        let dot = CGRect(x:x-11,y:row(i)-11,width:22,height:22)
                        context.fill(Path(ellipseIn:dot),with:.color(StudioPalette.raised))
                        context.draw(Text(i == 0 ? "L" : "R").font(.system(size:11,weight:.semibold))
                            .foregroundColor(StudioPalette.ink),at:CGPoint(x:x,y:row(i)))
                    }
                }
            }
            if gains.count == 4 {
                Grid(horizontalSpacing:10,verticalSpacing:7) {
                    GridRow { Text("Salida"); Text("de L"); Text("de R") }.foregroundStyle(StudioPalette.muted)
                    ForEach(0..<2,id:\.self) { i in
                        GridRow {
                            Text(i == 0 ? "L" : "R")
                            ForEach(0..<2,id:\.self) { j in
                                let gain = gains[2*i+j]
                                Text(String(format:"%+.2f",gain))
                                    .foregroundStyle(gain < 0 ? StudioPalette.amber : StudioPalette.ink)
                            }
                        }
                    }
                }.font(.system(size:11,design:.monospaced)).fixedSize()
            }
        }.padding(12).frame(height:102).background(StudioPalette.inset,in:RoundedRectangle(cornerRadius:5))
            .help("Contribución de cada entrada a la salida. Los coeficientes negativos aparecen en ámbar.")
    }
}

struct StudioComparisonPlot: View {
    let saved: [Double]
    let current: [Double]
    var body: some View {
        Canvas { context,size in
            let left:CGFloat = 36, w = size.width-left-24, h = size.height-38
            let peak = max(saved.map { abs($0) }.max() ?? 0, current.map { abs($0) }.max() ?? 0)
            let span = max(6,ceil(peak/6)*6)
            func y(_ db:Double) -> CGFloat { 14+h*CGFloat((1-db/span)/2) }
            func mark(_ a:CGPoint,_ b:CGPoint,_ color:Color) {
                var line = Path()
                line.move(to:a)
                line.addLine(to:b)
                context.stroke(line,with:.color(color),lineWidth:1)
            }
            for db in [-span,-span/2,0,span/2,span] {
                mark(CGPoint(x:left,y:y(db)),CGPoint(x:left+w,y:y(db)),db == 0 ? StudioPalette.outline : StudioPalette.edge)
                context.draw(Text(String(format:"%+.0f",db)).font(.system(size:10)).foregroundColor(StudioPalette.muted),
                             at:CGPoint(x:16,y:y(db)))
            }
            for hz in [20.0,50,100,200,500,1000,2000,5000,10000,20000] {
                let x = left + w*CGFloat(log10(hz/20)/3)
                mark(CGPoint(x:x,y:14),CGPoint(x:x,y:14+h),StudioPalette.edge)
                context.draw(Text(studioFrequency(hz)).font(.system(size:10)).foregroundColor(StudioPalette.muted),
                             at:CGPoint(x:x,y:h+26))
            }
            func draw(_ curve:[Double],_ color:Color,_ dash:[CGFloat]) {
                guard curve.count > 1 else { return }
                var path = Path()
                for (i,db) in curve.enumerated() {
                    let p = CGPoint(x:left+w*CGFloat(i)/CGFloat(curve.count-1),y:y(db))
                    if i == 0 { path.move(to:p) } else { path.addLine(to:p) }
                }
                context.stroke(path,with:.color(color),style:StrokeStyle(lineWidth:2,dash:dash))
            }
            draw(current,StudioPalette.accent,[])
            draw(saved,StudioPalette.amber,[6,4])
        }.frame(height:172).background(StudioPalette.inset,in:RoundedRectangle(cornerRadius:5))
            .accessibilityLabel("Respuesta en dB de la referencia A y del perfil actual B de 20 Hz a 20 kHz")
    }
}

// The test grid contains samples of one interpolated FFT envelope. Core Audio
// supplies L/R maxima in logarithmic intervals. Never imply a live bin is a tone.
struct StudioSpectrumProbe: View {
    let left: [Float]
    let right: [Float]
    let reference: Bool
    @State private var cursor: Int?
    private func fraction(_ i:Int) -> CGFloat {
        if reference { return CGFloat(i)/CGFloat(max(1,left.count-1)) }
        return (CGFloat(i)+0.5)/CGFloat(max(1,left.count))
    }
    private func inspect(_ x:CGFloat,_ width:CGFloat) {
        guard width > 60, left.count > 1 else { cursor = nil; return }
        let f = max(0,min(1,(x-36)/(width-60)))
        let index = reference ? Int((f*CGFloat(left.count-1)).rounded()) : Int(f*CGFloat(left.count))
        cursor = min(index,left.count-1)
    }
    private func reading(_ i:Int) -> String {
        guard left.indices.contains(i) else { return "" }
        func level(_ v:Float) -> String {
            v <= -100 ? "≤−100" : String(format:"%.1f",Double(v))
        }
        if reference {
            let hz = 20*pow(1000,Double(fraction(i)))
            return String(format:"≈%.0f Hz   ",hz) + level(left[i]) + " dBFS"
        }
        guard right.indices.contains(i) else { return "" }
        let lo = 20*pow(1000,Double(i)/Double(left.count))
        let hi = 20*pow(1000,Double(i+1)/Double(left.count))
        return String(format:"%.0f–%.0f Hz   ",lo,hi) + "L " + level(left[i]) + "   R " + level(right[i]) + " dBFS"
    }
    var body: some View {
        VStack(spacing:7) {
            HStack(spacing:8) {
                StudioCaption("FFT  /  dBFS")
                Text(reference ? "Máx. L/R" : "L").foregroundStyle(StudioPalette.accent)
                if !reference { Text("R").foregroundStyle(StudioPalette.spectrum) }
                Spacer()
                if let cursor {
                    Text(reading(cursor)).font(.system(size:11,design:.monospaced)).foregroundStyle(StudioPalette.amber)
                } else {
                    Text("Mueve el cursor para medir").foregroundStyle(StudioPalette.muted)
                }
            }.font(.caption)
            GeometryReader { proxy in
                Canvas { ctx,size in
                    let width = size.width-60, height = size.height-36
                    guard width > 0, height > 0 else { return }
                    let ceiling: CGFloat = reference ? 0 : 12
                    func y(_ v:Float) -> CGFloat {
                        12+height*(ceiling-min(ceiling,max(-100,CGFloat(v))))/(100+ceiling)
                    }
                    func line(_ a:CGPoint,_ b:CGPoint,_ color:Color) {
                        var path = Path()
                        path.move(to:a); path.addLine(to:b)
                        ctx.stroke(path,with:.color(color),lineWidth:1)
                    }
                    for db in (reference ? [0,-25,-50,-75,-100] : [12,0,-25,-50,-75,-100]) {
                        let row = y(Float(db))
                        line(CGPoint(x:36,y:row),CGPoint(x:36+width,y:row),StudioPalette.edge)
                        ctx.draw(Text(String(db)).font(.system(size:10)).foregroundColor(StudioPalette.muted),
                                 at:CGPoint(x:16,y:row))
                    }
                    for hz in [20.0,50,100,200,500,1000,2000,5000,10000,20000] {
                        let x = 36+width*CGFloat(log10(hz/20)/3)
                        line(CGPoint(x:x,y:12),CGPoint(x:x,y:12+height),StudioPalette.edge)
                        ctx.draw(Text(studioFrequency(hz)).font(.system(size:10)).foregroundColor(StudioPalette.muted),
                                 at:CGPoint(x:x,y:height+24))
                    }
                    func draw(_ bins:[Float],_ color:Color) {
                        guard bins.count > 1, bins.count == left.count else { return }
                        var path = Path()
                        for i in bins.indices {
                            let point = CGPoint(x:36+width*fraction(i),y:y(bins[i]))
                            if i == 0 { path.move(to:point) } else { path.addLine(to:point) }
                        }
                        ctx.stroke(path,with:.color(color),lineWidth:1.6)
                        path.addLine(to:CGPoint(x:36+width,y:12+height))
                        path.addLine(to:CGPoint(x:36,y:12+height))
                        path.closeSubpath()
                        ctx.fill(path,with:.color(color.opacity(0.12)))
                    }
                    if !reference { draw(right,StudioPalette.spectrum) }
                    draw(left,StudioPalette.accent)
                    if let cursor, left.indices.contains(cursor) {
                        let x = 36+width*fraction(cursor)
                        line(CGPoint(x:x,y:12),CGPoint(x:x,y:12+height),StudioPalette.amber)
                        let levels = !reference && right.indices.contains(cursor) ? [left[cursor],right[cursor]] : [left[cursor]]
                        for db in levels {
                            let dot = Path(ellipseIn:CGRect(x:x-3,y:y(db)-3,width:6,height:6))
                            ctx.fill(dot,with:.color(StudioPalette.amber))
                        }
                    }
                }.contentShape(Rectangle())
                .onContinuousHover { phase in
                    switch phase {
                    case .active(let point): inspect(point.x,proxy.size.width)
                    case .ended: cursor = nil
                    }
                }
            }.frame(height:158).background(StudioPalette.inset,in:RoundedRectangle(cornerRadius:5))
        }
        .accessibilityElement(children:.ignore)
        .accessibilityLabel("Espectro de salida de 20 Hz a 20 kHz")
        .accessibilityValue(Text(cursor.map { reading($0) } ?? "Ajusta para recorrer las frecuencias"))
        .accessibilityAdjustableAction { direction in
            guard !left.isEmpty else { return }
            switch direction {
            case .increment: cursor = min(left.count-1,(cursor ?? -1)+1)
            case .decrement: cursor = max(0,(cursor ?? left.count)-1)
            @unknown default: break
            }
        }
    }
}
