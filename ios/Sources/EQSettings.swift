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

    // Estimación conservadora; no sustituye un limitador true peak.
    var effectivePreamp: Float {
        guard !bypass else { return 0 }
        let totalBoost = gains.reduce(Float(0)) { $0 + max(0, $1) }
        return autoHeadroom ? max(-96, min(preamp, -totalBoost - 3)) : preamp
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
