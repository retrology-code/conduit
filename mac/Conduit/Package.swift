// swift-tools-version:5.10
import PackageDescription

let package = Package(
    name: "Conduit",
    platforms: [.macOS(.v14)],
    products: [
        .executable(name: "Conduit", targets: ["Conduit"]),
        .library(name: "ConduitSaver", type: .dynamic, targets: ["ConduitSaver"]),
    ],
    targets: [
        // The shared C growth engine (symlinked from ../../core), the same code as Linux, OS/2 and the web.
        .target(name: "ConduitC", path: "Sources/ConduitC"),
        // The Swift reference engine and the Event/Piece types; the tests check its rules.
        .target(name: "ConduitCore", path: "Sources/ConduitCore"),
        .target(name: "ConduitRender", dependencies: ["ConduitCore", "ConduitC"], path: "Sources/ConduitRender"),
        .executableTarget(name: "Conduit", dependencies: ["ConduitCore", "ConduitRender"], path: "Sources/Conduit"),
        .target(name: "ConduitSaver", dependencies: ["ConduitRender", "ConduitCore"], path: "Sources/ConduitSaver",
                linkerSettings: [.linkedFramework("ScreenSaver")]),
        .testTarget(name: "ConduitTests", dependencies: ["ConduitCore"], path: "Tests/ConduitTests"),
    ]
)
