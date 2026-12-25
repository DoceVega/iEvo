import Charts
import SwiftUI

let causeNames = ["Starvation", "Predators", "Cold", "Heat", "Disease", "Poison", "Old age", "Disasters"]

private struct TreeRow: Identifiable {
    let id: UInt32
    let species: IEvoSpecies
    let depth: Int
}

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
                deaths(history)
                chart("Population", history, [("alive", { $0.population })])
                chart("Defences", history, [("armor", { $0.armor }), ("spines", { $0.spike }), ("pelt", { $0.coat })])
                chart("Jaws, eyes and camouflage", history, [("jaw", { $0.jaw }), ("night vision", { $0.night }), ("camouflage", { $0.camouflage })])
                chart("Plant defences", history, [("toxin", { $0.plantToxin }), ("toughness", { $0.plantTough }), ("height m", { $0.plantHeight })])
                chart("Diversity", history, [("species", { $0.species }), ("body plans", { $0.bodyPlans })])
                chart("Mean speed (m/s)", history, [("speed", { $0.speed })])
                chart("Share of life", history, [("airborne", { $0.airborne }), ("in water", { $0.aquatic })])
                chart("Body", history, [("segments", { $0.segments }), ("mass kg", { $0.mass })])
                chart("Diet and membrane", history, [("meat digestion", { $0.diet }), ("membrane m²", { $0.membrane })])
            }
            mutations
            speciesTree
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
                     "Trait change", "Sexual", "Organ change", "Unmutated"]
        return Section("Offspring per individual, by mutation at birth") {
            ForEach(0..<10, id: \.self) { i in
                LabeledContent(names[i], value: stats[2 * i] > 0
                               ? String(format: "%.2f  (n = %.0f)", stats[2 * i + 1], stats[2 * i])
                               : "no data")
            }
            Text("A correlation over everyone who has died, not proof that a mutation caused the difference.")
                .font(.caption).foregroundStyle(.secondary)
        }
    }

    /// What is killing animals, per interval: the pressures currently doing the selecting.
    private func deaths(_ history: [IEvoSample]) -> some View {
        var points: [Point] = []
        let step = max(1, history.count / 60)
        var previous = history[0]
        for k in stride(from: step, to: history.count, by: step) {
            let s = history[k]
            let now = withUnsafeBytes(of: s.died) { Array($0.bindMemory(to: Float.self)) }
            let was = withUnsafeBytes(of: previous.died) { Array($0.bindMemory(to: Float.self)) }
            for c in 0..<min(8, now.count) {
                points.append(Point(id: points.count, minutes: Double(s.time) / 60,
                                    value: Double(max(0, now[c] - was[c])), series: causeNames[c]))
            }
            previous = s
        }
        return Section("Causes of death") {
            Chart(points) { p in
                BarMark(x: .value("minutes", p.minutes), y: .value("deaths", p.value))
                    .foregroundStyle(by: .value("cause", p.series))
            }
            .frame(height: 180)
        }
    }

    /// Family tree of the species that are alive, with the extinct ancestors that link them.
    private var speciesTree: some View {
        let all = engine.speciesList()
        var byID: [UInt32: IEvoSpecies] = [:]
        for s in all { byID[s.id] = s }
        var keep = Set<UInt32>()
        for s in all where s.living > 0 {
            var id = s.id
            while let node = byID[id], keep.insert(id).inserted { id = node.parent }
        }
        var children: [UInt32: [UInt32]] = [:]
        for id in keep.sorted() {
            let parent = byID[id]?.parent ?? 0
            children[keep.contains(parent) ? parent : 0, default: []].append(id)
        }
        var rows: [TreeRow] = []
        func walk(_ id: UInt32, _ depth: Int) {
            guard let node = byID[id] else { return }
            rows.append(TreeRow(id: id, species: node, depth: depth))
            for child in children[id] ?? [] { walk(child, depth + 1) }
        }
        for root in children[0] ?? [] { walk(root, 0) }
        return Section("Family tree (\(all.filter { $0.living > 0 }.count) living species)") {
            ForEach(rows) { row in
                let s = row.species, depth = row.depth
                return HStack(spacing: 6) {
                    if depth > 0 { Text("└").foregroundStyle(.secondary).padding(.leading, CGFloat(min(depth - 1, 8)) * 12) }
                    Circle().fill(Color(hue: Double(s.hue), saturation: 0.9, brightness: s.living > 0 ? 1 : 0.35)).frame(width: 9)
                    Text("Species \(s.id)").foregroundStyle(s.living > 0 ? .primary : .secondary)
                    Spacer()
                    Text(s.living > 0 ? "\(s.living) alive" : "extinct").font(.caption.monospacedDigit()).foregroundStyle(.secondary)
                }
            }
        }
    }
}
