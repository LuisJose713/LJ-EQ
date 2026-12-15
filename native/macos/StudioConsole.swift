import SwiftUI
import AppKit

enum StudioPalette {
    private static func rgb(_ n: Int) -> Color {
        Color(.sRGB, red:Double(n >> 16)/255, green:Double((n >> 8) & 255)/255, blue:Double(n & 255)/255, opacity:1)
    }
    static let canvas = rgb(0x0C111A)
    static let rail = rgb(0x0F1520)
    static let panel = rgb(0x141B28)
    static let inset = rgb(0x0A0F18)
    static let raised = rgb(0x1D2738)
    static let edge = rgb(0x283448)
    static let outline = rgb(0x3A495F)
    static let muted = rgb(0xA0B2C9)
    static let ink = rgb(0xEEF4FC)
    static let accent = rgb(0x55E1D5)
    static let active = rgb(0x163942)
    static let amber = rgb(0xFFB769)
    static let selection = rgb(0x3A2C25)
    static let spectrum = rgb(0x7394F0)
    static let phase = rgb(0xC5A1F4)
    static let warning = rgb(0xFF717F)
    static let bandColors: [Color] = [
        Color(red:242/255.0,green:151/255.0,blue:112/255.0),
        Color(red:235/255.0,green:184/255.0,blue:104/255.0),
        Color(red:190/255.0,green:209/255.0,blue:112/255.0),
        Color(red:111/255.0,green:209/255.0,blue:155/255.0),
        Color(red:68/255.0,green:222/255.0,blue:194/255.0),
        Color(red:83/255.0,green:196/255.0,blue:230/255.0),
        Color(red:110/255.0,green:162/255.0,blue:247/255.0),
        Color(red:157/255.0,green:145/255.0,blue:248/255.0),
        Color(red:204/255.0,green:145/255.0,blue:240/255.0),
        Color(red:241/255.0,green:144/255.0,blue:191/255.0),
        Color(red:239/255.0,green:139/255.0,blue:143/255.0),
        Color(red:219/255.0,green:192/255.0,blue:131/255.0),
        Color(red:255/255.0,green:127/255.0,blue:181/255.0),
        Color(red:139/255.0,green:218/255.0,blue:243/255.0),
        Color(red:160/255.0,green:225/255.0,blue:113/255.0),
        Color(red:184/255.0,green:163/255.0,blue:255/255.0)
    ]
}

struct StudioKey: ButtonStyle {
    enum Style { case normal, primary, active, stop, rail, selectedRail }
    let style: Style
    init(style:Style = .normal) { self.style = style }
    @Environment(\.isEnabled) private var enabled
    private var foreground: Color {
        switch style {
        case .active, .selectedRail: return StudioPalette.accent
        case .primary: return StudioPalette.inset
        case .rail: return StudioPalette.muted
        case .stop: return StudioPalette.warning
        case .normal: return StudioPalette.ink
        }
    }
    private var surface: Color {
        switch style {
        case .active, .selectedRail: return StudioPalette.active
        case .rail: return .clear
        case .primary: return StudioPalette.accent
        case .stop: return StudioPalette.warning.opacity(0.13)
        case .normal: return StudioPalette.raised
        }
    }
    func makeBody(configuration: Configuration) -> some View {
        let rail = style == .rail || style == .selectedRail
        let shape = RoundedRectangle(cornerRadius:rail ? 7 : 5)
        return configuration.label
            .lineLimit(1).font(.system(size:12,weight:style == .primary ? .semibold : .medium))
            .foregroundStyle(foreground)
            .padding(.horizontal,rail ? 0 : 10)
            .frame(minHeight:rail ? 46 : 29)
            .background(surface,in:shape)
            .overlay(shape.strokeBorder(style == .active ? StudioPalette.accent.opacity(0.6) : .clear))
            .overlay(alignment:.leading) {
                if style == .selectedRail { Capsule().fill(StudioPalette.accent).frame(width:3,height:23) }
            }
            .contentShape(shape).opacity(enabled ? (configuration.isPressed ? 0.64 : 1) : 0.43)
    }
}

struct StudioMark: View {
    var body: some View {
        HStack(spacing:3) {
            ForEach(0..<6,id:\.self) { i in
                Capsule().fill(i == 4 ? StudioPalette.amber : StudioPalette.accent)
                    .frame(width:3,height:CGFloat([10,24,36,18,28,12][i]))
            }
        }.accessibilityHidden(true)
    }
}

struct StudioCaption: View {
    let text: String
    init(_ text:String) { self.text = text }
    var body: some View {
        Text(text).font(.system(size:10,weight:.medium)).tracking(0.5)
            .foregroundStyle(StudioPalette.muted).lineLimit(1)
    }
}

func studioFrequency(_ hz: Double) -> String {
    if hz < 1000 { return String(format:"%.0f",hz) }
    if hz.truncatingRemainder(dividingBy:1000) == 0 { return String(format:"%.0fk",hz/1000) }
    return String(format:hz >= 10000 ? "%.1fk" : "%.2fk",hz/1000)
}

struct StudioMeter: View {
    let peaks: [Double]
    let segment: Bool
    let reference: Bool
    var body: some View {
        VStack(spacing:3) {
            HStack(spacing:6) {
                Text("L").hidden()
                Canvas { context,size in
                    let marks = size.width > 335 ? [-60,-48,-36,-24,-12,-6,0] : [-60,-36,-12,0]
                    for db in marks {
                        let x = min(size.width-5,max(9,size.width*CGFloat(db+60)/60))
                        context.draw(Text(String(db)).font(.system(size:9,design:.monospaced)).foregroundColor(StudioPalette.muted),
                                     at:CGPoint(x:x,y:size.height/2))
                    }
                }.frame(height:11)
                Text(reference ? "dBFS" : "dBTP est.").frame(width:57,alignment:.trailing)
            }.font(.system(size:10,design:.monospaced)).foregroundStyle(StudioPalette.muted)
            ForEach(0..<2,id:\.self) { channel in
                let db: Double? = peaks.count == 2 ? peaks[channel] : nil
                let formatted = db.map { $0.isFinite ? String(format:"%.1f",$0) : "−∞" } ?? "—"
                HStack(spacing:6) {
                    Text(channel == 0 ? "L" : "R")
                    Canvas { context,size in
                        let step = size.width / 40
                        let lit = Int(ceil(min(1,max(0,((db ?? -60)+60)/60))*40))
                        for i in 0..<40 {
                            let level = i >= 38 ? StudioPalette.warning : (i >= 34 ? StudioPalette.amber : StudioPalette.accent)
                            let bar = CGRect(x:CGFloat(i)*step,y:0,width:max(0.5,step-1),height:size.height)
                            context.fill(Path(bar),with:.color(i < lit ? level : StudioPalette.edge))
                        }
                    }.frame(height:8)
                    Text(formatted).foregroundStyle((db ?? -60) >= 0 ? StudioPalette.warning : StudioPalette.muted)
                        .frame(width:57,alignment:.trailing)
                }.font(.system(size:10,design:.monospaced))
            }
        }.accessibilityElement(children:.combine)
            .help(reference ? "Pico de la señal interna en dBFS" :
                  (segment ? "Pico de tramo estimado en dBTP" : "Pico de sesión estimado en dBTP"))
    }
}

struct StereoDraft {
    let epoch: UInt64
    var mode: UInt32 = 0
    var balance: Int32 = 0
    var width: UInt32 = 100
}

struct DynamicDraft {
    let epoch: UInt64
    let index: Int
    var band: LJDynamicBand
}

enum StudioPanel: String, Identifiable {
    case stereo = "Imagen estéreo", dynamics = "Ecualización dinámica", audio = "Audio del sistema"
    case comparison = "Comparación A/B", profiles = "Perfiles", analysis = "Análisis"
    var id: String { rawValue }
}

// Drafts are local to the sheet. Cancel, a stale selection or an invalid
// field must never leave a partial edit in the profile.
struct StudioParameters: View {
    @ObservedObject var model: StudioModel
    @Environment(\.dismiss) private var dismiss
    @State private var stereo: StereoDraft?
    @State private var parameters: DynamicDraft?
    @State private var values: [String]
    @State private var mode: UInt32
    @State private var enabled: Bool
    @State private var error = ""

    init(model:StudioModel,stereo:StereoDraft?,parameters:DynamicDraft?) {
        self.model = model
        _stereo = State(initialValue:stereo)
        _parameters = State(initialValue:parameters)
        _mode = State(initialValue:stereo?.mode ?? 0)
        _enabled = State(initialValue:parameters?.band.enabled == 1)
        if let b = parameters?.band {
            _values = State(initialValue:[b.hz,b.q,b.threshold,b.range,b.attack,b.release].map { String($0) })
        } else {
            _values = State(initialValue:[String(stereo?.balance ?? 0),String(stereo?.width ?? 100)])
        }
    }
    private var labels: [String] {
        parameters == nil ? ["Balance","Ancho (%)"] :
            ["Frecuencia (Hz)","Q","Umbral (dBFS)","Rango (dB)","Ataque (ms)","Liberación (ms)"]
    }
    private var limits: [ClosedRange<Double>] {
        parameters == nil ? [-100...100,0...150] :
            [20...20000,0.25...10,-80 ... -6,-24...0,1...200,10...2000]
    }
    private func number(_ i: Int) -> Double? {
        guard let v = Double(values[i].replacingOccurrences(of:",",with:".")),
              v.isFinite, limits[i].contains(v), parameters != nil || v == v.rounded() else { return nil }
        return v
    }
    private var units: [String] {
        parameters == nil ? ["","%"] : ["Hz","","dBFS","dB","ms","ms"]
    }
    private var captions: [String] {
        parameters == nil ? ["BALANCE","AMPLITUD ESTÉREO"] :
            ["FRECUENCIA","Q","UMBRAL","RANGO","ATAQUE","LIBERACIÓN"]
    }
    private var bounds: [(String,String)] {
        parameters == nil ? [("−100 · Izquierda","+100 · Derecha"),("0 · Mono","150 % · Amplio")] :
            [("20 Hz","20 kHz"),("0,25","10"),("−80 dBFS","−6 dBFS"),("−24 dB","0 dB"),("1 ms","200 ms"),("10 ms","2000 ms")]
    }
    private func parameter(_ i: Int) -> some View {
        let limits = self.limits[i]
        let isStereo = parameters == nil
        let logScale = !isStereo && (i == 0 || i >= 4)
        let id = captions[i]
        let value = Binding<Double>(get:{ number(i) ?? limits.lowerBound },set:{ next in
            values[i] = String(format:isStereo ? "%.0f" : "%.2f",next)
        })
        return VStack(alignment:.leading,spacing:3) {
            HStack(spacing:4) {
                StudioCaption(id)
                Spacer(minLength:2)
                TextField(labels[i],text:$values[i])
                    .textFieldStyle(.plain).font(.system(size:13,weight:.medium,design:.monospaced))
                    .multilineTextAlignment(.trailing).foregroundStyle(number(i) == nil ? StudioPalette.warning : StudioPalette.ink)
                    .padding(.horizontal,6).frame(width:70,height:24)
                    .background(StudioPalette.inset,in:RoundedRectangle(cornerRadius:4))
                if !units[i].isEmpty { Text(units[i]).font(.caption).foregroundStyle(StudioPalette.muted) }
            }
            StudioFader(value:value,vertical:false,label:labels[i],
                        tint:!isStereo && i == 2 ? StudioPalette.amber : StudioPalette.accent,
                        limits:limits,step:isStereo ? 1 : 0.01,logarithmic:logScale,unit:units[i],
                        anchor:isStereo ? (i == 0 ? 0 : 100) : nil)
                .frame(height:23)
            HStack {
                Text(bounds[i].0)
                Spacer()
                if isStereo { Text(i == 0 ? "Centro" : "100 % original"); Spacer() }
                Text(bounds[i].1)
            }.font(.system(size:10)).foregroundStyle(StudioPalette.muted)
        }
    }
    private func resetDraft() {
        if let draft = parameters, model.bands.indices.contains(draft.index) {
            let band = model.bands[draft.index]
            values = [String(band.hz),String(band.q),"-30","-6","10","100"]
            enabled = false
        } else if stereo != nil {
            mode = 0
            values = ["0","100"]
        }
        error = ""
    }
    private func dynamics(_ draft:DynamicDraft) -> some View {
        VStack(alignment:.leading,spacing:13) {
            HStack {
                Text(String(format:"Banda %02d   /   Estéreo enlazado",draft.index+1))
                    .foregroundStyle(StudioPalette.accent)
                Spacer()
                Toggle("Filtro activo",isOn:$enabled).toggleStyle(.switch).controlSize(.small)
            }
            VStack(spacing:5) {
                HStack {
                    StudioCaption("ATENUACIÓN TEÓRICA · dB")
                    Spacer()
                    StudioCaption("NIVEL DEL DETECTOR · dBFS")
                }
                if let threshold = number(2), let depth = number(3) {
                    StudioReductionPlot(threshold:threshold,range:depth)
                } else {
                    Text("Revisa el umbral y el rango").foregroundStyle(StudioPalette.warning)
                        .frame(maxWidth:.infinity,minHeight:132)
                }
            }
            HStack(spacing:16) {
                ForEach(0..<3,id:\.self) { column in
                    VStack(spacing:14) { parameter(2*column); parameter(2*column+1) }
                        .frame(maxWidth:.infinity)
                }
            }
            Text("Curva en la frecuencia central, con nivel estable. Los cambios se aplican al iniciar la próxima ruta.")
                .font(.caption).foregroundStyle(StudioPalette.muted)
        }
    }
    private var channels: some View {
        let modes = ["Estéreo","Mono (L + R)","Solo izquierda","Solo derecha","Intercambiar L/R"]
        return HStack(alignment:.top,spacing:20) {
            VStack(alignment:.leading,spacing:9) {
                StudioCaption("CANALES")
                ForEach([0,1,4,2,3],id:\.self) { i in
                    Button { mode = UInt32(i) } label: {
                        Text(modes[i]).frame(maxWidth:.infinity,minHeight:37)
                    }.buttonStyle(StudioKey(style:mode == UInt32(i) ? .active : .normal))
                        .accessibilityAddTraits(mode == UInt32(i) ? .isSelected : [])
                }
            }.frame(width:164)
            Divider().frame(height:258)
            VStack(spacing:12) {
                if let balance = number(0), let width = number(1) {
                    StudioRoutingDiagram(mode:mode,balance:Int32(balance),width:UInt32(width))
                } else {
                    Text("Revisa los valores").frame(height:102).foregroundStyle(StudioPalette.warning)
                }
                parameter(0)
                parameter(1).disabled(mode != 0 && mode != 4 && number(1) != nil)
                    .help("El ancho se aplica en estéreo y al intercambiar L/R.")
            }
        }
    }
    private func save() {
        let numbers = values.indices.compactMap { number($0) }
        guard numbers.count == values.count else { error = "Revisa los valores marcados."; return }
        var ok = false
        if var draft = parameters {
            draft.band.hz = numbers[0]; draft.band.q = numbers[1]
            draft.band.threshold = numbers[2]; draft.band.range = numbers[3]
            draft.band.attack = numbers[4]; draft.band.release = numbers[5]
            draft.band.enabled = enabled ? 1 : 0
            ok = model.saveDynamic(draft)
        } else if var draft = stereo {
            draft.mode = mode; draft.balance = Int32(numbers[0]); draft.width = UInt32(numbers[1])
            ok = model.saveStereo(draft)
        }
        if ok { dismiss() } else { error = "El ajuste ya no está disponible. Vuelve a abrir el panel." }
    }
    var body: some View {
        VStack(alignment:.leading,spacing:16) {
            if let draft = parameters { dynamics(draft) } else { channels }
            if !error.isEmpty { Text(error).foregroundStyle(StudioPalette.warning) }
            Divider()
            HStack {
                Button(parameters == nil ? "Restablecer" : "Restablecer banda",action:resetDraft)
                Spacer()
                Button("Cancelar") { dismiss() }.keyboardShortcut(.cancelAction)
                Button("Aplicar",action:save).buttonStyle(StudioKey(style:.primary)).keyboardShortcut(.defaultAction)
            }
        }
    }
}

struct HiFiWorkspaceView: View {
    @AppStorage("LJEQ.UniformBandColors.v1") private var uniformBands = true
    @ObservedObject var model: HiFiWorkspaceModel
    let stereoBusy: Bool
    @Environment(\.dismiss) private var dismiss
    private let accent = StudioPalette.accent
    private let names = ["Frontal L","Frontal R","Trasero L","Trasero R","Sub 1","Sub 2","Master"]
    @State private var mapping = false
    @Environment(\.displayScale) private var displayScale
    private let modes = ["2.0","2.1","2.2","4.0","4.1","4.2"]
    private var canEdit: Bool { !model.checking || model.liveEditing }
    private var state: String {
        if model.continuousHiFi { return "Hi-Fi continuo · validación" }
        if model.audibleTrial { return "Prueba audible · perfil fijo" }
        if model.checking { return "Comprobando salidas" }
        return "Editor de perfiles · sin ruta activa"
    }
    private var title: some View {
        HStack(spacing:12) {
            Rectangle().fill(accent).frame(width:4,height:26)
            VStack(alignment:.leading,spacing:4) {
                Text("Hi-Fi multicanal").font(.system(size:21,weight:.semibold))
                Text(state).font(.caption).foregroundStyle(StudioPalette.muted)
            }
            Spacer()
            StudioTabs(options:["Curva","Salidas"],index:Binding(get:{ mapping ? 1 : 0 },set:{ mapping = $0 == 1 }))
                .frame(width:164).accessibilityLabel("Vista de Hi-Fi")
            Button("Recuperar") { model.file(false) }.disabled(model.checking)
            Button("Guardar perfil") { model.file(true) }.buttonStyle(StudioKey(style:.primary)).disabled(model.checking)
            Button("Cerrar") {
                if model.flush() {
                    if !model.continuousHiFi { model.stopCheck() }
                    dismiss()
                }
            }.keyboardShortcut(.cancelAction)
        }.padding(.horizontal,18).frame(height:70).background(StudioPalette.panel)
    }
    private func roleButton(_ i:Int) -> some View {
        let selected = model.role == UInt32(i)
        return Button { model.selectRole(UInt32(i)) } label: {
            Text(names[i]).frame(maxWidth:.infinity,minHeight:35)
        }.buttonStyle(StudioKey(style:selected ? .active : .normal))
            .accessibilityAddTraits(selected ? .isSelected : [])
            .disabled(i < 6 && model.roles & (UInt32(1) << UInt32(i)) == 0)
    }
    private var layout: some View {
        VStack(alignment:.leading,spacing:14) {
            StudioCaption("CONFIGURACIÓN")
            LazyVGrid(columns:Array(repeating:GridItem(.flexible(),spacing:5),count:3),spacing:5) {
                ForEach(0..<6,id:\.self) { i in
                    Button { model.selectMode(UInt32(i)) } label: { Text(modes[i]).frame(maxWidth:.infinity) }
                        .buttonStyle(StudioKey(style:model.mode == UInt32(i) ? .active : .normal))
                        .accessibilityAddTraits(model.mode == UInt32(i) ? .isSelected : [])
                        .disabled(model.checking)
                }
            }
            Divider()
            StudioCaption("SALIDA")
            VStack(spacing:24) {
                HStack(spacing:22) { roleButton(0); roleButton(1) }
                HStack(spacing:22) { roleButton(4); roleButton(5) }
                HStack(spacing:22) { roleButton(2); roleButton(3) }
            }.background {
                Canvas { context,size in
                    var wire = Path()
                    wire.move(to:CGPoint(x:size.width/2,y:17.5))
                    wire.addLine(to:CGPoint(x:size.width/2,y:size.height-17.5))
                    for y in [17.5,size.height/2,size.height-17.5] {
                        wire.move(to:CGPoint(x:0,y:y)); wire.addLine(to:CGPoint(x:size.width,y:y))
                    }
                    context.stroke(wire,with:.color(StudioPalette.outline),lineWidth:1)
                    let hub = CGRect(x:size.width/2-4,y:size.height/2-4,width:8,height:8)
                    context.fill(Path(hub),with:.color(StudioPalette.accent))
                }
            }
            roleButton(6)
            Spacer(minLength:4)
            Button(action:model.reset) { Text("Restablecer canal").frame(maxWidth:.infinity) }.disabled(!canEdit)
        }.padding(16).frame(width:238).background(StudioPalette.rail)
    }
    private func drawResponse(_ context:GraphicsContext,_ size:CGSize) {
        let width = max(1,size.width-56), height = max(1,size.height-34)
        func x(_ hz:Double) -> CGFloat { 32+width*CGFloat(log10(hz/20)/3) }
        func y(_ db:Double) -> CGFloat { 10+height*CGFloat((24-max(-24,min(24,db)))/48) }
        for db in [-24.0,-12,0,12,24] {
            var grid = Path()
            grid.move(to:CGPoint(x:32,y:y(db)))
            grid.addLine(to:CGPoint(x:32+width,y:y(db)))
            context.stroke(grid,with:.color(db == 0 ? StudioPalette.outline : StudioPalette.edge),lineWidth:1)
            context.draw(Text(String(format:"%+.0f",db)).font(.system(size:10)).foregroundColor(StudioPalette.muted),
                         at:CGPoint(x:15,y:y(db)))
        }
        for hz in [20.0,50,100,200,500,1000,2000,5000,10000,20000] {
            var grid = Path()
            grid.move(to:CGPoint(x:x(hz),y:10))
            grid.addLine(to:CGPoint(x:x(hz),y:10+height))
            context.stroke(grid,with:.color(StudioPalette.edge),lineWidth:1)
            context.draw(Text(studioFrequency(hz)).font(.system(size:10)).foregroundColor(StudioPalette.muted),
                         at:CGPoint(x:x(hz),y:height+22))
        }
        guard model.response.count > 1 else { return }
        if model.bands.indices.contains(Int(model.band)) {
            let center = x(model.bands[Int(model.band)].hz)
            context.fill(Path(CGRect(x:center,y:10,width:1,height:height)),with:.color(StudioPalette.amber.opacity(0.8)))
        }
        var curve = Path()
        for (i,db) in model.response.enumerated() {
            let point = CGPoint(x:32+width*CGFloat(i)/CGFloat(model.response.count-1),y:y(db))
            if i == 0 { curve.move(to:point) } else { curve.addLine(to:point) }
        }
        if !model.bypass {
            var area = curve
            area.addLine(to:CGPoint(x:32+width,y:y(0)))
            area.addLine(to:CGPoint(x:32,y:y(0)))
            area.closeSubpath()
            context.fill(area,with:.color(accent.opacity(0.09)))
        }
        context.stroke(curve,with:.color(model.bypass ? StudioPalette.muted : accent),lineWidth:2)
        if model.bands.indices.contains(Int(model.band)), !model.bypass {
            let hz = model.bands[Int(model.band)].hz
            let index = Int((log10(hz/20)/3*Double(model.response.count-1)).rounded())
            if model.response.indices.contains(index) {
                let dot = CGRect(x:x(hz)-5,y:y(model.response[index])-5,width:10,height:10)
                context.fill(Path(ellipseIn:dot),with:.color(StudioPalette.inset))
                context.stroke(Path(ellipseIn:dot),with:.color(StudioPalette.amber),lineWidth:2)
            }
        }
    }
    private var chart: some View {
        GeometryReader { proxy in
            Canvas { context,size in drawResponse(context,size) }
                .background(StudioPalette.inset)
                .contentShape(Rectangle())
                .onTapGesture { point in
                    let fraction = Double((point.x-32)/max(1,proxy.size.width-56))
                    let target = 3*min(1,max(0,fraction))
                    func distance(_ i:Int) -> Double { abs(log10(model.bands[i].hz/20)-target) }
                    if let i = model.bands.indices.min(by:{ distance($0) < distance($1) }) {
                        model.selectBand(UInt32(i))
                    }
                }
                .onChange(of:proxy.size.width*displayScale,initial:true) { _,width in
                    model.setDisplaySamples(Int(ljstudio_curve_samples(Double(width))))
                }
                .onDisappear { model.setDisplaySamples(0) }
                .accessibilityLabel("Respuesta de " + names[Int(model.role)] + " a 48 kHz de referencia")
        }.frame(minHeight:132)
    }
    private func tile(_ i:Int) -> some View {
        let b = model.bands[i], selected = model.band == UInt32(i)
        let base = uniformBands ? StudioPalette.ink : StudioPalette.bandColors[i]
        let color = b.enabled == 0 ? StudioPalette.muted : (selected ? StudioPalette.amber : base)
        return Button { model.selectBand(UInt32(i)) } label: {
            VStack(spacing:4) {
                Text(studioFrequency(b.hz) + (b.hz < 1000 ? " Hz" : ""))
                Text(String(format:"%+.1f dB",b.gain))
                    .foregroundStyle(selected ? color : StudioPalette.muted)
            }.font(.system(size:11,design:.monospaced)).foregroundStyle(color)
                .frame(maxWidth:.infinity,minHeight:46).opacity(b.enabled == 0 ? 0.55 : 1)
                .background(selected ? StudioPalette.selection : StudioPalette.raised)
                .overlay(alignment:.bottom) { if selected { Rectangle().fill(StudioPalette.amber).frame(height:2) } }
                .contentShape(Rectangle())
        }.buttonStyle(.plain).accessibilityAddTraits(selected ? .isSelected : [])
            .accessibilityLabel(Text(String(format:"%.1f Hz, %+.1f dB",b.hz,b.gain)))
    }
    private func adjustment(_ label:String,field:UInt32,value:Double,limits:ClosedRange<Double>,
                            unit:String,token:UInt64) -> some View {
        let binding = Binding<Double>(get:{value},set:{ newValue in
            guard newValue.isFinite, limits.contains(newValue), token == model.epoch,
                  canEdit, newValue != value else { return }
            model.edit(token,field,newValue)
        })
        return VStack(alignment:.leading,spacing:4) {
            HStack(spacing:4) {
                StudioCaption(label)
                Spacer(minLength:2)
                TextField(label,value:binding,format:.number.grouping(.never).precision(.fractionLength(1...2)))
                    .textFieldStyle(.plain).multilineTextAlignment(.trailing)
                    .font(.system(size:13,design:.monospaced)).foregroundStyle(StudioPalette.ink)
                    .frame(width:72).padding(4).background(StudioPalette.inset,in:RoundedRectangle(cornerRadius:4))
                if !unit.isEmpty { Text(unit).font(.caption).foregroundStyle(StudioPalette.muted) }
            }
            StudioFader(value:binding,vertical:false,label:label,tint:accent,limits:limits,
                        step:field == 2 ? 0.01 : 0.1,logarithmic:field == 1,unit:unit,
                        anchor:field == 0 ? 0 : nil)
                .frame(height:23)
        }
    }
    private func bandControls(_ b:LJBand,token:UInt64) -> some View {
        VStack(spacing:12) {
            HStack(spacing:20) {
                adjustment("GANANCIA",field:0,value:b.gain,limits:-24...24,unit:"dB",token:token)
                adjustment("FRECUENCIA",field:1,value:b.hz,limits:20...20000,unit:"Hz",token:token)
                adjustment("Q",field:2,value:b.q,limits:0.25...10,unit:"",token:token)
                    .disabled(b.kind != 1)
            }.disabled(b.enabled == 0)
            HStack(spacing:10) {
                Menu {
                    ForEach(0..<3,id:\.self) { i in
                        Button(StudioMenuLabel.filters[i]) { model.edit(token,3,Double(i)) }
                    }
                } label: {
                    StudioMenuLabel(title:StudioMenuLabel.filters[Int(b.kind)],filter:b.kind)
                }.menuStyle(.borderlessButton).menuIndicator(.hidden).accessibilityLabel("Tipo de filtro")
                Button { model.edit(token,4,b.enabled == 0 ? 1 : 0) } label: {
                    Text(b.enabled == 0 ? "Banda inactiva" : "Banda activa").frame(maxWidth:.infinity)
                }.buttonStyle(StudioKey(style:b.enabled == 0 ? .normal : .active))
                Button { model.edit(token,6,model.bypass ? 0 : 1) } label: {
                    Text(model.bypass ? "Bypass activo" : "Bypass inactivo").frame(maxWidth:.infinity)
                }.buttonStyle(StudioKey(style:model.bypass ? .active : .normal))
            }
            Divider()
            HStack(spacing:16) {
                StudioCaption("PREAMP DE SALIDA")
                StudioGainFader(scope:names[Int(model.role)],value:Binding(get:{model.preamp},set:{ value in
                    guard !model.bypass, model.epoch == token, value != model.preamp else { return }
                    model.edit(token,5,value)
                })).disabled(model.bypass)
            }
        }.disabled(!canEdit).id(token)
    }
    private var curveEditor: some View {
        VStack(alignment:.leading,spacing:12) {
            HStack {
                Text(modes[Int(model.mode)] + "  /  " + names[Int(model.role)] + String(format:"  /  Banda %02d",model.band+1))
                    .foregroundStyle(accent)
                Spacer()
                Text(model.bypass ? "Bypass" : "EQ + preamp · 48 kHz de referencia").foregroundStyle(StudioPalette.muted)
            }.font(.system(size:12,weight:.medium))
            chart
            LazyVGrid(columns:Array(repeating:GridItem(.flexible(),spacing:4),count:8),spacing:4) {
                ForEach(model.bands.indices,id:\.self) { i in tile(i) }
            }
            if model.bands.indices.contains(Int(model.band)) {
                bandControls(model.bands[Int(model.band)],token:model.epoch)
            }
        }.padding(16)
    }
    private var outputs: some View {
        ScrollView {
            VStack(alignment:.leading,spacing:16) {
                StudioCaption("ASIGNACIÓN DE SALIDAS")
                if stereoBusy { Text("Detén la ruta estéreo para probar las salidas.").foregroundStyle(StudioPalette.amber) }
                VStack(alignment:.leading,spacing:11) {
                    Text("Asigna un canal y confirma qué altavoz escuchas al probarlo.").font(.caption).foregroundStyle(.secondary)
                    ForEach(0..<6,id:\.self) { role in
                        if model.channelMap[role] != 255 {
                            HStack {
                                Text(names[role]).frame(width:100,alignment:.leading)
                                Picker(names[role],selection:Binding(get:{model.channelMap[role]},set:{model.assignChannel(role,$0)})) {
                                    ForEach(0..<model.outputCount,id:\.self) { slot in
                                        Text("Canal \(slot+1)").tag(UInt32(slot))
                                    }
                                }.labelsHidden().frame(width:110).disabled(model.checking)
                                Button("Probar") { model.playChannel(role) }.disabled(model.checking || stereoBusy)
                                if model.pendingListeningRole == role {
                                    Button("Sí") { model.confirmListening(role,true) }
                                    Button("No") { model.confirmListening(role,false) }
                                } else if model.confirmedRoles.contains(role) {
                                    Label("Confirmado",systemImage:"checkmark.circle").font(.caption).foregroundStyle(accent)
                                }
                                let slot = Int(model.channelMap[role])
                                if model.checkPeaks.indices.contains(slot) {
                                    ProgressView(value:Double(min(1,max(0,model.checkPeaks[slot])))).tint(accent)
                                    Text("DSP").font(.caption2).foregroundStyle(.secondary)
                                }
                            }
                        }
                    }
                }.padding(.top,8)
                Divider()
                HStack {
                    Button("Comprobar salida",action:model.startCheck).disabled(model.checking || stereoBusy)
                    Button("Probar Hi-Fi audible") { model.startAudibleTrial() }.disabled(!model.canPlayAudible || stereoBusy)
                    Button("Activar Hi-Fi continuo") { model.startAudibleTrial(continuous:true) }
                        .buttonStyle(StudioKey(style:.active)).disabled(!model.canPlayAudible || stereoBusy)
                }
            }.frame(maxWidth:.infinity,alignment:.leading).padding(20)
        }
    }
    var body: some View {
        VStack(spacing:1) {
            title
            HStack(spacing:1) {
                layout
                Group {
                    if mapping { outputs } else { curveEditor }
                }.frame(maxWidth:.infinity,maxHeight:.infinity).background(StudioPalette.canvas)
            }
            HStack(spacing:12) {
                VStack(alignment:.leading,spacing:3) {
                    Text(model.checkStatus).help(model.checkStatus)
                    Text(model.status).foregroundStyle(StudioPalette.muted).help(model.status)
                }.font(.caption).lineLimit(2)
                Spacer(minLength:0)
                if model.checking {
                    Button("Detener",action:model.stopCheck).buttonStyle(StudioKey(style:.stop))
                } else if !mapping {
                    Button("Configurar salidas") { mapping = true }
                }
            }.padding(.horizontal,18).frame(height:64).background(StudioPalette.panel)
        }.frame(width:982,height:655).background(StudioPalette.edge)
            .buttonStyle(StudioKey()).foregroundStyle(StudioPalette.ink).preferredColorScheme(.dark).tint(accent)
            .onAppear { model.restore() }
            .onDisappear { if !model.continuousHiFi { model.stopCheck() }; model.flush() }
            .interactiveDismissDisabled(true)
    }
}
