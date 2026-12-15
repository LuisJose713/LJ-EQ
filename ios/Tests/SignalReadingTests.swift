import XCTest
import AVFoundation
@testable import LJEQStudio

final class SignalReadingTests: XCTestCase {
    func testSpectrumFindsOneKilohertz() {
        let tone = (0..<4096).map { Float(0.5 * sin(2 * Double.pi * 1000 * Double($0) / 48000)) }
        let values = SignalReading.spectrum(tone, rate: 48000)
        XCTAssertEqual(values.count, 16)
        XCTAssertEqual(values[8], -6.02, accuracy: 0.2)
        XCTAssertEqual(values.indices.max(by: { values[$0] < values[$1] }), 8)
    }
    func testSilenceAndLowRate() {
        let values = SignalReading.spectrum(Array(repeating: 0, count: 4096), rate: 22050)
        XCTAssertTrue(values.allSatisfy { abs($0 + 90) < 0.01 })
        XCTAssertEqual(values[15], -90)
    }
    func testMailboxMeasuresStereoAndClearsInterval() throws {
        let format = try XCTUnwrap(AVAudioFormat(standardFormatWithSampleRate: 48000, channels: 2))
        let buffer = try XCTUnwrap(AVAudioPCMBuffer(pcmFormat: format, frameCapacity: 1024))
        buffer.frameLength = 1024
        let data = try XCTUnwrap(buffer.floatChannelData)
        for i in 0..<1024 { data[0][i] = 0.5; data[1][i] = 0 }
        data[0][0] = 1
        let mailbox = SignalMailbox()
        mailbox.ingest(buffer)
        let reading = try XCTUnwrap(mailbox.consume())
        XCTAssertTrue(reading.hasSamples)
        XCTAssertFalse(SignalReading().hasSamples)
        XCTAssertEqual(reading.peakL, 0, accuracy: 0.01)
        XCTAssertEqual(reading.rmsL, -6.02, accuracy: 0.05)
        XCTAssertEqual(reading.peakR, -90, accuracy: 0.01)
        XCTAssertTrue(reading.clipped)
        XCTAssertNil(mailbox.consume())
    }
    // A known window at the meter input. This exercises the visual reading,
    // independently of playback, the hardware route and the filter coefficients.
    func testConsoleMeterWindow() throws {
        let format = try XCTUnwrap(AVAudioFormat(standardFormatWithSampleRate: 48000, channels: 2))
        let buffer = try XCTUnwrap(AVAudioPCMBuffer(pcmFormat: format, frameCapacity: 4096))
        buffer.frameLength = 4096
        let data = try XCTUnwrap(buffer.floatChannelData)
        let levels: [Double] = [-46,-38,-27,-29,-35,-51,-56,-45,-36,-51,-44,-55,-42,-54,-67,-73]
        for i in 0..<4096 {
            var sample = 0.0
            for j in levels.indices {
                let hz = Double(EQSettings.frequencies[j])
                let phase = 2 * Double.pi * Double(i) * hz / 48000 + 0.7 * Double(j)
                sample += pow(10.0, levels[j] / 20) * sin(phase)
            }
            data[0][i] = Float(sample)
            data[1][i] = data[0][i] * 0.78
        }
        let mailbox = SignalMailbox()
        mailbox.ingest(buffer)
        let frame = try XCTUnwrap(mailbox.consume())
        XCTAssertTrue(frame.hasSamples)
        XCTAssertFalse(frame.clipped)
        XCTAssertEqual(frame.peakL, -17.59, accuracy: 0.02)
        XCTAssertEqual(frame.peakR, -19.75, accuracy: 0.02)
        XCTAssertEqual(frame.rmsL, -26.86, accuracy: 0.02)
        XCTAssertEqual(frame.rmsR, -29.02, accuracy: 0.02)
        XCTAssertEqual(frame.bands[3], -29.0, accuracy: 0.1)
    }
}
