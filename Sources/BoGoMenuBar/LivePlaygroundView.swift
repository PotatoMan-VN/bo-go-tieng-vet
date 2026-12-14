import SwiftUI
import AppKit
import Carbon
import BoGoShared

private final class PlaygroundTextView: NSTextView {
    var onSimulateKeys: ((String) -> Void)?
    private let localEngine = TelexEngine()
    var settings: BoGoSettings? {
        didSet {
            syncLocalEngine()
        }
    }
    var onTelemetryUpdate: ((String, String, String) -> Void)?

    func syncLocalEngine() {
        guard let settings else { return }
        localEngine.apply(settings: settings)
    }

    override func keyDown(with event: NSEvent) {
        guard let settings else {
            super.keyDown(with: event)
            return
        }
        syncLocalEngine()

        // If global CGEventTap is already active in this app and Accessibility is granted,
        // avoid double-processing if the global tap handles it, UNLESS we handle locally cleanly.
        // In the playground we run localEngine directly ONLY when Accessibility is NOT trusted,
        // or let's mark local handling when tap isn't active:
        if AccessibilityHelper.isAccessibilityTrusted(prompt: false) &&
            settings.effectiveEnabled(for: Bundle.main.bundleIdentifier) {
            super.keyDown(with: event)
            return
        }

        let mods = event.modifierFlags.intersection([.command, .control, .option])
        if mods.contains(.command) || mods.contains(.control) {
            localEngine.reset()
            super.keyDown(with: event)
            return
        }

        if mods.contains(.option) {
            if settings.optionWLiteral && event.keyCode == UInt16(kVK_ANSI_W) {
                let isUpper = event.modifierFlags.contains(.shift) || event.modifierFlags.contains(.capsLock)
                let action = localEngine.processLiteralW(uppercase: isUpper)
                applyLocalAction(action, fallbackText: isUpper ? "W" : "w", originalEvent: event)
                return
            }
            localEngine.reset()
            super.keyDown(with: event)
            return
        }

        if event.keyCode == UInt16(kVK_Escape) {
            let action = localEngine.escapeToRaw()
            if case .replace(let bs, let text) = action {
                replaceInTextStorage(backspaces: bs, text: text)
                publishTelemetry("Escape → raw")
                return
            }
            super.keyDown(with: event)
            return
        }

        if event.keyCode == UInt16(kVK_Delete) {
            let action = localEngine.processKey(codepoint: 0, isBackspace: true)
            applyLocalAction(action, fallbackText: nil, originalEvent: event)
            return
        }

        if event.keyCode == UInt16(kVK_Return) || event.keyCode == UInt16(kVK_ANSI_KeypadEnter) {
            _ = localEngine.processKey(codepoint: 0x0A, isBackspace: false)
            publishTelemetry("Enter (screen preserved)")
            super.keyDown(with: event)
            return
        }

        if let chars = event.characters, chars.count == 1, let scalar = chars.unicodeScalars.first,
           scalar.value >= 0x20 && scalar.value < 0x7F {
            let action = localEngine.processKey(codepoint: scalar.value, isBackspace: false)
            applyLocalAction(action, fallbackText: nil, originalEvent: event)
            return
        }

        localEngine.reset()
        super.keyDown(with: event)
    }

    override func mouseDown(with event: NSEvent) {
        localEngine.reset()
        super.mouseDown(with: event)
    }

    func replaySample(keys: String) {
        localEngine.reset()
        syncLocalEngine()
        var current = self.string
        if !current.isEmpty && !current.hasSuffix("\n") && !current.hasSuffix(" ") {
            current.append(" ")
        }
        self.string = current
        self.setSelectedRange(NSRange(location: (current as NSString).length, length: 0))

        for scalar in keys.unicodeScalars {
            let action = localEngine.processKey(codepoint: scalar.value, isBackspace: false)
            switch action {
            case .passthrough:
                insertText(String(scalar), replacementRange: selectedRange())
            case .replace(let bs, let text):
                replaceInTextStorage(backspaces: bs, text: text)
            case .consumeOnly:
                break
            }
        }
        publishTelemetry("Sample replayed")
    }

    private func applyLocalAction(_ action: EngineAction, fallbackText: String?, originalEvent: NSEvent) {
        switch action {
        case .passthrough:
            if let fallbackText {
                insertText(fallbackText, replacementRange: selectedRange())
            } else {
                super.keyDown(with: originalEvent)
            }
            publishTelemetry("Passthrough")
        case .replace(let bs, let text):
            replaceInTextStorage(backspaces: bs, text: text)
            publishTelemetry("Replace (-\(bs), \"\(text)\")")
        case .consumeOnly:
            publishTelemetry("Consume")
        }
    }

    private func replaceInTextStorage(backspaces: Int, text: String) {
        let sel = selectedRange()
        let start = max(0, sel.location - backspaces)
        let delLen = sel.location - start
        let range = NSRange(location: start, length: delLen + sel.length)
        insertText(text, replacementRange: range)
    }

    private func publishTelemetry(_ lastAction: String) {
        onTelemetryUpdate?(localEngine.rawWord, localEngine.composedWord, lastAction)
    }
}

private struct PlaygroundEditorRepresentable: NSViewRepresentable {
    @ObservedObject var settings: BoGoSettings
    @Binding var sampleToRun: String?
    @Binding var rawWord: String
    @Binding var composedWord: String
    @Binding var lastAction: String
    @Binding var clearCounter: Int

    func makeCoordinator() -> Coordinator {
        Coordinator()
    }

    func makeNSView(context: Context) -> NSScrollView {
        let scroll = NSScrollView()
        scroll.hasVerticalScroller = true
        scroll.borderType = .bezelBorder

        let tv = PlaygroundTextView()
        tv.isEditable = true
        tv.isSelectable = true
        tv.isRichText = false
        tv.isVerticallyResizable = true
        tv.isHorizontallyResizable = false
        tv.minSize = NSSize(width: 0, height: 150)
        tv.maxSize = NSSize(width: CGFloat.greatestFiniteMagnitude, height: CGFloat.greatestFiniteMagnitude)
        tv.textContainer?.widthTracksTextView = true
        tv.textContainerInset = NSSize(width: 8, height: 8)
        tv.isAutomaticQuoteSubstitutionEnabled = false
        tv.isAutomaticDashSubstitutionEnabled = false
        tv.isAutomaticSpellingCorrectionEnabled = false
        tv.font = NSFont.monospacedSystemFont(ofSize: 14, weight: .regular)
        tv.settings = settings
        tv.onTelemetryUpdate = { raw, composed, action in
            DispatchQueue.main.async {
                rawWord = raw
                composedWord = composed
                lastAction = action
            }
        }
        tv.autoresizingMask = [.width]
        scroll.documentView = tv
        context.coordinator.textView = tv
        context.coordinator.lastClearCounter = clearCounter
        return scroll
    }

    func updateNSView(_ nsView: NSScrollView, context: Context) {
        guard let tv = context.coordinator.textView else { return }
        tv.settings = settings
        tv.syncLocalEngine()

        if context.coordinator.lastClearCounter != clearCounter {
            context.coordinator.lastClearCounter = clearCounter
            tv.string = ""
            rawWord = ""
            composedWord = ""
            lastAction = "Cleared"
        }

        if let sample = sampleToRun {
            DispatchQueue.main.async {
                tv.replaySample(keys: sample)
                sampleToRun = nil
            }
        }
    }

    final class Coordinator {
        weak var textView: PlaygroundTextView?
        var lastClearCounter: Int = 0
    }
}

public struct LivePlaygroundView: View {
    @ObservedObject var settings: BoGoSettings
    @State private var sampleToRun: String?
    @State private var rawWord: String = ""
    @State private var composedWord: String = ""
    @State private var lastAction: String = "Ready"
    @State private var clearCounter: Int = 0

    private let samples: [(title: String, keys: String)] = [
        ("Smart W + URLs", "vaof web www.apple.com xem view mowis va wifi "),
        ("Vietnamese ươ & gi/qu", "tiengs Vieejt dduowcj truwowngf giaf gif gieengs quaf quys "),
        ("Mixed Dev & English", "fix text next export string refresh right now scroll down "),
        ("Vietnamese nơ/mơ/bơ", "cais now , uwowcs mow , quar bow , coo ddown ")
    ]

    public init(settings: BoGoSettings) {
        self.settings = settings
    }

    public var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Live Telex Playground")
                .font(.headline)

            Text("Type directly below to test Smart W, free-order tones, and English auto-restoration (works immediately even before granting system Accessibility).")
                .font(.caption)
                .foregroundColor(.secondary)

            ScrollView(.horizontal, showsIndicators: false) {
                HStack(spacing: 8) {
                    ForEach(samples, id: \.title) { sample in
                        Button(sample.title) {
                            sampleToRun = sample.keys
                        }
                        .buttonStyle(.bordered)
                    }
                    Button("Clear") {
                        clearCounter += 1
                    }
                    .buttonStyle(.borderedProminent)
                }
            }

            PlaygroundEditorRepresentable(
                settings: settings,
                sampleToRun: $sampleToRun,
                rawWord: $rawWord,
                composedWord: $composedWord,
                lastAction: $lastAction,
                clearCounter: $clearCounter
            )
            .frame(minHeight: 160)

            HStack(spacing: 16) {
                Label("Raw: \(rawWord.isEmpty ? "—" : rawWord)", systemImage: "keyboard")
                Label("Composed: \(composedWord.isEmpty ? "—" : composedWord)", systemImage: "character.textbox")
                Spacer()
                Text(lastAction)
                    .foregroundColor(.secondary)
            }
            .font(.caption.monospaced())
        }
        .padding()
    }
}
