import Foundation
import CoreGraphics
import Carbon
import BoGoShared

public final class TextInjector {
    /// Magic userData value ("VTLX") attached to synthetic events so our tap ignores them.
    public static let selfEventMarker: Int64 = 0x5654_4C58

    private let source: CGEventSource?

    public init() {
        self.source = CGEventSource(stateID: .privateState)
    }

    public func injectReplacement(backspaces: Int, text: String, strategy: InjectionStrategy) {
        if strategy == .autocompleteSafe && backspaces > 0 && AccessibilityHelper.hasInlineAutocompleteSelection() {
            postKey(virtualKey: CGKeyCode(kVK_ForwardDelete))
            usleep(2000)
        }

        if backspaces > 0 {
            let bsDelay: useconds_t
            switch strategy {
            case .fastUnicodeBatch:
                bsDelay = 150
            case .autocompleteSafe:
                bsDelay = 350
            case .terminalPaced:
                bsDelay = 1200
            }

            for _ in 0..<backspaces {
                postKey(virtualKey: CGKeyCode(kVK_Delete))
                if bsDelay > 0 {
                    usleep(bsDelay)
                }
            }

            if strategy == .terminalPaced {
                usleep(2000)
            } else if strategy == .autocompleteSafe {
                usleep(600)
            }
        }

        guard !text.isEmpty else { return }

        let utf16 = Array(text.utf16)
        if strategy == .terminalPaced {
            for unit in utf16 {
                postUnicodeUnits([unit])
                usleep(1200)
            }
            return
        }

        // Chunk UTF-16 units in batches of <= 16 (macOS CGEventKeyboardSetUnicodeString limit is 20)
        let chunkSize = 16
        var idx = 0
        while idx < utf16.count {
            let end = min(idx + chunkSize, utf16.count)
            let slice = Array(utf16[idx..<end])
            postUnicodeUnits(slice)
            idx = end
            if idx < utf16.count {
                usleep(300)
            }
        }
    }

    private func postKey(virtualKey: CGKeyCode) {
        guard let down = CGEvent(keyboardEventSource: source, virtualKey: virtualKey, keyDown: true),
              let up = CGEvent(keyboardEventSource: source, virtualKey: virtualKey, keyDown: false) else {
            return
        }
        down.setIntegerValueField(.eventSourceUserData, value: Self.selfEventMarker)
        up.setIntegerValueField(.eventSourceUserData, value: Self.selfEventMarker)
        down.post(tap: .cgSessionEventTap)
        up.post(tap: .cgSessionEventTap)
    }

    private func postUnicodeUnits(_ units: [UniChar]) {
        guard !units.isEmpty,
              let down = CGEvent(keyboardEventSource: source, virtualKey: 0, keyDown: true),
              let up = CGEvent(keyboardEventSource: source, virtualKey: 0, keyDown: false) else {
            return
        }
        units.withUnsafeBufferPointer { buf in
            guard let base = buf.baseAddress else { return }
            down.keyboardSetUnicodeString(stringLength: buf.count, unicodeString: base)
            up.keyboardSetUnicodeString(stringLength: buf.count, unicodeString: base)
        }
        down.setIntegerValueField(.eventSourceUserData, value: Self.selfEventMarker)
        up.setIntegerValueField(.eventSourceUserData, value: Self.selfEventMarker)
        down.post(tap: .cgSessionEventTap)
        up.post(tap: .cgSessionEventTap)
    }
}
