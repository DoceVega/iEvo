import MetalKit
import SwiftUI
import simd

struct Camera {
    var x: Float = 24
    var y: Float = 2
    var pointsPerMetre: Float = 40
}

/// Shared between gestures and the renderer (main thread only).
final class CameraBox {
    var camera = Camera()
}

private struct Capsule {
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

private struct ViewUniform {
    var camera: SIMD2<Float>
    var scale: SIMD2<Float>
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

final class Renderer: NSObject, MTKViewDelegate {
    let device: MTLDevice
    private let queue: MTLCommandQueue
    private let capsulePipeline: MTLRenderPipelineState
    private let flatPipeline: MTLRenderPipelineState
    private let engine: SimEngine
    private let box: CameraBox

    init?(engine: SimEngine, box: CameraBox) {
        guard let device = MTLCreateSystemDefaultDevice(),
              let queue = device.makeCommandQueue(),
              let library = device.makeDefaultLibrary() else { return nil }
        self.device = device
        self.queue = queue
        self.engine = engine
        self.box = box
        func pipeline(_ vertex: String, _ fragment: String) -> MTLRenderPipelineState? {
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = library.makeFunction(name: vertex)
            d.fragmentFunction = library.makeFunction(name: fragment)
            let c = d.colorAttachments[0]!
            c.pixelFormat = .bgra8Unorm
            c.isBlendingEnabled = true
            c.sourceRGBBlendFactor = .sourceAlpha
            c.destinationRGBBlendFactor = .oneMinusSourceAlpha
            c.sourceAlphaBlendFactor = .one
            c.destinationAlphaBlendFactor = .oneMinusSourceAlpha
            return try? device.makeRenderPipelineState(descriptor: d)
        }
        guard let a = pipeline("capsule_vertex", "capsule_fragment"),
              let b = pipeline("flat_vertex", "flat_fragment") else { return nil }
        capsulePipeline = a
        flatPipeline = b
        super.init()
    }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {}

    func draw(in view: MTKView) {
        guard let pass = view.currentRenderPassDescriptor,
              let drawable = view.currentDrawable,
              let command = queue.makeCommandBuffer(),
              let encoder = command.makeRenderCommandEncoder(descriptor: pass) else { return }
        let shot = engine.snapshot()
        let size = view.bounds.size
        let width = shot.worldWidth
        func wrap(_ d: Float) -> Float { d - width * (d / width + 0.5).rounded(.down) }

        if engine.follow, let target = shot.briefs.first(where: { $0.id == engine.selected }) {
            box.camera.x += wrap(target.x - box.camera.x) * 0.15
            box.camera.y += (target.y - box.camera.y) * 0.1
        }
        let cam = box.camera
        let ppm = cam.pointsPerMetre
        let halfW = Float(size.width) / ppm / 2
        let halfH = Float(size.height) / ppm / 2
        // Positions are sent relative to the camera, which also handles world wrap-around.
        var uniform = ViewUniform(camera: SIMD2(0, cam.y), scale: SIMD2(1 / max(halfW, 0.001), 1 / max(halfH, 0.001)))

        var back: [FlatVertex] = []
        var front: [FlatVertex] = []
        var capsules: [Capsule] = []
        func quad(_ list: inout [FlatVertex], _ p: [SIMD2<Float>], _ c0: SIMD4<Float>, _ c1: SIMD4<Float>) {
            let v = [FlatVertex(position: p[0], color: c0), FlatVertex(position: p[1], color: c0),
                     FlatVertex(position: p[2], color: c1), FlatVertex(position: p[3], color: c1)]
            list.append(contentsOf: [v[0], v[1], v[2], v[1], v[3], v[2]])
        }

        let cells = shot.terrain.count
        if cells > 0 {
            let cell = width / Float(cells)
            let first = Int(((cam.x - halfW) / cell).rounded(.down)) - 1
            let count = min(cells, Int(halfW * 2 / cell) + 4)
            let bottom = cam.y - halfH - 1
            for k in 0..<count {
                let i = ((first + k) % cells + cells) % cells
                let j = (i + 1) % cells
                let x0 = Float(first + k) * cell - cam.x
                let h0 = shot.terrain[i], h1 = shot.terrain[j]
                quad(&back, [SIMD2(x0, h0), SIMD2(x0 + cell, h1), SIMD2(x0, bottom), SIMD2(x0 + cell, bottom)],
                     SIMD4(0.20, 0.27, 0.22, 1), SIMD4(0.05, 0.07, 0.08, 1))
                capsules.append(Capsule(a: SIMD2(x0, h0), b: SIMD2(x0 + cell, h1), radius: 0.025,
                                        color: SIMD4(0.36, 0.50, 0.36, 1)))
                if h0 < 0 || h1 < 0 {
                    quad(&front, [SIMD2(x0, 0), SIMD2(x0 + cell, 0), SIMD2(x0, h0), SIMD2(x0 + cell, h1)],
                         SIMD4(0.2, 0.5, 0.85, 0.22), SIMD4(0.05, 0.15, 0.4, 0.4))
                }
            }
        }

        let foodColors: [SIMD4<Float>] = [
            SIMD4(0.45, 0.85, 0.35, 1), SIMD4(1.0, 0.62, 0.2, 1), SIMD4(0.2, 0.8, 0.65, 1),
            SIMD4(0.95, 0.92, 0.55, 1), SIMD4(0.8, 0.25, 0.25, 1),
        ]
        let foodRadius: [Float] = [0.045, 0.09, 0.045, 0.04, 0.09]
        for f in shot.food {
            let x = wrap(f.x - cam.x)
            if abs(x) > halfW + 1 { continue }
            let type = min(Int(f.type), 4)
            let p = SIMD2<Float>(x, f.y)
            capsules.append(Capsule(a: p, b: p, radius: foodRadius[type], color: foodColors[type]))
        }

        for s in shot.segments {
            let x = wrap(s.ax - cam.x)
            if abs(x) > halfW + 2 { continue }
            let a = SIMD2<Float>(x, s.ay)
            let b = SIMD2<Float>(x + (s.bx - s.ax), s.by)
            // Carnivores lean red; hue otherwise comes from the genome.
            var rgb = hsv(s.hue, 0.55, 0.95)
            rgb = simd_mix(rgb, SIMD3(1.0, 0.25, 0.2), SIMD3(repeating: max(0, s.diet - 0.35)))
            let selected = s.creature == engine.selected
            if selected {
                capsules.append(Capsule(a: a, b: b, radius: s.radius + 3 / ppm, color: SIMD4(1, 1, 1, 0.9)))
            }
            capsules.append(Capsule(a: a, b: b, radius: max(s.radius, 1.2 / ppm), color: SIMD4(rgb, 1)))
            if s.span > 0.03 {
                // Membrane seen from the side: its tip rises and falls with the stroke.
                let tip = SIMD2<Float>(0, s.span * 0.5 * sin(s.flap) + s.span * 0.08)
                quad(&front, [a, b, a + tip, b + tip * 0.6], SIMD4(rgb, 0.55), SIMD4(rgb, 0.2))
            }
            if s.head == 1 {
                capsules.append(Capsule(a: a, b: a, radius: max(s.radius * 0.55, 1 / ppm), color: SIMD4(0.03, 0.03, 0.05, 1)))
            }
        }

        func drawFlat(_ list: [FlatVertex]) {
            guard !list.isEmpty,
                  let buffer = device.makeBuffer(bytes: list, length: list.count * MemoryLayout<FlatVertex>.stride) else { return }
            encoder.setRenderPipelineState(flatPipeline)
            encoder.setVertexBuffer(buffer, offset: 0, index: 0)
            encoder.setVertexBytes(&uniform, length: MemoryLayout<ViewUniform>.stride, index: 1)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: list.count)
        }

        drawFlat(back)
        if !capsules.isEmpty,
           let buffer = device.makeBuffer(bytes: capsules, length: capsules.count * MemoryLayout<Capsule>.stride) {
            encoder.setRenderPipelineState(capsulePipeline)
            encoder.setVertexBuffer(buffer, offset: 0, index: 0)
            encoder.setVertexBytes(&uniform, length: MemoryLayout<ViewUniform>.stride, index: 1)
            encoder.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4, instanceCount: capsules.count)
        }
        drawFlat(front)

        encoder.endEncoding()
        command.present(drawable)
        command.commit()
    }
}

struct WorldMetalView: UIViewRepresentable {
    let engine: SimEngine
    let box: CameraBox

    func makeCoordinator() -> Coordinator { Coordinator() }

    final class Coordinator {
        var renderer: Renderer?
    }

    func makeUIView(context: Context) -> MTKView {
        let view = MTKView()
        context.coordinator.renderer = Renderer(engine: engine, box: box)
        view.device = context.coordinator.renderer?.device
        view.delegate = context.coordinator.renderer
        view.colorPixelFormat = .bgra8Unorm
        view.clearColor = MTLClearColor(red: 0.035, green: 0.05, blue: 0.09, alpha: 1)
        view.preferredFramesPerSecond = 60
        view.isUserInteractionEnabled = false
        return view
    }

    func updateUIView(_ uiView: MTKView, context: Context) {}
}
