import AVFoundation
import Foundation

struct SignalReading: Equatable {
    var peakL: Float = -90
    var peakR: Float = -90
    var rmsL: Float = -90
    var rmsR: Float = -90
    var clipped = false
    var hasSamples = false
    var bands = Array(repeating: Float(-90), count: EQSettings.frequencies.count)

    static func decibels(_ value: Double) -> Float {
        Float(max(-90, 20 * log10(max(value, 0.0000316227766))))
    }

    // Estimación de amplitud por frecuencia con ventana Hann.
    // No representa un analizador FFT calibrado ni una medición true peak.
    static func spectrum(_ samples: [Float], rate: Double) -> [Float] {
        guard samples.count >= 64, rate.isFinite, rate > 0 else {
            return Array(repeating: -90, count: EQSettings.frequencies.count)
        }
        let n = samples.count
        var windowSum = 0.0
        let windowed = samples.enumerated().map { i, sample -> Double in
            let w = 0.5 - 0.5 * cos(2 * Double.pi * Double(i) / Double(n - 1))
            windowSum += w
            return Double(sample.isFinite ? sample : 0) * w
        }
        return EQSettings.frequencies.indices.map { index in
            guard EQSettings.supports(index, at: rate) else { return -90 }
            let frequency = EQSettings.frequencies[index]
            let coefficient = 2 * cos(2 * Double.pi * Double(frequency) / rate)
            var a = 0.0, b = 0.0
            for sample in windowed {
                let next = sample + coefficient * a - b
                b = a; a = next
            }
            let power = max(0, a*a + b*b - coefficient*a*b)
            return decibels(2 * sqrt(power) / windowSum)
        }
    }
}

// Buzón de tamaño fijo. El productor nunca espera por el consumidor.
// No se retienen buffers prestados por AVAudioEngine ni se despachan tareas por callback.
final class SignalMailbox: @unchecked Sendable {
    private let lock = NSLock()
    private var samples = [Float](repeating: 0, count: 4096)
    private var written = 0
    private var cursor = 0
    private var rate = 0.0
    private var peakL = 0.0, peakR = 0.0
    private var sumL = 0.0, sumR = 0.0
    private var frames = 0
    private var clipped = false

    func ingest(_ buffer: AVAudioPCMBuffer) {
        let count = Int(buffer.frameLength)
        let channels = Int(buffer.format.channelCount)
        let sampleRate = buffer.format.sampleRate
        guard count > 0, (1...2).contains(channels),
              sampleRate.isFinite, sampleRate > 0,
              !buffer.format.isInterleaved,
              let data = buffer.floatChannelData,
              lock.try() else { return }
        defer { lock.unlock() }
        if rate != sampleRate {
            rate = sampleRate
            written = 0; cursor = 0
            frames = 0; sumL = 0; sumR = 0
            peakL = 0; peakR = 0; clipped = false
        }
        // Acotar el trabajo y la acumulación incluso si se suspende la UI.
        if frames > 192000 {
            frames = 0; sumL = 0; sumR = 0
            peakL = 0; peakR = 0; clipped = false
        }
        let right = channels == 2 ? data[1] : data[0]
        let limit = min(count, samples.count)
        for i in (count - limit)..<count {
            let l = data[0][i], r = right[i]
            let safeL = l.isFinite ? l : 0
            let safeR = r.isFinite ? r : 0
            let dl = Double(safeL), dr = Double(safeR)
            peakL = max(peakL, abs(dl)); peakR = max(peakR, abs(dr))
            sumL += dl*dl; sumR += dr*dr
            clipped = clipped || !l.isFinite || !r.isFinite || abs(dl) >= 1 || abs(dr) >= 1
            samples[cursor] = safeL
            cursor = (cursor + 1) % samples.count
            written = min(samples.count, written + 1)
            frames += 1
        }
    }

    func consume() -> SignalReading? {
        lock.lock()
        guard frames > 0 else { lock.unlock(); return nil }
        var copy = [Float](repeating: 0, count: written)
        let start = (cursor - written + samples.count) % samples.count
        for i in 0..<written { copy[i] = samples[(start + i) % samples.count] }
        var reading = SignalReading(peakL: SignalReading.decibels(peakL),
                                    peakR: SignalReading.decibels(peakR),
                                    rmsL: SignalReading.decibels(sqrt(sumL / Double(frames))),
                                    rmsR: SignalReading.decibels(sqrt(sumR / Double(frames))),
                                    clipped: clipped, hasSamples: true)
        let sampleRate = rate
        frames = 0; sumL = 0; sumR = 0
        peakL = 0; peakR = 0; clipped = false
        lock.unlock()
        reading.bands = SignalReading.spectrum(copy, rate: sampleRate)
        return reading
    }
}
