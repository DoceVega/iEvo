import SwiftUI

@main
struct IEvoApp: App {
    @State private var engine = SimEngine()
    @Environment(\.scenePhase) private var phase

    var body: some Scene {
        WindowGroup {
            ContentView()
                .environment(engine)
                .preferredColorScheme(.dark)
        }
        .onChange(of: phase) { _, new in
            // iOS suspends the app in the background, so keep the world on disk.
            if new == .background { engine.autosave() }
            engine.setActive(new == .active)
        }
    }
}
