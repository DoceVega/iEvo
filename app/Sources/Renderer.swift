import MetalKit
import SwiftUI
import simd

struct Camera {
    var x: Float = 40
    var y: Float = 2
    var pointsPerMetre: Float = 45
}

/// Shared between gestures and the renderer (main thread only).
final class CameraBox {
    var camera = Camera()
}

// These mirror the structs in Shaders.metal.
private struct Shape {
    var a: SIMD2<Float>
    var b: SIMD2<Float>
    var radius: Float
    var pad: Float = 0
    var color: SIMD4<Float>
}

private struct FlatVertex {
    var position: SIMD2<Float>
    var pad = SIMD2<Float>(0, 0)
    var color: SIMD4<Float>
}

private struct SkinSegment {
    var a: SIMD2<Float>
    var b: SIMD2<Float>
    var ra: Float
    var rb: Float
    var armor: Float
    var coat: Float
}

private struct SkinBody {
    var lo: SIMD2<Float>
    var hi: SIMD2<Float>
    var color: SIMD4<Float>
    var accent: SIMD4<Float>
    var first: UInt32
    var count: UInt32
    var seed: Float
    var light: Float
}

private struct ViewUniform {
    var camera: SIMD2<Float>
    var scale: SIMD2<Float>
}

private struct SkyUniform {
    var camera: SIMD2<Float>
    var size: SIMD2<Float>
    var daylight: Float
    var phase: Float
    var time: Float
    var overcast: Float
    var land: SIMD4<Float>
}

func hsv(_ h: Float, _ s: Float, _ v: Float) -> SIMD3<Float> {
    let k = SIMD3<Float>(5, 3, 1)
    var out = SIMD3<Float>()
    for i in 0..<3 {
        let t = (k[i] + h * 6).truncatingRemainder(dividingBy: 6)
        out[i] = v - v * s * max(0, min(min(t, 4 - t), 1))
    }
    return out
}

/// Ground colours per biome, in the order of the core's enum.
let biomeGround: [SIMD3<Float>] = [
    SIMD3(0.33, 0.55, 0.23), SIMD3(0.45, 0.40, 0.28), SIMD3(0.55, 0.45, 0.37), SIMD3(0.90, 0.93, 0.97),
    SIMD3(0.36, 0.36, 0.32), SIMD3(0.85, 0.70, 0.40), SIMD3(0.20, 0.38, 0.19),
]
let biomeNames = ["Meadow", "Lake", "Cliffs", "Snowfields", "Deep sea", "Desert", "Forest"]

private func rgba(_ c: SIMD3<Float>, _ a: Float = 1) -> SIMD4<Float> { SIMD4(c.x, c.y, c.z, a) }

private func noise(_ n: Int) -> Float {
    var x = UInt32(truncatingIfNeeded: n) &* 2654435761
    x ^= x >> 15
    x &*= 2246822519
    x ^= x >> 13
    return Float(x % 1000) / 1000
}

/// Turns simulation data into shapes. Everything drawn about an animal comes from its
/// genes or its state.
private struct SceneShapes {
    var sceneryBack: [FlatVertex] = []
    var plants: [Shape] = []
    var wings: [FlatVertex] = []
    var skins: [SkinBody] = []
    var skinSegments: [SkinSegment] = []
    var trim: [FlatVertex] = []       // spines, fangs, claws, crests
    var features: [Shape] = []        // eyes, mouths, wounds
    var front: [FlatVertex] = []      // water
    var weather: [Shape] = []

    mutating func triangle(_ list: WritableKeyPath<SceneShapes, [FlatVertex]>, _ a: SIMD2<Float>, _ b: SIMD2<Float>,
                           _ c: SIMD2<Float>, _ color: SIMD4<Float>) {
        self[keyPath: list].append(FlatVertex(position: a, color: color))
        self[keyPath: list].append(FlatVertex(position: b, color: color))
        self[keyPath: list].append(FlatVertex(position: c, color: color))
    }

    mutating func quad(_ list: WritableKeyPath<SceneShapes, [FlatVertex]>, _ p: [SIMD2<Float>],
                       _ c0: SIMD4<Float>, _ c1: SIMD4<Float>) {
        let v = [FlatVertex(position: p[0], color: c0), FlatVertex(position: p[1], color: c0),
                 FlatVertex(position: p[2], color: c1), FlatVertex(position: p[3], color: c1)]
        self[keyPath: list].append(contentsOf: [v[0], v[1], v[2], v[1], v[3], v[2]])
    }

    mutating func dot(_ p: SIMD2<Float>, _ radius: Float, _ color: SIMD4<Float>) {
        features.append(Shape(a: p, b: p, radius: radius, color: color))
    }

    mutating func creature(_ look: IEvoLook, _ segments: ArraySlice<IEvoSegment>, offset: Float, px: Float,
                           light: Float, time: Float, selected: Bool) {
        guard !segments.isEmpty else { return }
        let seed = Float(look.id % 977) / 977
        var base = hsv(look.hue, look.saturation, look.value)
        if look.sick != 0 { base = simd_mix(base, SIMD3(0.55, 0.75, 0.2), SIMD3(repeating: 0.45)) }
        let belly = simd_mix(base, SIMD3(1.0, 0.95, 0.82), SIMD3(repeating: 0.55))
        let dark = base * 0.35 * light
        let first = UInt32(skinSegments.count)
        var lo = SIMD2<Float>(1e9, 1e9), hi = SIMD2<Float>(-1e9, -1e9)
        var biggest: Float = 0
        func add(_ s: SkinSegment) {
            skinSegments.append(s)
            let r = max(s.ra, s.rb) * 1.7 + px * 6
            lo = simd_min(lo, simd_min(s.a, s.b) - SIMD2(r, r))
            hi = simd_max(hi, simd_max(s.a, s.b) + SIMD2(r, r))
            biggest = max(biggest, max(s.ra, s.rb))
        }
        let minimum = px * 1.3
        for s in segments {
            let a = SIMD2<Float>(s.ax + offset, s.ay), b = SIMD2<Float>(s.bx + offset, s.by)
            // Stored fat rounds the body out.
            let plump = 1 + 0.45 * look.fat * look.energy
            add(SkinSegment(a: a, b: b, ra: max(s.ra * plump, minimum), rb: max(s.rb * plump, minimum),
                            armor: s.armor, coat: s.coat))
        }

        let head = segments[segments.startIndex]
        let mouth = SIMD2<Float>(head.ax + offset, head.ay)
        let neck = SIMD2<Float>(head.bx + offset, head.by)
        var forward = mouth - neck
        forward = simd_length(forward) > 1e-4 ? simd_normalize(forward) : SIMD2(look.facing != 0 ? 1 : -1, 0)
        var up = SIMD2<Float>(-forward.y, forward.x)
        if up.y < 0 { up = -up }
        // Juveniles have proportionally bigger heads.
        let young = 1 + (1 - look.growth) * 0.9
        let headRadius = max(head.ra * 1.3 * young, minimum * 1.6)
        add(SkinSegment(a: mouth, b: mouth - forward * headRadius * 0.4, ra: headRadius, rb: headRadius * 0.95,
                        armor: head.armor, coat: head.coat * 0.6))

        skins.append(SkinBody(lo: lo, hi: hi, color: rgba(base, look.pattern),
                              accent: rgba(belly, selected ? 1 : 0), first: first,
                              count: UInt32(skinSegments.count) - first, seed: seed, light: light))

        let detail = biggest > px * 2.5
        for (n, s) in segments.enumerated() {
            let a = SIMD2<Float>(s.ax + offset, s.ay), b = SIMD2<Float>(s.bx + offset, s.by)
            let axis = b - a
            let length = max(simd_length(axis), 1e-4)
            let t = axis / length
            var side = SIMD2<Float>(-t.y, t.x)
            if side.y < 0 { side = -side }
            if s.span > 0.03 {
                // Membrane on ribs; the tip rises and falls with the stroke.
                let lift = s.span * (0.55 * sin(s.flap) + 0.12)
                let tipA = a + SIMD2(-t.x * s.span * 0.15, lift)
                let tipB = b + SIMD2(t.x * s.span * 0.1, lift * 0.55)
                let skin = rgba(simd_mix(base, SIMD3(0.9, 0.55, 0.5), SIMD3(repeating: 0.3)) * light, 0.6)
                triangle(\.wings, a, tipA, tipB, skin)
                triangle(\.wings, a, tipB, b, skin)
                for tip in [tipA, (tipA + tipB) / 2, tipB] {
                    let root = (a + b) / 2
                    let w = SIMD2<Float>(-(tip - root).y, (tip - root).x)
                    let n = simd_length(w) > 1e-4 ? simd_normalize(w) * max(px, s.ra * 0.14) : .zero
                    triangle(\.wings, root + n, tip, root - n, rgba(dark, 0.9))
                }
            }
            guard detail else { continue }
            if s.spike > 0.05 {
                let count = max(1, min(6, Int(length / 0.07)))
                for k in 0..<count {
                    let u = (Float(k) + 0.5) / Float(count)
                    let r = s.ra + (s.rb - s.ra) * u
                    let root = a + t * (length * u) + side * r * 0.7
                    let tip = root + side * (0.03 + 0.14 * s.spike) - forward * 0.04 * s.spike
                    triangle(\.trim, root - t * r * 0.35, tip, root + t * r * 0.35,
                             rgba(SIMD3(0.93, 0.88, 0.74) * light))
                }
            }
            if s.flags & 2 != 0 && n != 0 && s.grip > 0.6 {
                let claw = 0.02 + 0.03 * s.grip
                for k in -1...1 {
                    let dir = simd_normalize(t + side * Float(k) * 0.6)
                    triangle(\.trim, b + side * s.rb * 0.4, b + dir * (s.rb + claw), b - side * s.rb * 0.4,
                             rgba(SIMD3(0.16, 0.13, 0.12) * light))
                }
            }
        }

        // Ornamental crest.
        if look.display > 0.12 && detail {
            let bright = hsv(look.hue + 0.45, 0.85, 1.0) * light
            let feathers = 3 + Int(look.display * 4)
            for k in 0..<feathers {
                let u = Float(k) / Float(feathers - 1) - 0.5
                let dir = simd_normalize(up - forward * (0.5 + u))
                let root = mouth - forward * headRadius * 0.4 + up * headRadius * 0.6
                let tip = root + dir * (headRadius * (0.6 + 2.4 * look.display))
                triangle(\.trim, root - forward * headRadius * 0.25, tip, root + forward * headRadius * 0.25, rgba(bright, 0.92))
                dot(tip, headRadius * 0.14, rgba(bright))
            }
        }

        // Mouth: a blunt beak for plant eaters, fangs for meat eaters, larger with a stronger jaw.
        let jaw = headRadius * (0.55 + 0.75 * look.jaw)
        let lip = mouth + forward * headRadius * 0.75 - up * headRadius * 0.25
        if detail {
            if look.diet > 0.35 {
                let gape: Float = 0.35 + 0.2 * sin(time * 3 + seed * 20)
                let under = simd_normalize(forward - up * gape)
                triangle(\.trim, lip - forward * jaw * 0.4 - up * jaw * 0.15, lip + under * jaw,
                         lip - up * jaw * 0.55 - forward * jaw * 0.3, rgba(dark))
                let fang = rgba(SIMD3(1, 0.98, 0.92) * light)
                for k in 0..<3 {
                    let p = lip + forward * jaw * (0.08 + 0.24 * Float(k))
                    triangle(\.trim, p - forward * jaw * 0.09, p - up * jaw * 0.36 * look.diet, p + forward * jaw * 0.09, fang)
                }
            } else {
                let horn = rgba(SIMD3(0.86, 0.66, 0.32) * light)
                triangle(\.trim, lip + up * jaw * 0.35 - forward * jaw * 0.2, lip + forward * jaw * 0.7,
                         lip - up * jaw * 0.3 - forward * jaw * 0.2, horn)
            }
        }

        // Eyes: larger for longer sight; they shine at night if adapted to the dark.
        let eyeRadius = max(headRadius * min(0.62, 0.22 + look.eye * 0.045), px * 0.9)
        let eye = mouth + up * headRadius * 0.38 + forward * headRadius * 0.12
        if detail {
            let blink = fmod(time + seed * 11, 3.7) < 0.12
            if blink {
                features.append(Shape(a: eye - forward * eyeRadius, b: eye + forward * eyeRadius,
                                      radius: eyeRadius * 0.18, color: rgba(dark)))
            } else {
                dot(eye, eyeRadius * 1.12, rgba(dark))
                let glow = look.night * max(0, 1 - light) * 2.2
                let white = simd_mix(SIMD3<Float>(0.97, 0.97, 0.94) * light, SIMD3(0.75, 1.0, 0.45),
                                     SIMD3(repeating: min(1, glow)))
                dot(eye, eyeRadius, rgba(white))
                dot(eye + forward * eyeRadius * 0.3, eyeRadius * 0.52, rgba(SIMD3(0.04, 0.03, 0.05)))
                dot(eye + forward * eyeRadius * 0.45 + up * eyeRadius * 0.25, eyeRadius * 0.17, SIMD4(1, 1, 1, 0.9))
            }
        } else {
            dot(eye, eyeRadius, SIMD4(0.03, 0.02, 0.04, 1))
        }

        if look.health < 0.75 && detail {
            for (n, s) in segments.enumerated() where noise(Int(look.id) &* 31 &+ n) > look.health {
                let p = SIMD2<Float>((s.ax + s.bx) / 2 + offset, (s.ay + s.by) / 2)
                features.append(Shape(a: p - forward * s.ra * 0.4, b: p + forward * s.ra * 0.3 - up * s.ra * 0.3,
                                      radius: s.ra * 0.14, color: SIMD4(0.65, 0.05, 0.05, 0.9)))
            }
        }
    }

    mutating func plant(_ p: IEvoPlant, x: Float, light: Float, snow: Bool, time: Float, px: Float) {
        let height = max(p.top - p.ground, 0.03)
        let base = SIMD2<Float>(x, p.ground)
        let n = Int(p.x * 91)
        let sway = (p.submerged != 0 ? 0.12 : 0.03) * sin(time * 1.3 + p.x * 2) * min(height, 1.2)
        let tip = SIMD2<Float>(x + sway + (noise(n) - 0.5) * height * 0.25, p.top)
        var leaf = hsv(p.hue, 0.65, 0.75)
        if p.submerged != 0 { leaf = hsv(p.hue + 0.12, 0.7, 0.62) }
        // Toxic plants warn with purple; tough ones turn woody.
        leaf = simd_mix(leaf, SIMD3(0.62, 0.18, 0.62), SIMD3(repeating: min(1, p.tough * 0 + p.toxin * 1.6)))
        leaf = simd_mix(leaf, SIMD3(0.42, 0.40, 0.18), SIMD3(repeating: p.tough * 0.6))
        if snow { leaf = simd_mix(leaf, SIMD3(0.85, 0.92, 0.95), SIMD3(repeating: 0.35)) }
        let stem = simd_mix(SIMD3(0.28, 0.45, 0.18), SIMD3(0.40, 0.27, 0.16), SIMD3(repeating: min(1, p.tough * 1.5))) * light
        let thick = max(0.008 + 0.03 * p.tough * min(height, 1.5), px * 0.5)
        plants.append(Shape(a: base, b: tip, radius: thick, color: rgba(stem)))
        let full = 0.35 + 0.65 * p.energy
        let size = max((0.025 + 0.05 * min(height, 1)) * full, px * 0.8)
        let leaves = height > 0.6 ? 7 : height > 0.25 ? 4 : 2
        for k in 0..<leaves {
            let u = 0.55 + 0.45 * noise(n &+ k &* 7)
            let side: Float = k % 2 == 0 ? 1 : -1
            let at = base + (tip - base) * u
            let reach = side * size * (1.3 + 2.2 * noise(n &+ k))
            let end = at + SIMD2(reach, size * (noise(n &+ k &* 13) - 0.2) * 1.6)
            plants.append(Shape(a: at, b: end, radius: size * 0.62, color: rgba(leaf * light * (0.82 + 0.3 * noise(k &+ n)))))
        }
        plants.append(Shape(a: tip, b: tip, radius: size, color: rgba(leaf * light * 1.1)))
        if p.toxin > 0.25 {
            plants.append(Shape(a: tip, b: tip, radius: size * 0.45, color: rgba(SIMD3(0.95, 0.25, 0.3) * light)))
        }
    }
}

final class Renderer: NSObject, MTKViewDelegate {
    let device: MTLDevice
    private let queue: MTLCommandQueue
    private let shapePipeline: MTLRenderPipelineState
    private let flatPipeline: MTLRenderPipelineState
    private let skinPipeline: MTLRenderPipelineState
    private let skyPipeline: MTLRenderPipelineState
    private let engine: SimEngine
    private let box: CameraBox?
    /// When set, only this creature's body is drawn (inspector close-up).
    var portrait: UInt32 = 0
    private let start = Date()

    init?(engine: SimEngine, box: CameraBox?) {
        guard let device = MTLCreateSystemDefaultDevice(),
              let queue = device.makeCommandQueue(),
              let library = device.makeDefaultLibrary() else { return nil }
        self.device = device
        self.queue = queue
        self.engine = engine
        self.box = box
        func pipeline(_ name: String) -> MTLRenderPipelineState? {
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = library.makeFunction(name: name + "_vertex")
            d.fragmentFunction = library.makeFunction(name: name + "_fragment")
            let c = d.colorAttachments[0]!
            c.pixelFormat = .bgra8Unorm
            c.isBlendingEnabled = true
            c.sourceRGBBlendFactor = .sourceAlpha
            c.destinationRGBBlendFactor = .oneMinusSourceAlpha
            c.sourceAlphaBlendFactor = .one
            c.destinationAlphaBlendFactor = .oneMinusSourceAlpha
            return try? device.makeRenderPipelineState(descriptor: d)
        }
        guard let a = pipeline("capsule"), let b = pipeline("flat"),
              let c = pipeline("skin"), let d = pipeline("sky") else { return nil }
        shapePipeline = a
        flatPipeline = b
        skinPipeline = c
        skyPipeline = d
        super.init()
    }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {}

    func draw(in view: MTKView) {
        guard let pass = view.currentRenderPassDescriptor,
              let drawable = view.currentDrawable,
              let command = queue.makeCommandBuffer(),
              let encoder = command.makeRenderCommandEncoder(descriptor: pass) else { return }
        let time = Float(Date().timeIntervalSince(start))
        let size = view.bounds.size
        var scene = SceneShapes()
        var uniform = ViewUniform(camera: .zero, scale: SIMD2(1, 1))
        var sky: SkyUniform?
        if portrait != 0 {
            drawPortrait(into: &scene, uniform: &uniform, size: size, time: time)
        } else {
            sky = drawWorld(into: &scene, uniform: &uniform, size: size, time: time)
        }

        func buffer<T>(_ list: [T]) -> MTLBuffer? {
            list.isEmpty ? nil : device.makeBuffer(bytes: list, length: list.count * MemoryLayout<T>.stride)
        }
        func flat(_ list: [FlatVertex]) {
            guard let b = buffer(list) else { return }
            encoder.setRenderPipelineState(flatPipeline)
            encoder.setVertexBuffer(b, offset: 0, index: 0)
            encoder.setVertexBytes(&uniform, length: MemoryLayout<ViewUniform>.stride, index: 1)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: list.count)
        }
        func shapes(_ list: [Shape]) {
            guard let b = buffer(list) else { return }
            encoder.setRenderPipelineState(shapePipeline)
            encoder.setVertexBuffer(b, offset: 0, index: 0)
            encoder.setVertexBytes(&uniform, length: MemoryLayout<ViewUniform>.stride, index: 1)
            encoder.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4, instanceCount: list.count)
        }

        if var sky {
            encoder.setRenderPipelineState(skyPipeline)
            encoder.setFragmentBytes(&sky, length: MemoryLayout<SkyUniform>.stride, index: 0)
            encoder.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4)
        }
        flat(scene.sceneryBack)
        shapes(scene.plants)
        flat(scene.wings)
        if let bodies = buffer(scene.skins), let segments = buffer(scene.skinSegments) {
            encoder.setRenderPipelineState(skinPipeline)
            encoder.setVertexBuffer(bodies, offset: 0, index: 0)
            encoder.setVertexBytes(&uniform, length: MemoryLayout<ViewUniform>.stride, index: 1)
            encoder.setFragmentBuffer(bodies, offset: 0, index: 0)
            encoder.setFragmentBuffer(segments, offset: 0, index: 1)
            encoder.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4,
                                   instanceCount: scene.skins.count)
        }
        flat(scene.trim)
        shapes(scene.features)
        flat(scene.front)
        shapes(scene.weather)

        encoder.endEncoding()
        command.present(drawable)
        command.commit()
    }

    private func drawPortrait(into scene: inout SceneShapes, uniform: inout ViewUniform, size: CGSize, time: Float) {
        let (segments, look) = engine.body(portrait)
        guard !segments.isEmpty else { return }
        let xs = segments.flatMap { [$0.ax, $0.bx] }, ys = segments.flatMap { [$0.ay, $0.by] }
        let minX = xs.min()!, maxX = xs.max()!, minY = ys.min()!, maxY = ys.max()!
        let spanX = maxX - minX + 0.5, spanY = maxY - minY + 0.5
        let ppm = min(Float(size.width) / spanX, Float(size.height) / spanY)
        let halfW = Float(size.width) / ppm / 2, halfH = Float(size.height) / ppm / 2
        uniform = ViewUniform(camera: SIMD2((minX + maxX) / 2, (minY + maxY) / 2), scale: SIMD2(1 / halfW, 1 / halfH))
        scene.creature(look, segments[...], offset: 0, px: 1 / ppm / 2, light: 1, time: time, selected: false)
    }

    private func drawWorld(into scene: inout SceneShapes, uniform: inout ViewUniform, size: CGSize, time: Float) -> SkyUniform {
        let shot = engine.snapshot()
        let width = shot.worldWidth
        func wrap(_ d: Float) -> Float { d - width * (d / width + 0.5).rounded(.down) }
        guard let box else { return SkyUniform(camera: .zero, size: SIMD2(1, 1), daylight: 1, phase: 0.25, time: 0, overcast: 0, land: .zero) }

        if engine.follow, let target = shot.looks.first(where: { $0.id == engine.selected }) {
            box.camera.x += wrap(target.x - box.camera.x) * 0.15
            box.camera.y += (target.y - box.camera.y) * 0.1
        }
        box.camera.x -= width * (box.camera.x / width).rounded(.down)
        let cam = box.camera
        let ppm = cam.pointsPerMetre
        let px = 1 / ppm / 2
        let halfW = max(Float(size.width) / ppm / 2, 0.001)
        let halfH = max(Float(size.height) / ppm / 2, 0.001)
        // Positions are sent relative to the camera, which also handles world wrap-around.
        uniform = ViewUniform(camera: SIMD2(0, cam.y), scale: SIMD2(1 / halfW, 1 / halfH))

        let climate = shot.climate
        let light = 0.35 + 0.65 * climate.daylight
        func region(_ x: Float) -> IEvoRegion? {
            let w = x - width * (x / width).rounded(.down)
            return shot.regions.first { w >= $0.from && w < $0.to }
        }
        let here = region(cam.x)
        let biome = Int(here?.biome ?? 0)
        let strength = climate.eventStrength

        let cells = shot.terrain.count
        if cells > 0 {
            let cell = width / Float(cells)
            let first = Int(((cam.x - halfW) / cell).rounded(.down)) - 1
            let count = min(cells, Int(halfW * 2 / cell) + 4)
            let bottom = cam.y - halfH - 1
            // Draw wider strips when zoomed far out.
            let step = max(1, Int(2 / (ppm * cell)))
            var k = 0
            while k < count {
                let i = ((first + k) % cells + cells) % cells
                let j = (i + step) % cells
                let x0 = Float(first + k) * cell - cam.x
                let x1 = x0 + cell * Float(step)
                let h0 = shot.terrain[i], h1 = shot.terrain[j]
                let b = Int(region(Float(first + k) * cell)?.biome ?? 0)
                var ground = biomeGround[min(b, 6)]
                if climate.event == 3 { ground = simd_mix(ground, SIMD3(0.62, 0.48, 0.26), SIMD3(repeating: strength * 0.7)) }
                if climate.event == 1 { ground = simd_mix(ground, SIMD3(0.9, 0.95, 1.0), SIMD3(repeating: strength * 0.8)) }
                ground *= light
                let soil = SIMD3<Float>(0.24, 0.17, 0.12) * light
                scene.quad(\.sceneryBack, [SIMD2(x0, h0), SIMD2(x1, h1), SIMD2(x0, h0 - 0.16), SIMD2(x1, h1 - 0.16)],
                           rgba(ground), rgba(ground * 0.75))
                scene.quad(\.sceneryBack, [SIMD2(x0, h0 - 0.16), SIMD2(x1, h1 - 0.16), SIMD2(x0, bottom), SIMD2(x1, bottom)],
                           rgba(soil), rgba(soil * 0.25))
                if ppm > 30 {
                    let n = first + k
                    for s in 0..<2 {
                        let u = noise(n &* 3 &+ s)
                        let p = SIMD2<Float>(x0 + u * (x1 - x0), h0 + (h1 - h0) * u - 0.04 - noise(n &+ s &* 5) * 0.8)
                        scene.plants.append(Shape(a: p, b: p, radius: 0.012 + 0.03 * noise(n &* 11 &+ s),
                                                  color: rgba(soil * (1.25 + 0.5 * u), 0.8)))
                    }
                }
                let water = climate.water
                if h0 < water || h1 < water {
                    scene.quad(\.front, [SIMD2(x0, water), SIMD2(x1, water), SIMD2(x0, min(h0, water)), SIMD2(x1, min(h1, water))],
                               SIMD4(0.25 * light, 0.62 * light, 0.85 * light, 0.24), SIMD4(0.02, 0.10, 0.28, 0.55))
                    let wave = water + 0.03 * sin(Float(first + k) * 0.9 + time * 2)
                    let next = water + 0.03 * sin(Float(first + k + step) * 0.9 + time * 2)
                    scene.weather.append(Shape(a: SIMD2(x0, wave), b: SIMD2(x1, next), radius: max(0.012, px),
                                               color: SIMD4(0.8 * light, 0.95 * light, light, 0.55)))
                }
                k += step
            }
        }

        let visible = halfW + 2
        for p in shot.plants {
            let x = wrap(p.x - cam.x)
            if abs(x) > visible || p.top < cam.y - halfH - 1 { continue }
            let snowy = region(p.x)?.biome == 3 || climate.event == 1
            if ppm < 14 {
                scene.plants.append(Shape(a: SIMD2(x, p.ground), b: SIMD2(x, p.top), radius: max(0.04, px),
                                          color: rgba(hsv(p.hue, 0.6, 0.6) * light)))
            } else {
                scene.plant(p, x: x, light: light, snow: snowy, time: time, px: px)
            }
        }
        for f in shot.food {
            let x = wrap(f.x - cam.x)
            if abs(x) > halfW + 1 { continue }
            let p = SIMD2<Float>(x, f.y)
            if f.type == 0 {
                // Carrion.
                let meat = rgba(SIMD3(0.70, 0.22, 0.20) * light), bone = rgba(SIMD3(0.92, 0.88, 0.80) * light)
                scene.plants.append(Shape(a: p - SIMD2(0.08, 0), b: p + SIMD2(0.08, 0.01), radius: max(0.055, px), color: meat))
                scene.plants.append(Shape(a: p + SIMD2(-0.03, 0.03), b: p + SIMD2(0.09, 0.09), radius: 0.015, color: bone))
            } else {
                let q = p + SIMD2(0, 0.05 * sin(time * 2 + f.x))
                scene.plants.append(Shape(a: q, b: q, radius: max(0.11, px * 3), color: SIMD4(1, 0.95, 0.55, 0.18)))
                scene.plants.append(Shape(a: q, b: q, radius: max(0.04, px), color: SIMD4(1, 0.95, 0.6, 1)))
            }
        }

        let segments = shot.segments
        for look in shot.looks {
            let x = wrap(look.x - cam.x)
            if abs(x) > halfW + 4 { continue }
            let first = Int(look.first), count = Int(look.count)
            guard first + count <= segments.count else { continue }
            scene.creature(look, segments[first..<first + count], offset: x - look.x, px: px, light: light,
                           time: time, selected: look.id == engine.selected)
        }

        // Weather: snow where it freezes, rain during floods, embers in fires, dust in drought.
        func fall(_ count: Int, speed: Float, slant: Float, length: Float, radius: Float, color: SIMD4<Float>) {
            for k in 0..<count {
                let u = noise(k &* 17 &+ 3), v = noise(k &* 29 &+ 11)
                var x = u * halfW * 2 - halfW + time * slant - cam.x
                x -= halfW * 2 * (x / (halfW * 2) + 0.5).rounded(.down)
                var y = v * halfH * 2 - time * speed - cam.y
                y -= halfH * 2 * (y / (halfH * 2) + 0.5).rounded(.down)
                let p = SIMD2<Float>(x, cam.y + y)
                scene.weather.append(Shape(a: p, b: p + SIMD2(-slant, speed) * length, radius: max(radius, px * 0.6), color: color))
            }
        }
        var overcast: Float = 0
        if shot.temperature < 0 {
            fall(Int(min(140, 30 - shot.temperature * 8)), speed: 1.1, slant: 0.5, length: 0, radius: 0.022, color: SIMD4(1, 1, 1, 0.85))
            overcast = 0.5
        }
        if climate.event == 4 {
            fall(Int(160 * strength), speed: 9, slant: 1.5, length: 0.04, radius: 0.006, color: SIMD4(0.7, 0.82, 1, 0.55))
            overcast = strength
        }
        if climate.event == 3 || climate.event == 2 {
            fall(Int(50 * strength), speed: 0.1, slant: 2.5, length: 0.05, radius: 0.01, color: SIMD4(0.95, 0.75, 0.4, 0.35))
        }
        if climate.event == 5 {
            for k in 0..<120 {
                let x = wrap(climate.eventX + (noise(k) * 2 - 1) * climate.eventRadius * strength - cam.x)
                if abs(x) > halfW || cells == 0 { continue }
                var wx = x + cam.x
                wx -= width * (wx / width).rounded(.down)
                let ground = shot.terrain[min(cells - 1, Int(wx / width * Float(cells)))]
                if ground < climate.water { continue }
                let flicker = 0.6 + 0.4 * sin(time * 13 + Float(k))
                let a = SIMD2<Float>(x, ground)
                scene.weather.append(Shape(a: a, b: a + SIMD2(0.08 * sin(time * 7 + Float(k)), 0.45 * flicker),
                                           radius: 0.09 * flicker, color: SIMD4(1, 0.45 + 0.3 * flicker, 0.08, 0.8)))
            }
            overcast = max(overcast, 0.4 * strength)
        }

        return SkyUniform(camera: SIMD2(cam.x, cam.y), size: SIMD2(halfW, halfH), daylight: climate.daylight,
                          phase: climate.dayPhase, time: time, overcast: overcast,
                          land: rgba(biomeGround[min(biome, 6)]))
    }
}

struct WorldMetalView: UIViewRepresentable {
    let engine: SimEngine
    var box: CameraBox? = nil
    var portrait: UInt32 = 0

    func makeCoordinator() -> Coordinator { Coordinator() }

    final class Coordinator {
        var renderer: Renderer?
    }

    func makeUIView(context: Context) -> MTKView {
        let view = MTKView()
        context.coordinator.renderer = Renderer(engine: engine, box: box)
        context.coordinator.renderer?.portrait = portrait
        view.device = context.coordinator.renderer?.device
        view.delegate = context.coordinator.renderer
        view.colorPixelFormat = .bgra8Unorm
        view.clearColor = portrait != 0 ? MTLClearColor(red: 0.16, green: 0.22, blue: 0.28, alpha: 1)
                                        : MTLClearColor(red: 0.035, green: 0.05, blue: 0.09, alpha: 1)
        view.preferredFramesPerSecond = portrait != 0 ? 20 : 60
        view.isUserInteractionEnabled = false
        return view
    }

    func updateUIView(_ uiView: MTKView, context: Context) {
        context.coordinator.renderer?.portrait = portrait
    }
}
