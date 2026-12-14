import Cocoa
import InputMethodKit
import Carbon
import BoGoShared

@objc(BoGoIMInputController)
final class BoGoIMInputController: IMKInputController {
    private let engine = TelexEngine()
    private let settings = BoGoSettings.shared
    private var usingMarkedFallback = false

    override init!(server: IMKServer!, delegate: Any!, client inputClient: Any!) {
        super.init(server: server, delegate: delegate, client: inputClient)
        syncEngineConfig(for: inputClient)
    }

    override func recognizedEvents(_ sender: Any!) -> Int {
        return Int(NSEvent.EventTypeMask.keyDown.rawValue)
    }

    override func activateServer(_ sender: Any!) {
        super.activateServer(sender)
        usingMarkedFallback = false
        engine.reset()
        syncEngineConfig(for: sender)
    }

    override func deactivateServer(_ sender: Any!) {
        commitAndReset(client: sender)
        super.deactivateServer(sender)
    }

    override func commitComposition(_ sender: Any!) {
        commitMarkedIfAny(client: sender)
        engine.reset()
        usingMarkedFallback = false
    }

    override func handle(_ event: NSEvent!, client sender: Any!) -> Bool {
        guard let event, event.type == .keyDown else { return false }
        guard let client = sender as? (any IMKTextInput) else { return false }

        syncEngineConfig(for: sender)
        let bundleID = client.bundleIdentifier() ?? AccessibilityHelper.focusedBundleIdentifier()
        guard settings.effectiveEnabled(for: bundleID) else {
            commitAndReset(client: sender)
            return false
        }

        let mods = event.modifierFlags.intersection([.command, .control, .option])

        // Command or Control shortcuts (Cmd+C, Ctrl+C in terminal, etc.) commit & pass through
        if mods.contains(.command) || mods.contains(.control) {
            commitAndReset(client: sender)
            return false
        }

        // Option+W inserts locked literal 'w' / 'W'; any other Option shortcut commits & passes through
        if mods.contains(.option) {
            if settings.optionWLiteral && event.keyCode == UInt16(kVK_ANSI_W) {
                let isUpper = event.modifierFlags.contains(.shift) || event.modifierFlags.contains(.capsLock)
                let action = engine.processLiteralW(uppercase: isUpper)
                return applyAction(action, client: client, passthroughChar: isUpper ? "W" : "w", forceReplace: true)
            }
            commitAndReset(client: sender)
            return false
        }

        let keyCode = Int(event.keyCode)

        // Return / Keypad Enter / Tab: commit immediately and return false (single-Enter send!)
        if keyCode == kVK_Return || keyCode == kVK_ANSI_KeypadEnter || keyCode == kVK_Tab {
            if usingMarkedFallback {
                commitMarkedIfAny(client: sender)
                engine.reset()
                usingMarkedFallback = false
            } else {
                _ = engine.processKey(codepoint: (keyCode == kVK_Tab) ? 0x09 : 0x0A, isBackspace: false)
            }
            return false
        }

        // Navigation keys reset composition
        if keyCode == kVK_LeftArrow || keyCode == kVK_RightArrow ||
           keyCode == kVK_UpArrow || keyCode == kVK_DownArrow ||
           keyCode == kVK_Home || keyCode == kVK_End ||
           keyCode == kVK_PageUp || keyCode == kVK_PageDown ||
           keyCode == kVK_ForwardDelete {
            commitAndReset(client: sender)
            return false
        }

        // Escape: restore modified word to raw ASCII if applicable
        if keyCode == kVK_Escape {
            let action = engine.escapeToRaw()
            if case .replace = action {
                return applyAction(action, client: client, passthroughChar: nil, forceReplace: true)
            }
            commitAndReset(client: sender)
            return false
        }

        // Backspace
        if keyCode == kVK_Delete {
            if usingMarkedFallback {
                let action = engine.processKey(codepoint: 0, isBackspace: true)
                if engine.hasActiveWord {
                    updateMarkedComposition(client: client)
                    return true
                } else {
                    _ = action
                    client.setMarkedText("", selectionRange: NSRange(location: 0, length: 0), replacementRange: NSRange(location: NSNotFound, length: 0))
                    usingMarkedFallback = false
                    return true
                }
            }
            let action = engine.processKey(codepoint: 0, isBackspace: true)
            return applyAction(action, client: client, passthroughChar: nil, forceReplace: false)
        }

        // Printable ASCII character
        guard let chars = event.characters, chars.count == 1,
              let scalar = chars.unicodeScalars.first,
              scalar.value >= 0x20 && scalar.value < 0x7F else {
            commitAndReset(client: sender)
            return false
        }

        let strChar = String(scalar)

        if usingMarkedFallback {
            let action = engine.processKey(codepoint: scalar.value, isBackspace: false)
            if !engine.hasActiveWord {
                // Word ended at delimiter
                if case .replace(_, let text) = action {
                    client.insertText(text, replacementRange: NSRange(location: NSNotFound, length: 0))
                    usingMarkedFallback = false
                    return true
                }
                commitMarkedIfAny(client: sender, suffix: strChar)
                usingMarkedFallback = false
                return true
            }
            updateMarkedComposition(client: client)
            return true
        }

        let action = engine.processKey(codepoint: scalar.value, isBackspace: false)
        return applyAction(action, client: client, passthroughChar: strChar, forceReplace: false)
    }

    private func applyAction(
        _ action: EngineAction,
        client: any IMKTextInput,
        passthroughChar: String?,
        forceReplace: Bool
    ) -> Bool {
        switch action {
        case .passthrough:
            if forceReplace, let passthroughChar {
                client.insertText(passthroughChar, replacementRange: NSRange(location: NSNotFound, length: 0))
                return true
            }
            return false

        case .consumeOnly:
            return true

        case .replace(let backspaces, let text):
            let sel = client.selectedRange()
            if sel.location != NSNotFound && sel.location >= backspaces {
                let replaceRange = NSRange(location: sel.location - backspaces, length: backspaces + sel.length)
                client.insertText(text, replacementRange: replaceRange)
                return true
            }

            if backspaces == 0 {
                client.insertText(text, replacementRange: NSRange(location: NSNotFound, length: 0))
                return true
            }

            // Fallback for clients returning NSNotFound for selectedRange()
            if AccessibilityHelper.isAccessibilityTrusted(prompt: false) {
                injectViaCGEventFallback(backspaces: backspaces, text: text)
                return true
            }

            // Last-resort marked-text fallback
            usingMarkedFallback = true
            updateMarkedComposition(client: client)
            return true
        }
    }

    private func updateMarkedComposition(client: any IMKTextInput) {
        let word = engine.composedWord
        let nsWord = word as NSString
        client.setMarkedText(
            word,
            selectionRange: NSRange(location: nsWord.length, length: 0),
            replacementRange: NSRange(location: NSNotFound, length: 0)
        )
    }

    private func commitMarkedIfAny(client sender: Any?, suffix: String = "") {
        guard usingMarkedFallback, let client = sender as? (any IMKTextInput) else { return }
        let committed = engine.composedWord + suffix
        client.insertText(committed, replacementRange: NSRange(location: NSNotFound, length: 0))
        usingMarkedFallback = false
    }

    private func commitAndReset(client sender: Any?) {
        commitMarkedIfAny(client: sender)
        engine.reset()
        usingMarkedFallback = false
    }

    private func syncEngineConfig(for sender: Any?) {
        let bundleID = (sender as? (any IMKTextInput))?.bundleIdentifier()
            ?? AccessibilityHelper.focusedBundleIdentifier()
        let active = settings.effectiveEnabled(for: bundleID)
        engine.apply(settings: settings, enabledOverride: active)
    }

    private func injectViaCGEventFallback(backspaces: Int, text: String) {
        let src = CGEventSource(stateID: .privateState)
        for _ in 0..<backspaces {
            if let down = CGEvent(keyboardEventSource: src, virtualKey: CGKeyCode(kVK_Delete), keyDown: true),
               let up = CGEvent(keyboardEventSource: src, virtualKey: CGKeyCode(kVK_Delete), keyDown: false) {
                down.post(tap: .cgSessionEventTap)
                up.post(tap: .cgSessionEventTap)
                usleep(900)
            }
        }
        guard !text.isEmpty else { return }
        let units = Array(text.utf16)
        if let down = CGEvent(keyboardEventSource: src, virtualKey: 0, keyDown: true),
           let up = CGEvent(keyboardEventSource: src, virtualKey: 0, keyDown: false) {
            units.withUnsafeBufferPointer { buf in
                guard let base = buf.baseAddress else { return }
                down.keyboardSetUnicodeString(stringLength: buf.count, unicodeString: base)
                up.keyboardSetUnicodeString(stringLength: buf.count, unicodeString: base)
            }
            down.post(tap: .cgSessionEventTap)
            up.post(tap: .cgSessionEventTap)
        }
    }

    // MARK: - Input Source Menu

    override func menu() -> NSMenu! {
        let menu = NSMenu(title: "BoGoTiengViet")

        for mode in WMode.allCases {
            let item = NSMenuItem(
                title: mode.displayName,
                action: #selector(selectWMode(_:)),
                keyEquivalent: ""
            )
            item.target = self
            item.tag = mode.rawValue
            item.state = (settings.wMode == mode) ? .on : .off
            menu.addItem(item)
        }

        menu.addItem(.separator())

        let orthoItem = NSMenuItem(
            title: settings.orthography == .modern ? "Tone: Modern (hoà, thuý)" : "Tone: Traditional (hòa, thúy)",
            action: #selector(toggleOrthography),
            keyEquivalent: ""
        )
        orthoItem.target = self
        menu.addItem(orthoItem)

        let autoRestoreItem = NSMenuItem(
            title: "Auto-Restore English Words",
            action: #selector(toggleAutoRestore),
            keyEquivalent: ""
        )
        autoRestoreItem.target = self
        autoRestoreItem.state = settings.autoRestoreEnglish ? .on : .off
        menu.addItem(autoRestoreItem)

        return menu
    }

    @objc private func selectWMode(_ sender: NSMenuItem) {
        if let mode = WMode(rawValue: sender.tag) {
            settings.wMode = mode
        }
    }

    @objc private func toggleOrthography() {
        settings.orthography = (settings.orthography == .modern) ? .traditional : .modern
    }

    @objc private func toggleAutoRestore() {
        settings.autoRestoreEnglish.toggle()
    }
}
