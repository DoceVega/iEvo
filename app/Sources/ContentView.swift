import SwiftUI

struct ContentView: View {
    @Environment(SimEngine.self) private var engine
    @State private var box = CameraBox()
    @State private var lastDrag = CGSize.zero
    @State private var zoomStart: Float?
    @State private var sheet: Panel?

    enum Panel: String, Identifiable {
        case creature, ecosystem, lab
        var id: String { rawValue }
    }

    var body: some View {
        ZStack {
            GeometryReader { proxy in
                WorldMetalView(engine: engine, box: box)
                    .contentShape(Rectangle())
                    .gesture(drag)
                    .simultaneousGesture(zoom)
                    .onTapGesture { select($0, in: proxy.size) }
            }
            .ignoresSafeArea()

            VStack(spacing: 8) {
                statusBar
                Spacer()
                if engine.selected != 0 { creatureCard }
                controls
            }
            .padding(10)
        }
        .sheet(item: $sheet) { panel in
            Group {
                switch panel {
                case .creature: InspectorView(id: engine.selected)
                case .ecosystem: EcosystemView()
                case .lab: LabView()
                }
            }
            .environment(engine)
            .presentationDetents([.medium, .large])
        }
    }

    private var drag: some Gesture {
        DragGesture(minimumDistance: 6)
            .onChanged { value in
                engine.follow = false
                let dx = Float(value.translation.width - lastDrag.width)
                let dy = Float(value.translation.height - lastDrag.height)
                box.camera.x -= dx / box.camera.pointsPerMetre
                box.camera.y += dy / box.camera.pointsPerMetre
                lastDrag = value.translation
            }
            .onEnded { _ in lastDrag = .zero }
    }

    private var zoom: some Gesture {
        MagnifyGesture()
            .onChanged { value in
                if zoomStart == nil { zoomStart = box.camera.pointsPerMetre }
                box.camera.pointsPerMetre = min(250, max(4, (zoomStart ?? 40) * Float(value.magnification)))
            }
            .onEnded { _ in zoomStart = nil }
    }

    private func select(_ point: CGPoint, in size: CGSize) {
        let shot = engine.snapshot()
        let cam = box.camera
        // The Metal view ignores safe areas, and so does this GeometryReader's child.
        let x = cam.x + Float(point.x - size.width / 2) / cam.pointsPerMetre
        let y = cam.y - Float(point.y - size.height / 2) / cam.pointsPerMetre
        let width = shot.worldWidth
        var best: (id: UInt32, d: Float) = (0, max(0.6, 36 / cam.pointsPerMetre))
        for c in shot.briefs {
            var dx = c.x - x
            dx -= width * (dx / width + 0.5).rounded(.down)
            let d = hypot(dx, c.y - y)
            if d < best.d { best = (c.id, d) }
        }
        engine.selected = best.id
        if best.id == 0 { engine.follow = false }
    }

    private var statusBar: some View {
        let s = engine.status
        return HStack(spacing: 12) {
            stat("time", clock(s.time))
            stat("alive", "\(s.population)")
            stat("species", "\(s.species)")
            stat("gen", "\(s.maxGeneration)")
            stat("speed", String(format: "%.1f×", engine.achievedSpeed))
        }
        .padding(.horizontal, 14)
        .padding(.vertical, 6)
        .background(.ultraThinMaterial, in: Capsule())
    }

    private func stat(_ label: String, _ value: String) -> some View {
        VStack(spacing: 0) {
            Text(value).font(.subheadline.monospacedDigit().bold())
            Text(label).font(.caption2).foregroundStyle(.secondary)
        }
    }

    private func clock(_ t: Float) -> String {
        let s = Int(t)
        return s >= 3600 ? String(format: "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60)
                         : String(format: "%d:%02d", s / 60, s % 60)
    }

    private var creatureCard: some View {
        TimelineView(.periodic(from: .now, by: 0.5)) { _ in
            if let info = engine.info(engine.selected) {
                HStack {
                    VStack(alignment: .leading, spacing: 2) {
                        Text("#\(info.id) · species \(info.species) · generation \(info.generation)").font(.subheadline.bold())
                        Text(info.alive == 1
                             ? "\(info.behaviourText) · \(info.segments) segments · energy \(Int(info.energy))"
                             : "died")
                            .font(.caption).foregroundStyle(.secondary)
                    }
                    Spacer()
                    Button { engine.follow.toggle() } label: {
                        Image(systemName: engine.follow ? "scope" : "location")
                    }
                    Button("Inspect") { sheet = .creature }.buttonStyle(.borderedProminent)
                }
                .padding(10)
                .background(.ultraThinMaterial, in: RoundedRectangle(cornerRadius: 14))
            }
        }
    }

    private var controls: some View {
        HStack(spacing: 18) {
            Button { engine.paused.toggle() } label: {
                Image(systemName: engine.paused ? "play.fill" : "pause.fill").frame(width: 24)
            }
            Menu {
                ForEach([0.25, 0.5, 1, 2, 4, 8, 16, 0], id: \.self) { v in
                    Button(speedName(v)) { engine.speed = v }
                }
            } label: {
                Text(speedName(engine.speed)).font(.subheadline.bold()).frame(minWidth: 44)
            }
            Spacer()
            Button { follow() } label: { Image(systemName: "shuffle") }
            Button { sheet = .ecosystem } label: { Image(systemName: "chart.xyaxis.line") }
            Button { sheet = .lab } label: { Image(systemName: "flask") }
        }
        .font(.title3)
        .padding(.horizontal, 18)
        .padding(.vertical, 12)
        .background(.ultraThinMaterial, in: Capsule())
    }

    private func speedName(_ v: Double) -> String {
        v == 0 ? "Max" : v < 1 ? String(format: "%.2g×", v) : "\(Int(v))×"
    }

    /// Jump to a random living creature and follow it.
    private func follow() {
        guard let pick = engine.snapshot().briefs.randomElement() else { return }
        engine.selected = pick.id
        engine.follow = true
        box.camera.x = pick.x
        box.camera.y = pick.y
        box.camera.pointsPerMetre = max(box.camera.pointsPerMetre, 70)
    }
}
