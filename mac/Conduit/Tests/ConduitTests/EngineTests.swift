import ConduitCore
import XCTest

final class EngineTests: XCTestCase {
    func testGridShapeFollowsAspect() {
        let g = NodeGrid.forAspect(4.0 / 3.0)
        XCTAssertEqual([g.nx, g.ny, g.nz], [15, 11, 15])   // spec §4: 15 x 11 x 15 on 4:3
    }

    func testScreenRunsToCompletionWithoutOverlap() {
        for seed in 1...50 as ClosedRange<UInt64> {
            var cfg = ScreenConfig(); cfg.multiple = seed % 2 == 0
            var s = Screen(grid: NodeGrid.forAspect(1.6), config: cfg, cycleIndex: Int(seed), rng: SeededRNG(seed: seed))
            var seen = Set<Node>(), steps = 0
            while !s.finished {
                for e in s.step() {
                    let n: Node
                    switch e.piece {
                    case let .start(p, _), let .straight(p, _), let .turn(p, _, _, _), let .end(p, _): n = p
                    }
                    XCTAssertTrue(seen.insert(n).inserted, "node drawn twice (seed \(seed))")
                }
                steps += 1
                XCTAssertLessThan(steps, 20_000)
            }
            XCTAssertLessThanOrEqual(s.drawn, s.totalPipes)
        }
    }

    func testTurnsAreTurnsAndStraightsAreStraight() {
        var s = Screen(grid: NodeGrid(nx: 15, ny: 15, nz: 15), config: ScreenConfig(), cycleIndex: 0, rng: SeededRNG(seed: 7))
        while !s.finished {
            for e in s.step() {
                if case let .turn(_, a, b, _) = e.piece { XCTAssertNotEqual(a.axis, b.axis) }
            }
        }
    }

    func testClassicIsOnePipeFromTheCentre() {
        var cfg = ScreenConfig(); cfg.rules = .classic; cfg.multiple = true
        for seed in 1...30 as ClosedRange<UInt64> {
            var s = Screen(grid: .classic, config: cfg, cycleIndex: 0, rng: SeededRNG(seed: seed))
            XCTAssertEqual(s.pipes.count, 1)
            XCTAssertEqual(s.pipes[0].head, Node(7, 7, 7))
            XCTAssertFalse(s.chase)
            var steps = 0
            while !s.finished {
                XCTAssertLessThanOrEqual(s.pipes.filter(\.alive).count, 1)
                _ = s.step(); steps += 1
                XCTAssertLessThan(steps, 20_000)
            }
            XCTAssertLessThanOrEqual(s.drawn, 5)
        }
    }

    /// Spec §13: straight is listed twice, so with all 5 forward neighbours free, P(straight) = 2/6.
    func testClassicStraightIsCountedTwice() {
        var cfg = ScreenConfig(); cfg.rules = .classic
        var straight = 0, total = 0
        for seed in 1...400 as ClosedRange<UInt64> {
            var s = Screen(grid: .classic, config: cfg, cycleIndex: 0, rng: SeededRNG(seed: seed))
            _ = s.step()                       // start piece, from the centre
            let events = s.step()              // first real decision: all 5 non-reverse neighbours are free
            guard let e = events.first else { continue }
            total += 1
            if case .straight = e.piece { straight += 1 }
        }
        let p = Double(straight) / Double(total)
        XCTAssertEqual(p, 2.0 / 6.0, accuracy: 0.07)
    }
}
