import XCTest
import AVFoundation
@testable import LJEQStudio

final class PCMRenderTests: XCTestCase {
    // Render PCM offline mediante la misma clase de Audio Unit de Studio.
    @MainActor private func render(frequency: Float, initial: EQSettings,
                                   updated: EQSettings? = nil,
                                   rightSilent: Bool = false, liveBand: Int? = nil,
                                   rate: Double = 48000) throws -> [(Double, Double)] {
        let format = try XCTUnwrap(AVAudioFormat(standardFormatWithSampleRate: rate, channels: 2))
        let block: AVAudioFrameCount = 1024
        let blocks = 128
        let source = try XCTUnwrap(AVAudioPCMBuffer(pcmFormat: format, frameCapacity: block * AVAudioFrameCount(blocks)))
        source.frameLength = source.frameCapacity
        let input = try XCTUnwrap(source.floatChannelData)
        for n in 0..<Int(source.frameLength) {
            let sample = Float(0.1 * sin(2 * Double.pi * Double(frequency) * Double(n) / rate))
            input[0][n] = sample
            input[1][n] = rightSilent ? 0 : sample
        }
        let engine = AVAudioEngine()
        let player = AVAudioPlayerNode()
        let eq = AVAudioUnitEQ(numberOfBands: 16)
        engine.attach(player)
        engine.attach(eq)
        engine.connect(player, to: eq, format: format)
        engine.connect(eq, to: engine.mainMixerNode, format: format)
        StudioAudio.configure(eq, settings: initial, sampleRate: rate)
        try engine.enableManualRenderingMode(.offline, format: format, maximumFrameCount: block)
        let output = try XCTUnwrap(AVAudioPCMBuffer(pcmFormat: engine.manualRenderingFormat, frameCapacity: block))
        engine.prepare()
        try engine.start()
        defer { player.stop(); engine.stop(); engine.disableManualRenderingMode() }
        player.scheduleBuffer(source, at: nil, options: [])
        player.play()
        var sums = [(Double, Double)]()
        var count = 0
        var attempts = 0
        while count < blocks {
            attempts += 1
            guard attempts <= blocks + 32 else { throw RenderError.stalled }
            if count == 64, let updated {
                if let liveBand {
                    StudioAudio.updateBand(eq, settings: updated, index: liveBand, sampleRate: rate)
                } else {
                    StudioAudio.configure(eq, settings: updated, sampleRate: rate)
                }
            }
            switch try engine.renderOffline(block, to: output) {
            case .success:
                guard output.frameLength == block else { throw RenderError.stalled }
                let channels = try XCTUnwrap(output.floatChannelData)
                var left = 0.0, right = 0.0
                for n in 0..<Int(output.frameLength) {
                    let l = Double(channels[0][n]), r = Double(channels[1][n])
                    guard l.isFinite, r.isFinite else { throw RenderError.nonFinite }
                    left += l*l; right += r*r
                }
                sums.append((left / Double(block), right / Double(block)))
                count += 1
            case .cannotDoInCurrentContext: continue
            case .insufficientDataFromInputNode, .error: throw RenderError.stalled
            @unknown default: throw RenderError.stalled
            }
        }
        return sums
    }
    private func rms(_ values: [(Double, Double)], range: Range<Int>, right: Bool = false) -> Double {
        sqrt(values[range].reduce(0.0) { $0 + (right ? $1.1 : $1.0) } / Double(range.count))
    }
    @MainActor func testAllSixteenBandsChangePCM() throws {
        for (index, hz) in EQSettings.frequencies.enumerated() {
            var flat = EQSettings()
            flat.autoHeadroom = false
            flat.preamp = 0
            var cut = flat
            cut.gains[index] = -12
            let values = try render(frequency: hz, initial: flat, updated: cut, liveBand: index)
            let before = rms(values, range: 32..<60)
            let after = rms(values, range: 100..<124)
            XCTAssertGreaterThan(before, 0.05, "Sin señal de referencia")
            XCTAssertEqual(20 * log10(max(after, 1e-12) / max(before, 1e-12)), -12, accuracy: 2, "Banda \(hz) Hz")
        }
    }
    @MainActor func testBypassRestoresPCM() throws {
        var cut = EQSettings()
        cut.autoHeadroom = false
        cut.preamp = 0
        cut.gains[8] = -12
        var bypass = cut
        bypass.bypass = true
        let values = try render(frequency: 1000, initial: cut, updated: bypass)
        let before = rms(values, range: 32..<60)
        let after = rms(values, range: 100..<124)
        XCTAssertGreaterThan(before, 0.01)
        XCTAssertEqual(after, 0.1 / sqrt(2), accuracy: 0.005)
        XCTAssertEqual(20 * log10(after / max(before, 1e-12)), 12, accuracy: 2)
    }
    @MainActor func testStereoDoesNotLeakIntoSilentChannel() throws {
        var flat = EQSettings()
        flat.autoHeadroom = false
        flat.preamp = 0
        flat.gains[8] = 6
        let values = try render(frequency: 1000, initial: flat, rightSilent: true)
        XCTAssertGreaterThan(rms(values, range: 100..<124), 0.08)
        XCTAssertLessThan(rms(values, range: 100..<124, right: true), 0.00001)
    }
    @MainActor func testUnavailableBoostLeavesPCMUnchanged() throws {
        let flat = EQSettings()
        var edited = flat
        edited.gains[15] = 24
        let values = try render(frequency: 1000, initial: flat, updated: edited, liveBand: 15, rate: 22050)
        let before = rms(values, range: 32..<60)
        let after = rms(values, range: 100..<124)
        XCTAssertGreaterThan(before, 0.02)
        XCTAssertEqual(after, before, accuracy: 0.0001)
    }
    @MainActor func testHighBandsDisabledAtLowSampleRate() {
        let eq = AVAudioUnitEQ(numberOfBands: 16)
        StudioAudio.configure(eq, settings: EQSettings(), sampleRate: 22050)
        XCTAssertTrue(eq.bands[15].bypass)
        XCTAssertFalse(eq.bands[8].bypass)
    }
    enum RenderError: Error { case stalled, nonFinite }
}
