import Foundation

enum PlaybackPosition {
    // Solo usa posiciones observadas; no estima avance durante una interrupción.
    static func startFrame(seconds: Double, rate: Double, length: Int64) -> Int64 {
        guard seconds.isFinite, rate.isFinite, rate > 0, length > 0 else { return 0 }
        let frames = max(0, seconds) * rate
        guard frames.isFinite, frames < Double(length) else { return 0 }
        return min(length - 1, Int64(frames.rounded(.down)))
    }
    // La búsqueda explícita al final no debe saltar inesperadamente al comienzo.
    static func seekFrame(seconds: Double, rate: Double, length: Int64) -> Int64 {
        guard seconds.isFinite, rate.isFinite, rate > 0, length > 0 else { return 0 }
        let frames = max(0, seconds) * rate
        if !frames.isFinite || frames >= Double(length - 1) { return length - 1 }
        return Int64(frames.rounded(.down))
    }
    static func elapsed(start: Int64, renderedSeconds: Double, rate: Double, length: Int64) -> Double {
        guard rate.isFinite, rate > 0, length > 0, renderedSeconds.isFinite else { return 0 }
        return min(Double(length) / rate, max(0, Double(start) / rate + max(0, renderedSeconds)))
    }
}
