import XCTest
@testable import LJEQStudio

final class PlaybackSeekTests: XCTestCase {
    func testExplicitSeekDoesNotWrapAtEnd() {
        XCTAssertEqual(PlaybackPosition.seekFrame(seconds: 1, rate: 48000, length: 48000), 47999)
        XCTAssertEqual(PlaybackPosition.seekFrame(seconds: 10, rate: 48000, length: 48000), 47999)
    }
    func testSeekRejectsInvalidAndClampsNegative() {
        XCTAssertEqual(PlaybackPosition.seekFrame(seconds: .nan, rate: 48000, length: 48000), 0)
        XCTAssertEqual(PlaybackPosition.seekFrame(seconds: -2, rate: 48000, length: 48000), 0)
        XCTAssertEqual(PlaybackPosition.seekFrame(seconds: 1, rate: 0, length: 48000), 0)
        XCTAssertEqual(PlaybackPosition.seekFrame(seconds: 1, rate: 48000, length: 0), 0)
    }
    func testSeekUsesFramePrecision() {
        XCTAssertEqual(PlaybackPosition.seekFrame(seconds: 0.5, rate: 44100, length: 44100), 22050)
        XCTAssertEqual(PlaybackPosition.seekFrame(seconds: 0.5, rate: 192000, length: 1), 0)
    }
}
