import XCTest
@testable import LJEQStudio

final class BandAvailabilityTests: XCTestCase {
    func testActiveBandsFollowTheTrackFormat() {
        for (rate, expected) in [(8000, 11), (22050, 13), (32000, 15), (44100, 16), (192000, 16)] {
            let active = EQSettings.frequencies.indices.filter { EQSettings.supports($0, at: Double(rate)) }
            XCTAssertEqual(active, Array(0..<expected))
        }
        XCTAssertFalse(EQSettings.supports(15, at: .nan))
        XCTAssertFalse(EQSettings.supports(16, at: nil))
        XCTAssertTrue(EQSettings.supports(15, at: nil))
    }

    func testHeadroomFollowsAvailableBoostsWithoutChangingTheProfile() {
        var settings = EQSettings()
        settings.gains[8] = 6.5
        settings.gains[15] = 24
        XCTAssertEqual(settings.effectivePreamp(at: 22050), -9.5)
        XCTAssertEqual(settings.effectivePreamp(at: 48000), -33.5)
        XCTAssertEqual(settings.effectivePreamp(at: nil), -33.5)
        settings.autoHeadroom = false
        XCTAssertEqual(settings.effectivePreamp(at: 22050), -6)
        settings.bypass = true
        XCTAssertEqual(settings.effectivePreamp(at: 22050), 0)
        XCTAssertEqual(settings.gains[15], 24)
    }
}
