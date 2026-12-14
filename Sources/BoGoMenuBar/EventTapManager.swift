import Foundation
import Cocoa
import Carbon
import Combine
import BoGoShared

public final class EventTapManager {
    private let settings: BoGoSettings
    private let engine = TelexEngine()
    private let injector = TextInjector()

    private var eventTap: CFMachPort?
    private var runLoopSource: CFRunLoopSource?
    private var cancellables = Set<AnyCancellable>()
    private var currentBundleID: String?

    // Double-Option shortcut tracking
    private var optionDownTimestamp: TimeInterval = 0
    private var optionLastTapTimestamp: TimeInterval = 0
    private var otherKeyDuringOption = false
    private var optionCurrentlyDown = false

    public var onStatusUpdate: (() -> Void)?

    private static let navigationKeyCodes: Set<CGKeyCode> = [
        CGKeyCode(kVK_LeftArrow),
        CGKeyCode(kVK_RightArrow),
        CGKeyCode(kVK_UpArrow),
        CGKeyCode(kVK_DownArrow),
        CGKeyCode(kVK_Home),
        CGKeyCode(kVK_End),
        CGKeyCode(kVK_PageUp),
        CGKeyCode(kVK_PageDown),
        CGKeyCode(kVK_ForwardDelete),
        CGKeyCode(kVK_Help)
    ]

    public init(settings: BoGoSettings = .shared) {
        self.settings = settings
        self.currentBundleID = AccessibilityHelper.focusedBundleIdentifier()
        syncEngineConfig()

        settings.objectWillChange
            .receive(on: DispatchQueue.main)
            .sink { [weak self] _ in
                DispatchQueue.main.async {
                    self?.syncEngineConfig()
                    self?.onStatusUpdate?()
                }
            }
            .store(in: &cancellables)

        NSWorkspace.shared.notificationCenter.addObserver(
            self,
            selector: #selector(handleActiveAppChanged(_:)),
            name: NSWorkspace.didActivateApplicationNotification,
            object: nil
        )
    }

    deinit {
        stop()
        NSWorkspace.shared.notificationCenter.removeObserver(self)
    }

    @discardableResult
    public func start() -> Bool {
        if eventTap != nil {
            return true
        }

        let mask =
            (1 << CGEventType.keyDown.rawValue) |
            (1 << CGEventType.flagsChanged.rawValue) |
            (1 << CGEventType.leftMouseDown.rawValue) |
            (1 << CGEventType.rightMouseDown.rawValue) |
            (1 << CGEventType.otherMouseDown.rawValue)

        let selfPtr = Unmanaged.passUnretained(self).toOpaque()
        guard let tap = CGEvent.tapCreate(
            tap: .cgSessionEventTap,
            place: .headInsertEventTap,
            options: .defaultTap,
            eventsOfInterest: CGEventMask(mask),
            callback: { proxy, type, event, refcon in
                guard let refcon else {
                    return Unmanaged.passUnretained(event)
                }
                let manager = Unmanaged<EventTapManager>.fromOpaque(refcon).takeUnretainedValue()
                return manager.handleEvent(proxy: proxy, type: type, event: event)
            },
            userInfo: selfPtr
        ) else {
            return false
        }

        let source = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, tap, 0)
        CFRunLoopAddSource(CFRunLoopGetMain(), source, .commonModes)
        CGEvent.tapEnable(tap: tap, enable: true)

        self.eventTap = tap
        self.runLoopSource = source
        return true
    }

    public func stop() {
        if let source = runLoopSource {
            CFRunLoopRemoveSource(CFRunLoopGetMain(), source, .commonModes)
            runLoopSource = nil
        }
        if let tap = eventTap {
            CGEvent.tapEnable(tap: tap, enable: false)
            CFMachPortInvalidate(tap)
            eventTap = nil
        }
    }

    public var isRunning: Bool {
        eventTap != nil
    }

    public func toggleLanguageForCurrentApp() {
        let bundleID = currentBundleID ?? AccessibilityHelper.focusedBundleIdentifier()
        let next = !settings.effectiveEnabled(for: bundleID)
        settings.setEffectiveEnabled(next, for: bundleID)
        engine.reset()
        syncEngineConfig()
        onStatusUpdate?()
    }

    public func syncEngineConfig() {
        let bundleID = currentBundleID ?? AccessibilityHelper.focusedBundleIdentifier()
        let active = settings.effectiveEnabled(for: bundleID)
        engine.apply(settings: settings, enabledOverride: active)
    }

    @objc private func handleActiveAppChanged(_ notification: Notification) {
        let app = notification.userInfo?[NSWorkspace.applicationUserInfoKey] as? NSRunningApplication
        currentBundleID = app?.bundleIdentifier ?? AccessibilityHelper.focusedBundleIdentifier()
        engine.reset()
        syncEngineConfig()
        onStatusUpdate?()
    }

    private func handleEvent(
        proxy: CGEventTapProxy,
        type: CGEventType,
        event: CGEvent
    ) -> Unmanaged<CGEvent>? {
        if type == .tapDisabledByTimeout || type == .tapDisabledByUserInput {
            if let tap = eventTap {
                CGEvent.tapEnable(tap: tap, enable: true)
            }
            return Unmanaged.passUnretained(event)
        }

        if event.getIntegerValueField(.eventSourceUserData) == TextInjector.selfEventMarker {
            return Unmanaged.passUnretained(event)
        }

        if type == .leftMouseDown || type == .rightMouseDown || type == .otherMouseDown {
            engine.reset()
            return Unmanaged.passUnretained(event)
        }

        if type == .flagsChanged {
            handleFlagsChanged(event)
            return Unmanaged.passUnretained(event)
        }

        guard type == .keyDown else {
            return Unmanaged.passUnretained(event)
        }

        if optionCurrentlyDown {
            otherKeyDuringOption = true
        }

        let keyCode = CGKeyCode(event.getIntegerValueField(.keyboardEventKeycode))
        let flags = event.flags

        if handleToggleShortcutIfMatched(keyCode: keyCode, flags: flags) {
            return nil
        }

        // Never intercept secure password fields (macOS Secure Event Input)
        if IsSecureEventInputEnabled() {
            engine.reset()
            return Unmanaged.passUnretained(event)
        }

        let bundleID = currentBundleID ?? AccessibilityHelper.focusedBundleIdentifier()
        let isEnabled = settings.effectiveEnabled(for: bundleID)
        guard isEnabled else {
            return Unmanaged.passUnretained(event)
        }

        // Command or Control shortcuts reset word buffer and pass through
        if flags.contains(.maskCommand) || flags.contains(.maskControl) {
            engine.reset()
            return Unmanaged.passUnretained(event)
        }

        // Option+W / Option+Shift+W -> insert locked literal 'w' / 'W'
        if flags.contains(.maskAlternate) {
            if settings.optionWLiteral && keyCode == CGKeyCode(kVK_ANSI_W) {
                let isUpper = flags.contains(.maskShift) || flags.contains(.maskAlphaShift)
                let action = engine.processLiteralW(uppercase: isUpper)
                let strategy = AppCompatibilityDetector.strategy(for: bundleID, settings: settings)
                switch action {
                case .passthrough:
                    injector.injectReplacement(backspaces: 0, text: isUpper ? "W" : "w", strategy: strategy)
                case .replace(let bs, let text):
                    injector.injectReplacement(backspaces: bs, text: text, strategy: strategy)
                case .consumeOnly:
                    break
                }
                return nil
            }
            engine.reset()
            return Unmanaged.passUnretained(event)
        }

        // Navigation keys reset composition buffer
        if Self.navigationKeyCodes.contains(keyCode) {
            engine.reset()
            return Unmanaged.passUnretained(event)
        }

        // Escape key: undo composed diacritics of current word back to raw ASCII if modified
        if keyCode == CGKeyCode(kVK_Escape) {
            let action = engine.escapeToRaw()
            if case .replace(let bs, let text) = action {
                let strategy = AppCompatibilityDetector.strategy(for: bundleID, settings: settings)
                injector.injectReplacement(backspaces: bs, text: text, strategy: strategy)
                return nil
            }
            return Unmanaged.passUnretained(event)
        }

        let strategy = AppCompatibilityDetector.strategy(for: bundleID, settings: settings)

        // Backspace (0x33)
        if keyCode == CGKeyCode(kVK_Delete) {
            let action = engine.processKey(codepoint: 0, isBackspace: true)
            return applyAction(action, event: event, strategy: strategy)
        }

        // Return / Keypad Enter: preserve screen text, reset engine, pass through cleanly (single Enter!)
        if keyCode == CGKeyCode(kVK_Return) || keyCode == CGKeyCode(kVK_ANSI_KeypadEnter) {
            _ = engine.processKey(codepoint: 0x0A, isBackspace: false)
            return Unmanaged.passUnretained(event)
        }

        // Tab
        if keyCode == CGKeyCode(kVK_Tab) {
            _ = engine.processKey(codepoint: 0x09, isBackspace: false)
            return Unmanaged.passUnretained(event)
        }

        // Extract typed character from CGEvent
        var unicodeBuffer = [UniChar](repeating: 0, count: 8)
        var actualLength = 0
        event.keyboardGetUnicodeString(
            maxStringLength: unicodeBuffer.count,
            actualStringLength: &actualLength,
            unicodeString: &unicodeBuffer
        )

        guard actualLength == 1 else {
            engine.reset()
            return Unmanaged.passUnretained(event)
        }

        let scalar = UInt32(unicodeBuffer[0])
        guard scalar >= 0x20 && scalar < 0x7F else {
            engine.reset()
            return Unmanaged.passUnretained(event)
        }

        let action = engine.processKey(codepoint: scalar, isBackspace: false)
        return applyAction(action, event: event, strategy: strategy)
    }

    private func applyAction(
        _ action: EngineAction,
        event: CGEvent,
        strategy: InjectionStrategy
    ) -> Unmanaged<CGEvent>? {
        switch action {
        case .passthrough:
            return Unmanaged.passUnretained(event)
        case .consumeOnly:
            return nil
        case .replace(let backspaces, let text):
            injector.injectReplacement(backspaces: backspaces, text: text, strategy: strategy)
            return nil
        }
    }

    private func handleToggleShortcutIfMatched(keyCode: CGKeyCode, flags: CGEventFlags) -> Bool {
        let relevant: CGEventFlags = [.maskCommand, .maskControl, .maskAlternate, .maskShift]
        let cleanFlags = flags.intersection(relevant)

        switch settings.toggleShortcut {
        case .ctrlSpace:
            if keyCode == CGKeyCode(kVK_Space) && cleanFlags == .maskControl {
                DispatchQueue.main.async { [weak self] in
                    self?.toggleLanguageForCurrentApp()
                }
                return true
            }
        case .cmdShiftV:
            if keyCode == CGKeyCode(kVK_ANSI_V) && cleanFlags == [.maskCommand, .maskShift] {
                DispatchQueue.main.async { [weak self] in
                    self?.toggleLanguageForCurrentApp()
                }
                return true
            }
        case .doubleOption:
            break
        }
        return false
    }

    private func handleFlagsChanged(_ event: CGEvent) {
        guard settings.toggleShortcut == .doubleOption else { return }
        let relevant: CGEventFlags = [.maskCommand, .maskControl, .maskAlternate, .maskShift]
        let cleanFlags = event.flags.intersection(relevant)
        let now = ProcessInfo.processInfo.systemUptime

        if cleanFlags == .maskAlternate && !optionCurrentlyDown {
            optionCurrentlyDown = true
            optionDownTimestamp = now
            otherKeyDuringOption = false
        } else if cleanFlags.isEmpty && optionCurrentlyDown {
            optionCurrentlyDown = false
            if !otherKeyDuringOption && (now - optionDownTimestamp) < 0.30 {
                if (now - optionLastTapTimestamp) < 0.38 {
                    optionLastTapTimestamp = 0
                    DispatchQueue.main.async { [weak self] in
                        self?.toggleLanguageForCurrentApp()
                    }
                } else {
                    optionLastTapTimestamp = now
                }
            }
        } else if !cleanFlags.isEmpty && cleanFlags != .maskAlternate {
            otherKeyDuringOption = true
        }
    }
}
