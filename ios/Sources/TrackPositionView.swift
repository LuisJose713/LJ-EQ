import SwiftUI

@MainActor
struct TrackPositionView: View {
    @ObservedObject var audio: StudioAudio
    let active: Bool
    @State private var draft: Double?
    var body: some View {
        VStack(spacing: 4) {
            Slider(value: Binding(get: { draft ?? audio.progress },
                                  set: { draft = $0 }),
                   in: 0...max(0.001, audio.duration),
                   onEditingChanged: { editing in
                       if editing {
                           if draft == nil { draft = audio.progress }
                       } else if let target = draft {
                           draft = nil
                           audio.seek(to: target)
                       }
                   })
                .disabled(!audio.loaded)
                .accessibilityLabel("Posición de reproducción")
                .accessibilityValue(time(draft ?? audio.progress))
            HStack {
                Text(time(draft ?? audio.progress))
                Spacer()
                Text(time(audio.duration))
            }.font(.caption2.monospacedDigit()).foregroundStyle(StudioInk.muted)
        }
        .task(id: active && audio.playing) {
            guard active, audio.playing else { return }
            while !Task.isCancelled {
                audio.refreshProgress()
                do { try await Task.sleep(nanoseconds: 250_000_000) } catch { return }
            }
        }
        .onChange(of: audio.title) { _, _ in draft = nil }
    }

    private func time(_ seconds: Double) -> String {
        guard seconds.isFinite, seconds >= 0 else { return "0:00" }
        let total = Int(min(seconds, 1_000_000_000))
        let hours = total / 3600
        if hours > 0 { return String(format: "%d:%02d:%02d", hours, (total / 60) % 60, total % 60) }
        return String(format: "%d:%02d", total / 60, total % 60)
    }
}
