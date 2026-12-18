// Conduit's teapot: an original model built here from a lathed body and lid and two swept tubes
// (spout and handle). It is not the Utah teapot data set and copies no other model.
// Local frame: base at y = 0, up +Y, spout toward +X. About 3 units wide and 1.35 tall.

import SceneKit
import simd

enum TeapotModel {
    static func geometry() -> SCNGeometry {
        var mesh = Mesh()
        // Body: a squat, full-bellied pot. Each profile point is (radius, height), from the base up to the rim.
        let body: [SIMD2<Float>] = (0...24).map { i in
            let t = Float(i) / 24
            let y = 0.02 + t * 0.93
            let r = 0.58 + 0.42 * sin(.pi * (0.12 + 0.82 * t)) - 0.06 * t
            return SIMD2(r, y)
        }
        mesh.lathe([SIMD2(0, 0), SIMD2(0.55, 0)] + body)
        // Lid: a low dome sitting on the rim, plus a round knob.
        let lid: [SIMD2<Float>] = (0...12).map { i in
            let a = Float(i) / 12 * (.pi / 2)
            return SIMD2(0.66 * cos(a), 0.95 + 0.22 * sin(a))
        }
        mesh.lathe([SIMD2(0.72, 0.93)] + lid)
        mesh.lathe((0...10).map { i in
            let a = -Float.pi / 2 + Float(i) / 10 * .pi
            return SIMD2(0.11 * cos(a), 1.26 + 0.11 * sin(a))
        })
        // Spout: rises from the belly and tapers to the tip.
        mesh.sweep(bezier(SIMD3(0.78, 0.32, 0), SIMD3(1.45, 0.30, 0), SIMD3(1.50, 0.98, 0)), radius: { 0.17 - 0.08 * $0 })
        // Handle: a loop on the far side.
        mesh.sweep(bezier(SIMD3(-0.86, 0.78, 0), SIMD3(-1.75, 0.62, 0), SIMD3(-0.92, 0.22, 0)), radius: { _ in 0.075 })
        return mesh.geometry()
    }

    private static func bezier(_ a: SIMD3<Float>, _ c: SIMD3<Float>, _ b: SIMD3<Float>, steps: Int = 24) -> [SIMD3<Float>] {
        (0...steps).map { i in
            let t = Float(i) / Float(steps), u = 1 - t
            return u * u * a + 2 * u * t * c + t * t * b
        }
    }

    private struct Mesh {
        var verts: [SCNVector3] = [], norms: [SCNVector3] = [], idx: [Int32] = []
        let ring = 40

        /// Adds rows of `ring` vertices each, stitched into quads between consecutive rows.
        mutating func addRows(_ rows: [[(SIMD3<Float>, SIMD3<Float>)]]) {
            let base = Int32(verts.count)
            for row in rows { for (v, n) in row { verts.append(SCNVector3(v)); norms.append(SCNVector3(n)) } }
            let w = Int32(rows[0].count)
            for r in 0..<Int32(rows.count - 1) {
                for j in 0..<w {
                    let a = base + r * w + j, b = base + r * w + (j + 1) % w
                    idx += [a, a + w, b, b, a + w, b + w]   // counter-clockwise seen from outside
                }
            }
        }

        /// Surface of revolution about Y from a (radius, height) profile.
        mutating func lathe(_ profile: [SIMD2<Float>]) {
            let rows = profile.indices.map { i -> [(SIMD3<Float>, SIMD3<Float>)] in
                let p = profile[i]
                let d = profile[min(i + 1, profile.count - 1)] - profile[max(i - 1, 0)]
                let n2 = simd_normalize(SIMD2(d.y, -d.x) + SIMD2(1e-6, 0))
                return (0..<ring).map { j in
                    let a = Float(j) / Float(ring) * 2 * .pi
                    return (SIMD3(p.x * cos(a), p.y, p.x * sin(a)), SIMD3(n2.x * cos(a), n2.y, n2.x * sin(a)))
                }
            }
            addRows(rows)
        }

        /// A tube along a path in the XY plane, radius as a function of path fraction 0…1.
        mutating func sweep(_ path: [SIMD3<Float>], radius: (Float) -> Float) {
            let rows = path.indices.map { i -> [(SIMD3<Float>, SIMD3<Float>)] in
                let t = simd_normalize(path[min(i + 1, path.count - 1)] - path[max(i - 1, 0)])
                let n1 = simd_normalize(simd_cross(t, SIMD3(0, 0, 1)))
                let n2 = simd_cross(n1, t)
                let r = radius(Float(i) / Float(path.count - 1))
                return (0..<ring / 2).map { j in
                    let a = Float(j) / Float(ring / 2) * 2 * .pi
                    let n = n1 * cos(a) + n2 * sin(a)
                    return (path[i] + n * r, n)
                }
            }
            addRows(rows)
        }

        func geometry() -> SCNGeometry {
            SCNGeometry(sources: [SCNGeometrySource(vertices: verts), SCNGeometrySource(normals: norms)],
                        elements: [SCNGeometryElement(indices: idx, primitiveType: .triangles)])
        }
    }
}
