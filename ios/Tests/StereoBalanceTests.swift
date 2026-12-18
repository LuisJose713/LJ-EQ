import XCTest
import AVFoundation
@testable import LJEQStudio

final class StereoBalanceTests: XCTestCase {
    func testLegacyProfileDecodesCentered() throws {
        let json = """
        {"gains":[0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0],"preamp":-6,"autoHeadroom":true,"bypass":false}
        """
        let value = try JSONDecoder().decode(EQSettings.self, from: Data(json.utf8))
        XCTAssertEqual(value.balance, 0)
        XCTAssertTrue(value.isValid)
    }
    func testBalanceRoundTripAndValidation() throws {
        var value = EQSettings()
        value.stereoBalance = -0.65
        let result = try JSONDecoder().decode(EQSettings.self, from: JSONEncoder().encode(value))
        XCTAssertEqual(result.balance, -0.65)
        value.stereoBalance = 2
        XCTAssertFalse(value.isValid)
        value.stereoBalance = .nan
        XCTAssertFalse(value.isValid)
    }
    @MainActor func testMixerBalanceAffectsRenderedPCM() throws {
        // Verifica el mezclador de salida por separado; no equivale a una prueba del DAC.
        let format = try XCTUnwrap(AVAudioFormat(standardFormatWithSampleRate: 48000, channels: 2))
        let engine = AVAudioEngine()
        let player = AVAudioPlayerNode()
        let mixer = AVAudioMixerNode()
        engine.attach(player)
        engine.attach(mixer)
        engine.connect(player, to: mixer, format: format)
        engine.connect(mixer, to: engine.mainMixerNode, format: format)
        try engine.enableManualRenderingMode(.offline, format: format, maximumFrameCount: 1024)
        let input = try XCTUnwrap(AVAudioPCMBuffer(pcmFormat: format, frameCapacity: 32768))
        input.frameLength = 32768
        let channels = try XCTUnwrap(input.floatChannelData)
        for n in 0..<Int(input.frameLength) {
            let sample = Float(0.1 * sin(2 * Double.pi * 1000 * Double(n) / 48000))
            channels[0][n] = sample
            channels[1][n] = sample
        }
        let output = try XCTUnwrap(AVAudioPCMBuffer(pcmFormat: engine.manualRenderingFormat, frameCapacity: 1024))
        try engine.start()
        defer { player.stop(); engine.stop(); engine.disableManualRenderingMode() }
        player.scheduleBuffer(input, at: nil)
        player.play()
        func measure(_ pan: Float) throws -> (Double, Double) {
            mixer.pan = pan
            var l = 0.0, r = 0.0
            for block in 0..<8 {
                guard try engine.renderOffline(1024, to: output) == .success else {
                    throw NSError(domain: "StereoBalanceTests", code: 1)
                }
                guard block >= 4 else { continue }
                let data = try XCTUnwrap(output.floatChannelData)
                for n in 0..<Int(output.frameLength) {
                    let left = Double(data[0][n]), right = Double(data[1][n])
                    l += left * left; r += right * right
                }
            }
            return (l, r)
        }
        let center = try measure(0)
        let left = try measure(-1)
        let right = try measure(1)
        XCTAssertGreaterThan(center.0, 0.1)
        XCTAssertEqual(center.0, center.1, accuracy: center.0 * 0.05)
        XCTAssertGreaterThan(left.0, left.1 * 4)
        XCTAssertGreaterThan(right.1, right.0 * 4)
    }
}
