// Conduit growth engine. Implements the growth rules written up in docs/SPEC.md §4–§7.
// Pure Swift, no rendering: it emits one Piece per pipe per step, and the renderer draws it.

import Foundation

public struct Node: Hashable, Sendable {
    public var x: Int, y: Int, z: Int
    public init(_ x: Int, _ y: Int, _ z: Int) { self.x = x; self.y = y; self.z = z }
    static func + (a: Node, d: Dir) -> Node { let v = d.vector; return Node(a.x + v.x, a.y + v.y, a.z + v.z) }
}

/// The six axis directions, in opposite pairs (spec §4: codes 0–5).
public enum Dir: Int, CaseIterable, Sendable {
    case px, nx, py, ny, pz, nz
    public var vector: (x: Int, y: Int, z: Int) {
        switch self {
        case .px: (1, 0, 0)
        case .nx: (-1, 0, 0)
        case .py: (0, 1, 0)
        case .ny: (0, -1, 0)
        case .pz: (0, 0, 1)
        case .nz: (0, 0, -1)
        }
    }
    public var axis: Int { rawValue / 2 }
    public var opposite: Dir { Dir(rawValue: rawValue ^ 1)! }
}

public enum Joint: Sendable { case elbow, ball, valve, teapot }

/// The 1-in-N rare joint in Mixed mode (spec §6 / §13: both NT builds used a teapot).
public enum RareJoint: String, CaseIterable, Sendable, Identifiable {
    case teapot = "Teapot", valve = "Valve wheel", both = "Both"
    public var id: String { rawValue }
}

/// What to draw at one node. The renderer draws each node from the midpoint of the edge the pipe
/// came in on to the midpoint of the edge it leaves by.
public enum Piece: Sendable {
    case start(Node, out: Dir)
    case straight(Node, Dir)
    case turn(Node, in: Dir, out: Dir, Joint)
    case end(Node, in: Dir)
}

/// Which build's growth rules to follow (spec §5–§7 for NT 4.0, §13 for NT 3.51).
public enum Rules: String, CaseIterable, Sendable, Identifiable {
    case nt4 = "NT 4.0", classic = "Classic (NT 3.51)"
    public var id: String { rawValue }
}

public enum JointMode: String, CaseIterable, Sendable, Identifiable {
    case elbow = "Elbow", ball = "Ball", mixed = "Mixed", cycle = "Cycle"
    public var id: String { rawValue }
}

/// A seedable random-number generator (SplitMix64), so tests can repeat a run exactly.
public struct SeededRNG: RandomNumberGenerator, Sendable {
    var state: UInt64
    public init(seed: UInt64) { state = seed }
    public mutating func next() -> UInt64 {
        state &+= 0x9E37_79B9_7F4A_7C15
        var z = state
        z = (z ^ (z >> 30)) &* 0xBF58_476D_1CE4_E5B9
        z = (z ^ (z >> 27)) &* 0x94D0_49BB_1331_11EB
        return z ^ (z >> 31)
    }
}

/// The 3-D node grid. Each cell is free or taken; a node outside the grid counts as taken (spec §4).
public struct NodeGrid: Sendable {
    public let nx: Int, ny: Int, nz: Int
    private var free: [Bool]

    public init(nx: Int, ny: Int, nz: Int) {
        self.nx = max(1, nx); self.ny = max(1, ny); self.nz = max(1, nz)
        free = Array(repeating: true, count: self.nx * self.ny * self.nz)
    }

    /// The grid shape for a viewport: 15 nodes on the long axis, the short axis scaled by aspect, 15 deep.
    public static func forAspect(_ aspect: Double, base: Int = 16) -> NodeGrid {
        let n = base - 1
        if aspect >= 1 { return NodeGrid(nx: n, ny: max(1, Int(Double(n) / aspect)), nz: n) }
        return NodeGrid(nx: max(1, Int(Double(n) * aspect)), ny: n, nz: n)
    }

    /// The fixed 15 × 15 × 15 grid of the NT 3.51 build (spec §13).
    public static let classic = NodeGrid(nx: 15, ny: 15, nz: 15)

    private func index(_ p: Node) -> Int? {
        guard (0..<nx).contains(p.x), (0..<ny).contains(p.y), (0..<nz).contains(p.z) else { return nil }
        return (p.z * ny + p.y) * nx + p.x
    }
    public func isFree(_ p: Node) -> Bool { index(p).map { free[$0] } ?? false }
    public mutating func occupy(_ p: Node) { if let i = index(p) { free[i] = false } }
    public var freeCount: Int { free.lazy.filter { $0 }.count }

    func randomFree<R: RandomNumberGenerator>(using rng: inout R) -> Node? {
        for _ in 0..<64 {
            let p = Node(Int.random(in: 0..<nx, using: &rng), Int.random(in: 0..<ny, using: &rng), Int.random(in: 0..<nz, using: &rng))
            if isFree(p) { return p }
        }
        // The grid is nearly full. Scan from a random offset so the pick is still unbiased in where it starts.
        let n = free.count, off = Int.random(in: 0..<n, using: &rng)
        for k in 0..<n where free[(k + off) % n] {
            let i = (k + off) % n
            return Node(i % nx, (i / nx) % ny, i / (nx * ny))
        }
        return nil
    }

    /// How many free nodes lie straight ahead, up to `depth` (the look-ahead used to pick an opening direction).
    func run(from p: Node, _ d: Dir, depth: Int) -> Int {
        var n = 0, q = p
        while n < depth { q = q + d; guard isFree(q) else { break }; n += 1 }
        return n
    }
}

public struct Pipe: Sendable {
    public let id: Int
    public var head: Node
    public var dir: Dir?
    /// Straightness weight (spec §5): 95% of pipes get 0–3, 5% get 25–100.
    public var weight: Int
    public var material: Int
    public var alive = true
}

public struct ScreenConfig: Sendable {
    public var multiple = true
    public var maxAtOnce = 5
    public var jointMode: JointMode = .mixed
    public var paletteSize = 16
    public var rules: Rules = .nt4
    /// 1-in-N odds of the rare joint in Mixed mode (spec §6: 1000). Lower it only for testing or screenshots.
    public var rarityOdds = 1000
    public var rareJoint: RareJoint = .teapot
    public init() {}
}

public struct Event: Sendable {
    public let pipe: Int
    public let material: Int
    public let piece: Piece
    public init(pipe: Int, material: Int, piece: Piece) { self.pipe = pipe; self.material = material; self.piece = piece }
}

/// One screen of growth, from an empty grid until every pipe has retired.
public struct Screen<R: RandomNumberGenerator> {
    public private(set) var grid: NodeGrid
    public private(set) var pipes: [Pipe] = []
    public private(set) var totalPipes: Int
    public private(set) var drawn = 0
    public private(set) var chase = false
    public private(set) var lead: Int?
    public let joint: JointMode
    let config: ScreenConfig
    var rng: R
    private var nextID = 0

    /// `cycleIndex` picks the joint type for Cycle mode: Elbow → Ball → Mixed (spec §6).
    public init(grid: NodeGrid, config: ScreenConfig, cycleIndex: Int, rng: R) {
        self.grid = grid; self.config = config; self.rng = rng
        joint = config.jointMode == .cycle ? [.elbow, .ball, .mixed][cycleIndex % 3] : config.jointMode
        if config.rules == .classic {
            // Spec §13: one pipe at a time, 5 a screen, and the first one starts at the grid centre.
            totalPipes = 5
            spawn(at: Node(grid.nx / 2, grid.ny / 2, grid.nz / 2))
            return
        }
        // Spec §7: 5 pipes a screen, ×1.5 with multiple pipes; 2…max of them grow at once.
        totalPipes = config.multiple ? Int((5.0 * 1.5).rounded(.down)) : 5
        let atOnce = config.multiple ? min(Int.random(in: 2...max(2, config.maxAtOnce), using: &self.rng), totalPipes) : 1
        chase = atOnce > 1 && Int.random(in: 0..<5, using: &self.rng) == 0
        for _ in 0..<atOnce { if !spawn() { break } }
        if chase { lead = pipes.first?.id }
    }

    public var finished: Bool { !pipes.contains { $0.alive } }

    @discardableResult
    private mutating func spawn(at fixed: Node? = nil) -> Bool {
        guard let p = fixed.flatMap({ grid.isFree($0) ? $0 : nil }) ?? grid.randomFree(using: &rng) else { totalPipes = drawn; return false }
        grid.occupy(p)
        let w = Int.random(in: 0..<20, using: &rng) == 0 ? Int.random(in: 25...100, using: &rng) : Int.random(in: 0..<4, using: &rng)
        pipes.append(Pipe(id: nextID, head: p, dir: nil, weight: w, material: Int.random(in: 0..<config.paletteSize, using: &rng)))
        nextID += 1; drawn += 1
        return true
    }

    /// Grow every live pipe by one node. Returns the pieces to draw.
    public mutating func step() -> [Event] {
        var out: [Event] = []
        for i in pipes.indices where pipes[i].alive {
            if let piece = advance(i) {
                out.append(Event(pipe: pipes[i].id, material: pipes[i].material, piece: piece))
            }
            if !pipes[i].alive {
                if chase, lead == pipes[i].id { lead = pipes.first { $0.alive && $0.id != pipes[i].id }?.id }
                if drawn < totalPipes { spawn() }
            }
        }
        return out
    }

    private mutating func advance(_ i: Int) -> Piece? {
        let p = pipes[i]
        guard let d = p.dir else {
            if config.rules == .classic {
                // Spec §13: any free direction, all equally likely.
                guard let nd = Dir.allCases.filter({ grid.isFree(p.head + $0) }).randomElement(using: &rng) else {
                    pipes[i].alive = false; return nil
                }
                move(i, nd)
                return .start(p.head, out: nd)
            }
            // A new pipe: pick an opening direction with the longest free run (3 deep), at random among the best.
            let scored = Dir.allCases.map { ($0, grid.run(from: p.head, $0, depth: 3)) }.filter { $0.1 > 0 }
            guard let best = scored.map(\.1).max() else { pipes[i].alive = false; return nil }
            let opts = scored.filter { $0.1 == best }.map(\.0)
            let nd = opts.randomElement(using: &rng)!
            move(i, nd)
            return .start(p.head, out: nd)
        }
        guard let nd = chooseNext(p, d) else {
            pipes[i].alive = false
            return .end(p.head, in: d)
        }
        move(i, nd)
        if nd == d { return .straight(p.head, d) }
        return .turn(p.head, in: d, out: nd, pickJoint())
    }

    private mutating func move(_ i: Int, _ d: Dir) {
        let n = pipes[i].head + d
        grid.occupy(n)
        pipes[i].head = n
        pipes[i].dir = d
    }

    /// Spec §5: roll over (free turns + weight). A roll below the weight goes straight; a weight of 100 always goes straight.
    private mutating func chooseNext(_ p: Pipe, _ d: Dir) -> Dir? {
        let straightFree = grid.isFree(p.head + d)
        if config.rules == .classic {
            // Spec §13: every free neighbour is a candidate, and straight ahead is listed twice.
            let free = Dir.allCases.filter { grid.isFree(p.head + $0) }
            return (free + (straightFree ? [d] : [])).randomElement(using: &rng)
        }
        let turns = Dir.allCases.filter { $0.axis != d.axis && grid.isFree(p.head + $0) }
        if chase, let l = lead, l != p.id, let target = pipes.first(where: { $0.id == l })?.head,
           Int.random(in: 0..<3, using: &rng) > 0 {
            // A follower in chase mode steers toward the lead's head (spec §7, approximate).
            let cands = (straightFree ? [d] : []) + turns
            if let best = cands.min(by: { distance($0, p.head, target) < distance($1, p.head, target) }) { return best }
        }
        if straightFree && p.weight >= 100 { return d }
        let w = straightFree ? p.weight : 0
        let total = turns.count + w
        guard total > 0 else { return nil }
        let r = Int.random(in: 0..<total, using: &rng)
        return r < w ? d : turns[r - w]
    }

    private func distance(_ d: Dir, _ from: Node, _ to: Node) -> Int {
        let n = from + d
        return abs(n.x - to.x) + abs(n.y - to.y) + abs(n.z - to.z)
    }

    /// Spec §6. The 1-in-1000 surprise in Mixed mode is Conduit's own teapot model or valve wheel.
    private mutating func pickJoint() -> Joint {
        switch joint {
        case .elbow: return .elbow
        case .ball: return .ball
        default:
            if Int.random(in: 0..<max(1, config.rarityOdds), using: &rng) == 0 {
                switch config.rareJoint {
                case .teapot: return .teapot
                case .valve: return .valve
                case .both: return Bool.random(using: &rng) ? .teapot : .valve
                }
            }
            // Mixed: 50/50 in NT 3.51, one ball in three in NT 4.0.
            return Int.random(in: 0..<(config.rules == .classic ? 2 : 3), using: &rng) == 0 ? .ball : .elbow
        }
    }
}
