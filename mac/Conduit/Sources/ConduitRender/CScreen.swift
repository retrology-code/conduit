// Swift wrapper over the shared C growth engine (core/engine.c). Emits the same Event/Piece
// values as the Swift reference engine in ConduitCore, so the SceneKit renderer is unchanged.

import ConduitC
import ConduitCore

final class CScreen {
    private let ptr: OpaquePointer
    let nx: Int, ny: Int, nz: Int

    init?(nx: Int, ny: Int, nz: Int, config: ScreenConfig, cycleIndex: Int) {
        var c = cconfig()
        conduit_default_config(&c)
        c.multiple = config.multiple ? 1 : 0
        c.max_at_once = Int32(config.maxAtOnce)
        c.joints = cjoint_mode(rawValue: UInt32([JointMode.elbow, .ball, .mixed, .cycle].firstIndex(of: config.jointMode) ?? 2))
        c.rules = config.rules == .classic ? CR_CLASSIC : CR_NT4
        c.rarity_odds = Int32(config.rarityOdds)
        c.rare = config.rareJoint == .valve ? CRJ_VALVE : config.rareJoint == .both ? CRJ_BOTH : CRJ_TEAPOT
        var rng = SystemRandomNumberGenerator()
        let seed = rng.next()
        guard let p = conduit_screen_new(Int32(nx), Int32(ny), Int32(nz), &c, Int32(cycleIndex),
                                         UInt(seed >> 32), UInt(seed & 0xFFFF_FFFF)) else { return nil }
        ptr = p
        // The NT 3.51 rules always use the fixed 15³ grid (spec §13).
        if config.rules == .classic { self.nx = 15; self.ny = 15; self.nz = 15 } else { self.nx = nx; self.ny = ny; self.nz = nz }
    }

    deinit { conduit_screen_free(ptr) }

    var finished: Bool { conduit_screen_finished(ptr) != 0 }

    func step() -> [Event] {
        var buf = [cevent](repeating: cevent(), count: 64)
        let n = Int(conduit_screen_step(ptr, &buf, 64))
        return buf.prefix(n).compactMap { e in
            let node = Node(Int(e.x), Int(e.y), Int(e.z))
            let din = Dir(rawValue: Int(e.din)), dout = Dir(rawValue: Int(e.dout))
            let piece: Piece
            switch e.kind {
            case CP_START: guard let o = dout else { return nil }; piece = .start(node, out: o)
            case CP_STRAIGHT: guard let o = dout else { return nil }; piece = .straight(node, o)
            case CP_END: guard let i = din else { return nil }; piece = .end(node, in: i)
            default:
                guard let i = din, let o = dout else { return nil }
                let j: Joint = e.joint == CJ_BALL ? .ball : e.joint == CJ_VALVE ? .valve : e.joint == CJ_TEAPOT ? .teapot : .elbow
                piece = .turn(node, in: i, out: o, j)
            }
            return Event(pipe: Int(e.pipe), material: Int(e.material), piece: piece)
        }
    }
}
