// SceneKit renderer for Conduit. Conduit's own look: enamel and metal PBR materials, wide
// sweeping elbows, flanged ends, a valve-wheel rarity and a staggered fade between screens.

import AppKit
import ConduitC
import ConduitCore
import SceneKit
import simd

public enum Finish: String, CaseIterable, Identifiable {
    case enamel = "Enamel", metal = "Metal"
    public var id: String { rawValue }
}

public struct ConduitConfig: Equatable {
    public init() {}
    public init(multiple: Bool, maxAtOnce: Int, joints: JointMode, stepsPerSecond: Double, finish: Finish, rules: Rules, rareJoint: RareJoint) {
        self.multiple = multiple; self.maxAtOnce = maxAtOnce; self.joints = joints; self.stepsPerSecond = stepsPerSecond
        self.finish = finish; self.rules = rules; self.rareJoint = rareJoint
    }
    public var multiple = true
    public var maxAtOnce = 5
    public var joints: JointMode = .mixed
    public var stepsPerSecond = 24.0
    public var finish: Finish = .enamel
    public var rules: Rules = .nt4
    public var rareJoint: RareJoint = .teapot
}

/// Conduit's own 16-colour palette: industrial enamels, chosen to sit on a dark slate background.
public let palette: [NSColor] = [
    0xC8553D, 0xE0A458, 0x2E86AB, 0x5B8E7D, 0xF4D35E, 0x8E5572, 0x3D5A80, 0xB56B45,
    0x98C1D9, 0x6A994E, 0xD1495B, 0xEDAE49, 0x00798C, 0x9A8C98, 0xC9ADA7, 0x4F6D7A,
].map { NSColor(srgbRed: CGFloat(($0 >> 16) & 0xFF) / 255, green: CGFloat(($0 >> 8) & 0xFF) / 255, blue: CGFloat($0 & 0xFF) / 255, alpha: 1) }

@MainActor
public final class PipeRenderer: NSObject {
    public let scene = SCNScene()
    private let world = SCNNode()
    private var content = SCNNode()
    private let cameraNode = SCNNode()

    private let cell: Float = 7.0               // spec §4
    private var half: Float { cell / 2 }
    private var radius: Float { cell * 0.19 }

    private var config = ConduitConfig()
    private var screen: CScreen?
    private var cycleIndex = 0
    private var timer: Timer?
    private var transitioning = false
    public var aspect: Double = 16.0 / 10.0

    private var materials: [SCNMaterial] = []
    private lazy var brass: SCNMaterial = makeMaterial(NSColor(srgbRed: 0.80, green: 0.62, blue: 0.28, alpha: 1), metal: true)
    private var geometryCache: [String: SCNGeometry] = [:]

    public override init() {
        super.init()
        scene.background.contents = Self.gradientImage(top: NSColor(srgbRed: 0.10, green: 0.12, blue: 0.16, alpha: 1),
                                                       bottom: NSColor(srgbRed: 0.02, green: 0.02, blue: 0.04, alpha: 1))
        // A dim, neutral environment: enough for reflections, not enough to wash the enamel toward pastel.
        scene.lightingEnvironment.contents = Self.gradientImage(top: NSColor(white: 0.55, alpha: 1), bottom: NSColor(white: 0.05, alpha: 1))
        scene.lightingEnvironment.intensity = 0.45

        let cam = SCNCamera()
        cam.fieldOfView = 90                    // spec §4: fovy 90°
        cam.zNear = 1
        cam.zFar = 600
        // No HDR: its auto-exposure brightened the frame and flattened the palette's saturation.
        cam.wantsHDR = false
        cameraNode.camera = cam
        cameraNode.position = SCNVector3(0, 0, 75)   // spec §4: eye 75 units back
        scene.rootNode.addChildNode(cameraNode)

        let key = SCNNode()
        key.light = SCNLight()
        key.light!.type = .directional
        key.light!.intensity = 1100
        key.eulerAngles = SCNVector3(-0.7, 0.5, 0)
        scene.rootNode.addChildNode(key)

        scene.rootNode.addChildNode(world)
        world.addChildNode(content)
        rebuildMaterials()
    }

    // MARK: Control

    public func apply(_ new: ConduitConfig) {
        let old = config
        config = new
        if old.finish != new.finish { rebuildMaterials(); geometryCache.removeAll() }
        if old.stepsPerSecond != new.stepsPerSecond || timer == nil { restartTimer() }
        if old.multiple != new.multiple || old.joints != new.joints || old.maxAtOnce != new.maxAtOnce || old.rules != new.rules || old.rareJoint != new.rareJoint { newScreen() }
    }

    public func newScreen() {
        content.removeFromParentNode()
        content = SCNNode()
        world.addChildNode(content)
        var sc = ScreenConfig()
        sc.multiple = config.multiple
        sc.maxAtOnce = config.maxAtOnce
        sc.jointMode = config.joints
        sc.paletteSize = palette.count
        sc.rules = config.rules
        sc.rareJoint = config.rareJoint
        // Hidden: `-rarityOdds 20` on the command line makes the valve wheel common, for screenshots.
        let odds = UserDefaults.standard.integer(forKey: "rarityOdds")
        if odds > 0 { sc.rarityOdds = odds }
        let grid = config.rules == .classic ? NodeGrid.classic : NodeGrid.forAspect(aspect)
        // The growth engine is the shared C core (core/engine.c), the same code as Linux, OS/2 and the web.
        screen = CScreen(nx: grid.nx, ny: grid.ny, nz: grid.nz, config: sc, cycleIndex: cycleIndex)
        cycleIndex += 1
        transitioning = false
    }

    private func restartTimer() {
        timer?.invalidate()
        timer = Timer.scheduledTimer(withTimeInterval: 1.0 / max(1, config.stepsPerSecond), repeats: true) { [weak self] _ in
            MainActor.assumeIsolated { self?.tick() }
        }
    }

    public func stop() { timer?.invalidate(); timer = nil }

    private var previewShown = false

    private func tick() {
        // Hidden: `-teapotPreview YES` shows one slowly turning teapot, for checking the model.
        if UserDefaults.standard.bool(forKey: "teapotPreview") {
            guard !previewShown else { return }
            previewShown = true
            let node = SCNNode(geometry: cached("teapot", materials[1]) { TeapotModel.geometry() })
            node.simdScale = SIMD3(repeating: 14)
            node.simdPosition = SIMD3(0, -9, 30)
            node.runAction(.repeatForever(.rotateBy(x: 0, y: .pi * 2, z: 0, duration: 12)))
            content.addChildNode(node)
            return
        }
        guard !transitioning else { return }
        guard let s = screen else { newScreen(); return }
        let events = s.step()
        for e in events { draw(e) }
        if s.finished { endScreen() }
    }

    /// Between screens: hold, fade the pipes out in random order, then turn the world 9.73° about Y (spec §7).
    private func endScreen() {
        transitioning = true
        let old = content
        for child in old.childNodes {
            child.runAction(.sequence([.wait(duration: 1.2 + Double.random(in: 0...0.9)), .fadeOut(duration: 0.35)]))
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + 2.6) { [weak self] in
            guard let self else { return }
            self.world.eulerAngles.y += CGFloat(9.73 * .pi / 180)
            self.newScreen()
        }
    }

    // MARK: Drawing

    private func position(_ n: Node) -> SIMD3<Float> {
        guard let g = screen else { return .zero }
        return SIMD3(Float(n.x) - Float(g.nx - 1) / 2, Float(n.y) - Float(g.ny - 1) / 2, Float(n.z) - Float(g.nz - 1) / 2) * cell
    }

    private func vec(_ d: Dir) -> SIMD3<Float> { let v = d.vector; return SIMD3(Float(v.x), Float(v.y), Float(v.z)) }

    private func draw(_ e: Event) {
        let mat = materials[e.material % materials.count]
        let piece = SCNNode()
        switch e.piece {
        case let .start(n, out):
            let c = position(n)
            piece.addChildNode(tube(from: c, dir: vec(out), length: half, mat))
            piece.addChildNode(flange(at: c, dir: vec(out), mat))
        case let .straight(n, d):
            let c = position(n)
            piece.addChildNode(tube(from: c - vec(d) * half, dir: vec(d), length: cell, mat))
        case let .turn(n, din, dout, joint):
            let c = position(n)
            switch joint {
            case .elbow:
                piece.addChildNode(elbow(at: c, din: vec(din), dout: vec(dout), mat))
            case .teapot:
                piece.addChildNode(tube(from: c - vec(din) * half, dir: vec(din), length: half, mat))
                piece.addChildNode(tube(from: c, dir: vec(dout), length: half, mat))
                piece.addChildNode(teapot(at: c, din: vec(din), dout: vec(dout), mat))
            case .ball, .valve:
                piece.addChildNode(tube(from: c - vec(din) * half, dir: vec(din), length: half, mat))
                piece.addChildNode(tube(from: c, dir: vec(dout), length: half, mat))
                let ball = SCNNode(geometry: cached("ball", mat) { SCNSphere(radius: CGFloat(self.radius * 1.45)) })
                ball.simdPosition = c
                piece.addChildNode(ball)
                if joint == .valve { piece.addChildNode(valveWheel(at: c, din: vec(din), dout: vec(dout))) }
            }
        case let .end(n, din):
            let c = position(n)
            piece.addChildNode(tube(from: c - vec(din) * half, dir: vec(din), length: half, mat))
            piece.addChildNode(flange(at: c, dir: vec(din), mat))
        }
        piece.opacity = 0
        piece.runAction(.fadeIn(duration: 0.12))
        content.addChildNode(piece)
    }

    /// A cylinder from `from` along the axis direction `dir`.
    private func tube(from: SIMD3<Float>, dir: SIMD3<Float>, length: Float, _ mat: SCNMaterial) -> SCNNode {
        let key = length == cell ? "tube-full" : "tube-half"
        let node = SCNNode(geometry: cached(key, mat) { SCNCylinder(radius: CGFloat(self.radius), height: CGFloat(length)) })
        node.simdOrientation = Self.rotation(fromY: dir)
        node.simdPosition = from + dir * (length / 2)
        return node
    }

    private func flange(at c: SIMD3<Float>, dir: SIMD3<Float>, _ mat: SCNMaterial) -> SCNNode {
        let node = SCNNode(geometry: cached("flange", mat) {
            let f = SCNCylinder(radius: CGFloat(self.radius * 1.35), height: CGFloat(self.radius * 0.45))
            f.radialSegmentCount = 36
            return f
        })
        node.simdOrientation = Self.rotation(fromY: dir)
        node.simdPosition = c
        return node
    }

    /// A quarter torus with a bend radius of half a cell, running from the incoming edge's midpoint to the outgoing one's.
    private func elbow(at c: SIMD3<Float>, din: SIMD3<Float>, dout: SIMD3<Float>, _ mat: SCNMaterial) -> SCNNode {
        let node = SCNNode(geometry: cached("elbow", mat) { Self.quarterTorus(bend: self.half, tube: self.radius) })
        let z = simd_cross(din, dout)
        node.simdTransform = simd_float4x4(SIMD4(din, 0), SIMD4(dout, 0), SIMD4(z, 0), SIMD4(c, 1))
        return node
    }

    /// The teapot sits on the joint with its lid along the bend's normal and its spout toward the outgoing pipe.
    private func teapot(at c: SIMD3<Float>, din: SIMD3<Float>, dout: SIMD3<Float>, _ mat: SCNMaterial) -> SCNNode {
        let node = SCNNode(geometry: cached("teapot", mat) { TeapotModel.geometry() })
        let up = simd_normalize(simd_cross(din, dout))
        let z = simd_cross(dout, up)
        let k = radius * 2.4   // big enough that the pot, not the pipe, reads at the joint
        node.simdTransform = simd_float4x4(SIMD4(dout * k, 0), SIMD4(up * k, 0), SIMD4(z * k, 0), SIMD4(c - up * (0.62 * k), 1))
        return node
    }

    private func valveWheel(at c: SIMD3<Float>, din: SIMD3<Float>, dout: SIMD3<Float>) -> SCNNode {
        let wheel = SCNNode()
        let ring = SCNNode(geometry: SCNTorus(ringRadius: CGFloat(radius * 2.4), pipeRadius: CGFloat(radius * 0.28)))
        ring.geometry?.firstMaterial = brass
        wheel.addChildNode(ring)
        for k in 0..<3 {
            let spoke = SCNNode(geometry: SCNCylinder(radius: CGFloat(radius * 0.18), height: CGFloat(radius * 4.8)))
            spoke.geometry?.firstMaterial = brass
            spoke.eulerAngles = SCNVector3(CGFloat.pi / 2, 0, 0)
            let holder = SCNNode()
            holder.eulerAngles.y = CGFloat(Float(k) * .pi / 3)
            holder.addChildNode(spoke)
            wheel.addChildNode(holder)
        }
        // Stand the wheel on a stem along the axis that is neither the incoming nor the outgoing direction.
        let axis = simd_normalize(simd_cross(din, dout))
        wheel.simdOrientation = Self.rotation(fromY: axis)
        wheel.simdPosition = c + axis * (radius * 2.2)
        let stem = SCNNode(geometry: SCNCylinder(radius: CGFloat(radius * 0.22), height: CGFloat(radius * 2.2)))
        stem.geometry?.firstMaterial = brass
        stem.simdOrientation = Self.rotation(fromY: axis)
        stem.simdPosition = c + axis * (radius * 1.1)
        let group = SCNNode()
        group.addChildNode(stem)
        group.addChildNode(wheel)
        return group
    }

    private func cached(_ key: String, _ mat: SCNMaterial, make: () -> SCNGeometry) -> SCNGeometry {
        let k = key + "#" + mat.name!
        if let g = geometryCache[k] { return g }
        let base = geometryCache[key] ?? { let g = make(); geometryCache[key] = g; return g }()
        let g = base.copy() as! SCNGeometry
        g.firstMaterial = mat
        geometryCache[k] = g
        return g
    }

    // MARK: Materials and helpers

    private func rebuildMaterials() {
        materials = palette.enumerated().map { i, c in
            let m = makeMaterial(c, metal: config.finish == .metal)
            m.name = "m\(i)"
            return m
        }
    }

    private func makeMaterial(_ color: NSColor, metal: Bool) -> SCNMaterial {
        let m = SCNMaterial()
        m.lightingModel = .physicallyBased
        m.diffuse.contents = color
        m.metalness.contents = metal ? 0.85 : 0.05
        m.roughness.contents = metal ? 0.32 : 0.5
        m.isDoubleSided = true
        m.name = "brass"
        return m
    }

    static func rotation(fromY d: SIMD3<Float>) -> simd_quatf {
        let y = SIMD3<Float>(0, 1, 0)
        if simd_dot(d, y) < -0.999 { return simd_quatf(angle: .pi, axis: SIMD3(1, 0, 0)) }
        return simd_quatf(from: y, to: simd_normalize(d))
    }

    /// In local space the elbow enters along +X at (-bend, 0, 0) and leaves along +Y at (0, bend, 0).
    static func quarterTorus(bend: Float, tube: Float, arcSegments: Int = 16, tubeSegments: Int = 24) -> SCNGeometry {
        var verts: [SCNVector3] = [], norms: [SCNVector3] = [], idx: [Int32] = []
        let center = SIMD3<Float>(-bend, bend, 0)
        for i in 0...arcSegments {
            let t = -Float.pi / 2 + Float(i) / Float(arcSegments) * (Float.pi / 2)
            let radial = SIMD3<Float>(cos(t), sin(t), 0)
            let c = center + radial * bend
            for j in 0..<tubeSegments {
                let p = Float(j) / Float(tubeSegments) * 2 * .pi
                let n = radial * cos(p) + SIMD3<Float>(0, 0, 1) * sin(p)
                let v = c + n * tube
                verts.append(SCNVector3(v.x, v.y, v.z))
                norms.append(SCNVector3(n.x, n.y, n.z))
            }
        }
        for i in 0..<arcSegments {
            for j in 0..<tubeSegments {
                let a = Int32(i * tubeSegments + j), b = Int32(i * tubeSegments + (j + 1) % tubeSegments)
                let c = a + Int32(tubeSegments), d = b + Int32(tubeSegments)
                idx += [a, c, b, b, c, d]
            }
        }
        return SCNGeometry(sources: [SCNGeometrySource(vertices: verts), SCNGeometrySource(normals: norms)],
                           elements: [SCNGeometryElement(indices: idx, primitiveType: .triangles)])
    }

    static func gradientImage(top: NSColor, bottom: NSColor) -> NSImage {
        let size = NSSize(width: 64, height: 256)
        let img = NSImage(size: size)
        img.lockFocus()
        NSGradient(starting: bottom, ending: top)?.draw(in: NSRect(origin: .zero, size: size), angle: 90)
        img.unlockFocus()
        return img
    }
}
