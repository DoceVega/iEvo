import SwiftUI

struct LabView: View {
    @Environment(SimEngine.self) private var engine
    @Environment(\.dismiss) private var dismiss
    @State private var config = SimEngine.defaultConfig()
    @State private var seed = "\(Int.random(in: 1...999_999))"
    @State private var files: [URL] = []
    @State private var message = ""
    @State private var confirming = false

    var body: some View {
        NavigationStack {
            Form {
                Section("Change this world, near where you are looking") {
                    ForEach(1..<6, id: \.self) { i in
                        Button {
                            engine.startEvent(UInt32(i))
                            dismiss()
                        } label: {
                            Label(eventNames[i], systemImage: eventIcons[i])
                        }
                    }
                }
                Section("New world") {
                    TextField("Seed", text: $seed).keyboardType(.numberPad)
                    slider("Food", $config.foodDensity, 0.5...3)
                    slider("Mutation rate", $config.mutationRate, 0...3)
                    slider("Wind and rising air", $config.wind, 0...3)
                    slider("Predator bite strength", $config.predation, 0...2)
                    slider("Seasons and day–night heat", $config.climate, 0...2)
                    slider("Disaster frequency", $config.disasters, 0...3)
                    Stepper("Population limit \(config.maxPopulation)", value: $config.maxPopulation, in: 100...600, step: 50)
                    toggle("Disease", $config.disease)
                    toggle("Lifetime learning", $config.lifetimeLearning)
                    toggle("Sexual reproduction", $config.sexual)
                    toggle("Protect new body plans", $config.juvenileGrace)
                    toggle("Reseed from seed bank", $config.seedBank)
                    Button("Start this world", role: .destructive) { confirming = true }
                }
                Section("Saved worlds and genomes") {
                    Button("Save the current world") { saveWorld() }
                    ForEach(files, id: \.self) { url in
                        Button {
                            open(url)
                        } label: {
                            Label(url.lastPathComponent, systemImage: url.pathExtension == "genome" ? "leaf" : "globe")
                        }
                    }
                    .onDelete { offsets in
                        for i in offsets { try? FileManager.default.removeItem(at: files[i]) }
                        refresh()
                    }
                    if !message.isEmpty { Text(message).font(.caption) }
                }
            }
            .navigationTitle("Lab")
            .navigationBarTitleDisplayMode(.inline)
            .onAppear(perform: refresh)
            .confirmationDialog("Replace the current world? Save it first if you want to keep it.",
                                isPresented: $confirming, titleVisibility: .visible) {
                Button("Replace", role: .destructive) {
                    config.seed = UInt64(seed) ?? 1
                    engine.restart(config)
                    dismiss()
                }
            }
        }
    }

    private func slider(_ name: String, _ value: Binding<Float>, _ range: ClosedRange<Float>) -> some View {
        VStack(alignment: .leading) {
            Text("\(name): \(value.wrappedValue, specifier: "%.1f")")
            Slider(value: value, in: range)
        }
    }

    private func toggle(_ name: String, _ value: Binding<Int32>) -> some View {
        Toggle(name, isOn: Binding(get: { value.wrappedValue != 0 }, set: { value.wrappedValue = $0 ? 1 : 0 }))
    }

    private func refresh() {
        let all = (try? FileManager.default.contentsOfDirectory(at: SimEngine.documents, includingPropertiesForKeys: nil)) ?? []
        files = all.filter { ["ievo", "genome"].contains($0.pathExtension) }
            .sorted { $0.lastPathComponent < $1.lastPathComponent }
    }

    private func saveWorld() {
        let url = SimEngine.documents.appendingPathComponent("world-\(Int(Date().timeIntervalSince1970)).ievo")
        do {
            try engine.saveData().write(to: url)
            message = "Saved."
        } catch {
            message = "Could not save: \(error.localizedDescription)"
        }
        refresh()
    }

    private func open(_ url: URL) {
        if url.pathExtension == "genome" {
            let id = engine.release(url, at: Float.random(in: 0..<ievo_world_width()))
            engine.selected = id
            engine.follow = id != 0
            message = id != 0 ? "Released as #\(id)." : "Could not read that genome."
        } else {
            message = engine.load(url) ? "Loaded." : "Could not read that world."
        }
    }
}
