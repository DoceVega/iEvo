import SwiftUI

/// Small sketch of a developed genome, for lineage strips.
struct BodyCanvas: View {
    let body_: (segments: [IEvoSegment], look: IEvoLook)

    var body: some View {
        Canvas { context, size in
            let segments = body_.segments, look = body_.look
            guard !segments.isEmpty else { return }
            let xs = segments.flatMap { [$0.ax, $0.bx] }, ys = segments.flatMap { [$0.ay, $0.by] }
            let minX = xs.min()!, maxX = xs.max()!, minY = ys.min()!, maxY = ys.max()!
            let scale = 0.7 * min(Float(size.width) / max(maxX - minX, 0.2), Float(size.height) / max(maxY - minY, 0.2))
            func point(_ x: Float, _ y: Float) -> CGPoint {
                CGPoint(x: size.width / 2 + CGFloat((x - (minX + maxX) / 2) * scale),
                        y: size.height / 2 - CGFloat((y - (minY + maxY) / 2) * scale))
            }
            let color = Color(hue: Double(look.hue), saturation: Double(look.saturation), brightness: Double(look.value))
            for s in segments {
                if s.span > 0.03 {
                    var wing = Path()
                    wing.move(to: point(s.ax, s.ay))
                    wing.addLine(to: point(s.bx, s.by))
                    wing.addLine(to: point(s.bx, s.by + s.span * 0.3))
                    wing.addLine(to: point(s.ax, s.ay + s.span * 0.4))
                    context.fill(wing, with: .color(color.opacity(0.4)))
                }
                var path = Path()
                path.move(to: point(s.ax, s.ay))
                path.addLine(to: point(s.bx, s.by))
                context.stroke(path, with: .color(color),
                               style: StrokeStyle(lineWidth: max(2, CGFloat((s.ra + s.rb) * scale)), lineCap: .round))
                if s.flags & 1 != 0 {
                    let p = point(s.ax, s.ay)
                    context.fill(Path(ellipseIn: CGRect(x: p.x - 4, y: p.y - 4, width: 8, height: 8)), with: .color(.white))
                    context.fill(Path(ellipseIn: CGRect(x: p.x - 2, y: p.y - 2, width: 4, height: 4)), with: .color(.black))
                }
            }
        }
    }
}

private let inputNames = [
    "bias", "rhythm sin", "rhythm cos", "joint angle", "joint speed", "contact", "tilt y", "tilt x",
    "airflow", "submerged", "food →", "food ↑", "prey →", "prey ↑", "threat →", "energy", "height",
    "rise", "depth", "tag A", "tag B", "fore/aft", "from parent", "from limbs", "slope", "wing angle",
    "daylight", "too hot/cold", "health", "kin →", "threat ↑", "smells toxin", "smells tough", "sick",
]
private let outputNames = ["muscle", "to parent", "to limbs", "turn", "learn", "wing beat"]

/// The controller as one segment runs it: inputs left, outputs right, hidden neurons between.
struct BrainCanvas: View {
    let nodes: [IEvoNode]
    let links: [IEvoLink]

    var body: some View {
        Canvas { context, size in
            let used = Set(links.flatMap { [Int($0.from), Int($0.to)] })
            let inputs = nodes.indices.filter { nodes[$0].kind == 0 && used.contains($0) }
            let outputs = nodes.indices.filter { nodes[$0].kind == 1 }
            let hidden = nodes.indices.filter { nodes[$0].kind == 2 }
            var place: [Int: CGPoint] = [:]
            func column(_ list: [Int], x: CGFloat) {
                for (k, i) in list.enumerated() {
                    place[i] = CGPoint(x: x, y: size.height * (CGFloat(k) + 0.5) / CGFloat(max(list.count, 1)))
                }
            }
            column(inputs, x: 90)
            column(hidden, x: size.width / 2)
            column(outputs, x: size.width - 80)
            for l in links {
                guard let a = place[Int(l.from)], let b = place[Int(l.to)] else { continue }
                var path = Path()
                path.move(to: a)
                path.addLine(to: b)
                let color: Color = l.learned >= 0 ? .cyan : .orange
                context.stroke(path, with: .color(color.opacity(0.65)), lineWidth: min(4, 0.4 + CGFloat(abs(l.learned))))
            }
            for (i, p) in place {
                let a = Double(min(1, abs(nodes[i].activation)))
                let dot = Path(ellipseIn: CGRect(x: p.x - 4, y: p.y - 4, width: 8, height: 8))
                context.fill(dot, with: .color(.white.opacity(0.25 + 0.75 * a)))
                if nodes[i].kind == 0, i < inputNames.count {
                    context.draw(Text(inputNames[i]).font(.system(size: 9)), at: CGPoint(x: p.x - 8, y: p.y), anchor: .trailing)
                } else if nodes[i].kind == 1, i - inputNames.count < outputNames.count, i >= inputNames.count {
                    context.draw(Text(outputNames[i - inputNames.count]).font(.system(size: 9)),
                                 at: CGPoint(x: p.x + 8, y: p.y), anchor: .leading)
                }
            }
        }
    }
}

func mutationNames(_ mask: UInt32) -> String {
    let names = ["shape", "new part", "new limb", "lost limb", "new wiring", "weights", "traits", "sexual", "organs"]
    let list = names.enumerated().filter { mask & (1 << $0.offset) != 0 }.map(\.element)
    return list.isEmpty ? "clone or founder" : list.joined(separator: ", ")
}

struct InspectorView: View {
    @Environment(SimEngine.self) private var engine
    let id: UInt32
    @State private var shown: UInt32 = 0
    @State private var segment = 0
    @State private var saved = false

    var body: some View {
        NavigationStack {
            TimelineView(.periodic(from: .now, by: 0.4)) { _ in
                content(shown == 0 ? id : shown)
            }
            .navigationTitle("Creature #\(shown == 0 ? id : shown)")
            .navigationBarTitleDisplayMode(.inline)
        }
    }

    @ViewBuilder
    private func content(_ current: UInt32) -> some View {
        if let info = engine.info(current) {
            List {
                Section("Body") {
                    WorldMetalView(engine: engine, portrait: current)
                        .id(current)
                        .frame(height: 220)
                        .clipShape(RoundedRectangle(cornerRadius: 10))
                    row("Segments", "\(info.segments)")
                    row("Mass", String(format: "%.2f kg", info.mass))
                    row("Membrane", String(format: "%.3f m²", info.membrane))
                    row("Eye range", String(format: "%.1f m", info.eyeRange))
                    row("Diet", String(format: "%.0f%% meat digestion", info.diet * 100))
                }
                Section("Organs and senses, each with a running cost") {
                    gauge("Armor", info.armor)
                    gauge("Spines", info.spike)
                    gauge("Pelt", info.coat)
                    gauge("Jaw", info.jaw)
                    gauge("Fermenting gut", info.gut)
                    gauge("Toxin resistance", info.resist)
                    gauge("Immunity", info.immunity)
                    gauge("Fat stores", info.fat)
                    gauge("Night vision", info.night)
                    gauge("Smell", info.smell)
                    gauge("Crest", info.display)
                    gauge("Choosiness", info.choosy)
                }
                Section("Life") {
                    row("Status", info.alive == 1 ? "alive, \(Int(info.age)) s old" : "dead")
                    row("Generation", "\(info.generation)")
                    row("Offspring", "\(info.offspring)")
                    row("Born with", mutationNames(info.mutations))
                    if info.alive != 1, info.cause < 8 { row("Died of", causeNames[Int(info.cause)].lowercased()) }
                }
                if info.alive == 1 {
                    Section("Right now") {
                        row("Health", String(format: "%.0f%%%@", info.health * 100, info.sick != 0 ? " · sick" : ""))
                        row("Air temperature", String(format: "%.0f °C", info.temperature))
                        row("Comfortable between", String(format: "%.0f and %.0f °C", info.coldBelow, info.hotAbove))
                        row("Camouflage here", String(format: "%.0f%%", info.camouflage * 100))
                    }
                    Section("Measured behaviour") {
                        row("Looks like", info.behaviourText)
                        row("Mean speed", String(format: "%.2f m/s", info.speed))
                        row("Time airborne", String(format: "%.0f%%", info.airFraction * 100))
                        row("Longest airtime", String(format: "%.1f s", info.longestAir))
                        row("Best airborne climb", String(format: "%.1f m", info.airClimb))
                        row("Time in water", String(format: "%.0f%%", info.waterFraction * 100))
                        row("Learned weight change", String(format: "%.3f", info.learnedChange))
                    }
                    Section("Nervous system (one copy per segment)") {
                        Stepper("Segment \(segment + 1) of \(info.segments)", value: $segment,
                                in: 0...max(0, Int(info.segments) - 1))
                        let brain = engine.brain(current, segment: segment)
                        BrainCanvas(nodes: brain.nodes, links: brain.links).frame(height: 380)
                        Text("Blue excites, orange inhibits. Brightness is current activity.")
                            .font(.caption).foregroundStyle(.secondary)
                    }
                }
                lineage(current)
                Section("Genome") {
                    Text(engine.genomeText(current)).font(.system(size: 10, design: .monospaced))
                }
                Section {
                    Button(saved ? "Saved" : "Save this genome") { saved = engine.saveCreature(current) != nil }
                }
            }
        } else {
            ContentUnavailableView("No record left", systemImage: "leaf",
                                   description: Text("This creature died without living descendants."))
        }
    }

    private func lineage(_ current: UInt32) -> some View {
        let chain = engine.ancestors(id)
        // Show at most 24 ancestors, spread evenly from the founder to the present.
        let step = max(1, chain.count / 24)
        var picks = stride(from: 0, to: chain.count, by: step).map { chain[$0] }
        if let founder = chain.last, picks.last != founder { picks.append(founder) }
        return Section("Lineage: \(chain.count) generations, oldest first") {
            ScrollView(.horizontal) {
                LazyHStack {
                    ForEach(picks.reversed(), id: \.self) { ancestor in
                        Button { shown = ancestor; segment = 0; saved = false } label: {
                            VStack {
                                BodyCanvas(body_: engine.body(ancestor)).frame(width: 90, height: 70)
                                Text("gen \(engine.info(ancestor)?.generation ?? 0)").font(.caption2)
                            }
                            .padding(4)
                            .background(ancestor == current ? Color.accentColor.opacity(0.25) : Color.clear,
                                        in: RoundedRectangle(cornerRadius: 8))
                        }
                        .buttonStyle(.plain)
                    }
                }
            }
            .frame(height: 100)
        }
    }

    private func gauge(_ name: String, _ value: Float) -> some View {
        HStack {
            Text(name)
            Spacer()
            ProgressView(value: Double(min(max(value, 0), 1))).frame(width: 110)
            Text(String(format: "%.0f", value * 100)).font(.caption.monospacedDigit()).frame(width: 30, alignment: .trailing)
        }
    }

    private func row(_ name: String, _ value: String) -> some View {
        LabeledContent(name, value: value)
    }
}
