import XCTest
@testable import LJEQStudio

final class StudioScaleTests: XCTestCase {
    func testVisibleBankTracksSelectionAndKeepsTouchTargets() {
        for width in [320.0, 351, 352, 375, 390, 402, 430, 703, 704, 820, 1024] {
            var covered = Set<Int>()
            for i in 0..<16 {
                let bank = StudioScale.bank(for: i, width: width)
                XCTAssertTrue(bank.contains(i))
                XCTAssertGreaterThanOrEqual(width / Double(bank.count), 44)
                XCTAssertEqual(bank.count, width >= 704 ? 16 : (width >= 352 ? 8 : 4))
                covered.formUnion(bank)
            }
            XCTAssertEqual(covered, Set(0..<16))
        }
        XCTAssertEqual(StudioScale.bank(for: 11, width: 402), 8..<16)
    }

    func testLogFrequencyPositionsRoundTripAndExcludeUnavailableBands() {
        XCTAssertEqual(StudioScale.fraction(0), 0)
        XCTAssertEqual(StudioScale.fraction(15), 1)
        for rate in [nil, 8000, 22050, 32000, 44100, 96000, 192000] as [Double?] {
            for i in 0..<16 {
                let hit = StudioScale.nearest(StudioScale.fraction(i), rate: rate)
                XCTAssertEqual(hit, EQSettings.supports(i, at: rate) ? i : nil)
            }
        }
        XCTAssertNil(StudioScale.nearest(.nan, rate: nil))
        XCTAssertNil(StudioScale.nearest(0, rate: .nan))
        XCTAssertEqual(StudioScale.lastIndex(rate: 22050), 12)
    }

    func testGainDragAndHalfDecibelIncrements() {
        XCTAssertEqual(StudioScale.gain(start: 4, upward: 0, height: 150, span: 24), 4)
        XCTAssertEqual(StudioScale.gain(start: 4, upward: 1, height: 96, span: 24), 4.5)
        XCTAssertEqual(StudioScale.gain(start: 4, upward: -1, height: 96, span: 24), 3.5)
        XCTAssertEqual(StudioScale.gain(start: 4, upward: 25, height: 100, span: 12), 10)
        XCTAssertEqual(StudioScale.gain(start: 0, upward: -999, height: 96, span: 24), -24)
        XCTAssertEqual(StudioScale.gain(start: 0, upward: 999, height: 96, span: 24), 24)
        XCTAssertEqual(StudioScale.gain(start: 7.5, upward: .infinity, height: 0, span: 24), 7.5)
    }

    func testPlotScaleIgnoresInactiveBoosts() {
        var s = EQSettings()
        s.gains[15] = -21
        XCTAssertEqual(StudioScale.plotSpan(minimum: 12, gains: s.gains, rate: nil), 24)
        XCTAssertEqual(StudioScale.plotSpan(minimum: 12, gains: s.gains, rate: 22050), 12)
        XCTAssertEqual(StudioScale.plotSpan(minimum: 24, gains: s.gains, rate: 22050), 24)
        XCTAssertEqual(StudioScale.level(-90, valid: false), "—")
        XCTAssertEqual(StudioScale.level(-90, valid: true), "≤−90")
        XCTAssertEqual(StudioScale.level(.nan, valid: true), "—")
    }

    func testSwappingOnlyExchangesGainsAndRejectsInvalidProfiles() {
        var ref = BandReference()
        var a = EQSettings()
        XCTAssertNil(ref.swap(with: a))
        a.gains[0] = 2.5
        ref.capture(a)
        var b = EQSettings()
        b.preamp = -12
        b.stereoBalance = 0.5
        b.bypass = true
        b.autoHeadroom = false
        b.gains[7] = -6
        let original = b
        guard let stored = ref.swap(with: b) else { return XCTFail("Falta A") }
        b.gains = stored
        XCTAssertEqual(b.gains, a.gains)
        XCTAssertEqual(b.preamp, -12)
        XCTAssertEqual(b.balance, 0.5)
        XCTAssertTrue(b.bypass)
        XCTAssertFalse(b.autoHeadroom)
        XCTAssertEqual(ref.swap(with: b), original.gains)
        b.gains.removeLast()
        XCTAssertNil(ref.swap(with: b))
        XCTAssertEqual(ref.gains, a.gains)
    }
}
