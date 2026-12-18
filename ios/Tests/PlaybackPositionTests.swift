import XCTest
@testable import LJEQStudio

final class PlaybackPositionTests: XCTestCase {
    func testResumeFrameAndSegmentOffset() {
        XCTAssertEqual(PlaybackPosition.startFrame(seconds: 12.5, rate: 48000, length: 960000), 600000)
        XCTAssertEqual(PlaybackPosition.elapsed(start: 600000, renderedSeconds: 1.25, rate: 48000, length: 960000), 13.75, accuracy: 0.001)
    }
    func testInvalidOrCompletedPositionStartsAtZero() {
        XCTAssertEqual(PlaybackPosition.startFrame(seconds: .nan, rate: 48000, length: 48000), 0)
        XCTAssertEqual(PlaybackPosition.startFrame(seconds: 1, rate: 48000, length: 48000), 0)
        XCTAssertEqual(PlaybackPosition.startFrame(seconds: -1, rate: 48000, length: 48000), 0)
    }
    func testElapsedClampedToDuration() {
        XCTAssertEqual(PlaybackPosition.elapsed(start: 24000, renderedSeconds: 10, rate: 48000, length: 48000), 1)
    }
}
