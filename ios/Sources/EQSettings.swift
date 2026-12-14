import Foundation

struct EQSettings: Codable, Equatable {
    static let frequencies: [Float] = [25, 40, 63, 100, 160, 250, 400, 630, 1000, 1600, 2500, 4000, 6300, 10000, 12500, 16000]
    var gains = Array(repeating: Float(0), count: 16)
    var preamp: Float = -6
    var autoHeadroom = true
    var bypass = false
    // Opcional para decodificar perfiles v1 sin balance guardado.
    var stereoBalance: Float? = nil
    var balance: Float { stereoBalance ?? 0 }

    // Sin pista se puede editar todo el perfil. El límite lo fija el formato
    // de la fuente que recibe AVAudioUnitEQ, antes del mezclador de salida.
    static func supports(_ index: Int, at sampleRate: Double?) -> Bool {
        guard frequencies.indices.contains(index) else { return false }
        guard let sampleRate else { return true }
        return sampleRate.isFinite && Double(frequencies[index]) < sampleRate * 0.45
    }

    // Estimación conservadora de las bandas disponibles. No es un limitador.
    func effectivePreamp(at sampleRate: Double?) -> Float {
        guard !bypass else { return 0 }
        guard autoHeadroom else { return preamp }
        var totalBoost: Float = 0
        for i in gains.indices where Self.supports(i, at: sampleRate) {
            totalBoost += max(0, gains[i])
        }
        return max(-96, min(preamp, -totalBoost - 3))
    }
    var isValid: Bool {
        gains.count == Self.frequencies.count &&
        gains.allSatisfy { $0.isFinite && (-24...24).contains($0) } &&
        preamp.isFinite && (-24...0).contains(preamp) &&
        balance.isFinite && (-1...1).contains(balance)
    }
    // Mostrar el perfil real; una edición manual no conserva una etiqueta incorrecta.
    var activePresetName: String {
        Self.presets.first(where: { $0.1 == gains })?.0 ?? "Personalizado"
    }
    static let presets: [(String, [Float])] = [
        ("Plano", Array(repeating: 0, count: 16)),
        ("Rock", [2,3,3,2,0,-1,-2,-1,0,1,2,3,3,2,1,0]),
        ("Metal", [1,2,3,2,0,-2,-2,-1,0,1,3,4,3,2,1,0]),
        ("Jazz", [0,1,2,1,0,0,1,2,2,1,0,1,2,2,1,0]),
        ("Blues", [0,1,1,2,2,1,0,1,2,2,1,0,0,1,0,0]),
        ("Hip-hop", [4,4,3,2,0,-1,-1,0,0,1,1,2,2,1,0,0]),
        ("Reggaetón", [4,4,3,2,1,0,-1,-1,0,1,2,2,1,1,0,0])
    ]
    static func load(defaults: UserDefaults = .standard) -> Self {
        guard let data = defaults.data(forKey: "studio.eq.v1"),
              let value = try? JSONDecoder().decode(Self.self, from: data),
              value.isValid else { return Self() }
        return value
    }
    func save(defaults: UserDefaults = .standard) {
        guard isValid, let data = try? JSONEncoder().encode(self) else { return }
        defaults.set(data, forKey: "studio.eq.v1")
    }
}
