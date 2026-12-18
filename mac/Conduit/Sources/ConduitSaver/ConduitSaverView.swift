// Conduit as a macOS screen saver (.saver bundle). Hosts the same SceneKit renderer as the app.
// Settings live in ScreenSaverDefaults for the bundle and are edited in the Options… sheet.

import AppKit
import ConduitCore
import ConduitRender
import SceneKit
import ScreenSaver
import SwiftUI

/// The saver's stored settings (ScreenSaverDefaults, keyed by the bundle identifier).
enum SaverSettings {
    static let module = "org.retrology.conduit.saver"
    static var defaults: UserDefaults {
        ScreenSaverDefaults(forModuleWithName: module) ?? .standard
    }

    static func load() -> ConduitConfig {
        let d = defaults
        d.register(defaults: ["rules": Rules.nt4.rawValue, "multiple": true, "maxAtOnce": 5,
                              "joints": JointMode.mixed.rawValue, "rare": RareJoint.teapot.rawValue,
                              "finish": Finish.enamel.rawValue, "speed": 24.0])
        return ConduitConfig(multiple: d.bool(forKey: "multiple"),
                             maxAtOnce: min(8, max(2, d.integer(forKey: "maxAtOnce"))),
                             joints: JointMode(rawValue: d.string(forKey: "joints") ?? "") ?? .mixed,
                             stepsPerSecond: min(120, max(4, d.double(forKey: "speed"))),
                             finish: Finish(rawValue: d.string(forKey: "finish") ?? "") ?? .enamel,
                             rules: Rules(rawValue: d.string(forKey: "rules") ?? "") ?? .nt4,
                             rareJoint: RareJoint(rawValue: d.string(forKey: "rare") ?? "") ?? .teapot)
    }

    static func save(_ c: ConduitConfig) {
        let d = defaults
        d.set(c.rules.rawValue, forKey: "rules")
        d.set(c.multiple, forKey: "multiple")
        d.set(c.maxAtOnce, forKey: "maxAtOnce")
        d.set(c.joints.rawValue, forKey: "joints")
        d.set(c.rareJoint.rawValue, forKey: "rare")
        d.set(c.finish.rawValue, forKey: "finish")
        d.set(c.stepsPerSecond, forKey: "speed")
        d.synchronize()
    }
}

@objc(ConduitSaverView)
public final class ConduitSaverView: ScreenSaverView {
    private var renderer: PipeRenderer?
    private var scnView: SCNView?
    private var sheet: NSWindow?

    public override init?(frame: NSRect, isPreview: Bool) {
        super.init(frame: frame, isPreview: isPreview)
        setUp()
    }

    public required init?(coder: NSCoder) {
        super.init(coder: coder)
        setUp()
    }

    private func setUp() {
        let r = PipeRenderer()
        let v = SCNView(frame: bounds)
        v.autoresizingMask = [.width, .height]
        v.scene = r.scene
        v.antialiasingMode = isPreview ? .none : .multisampling4X
        v.rendersContinuously = true
        v.preferredFramesPerSecond = 60
        v.allowsCameraControl = false
        addSubview(v)
        renderer = r
        scnView = v
        if bounds.height > 0 { r.aspect = bounds.width / bounds.height }
        animationTimeInterval = 1.0 / 30.0
    }

    public override func startAnimation() {
        super.startAnimation()
        if bounds.height > 0 { renderer?.aspect = bounds.width / bounds.height }
        renderer?.apply(SaverSettings.load())
        renderer?.newScreen()
    }

    public override func stopAnimation() {
        renderer?.stop()
        super.stopAnimation()
    }

    public override func animateOneFrame() {}   // SceneKit drives its own frames

    // MARK: Options sheet

    public override var hasConfigureSheet: Bool { true }

    public override var configureSheet: NSWindow? {
        let w = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 380, height: 330),
                         styleMask: [.titled], backing: .buffered, defer: true)
        w.title = "Conduit Options"
        let form = SaverOptionsView(config: SaverSettings.load()) { [weak self, weak w] result in
            if let result {
                SaverSettings.save(result)
                self?.renderer?.apply(result)   // the preview picks up the change at once
                self?.renderer?.newScreen()
            }
            if let w { (w.sheetParent ?? w).endSheet(w) ; w.orderOut(nil) }
        }
        w.contentViewController = NSHostingController(rootView: form)
        sheet = w
        return w
    }
}

/// The Options… form. Calls `done` with the new settings, or nil on Cancel.
struct SaverOptionsView: View {
    @State var config: ConduitConfig
    let done: (ConduitConfig?) -> Void

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Form {
                Picker("Rules", selection: $config.rules) {
                    ForEach(Rules.allCases) { Text($0.rawValue).tag($0) }
                }
                Picker("Pipes", selection: $config.multiple) {
                    Text("Single").tag(false)
                    Text("Multiple").tag(true)
                }
                .pickerStyle(.segmented)
                .disabled(config.rules == .classic)
                Stepper("Up to \(config.maxAtOnce) at once", value: $config.maxAtOnce, in: 2...8)
                    .disabled(!config.multiple || config.rules == .classic)
                Picker("Joints", selection: $config.joints) {
                    ForEach(JointMode.allCases) { Text($0.rawValue).tag($0) }
                }
                Picker("Rare joint", selection: $config.rareJoint) {
                    ForEach(RareJoint.allCases) { Text($0.rawValue).tag($0) }
                }
                .disabled(config.joints != .mixed && config.joints != .cycle)
                Picker("Finish", selection: $config.finish) {
                    ForEach(Finish.allCases) { Text($0.rawValue).tag($0) }
                }
                LabeledContent("Speed") {
                    Slider(value: $config.stepsPerSecond, in: 4...120) { EmptyView() }
                        minimumValueLabel: { Text("Slow") } maximumValueLabel: { Text("Fast") }
                }
            }
            Text("Classic follows the NT 3.51 rules: one pipe at a time in a fixed cube, from the centre.")
                .font(.caption).foregroundStyle(.secondary)
            HStack {
                Spacer()
                Button("Cancel") { done(nil) }.keyboardShortcut(.cancelAction)
                Button("OK") { done(config) }.keyboardShortcut(.defaultAction)
            }
        }
        .padding(20)
        .frame(width: 380)
    }
}
