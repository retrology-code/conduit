// Conduit: an original SwiftUI + SceneKit pipe-growth screensaver app for macOS.
// The growth rules follow docs/SPEC.md. The look, name and assets are Conduit's own.

import AppKit
import ConduitCore
import ConduitRender
import SceneKit
import SwiftUI

@main
struct ConduitApp: App {
    init() {
        // Needed when launched with `swift run` (no app bundle).
        NSApplication.shared.setActivationPolicy(.regular)
        NSApplication.shared.activate(ignoringOtherApps: true)
    }

    var body: some Scene {
        WindowGroup("Conduit") {
            ContentView()
                .frame(minWidth: 480, minHeight: 300)
        }
        .windowStyle(.hiddenTitleBar)
        .defaultSize(width: 1280, height: 800)

        Settings { SettingsView().frame(width: 360) }
    }
}

struct ContentView: View {
    @AppStorage("multiple") private var multiple = true
    @AppStorage("maxAtOnce") private var maxAtOnce = 5
    @AppStorage("joints") private var joints = JointMode.mixed.rawValue
    @AppStorage("speed") private var speed = 24.0
    @AppStorage("finish") private var finish = Finish.enamel.rawValue
    @AppStorage("rules") private var rules = Rules.nt4.rawValue
    @AppStorage("rare") private var rare = RareJoint.teapot.rawValue

    var body: some View {
        PipesView(config: ConduitConfig(multiple: multiple, maxAtOnce: maxAtOnce,
                                        joints: JointMode(rawValue: joints) ?? .mixed,
                                        stepsPerSecond: speed,
                                        finish: Finish(rawValue: finish) ?? .enamel,
                                        rules: Rules(rawValue: rules) ?? .nt4,
                                        rareJoint: RareJoint(rawValue: rare) ?? .teapot))
            .ignoresSafeArea()
            .onTapGesture(count: 2) { NSApp.keyWindow?.toggleFullScreen(nil) }
    }
}

struct SettingsView: View {
    @AppStorage("multiple") private var multiple = true
    @AppStorage("maxAtOnce") private var maxAtOnce = 5
    @AppStorage("joints") private var joints = JointMode.mixed.rawValue
    @AppStorage("speed") private var speed = 24.0
    @AppStorage("finish") private var finish = Finish.enamel.rawValue
    @AppStorage("rules") private var rules = Rules.nt4.rawValue
    @AppStorage("rare") private var rare = RareJoint.teapot.rawValue

    var body: some View {
        Form {
            Picker("Rules", selection: $rules) {
                ForEach(Rules.allCases) { Text($0.rawValue).tag($0.rawValue) }
            }
            Picker("Pipes", selection: $multiple) {
                Text("Single").tag(false)
                Text("Multiple").tag(true)
            }
            .pickerStyle(.segmented)
            .disabled(rules == Rules.classic.rawValue)
            LabeledContent("At once") {
                Stepper("up to \(maxAtOnce)", value: $maxAtOnce, in: 2...8)
            }
            .disabled(!multiple || rules == Rules.classic.rawValue)
            Picker("Joints", selection: $joints) {
                ForEach(JointMode.allCases) { Text($0.rawValue).tag($0.rawValue) }
            }
            Picker("Rare joint", selection: $rare) {
                ForEach(RareJoint.allCases) { Text($0.rawValue).tag($0.rawValue) }
            }
            .disabled(joints != JointMode.mixed.rawValue && joints != JointMode.cycle.rawValue)
            Picker("Finish", selection: $finish) {
                ForEach(Finish.allCases) { Text($0.rawValue).tag($0.rawValue) }
            }
            LabeledContent("Speed") {
                Slider(value: $speed, in: 4...120) { EmptyView() } minimumValueLabel: { Text("Slow") } maximumValueLabel: { Text("Fast") }
                    .labelsHidden()
            }
            Text("Classic follows the NT 3.51 rules: one pipe at a time in a fixed cube, starting from the centre. Double-click the window for full screen. Press Space for a new screen.")
                .font(.caption).foregroundStyle(.secondary)
        }
        .padding()
    }
}

/// Hosts an SCNView driven by PipeRenderer.
struct PipesView: NSViewRepresentable {
    var config: ConduitConfig

    func makeCoordinator() -> PipeRenderer { PipeRenderer() }

    func makeNSView(context: Context) -> SCNView {
        let v = ConduitSCNView(frame: .zero)
        v.renderer = context.coordinator
        v.scene = context.coordinator.scene
        v.antialiasingMode = .multisampling4X
        v.rendersContinuously = true
        v.preferredFramesPerSecond = 60
        v.allowsCameraControl = false
        context.coordinator.apply(config)
        return v
    }

    func updateNSView(_ v: SCNView, context: Context) { context.coordinator.apply(config) }

    static func dismantleNSView(_ v: SCNView, coordinator: PipeRenderer) { coordinator.stop() }
}

/// Tracks the aspect ratio for the grid shape, and takes the Space key.
final class ConduitSCNView: SCNView {
    weak var renderer: PipeRenderer?
    override var acceptsFirstResponder: Bool { true }
    override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); window?.makeFirstResponder(self) }
    override func setFrameSize(_ newSize: NSSize) {
        super.setFrameSize(newSize)
        if newSize.height > 0 { renderer?.aspect = newSize.width / newSize.height }
    }
    override func keyDown(with e: NSEvent) {
        if e.charactersIgnoringModifiers == " " { renderer?.newScreen() } else { super.keyDown(with: e) }
    }
}
