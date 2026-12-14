import XCTest
import AVFoundation
@testable import LJEQStudio

final class EQSettingsTests: XCTestCase {
    func testPresetsAreValid() {
        for (_, gains) in EQSettings.presets {
            var settings = EQSettings()
            settings.gains = gains
            XCTAssertTrue(settings.isValid)
        }
    }
    func testHeadroomAndBypass() {
        var settings = EQSettings()
        settings.gains[0] = 12
        settings.gains[1] = 6
        XCTAssertEqual(settings.effectivePreamp(at: nil), -21)
        settings.bypass = true
        XCTAssertEqual(settings.effectivePreamp(at: nil), 0)
    }
    func testRejectsCorruption() {
        var settings = EQSettings()
        settings.gains = [0]
        XCTAssertFalse(settings.isValid)
    }
    func testPersistence() throws {
        let suite = "LJEQTests.\(UUID().uuidString)"
        let defaults = try XCTUnwrap(UserDefaults(suiteName: suite))
        defer { defaults.removePersistentDomain(forName: suite) }
        var settings = EQSettings()
        settings.gains[5] = 7.5
        settings.save(defaults: defaults)
        XCTAssertEqual(EQSettings.load(defaults: defaults), settings)
    }
    @MainActor func testAudioUnitConfiguration() {
        var settings = EQSettings()
        settings.gains[8] = -12
        let eq = AVAudioUnitEQ(numberOfBands: 16)
        StudioAudio.configure(eq, settings: settings, sampleRate: 48000)
        XCTAssertEqual(eq.bands[8].frequency, 1000)
        XCTAssertEqual(eq.bands[8].gain, -12)
        XCTAssertFalse(eq.bands[8].bypass)
        settings.bypass = true
        StudioAudio.configure(eq, settings: settings, sampleRate: 48000)
        XCTAssertTrue(eq.bands.allSatisfy(\.bypass))
        XCTAssertEqual(eq.globalGain, 0)
    }
    @MainActor func testDisabledBandDoesNotAttenuateLiveAudio() {
        var settings = EQSettings()
        settings.gains[15] = 12
        let eq = AVAudioUnitEQ(numberOfBands: 16)
        StudioAudio.configure(eq, settings: settings, sampleRate: 22050)
        XCTAssertEqual(eq.globalGain, -6)
        settings.gains[15] = 24
        StudioAudio.updateBand(eq, settings: settings, index: 15, sampleRate: 22050)
        XCTAssertTrue(eq.bands[15].bypass)
        XCTAssertEqual(eq.globalGain, -6)
        StudioAudio.configure(eq, settings: settings, sampleRate: 48000)
        XCTAssertFalse(eq.bands[15].bypass)
        XCTAssertEqual(eq.bands[15].gain, 24)
        XCTAssertEqual(eq.globalGain, -27)
    }

    @MainActor func testLiveBandEditPreservesOtherFiltersAndBypass() {
        var settings = EQSettings()
        let eq = AVAudioUnitEQ(numberOfBands: 16)
        StudioAudio.configure(eq, settings: settings, sampleRate: 22050)
        settings.gains[8] = 12
        StudioAudio.updateBand(eq, settings: settings, index: 8, sampleRate: 22050)
        XCTAssertEqual(eq.bands[8].gain, 12)
        XCTAssertEqual(eq.bands[7].gain, 0)
        XCTAssertEqual(eq.globalGain, settings.effectivePreamp(at: 22050))
        XCTAssertTrue(eq.bands[15].bypass)
        settings.bypass = true
        StudioAudio.configure(eq, settings: settings, sampleRate: 22050)
        settings.gains[8] = -8
        StudioAudio.updateBand(eq, settings: settings, index: 8, sampleRate: 22050)
        XCTAssertEqual(eq.globalGain, 0)
        XCTAssertTrue(eq.bands.allSatisfy(\.bypass))
        XCTAssertEqual(eq.bands[8].gain, -8)
    }
}
