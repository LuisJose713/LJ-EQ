import XCTest
@testable import LJEQStudio

final class ProfileLabelTests: XCTestCase {
    func testPresetNameMatchesActualBands() {
        var settings = EQSettings()
        for (name, gains) in EQSettings.presets {
            settings.gains = gains
            XCTAssertEqual(settings.activePresetName, name)
        }
    }

    func testManualEditDisplaysCustomAndResetReturnsFlat() {
        var settings = EQSettings()
        XCTAssertEqual(settings.activePresetName, "Plano")
        settings.gains[0] = 0.5
        XCTAssertEqual(settings.activePresetName, "Personalizado")
        settings.gains[0] = 0
        XCTAssertEqual(settings.activePresetName, "Plano")
    }
}
