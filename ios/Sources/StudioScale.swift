import Foundation

// The editor plots gain targets, not an invented AVAudioUnitEQ transfer function.
enum StudioScale {
    static let count = EQSettings.frequencies.count

    static func bankSize(width: Double) -> Int {
        if width >= Double(count * 44) { return count }
        return width >= 352 ? 8 : 4
    }

    static func bank(for selected: Int, width: Double) -> Range<Int> {
        let size = bankSize(width: width)
        let start = min(count - 1, max(0, selected)) / size * size
        return start..<min(start + size, count)
    }

    static func lastIndex(rate: Double?) -> Int? {
        EQSettings.frequencies.indices.last { EQSettings.supports($0, at: rate) }
    }

    static func fraction(_ index: Int) -> Double {
        let hz = Double(EQSettings.frequencies[index])
        return log(hz / 25) / log(16000.0 / 25)
    }

    static func nearest(_ x: Double, rate: Double?) -> Int? {
        guard x.isFinite, let last = lastIndex(rate: rate),
              x <= fraction(last) + 0.025 else { return nil }
        return (0...last).min { abs(fraction($0) - x) < abs(fraction($1) - x) }
    }

    static func gain(start: Float, upward: Double, height: Double, span: Float) -> Float {
        guard upward.isFinite, height.isFinite, height > 0, start.isFinite else { return start }
        let v = Double(start) + upward / height * Double(span) * 2
        return Float(min(24, max(-24, (v * 2).rounded() / 2)))
    }

    static func plotSpan(minimum: Int, gains: [Float], rate: Double?) -> Float {
        let needsFullScale = gains.indices.contains { index in
            EQSettings.supports(index, at: rate) && abs(gains[index]) > 12
        }
        return minimum == 24 || needsFullScale ? 24 : 12
    }

    static func frequency(_ i: Int, short: Bool = false) -> String {
        let hz = EQSettings.frequencies[i]
        if hz < 1000 { return "\(Int(hz))" + (short ? "" : " Hz") }
        return String(format: "%g", Double(hz) / 1000) + (short ? "k" : " kHz")
    }

    static func db(_ gain: Float) -> String {
        String(format: gain == 0 ? "%.1f" : "%+.1f", Double(gain))
    }

    static func level(_ value: Float, valid: Bool) -> String {
        guard valid && value.isFinite else { return "—" }
        return value <= -90 ? "≤−90" : String(format: "%.1f", Double(value))
    }
}

// A and B contain only gain values. Neither can change the bypass, balance,
// requested preamp, automatic margin policy, file or playback position.
struct BandReference {
    private(set) var gains: [Float]?

    mutating func capture(_ settings: EQSettings) {
        if settings.isValid { gains = settings.gains }
    }

    mutating func swap(with settings: EQSettings) -> [Float]? {
        guard settings.isValid, let stored = gains else { return nil }
        gains = settings.gains
        return stored
    }
}
