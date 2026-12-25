import Foundation
import Observation

/// Everything the renderer needs for one frame, copied out of the core.
struct Snapshot {
    var segments: [IEvoSegment] = []
    var food: [IEvoFood] = []
    var briefs: [IEvoBrief] = []
    var looks: [IEvoLook] = []
    var plants: [IEvoPlant] = []
    var regions: [IEvoRegion] = []
    var climate = IEvoClimate()
    var temperature: Float = 15   // where the camera is
    var terrain: [Float] = []
    var status = IEvoStatus()
    var worldWidth: Float = 480
}

/// Owns the simulation thread. All access to the core goes through `withWorld`.
@Observable
final class SimEngine {
    var paused = false { didSet { flags.lock.lock(); flags.paused = paused; flags.lock.unlock() } }
    var speed: Double = 1 { didSet { flags.lock.lock(); flags.speed = speed; flags.lock.unlock() } }
    /// Simulated seconds per real second actually achieved.
    private(set) var achievedSpeed: Double = 0
    private(set) var status = IEvoStatus()
    var selected: UInt32 = 0
    var follow = false
    private(set) var climate = IEvoClimate()
    @ObservationIgnored var cameraX: Float = 40

    @ObservationIgnored private var world: OpaquePointer
    @ObservationIgnored private let worldLock = NSLock()
    @ObservationIgnored private let snapshotLock = NSLock()
    @ObservationIgnored private var latest = Snapshot()
    @ObservationIgnored private let flags = Flags()

    private final class Flags {
        let lock = NSLock()
        var paused = false
        var active = true
        var speed: Double = 1
    }

    static var documents: URL {
        FileManager.default.urls(for: .documentDirectory, in: .userDomainMask)[0]
    }
    static var autosaveURL: URL { documents.appendingPathComponent("autosave.ievo") }

    init() {
        var config = SimEngine.defaultConfig()
        config.seed = UInt64.random(in: 1...999_999)
        world = ievo_create(&config)
        if let data = try? Data(contentsOf: SimEngine.autosaveURL) {
            _ = data.withUnsafeBytes { ievo_load(world, $0.bindMemory(to: UInt8.self).baseAddress, Int64($0.count)) }
        }
        // Used by the automated screenshot run.
        if ProcessInfo.processInfo.environment["IEVO_DEMO"] != nil {
            speed = 0
            flags.speed = 0
        }
        publish()
        let thread = Thread { [weak self] in self?.run() }
        thread.qualityOfService = .userInitiated
        thread.stackSize = 4 << 20
        thread.start()
    }

    static func defaultConfig() -> IEvoConfig {
        var config = ievo_default_config()
        config.threads = Int32(max(1, min(4, ProcessInfo.processInfo.activeProcessorCount - 2)))
        return config
    }

    func setActive(_ value: Bool) {
        flags.lock.lock(); flags.active = value; flags.lock.unlock()
    }

    func withWorld<T>(_ body: (OpaquePointer) -> T) -> T {
        worldLock.lock()
        defer { worldLock.unlock() }
        return body(world)
    }

    func snapshot() -> Snapshot {
        snapshotLock.lock()
        defer { snapshotLock.unlock() }
        return latest
    }

    /// speed == 0 means "as fast as the phone can".
    private func run() {
        var last = Date()
        var owed = 0.0
        var lastPublish = Date.distantPast
        var lastReport = Date()
        var ticksSinceReport = 0
        while true {
            flags.lock.lock()
            let (paused, active, speed) = (flags.paused, flags.active, flags.speed)
            flags.lock.unlock()
            let now = Date()
            let elapsed = min(now.timeIntervalSince(last), 0.1)
            last = now
            var ticks = 0
            if !paused && active {
                if speed == 0 {
                    ticks = 6
                } else {
                    owed = min(owed + elapsed * 60 * speed, 60 * speed * 0.1 + 1)
                    ticks = min(Int(owed), 6)
                    owed -= Double(ticks)
                }
            }
            if ticks > 0 {
                withWorld { ievo_step($0, Int32(ticks)) }
                ticksSinceReport += ticks
            }
            if now.timeIntervalSince(lastPublish) > 1.0 / 40 {
                publish()
                lastPublish = now
            }
            if now.timeIntervalSince(lastReport) > 0.5 {
                let rate = Double(ticksSinceReport) / 60 / now.timeIntervalSince(lastReport)
                let shot = snapshot()
                let (status, climate) = (shot.status, shot.climate)
                DispatchQueue.main.async {
                    self.achievedSpeed = rate
                    self.status = status
                    self.climate = climate
                }
                lastReport = now
                ticksSinceReport = 0
            }
            // Yield so that inspector queries can take the lock; idle when there is nothing to do.
            Thread.sleep(forTimeInterval: ticks == 0 ? 0.004 : 0.0004)
        }
    }

    private func publish() {
        let shot: Snapshot = withWorld { w in
            var s = Snapshot()
            s.worldWidth = ievo_world_width()
            ievo_status(w, &s.status)
            s.segments = Array(unsafeUninitializedCapacity: 16384) { buffer, count in
                count = Int(ievo_segments(w, buffer.baseAddress, 16384))
            }
            s.looks = Array(unsafeUninitializedCapacity: 1024) { buffer, count in
                count = Int(ievo_looks(w, buffer.baseAddress, 1024))
            }
            s.food = Array(unsafeUninitializedCapacity: 4096) { buffer, count in
                count = Int(ievo_food(w, buffer.baseAddress, 4096))
            }
            s.plants = Array(unsafeUninitializedCapacity: 8192) { buffer, count in
                count = Int(ievo_plants(w, buffer.baseAddress, 8192))
            }
            s.regions = Array(unsafeUninitializedCapacity: 16) { buffer, count in
                count = Int(ievo_regions(buffer.baseAddress, 16))
            }
            s.briefs = Array(unsafeUninitializedCapacity: 1024) { buffer, count in
                count = Int(ievo_creatures(w, buffer.baseAddress, 1024))
            }
            ievo_climate(w, &s.climate)
            s.temperature = ievo_temperature(w, cameraX)
            s.terrain = Array(unsafeUninitializedCapacity: 2048) { buffer, count in
                count = min(2048, Int(ievo_terrain(w, buffer.baseAddress, 2048)))
            }
            return s
        }
        snapshotLock.lock()
        latest = shot
        snapshotLock.unlock()
    }

    // MARK: - Persistence

    func saveData() -> Data {
        withWorld { w in
            let size = ievo_save(w, nil, 0)
            var data = Data(count: Int(size))
            data.withUnsafeMutableBytes { _ = ievo_save(w, $0.bindMemory(to: UInt8.self).baseAddress, size) }
            return data
        }
    }

    func autosave() {
        try? saveData().write(to: SimEngine.autosaveURL, options: .atomic)
    }

    func load(_ url: URL) -> Bool {
        guard let data = try? Data(contentsOf: url) else { return false }
        let ok = withWorld { w in
            data.withUnsafeBytes { ievo_load(w, $0.bindMemory(to: UInt8.self).baseAddress, Int64($0.count)) } == 1
        }
        if ok { selected = 0; publish() }
        return ok
    }

    func restart(_ config: IEvoConfig) {
        var config = config
        worldLock.lock()
        ievo_destroy(world)
        world = ievo_create(&config)
        worldLock.unlock()
        selected = 0
        follow = false
        publish()
    }

    func saveCreature(_ id: UInt32) -> URL? {
        let data: Data? = withWorld { w in
            let size = ievo_export_genome(w, id, nil, 0)
            guard size > 0 else { return nil }
            var data = Data(count: Int(size))
            data.withUnsafeMutableBytes { _ = ievo_export_genome(w, id, $0.bindMemory(to: UInt8.self).baseAddress, size) }
            return data
        }
        guard let data else { return nil }
        let url = SimEngine.documents.appendingPathComponent("creature-\(id)-\(Int(Date().timeIntervalSince1970)).genome")
        do { try data.write(to: url) } catch { return nil }
        return url
    }

    /// Releases a saved genome into the current world.
    func release(_ url: URL, at x: Float) -> UInt32 {
        guard let data = try? Data(contentsOf: url) else { return 0 }
        return withWorld { w in
            data.withUnsafeBytes { ievo_import_genome(w, $0.bindMemory(to: UInt8.self).baseAddress, Int64($0.count), x) }
        }
    }

    // MARK: - Inspection

    func info(_ id: UInt32) -> IEvoCreatureInfo? {
        withWorld { w in
            var out = IEvoCreatureInfo()
            return ievo_creature_info(w, id, &out) == 1 ? out : nil
        }
    }

    func body(_ id: UInt32) -> (segments: [IEvoSegment], look: IEvoLook) {
        withWorld { w in
            var look = IEvoLook()
            let segments = Array<IEvoSegment>(unsafeUninitializedCapacity: 32) { buffer, count in
                count = Int(ievo_body_preview(w, id, buffer.baseAddress, 32, &look))
            }
            return (segments, look)
        }
    }

    /// Shapes the environment, never a species.
    func startEvent(_ type: UInt32) {
        let x = cameraX
        withWorld { ievo_start_event($0, type, x) }
    }

    func ancestors(_ id: UInt32) -> [UInt32] {
        withWorld { w in
            Array(unsafeUninitializedCapacity: 400) { buffer, count in
                count = Int(ievo_ancestors(w, id, buffer.baseAddress, 400))
            }
        }
    }

    func genomeText(_ id: UInt32) -> String {
        withWorld { w in
            var buffer = [CChar](repeating: 0, count: 8000)
            _ = ievo_genome_text(w, id, &buffer, Int32(buffer.count))
            return String(cString: buffer)
        }
    }

    func brain(_ id: UInt32, segment: Int) -> (nodes: [IEvoNode], links: [IEvoLink]) {
        withWorld { w in
            var nodes = [IEvoNode](repeating: IEvoNode(), count: 64)
            var links = [IEvoLink](repeating: IEvoLink(), count: 160)
            var linkCount: Int32 = 0
            let n = ievo_brain(w, id, Int32(segment), &nodes, 64, &links, 160, &linkCount)
            return (Array(nodes.prefix(Int(n))), Array(links.prefix(Int(linkCount))))
        }
    }

    func history() -> [IEvoSample] {
        withWorld { w in
            Array(unsafeUninitializedCapacity: 1100) { buffer, count in
                count = Int(ievo_history(w, buffer.baseAddress, 1100))
            }
        }
    }

    func speciesList() -> [IEvoSpecies] {
        withWorld { w in
            Array(unsafeUninitializedCapacity: 1024) { buffer, count in
                count = Int(ievo_species(w, buffer.baseAddress, 1024))
            }
        }
    }

    func mutationStats() -> [Float] {
        withWorld { w in
            var out = [Float](repeating: 0, count: 20)
            ievo_mutation_stats(w, &out)
            return out
        }
    }
}

extension IEvoCreatureInfo {
    var behaviourText: String {
        withUnsafeBytes(of: behaviour) { raw in
            String(decoding: raw.prefix { $0 != 0 }, as: UTF8.self)
        }
    }
}
