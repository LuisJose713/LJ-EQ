import Foundation

// Exercise the same model as SwiftUI. No app delegate, login item, network,
// system capture or reads from the user's Application Support directory.
@main struct StudioModelTest {
    @MainActor static func main() throws {
        let fm = FileManager.default
        let root = fm.temporaryDirectory.appendingPathComponent("ljeq-editor-" + UUID().uuidString)
        try fm.createDirectory(at: root, withIntermediateDirectories: false)
        defer { try? fm.removeItem(at: root) }
        let session = root.appendingPathComponent("LastSession.ljeq")
        let backup = session.appendingPathExtension("bak")
        let model = StudioModel(sessionDirectory: root)
        precondition(model.bands.count == 16 && !model.canUndo && model.routeState == 0)
        let stale = model.editEpoch
        for count in StudioModel.layouts {
            model.resizeBands(count)
            precondition(model.bands.count == count && model.selection < count)
        }
        model.selection = 30
        precondition(!model.change(stale) { $0.gain = 6 })
        for kind: UInt32 in [1, 0, 2, 3, 4, 5, 6, 7] {
            model.changeFilter(model.editEpoch, kind)
            precondition(model.bands[30].kind == kind && model.curve.allSatisfy { $0.isFinite })
        }
        model.toggleLock()
        precondition(model.locked(30) && !model.change(model.editEpoch) { $0.hz = 16000 })
        model.setGraphVisible(false)
        model.togglePhase()
        model.graphResolution(900, compact: false)
        model.setGraphVisible(true)
        precondition(!model.curve.isEmpty && model.phaseCurve.count == model.curve.count)
        model.graphResolution(350, compact: true)
        precondition(model.phaseCurve.isEmpty)
        model.setDomain(1)
        model.selectDomain(1)
        model.toggleLock()
        model.changeFilter(model.editEpoch, 1)
        precondition(model.change(model.editEpoch) { $0.gain = -3.5 })
        model.historyStep(true)
        precondition(model.bands[30].gain == 0 && model.canRedo)
        model.historyStep(false)
        model.setPreamp(-6)
        model.flushSession()
        let saved = try Data(contentsOf: session)
        precondition(!saved.isEmpty)
        let restored = StudioModel(sessionDirectory: root)
        precondition(restored.preamp == -6 && restored.domain == 1 && restored.activeDomain == 1)
        precondition(restored.bands.count == 31 && restored.selection == 30 && !restored.canUndo)
        precondition(!restored.locked(30) && restored.bands[30].gain == -3.5)
        restored.selectDomain(0)
        precondition(restored.locked(30) && restored.bands[30].kind == 7)
        // A damaged backup must not permanently block saves of a valid primary.
        try Data("bad".utf8).write(to: backup)
        restored.setPreamp(-4)
        restored.flushSession()
        let previous = try Data(contentsOf: backup)
        precondition(previous == saved)
        // A zero-byte primary is recoverable, while a symbolic link is never overwritten.
        try Data().write(to: session)
        let recovered = StudioModel(sessionDirectory: root)
        precondition(recovered.preamp == -6 && recovered.selection == 30 && recovered.routeState == 0)
        let repaired = try Data(contentsOf: session)
        precondition(repaired == saved)
        try fm.removeItem(at: session)
        try fm.createSymbolicLink(at: session, withDestinationURL: backup)
        let protected = StudioModel(sessionDirectory: root)
        protected.setPreamp(-12)
        protected.flushSession()
        let destination = try fm.destinationOfSymbolicLink(atPath: session.path)
        let untouched = try Data(contentsOf: backup)
        precondition(!destination.isEmpty && untouched == saved)
        print("PASS: Swift editor, 31 bands, filter types, locks, undo, stereo, recovery and link protection.")
    }
}
