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
        XCTAssertEqual(reading.peakL, 0, accuracy: 0.01)
        XCTAssertEqual(reading.rmsL, -6.02, accuracy: 0.05)
        XCTAssertEqual(reading.peakR, -90, accuracy: 0.01)
        XCTAssertTrue(reading.clipped)
        XCTAssertNil(mailbox.consume())
    }
}
