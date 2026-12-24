import Charts
import SwiftUI

private struct Point: Identifiable {
    let id: Int
    let minutes: Double
    let value: Double
    let series: String
}

struct EcosystemView: View {
    @Environment(SimEngine.self) private var engine

    var body: some View {
        NavigationStack {
            TimelineView(.periodic(from: .now, by: 2)) { _ in
                list
            }
            .navigationTitle("Ecosystem")
            .navigationBarTitleDisplayMode(.inline)
        }
    }

    private var list: some View {
        let history = engine.history()
        return List {
            if history.count < 2 {
                Text("Charts appear after a few seconds of simulated time.")
            } else {
                chart("Population", history, [("alive", { $0.population })])
                chart("Diversity", history, [("species", { $0.species }), ("body plans", { $0.bodyPlans })])
                chart("Mean speed (m/s)", history, [("speed", { $0.speed })])
                chart("Share of life", history, [("airborne", { $0.airborne }), ("in water", { $0.aquatic })])
                chart("Body", history, [("segments", { $0.segments }), ("mass kg", { $0.mass })])
                chart("Diet and membrane", history, [("meat digestion", { $0.diet }), ("membrane m²", { $0.membrane })])
            }
            mutations
            species
        }
    }

    private func chart(_ title: String, _ history: [IEvoSample],
                       _ series: [(String, (IEvoSample) -> Float)]) -> some View {
        var points: [Point] = []
        for (name, value) in series {
            for s in history {
                points.append(Point(id: points.count, minutes: Double(s.time) / 60, value: Double(value(s)), series: name))
            }
        }
        return Section(title) {
            Chart(points) { p in
                LineMark(x: .value("minutes", p.minutes), y: .value(title, p.value))
                    .foregroundStyle(by: .value("series", p.series))
            }
            .frame(height: 140)
        }
    }

    private var mutations: some View {
        let stats = engine.mutationStats()
        let names = ["Shape change", "New part", "New limb", "Lost limb", "New wiring", "Weight change",
                     "Trait change", "Sexual", "Unmutated"]
        return Section("Offspring per individual, by mutation at birth") {
            ForEach(0..<9, id: \.self) { i in
                LabeledContent(names[i], value: stats[2 * i] > 0
                               ? String(format: "%.2f  (n = %.0f)", stats[2 * i + 1], stats[2 * i])
                               : "no data")
            }
            Text("A correlation over everyone who has died, not proof that a mutation caused the difference.")
                .font(.caption).foregroundStyle(.secondary)
        }
    }

    private var species: some View {
        let all = engine.speciesList()
        let living = all.filter { $0.living > 0 }.sorted { $0.living > $1.living }
        return Section("Living species (\(living.count))") {
            ForEach(living, id: \.id) { s in
                HStack {
                    Circle().fill(Color(hue: Double(s.hue), saturation: 0.6, brightness: 0.9)).frame(width: 10)
                    Text("Species \(s.id)")
                    Text(s.parent == 0 ? "founder" : "from \(s.parent)").foregroundStyle(.secondary)
                    Spacer()
                    Text("\(s.living) alive · \(s.total) ever").font(.caption.monospacedDigit())
                }
            }
        }
    }
}
