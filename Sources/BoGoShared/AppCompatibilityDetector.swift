import Foundation
import AppKit
import ApplicationServices

public enum InjectionStrategy: String, Sendable {
    case fastUnicodeBatch
    case autocompleteSafe
    case terminalPaced
}

public enum AppCompatibilityDetector {
    private static let autocompleteBundleIDs: Set<String> = [
        "com.google.Chrome",
        "com.google.Chrome.canary",
        "com.apple.Safari",
        "company.thebrowser.Browser",
        "com.brave.Browser",
        "com.microsoft.edgemac",
        "org.mozilla.firefox",
        "org.chromium.Chromium",
        "com.operasoftware.Opera",
        "com.vivaldi.Vivaldi",
        "com.apple.Spotlight",
        "com.raycast.macos",
        "com.runningwithcrayons.Alfred",
        "com.microsoft.Excel"
    ]

    private static let terminalBundleIDs: Set<String> = [
        "com.apple.Terminal",
        "com.googlecode.iterm2",
        "dev.warp.Warp-Stable",
        "com.mitchellh.ghostty",
        "net.kovidgoyal.kitty",
        "org.alacritty",
        "com.github.wez.wezterm",
        "com.microsoft.VSCode",
        "com.microsoft.VSCodeInsiders",
        "com.todesktop.230313mzl4w4u92" /* Cursor */
    ]

    public static func strategy(for bundleID: String?, settings: BoGoSettings) -> InjectionStrategy {
        guard let bundleID else { return .fastUnicodeBatch }
        if settings.browserAutocompleteFix && autocompleteBundleIDs.contains(bundleID) {
            return .autocompleteSafe
        }
        if settings.terminalPacingFix && terminalBundleIDs.contains(bundleID) {
            return .terminalPaced
        }
        return .fastUnicodeBatch
    }

    public static func isAutocompleteCandidate(_ bundleID: String?) -> Bool {
        guard let bundleID else { return false }
        return autocompleteBundleIDs.contains(bundleID)
    }

    public static func isTerminalCandidate(_ bundleID: String?) -> Bool {
        guard let bundleID else { return false }
        return terminalBundleIDs.contains(bundleID)
    }
}

public enum AccessibilityHelper {
    public static func isAccessibilityTrusted(prompt: Bool = false) -> Bool {
        let key = kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String
        let options = [key: prompt] as CFDictionary
        return AXIsProcessTrustedWithOptions(options)
    }

    public static func focusedBundleIdentifier() -> String? {
        return NSWorkspace.shared.frontmostApplication?.bundleIdentifier
    }

    public static func focusedApplicationName() -> String? {
        return NSWorkspace.shared.frontmostApplication?.localizedName
    }

    /// Detects whether the focused UI element currently has an active inline autocomplete selection.
    /// Prevents blindly emitting ForwardDelete mid-paragraph where text exists after the caret.
    public static func hasInlineAutocompleteSelection() -> Bool {
        guard AXIsProcessTrusted() else { return false }
        let systemWide = AXUIElementCreateSystemWide()
        var focusedRef: CFTypeRef?
        guard AXUIElementCopyAttributeValue(
            systemWide,
            kAXFocusedUIElementAttribute as CFString,
            &focusedRef
        ) == .success, let focusedElement = focusedRef else {
            return false
        }

        let axElement = focusedElement as! AXUIElement

        var roleRef: CFTypeRef?
        if AXUIElementCopyAttributeValue(
            axElement,
            kAXRoleAttribute as CFString,
            &roleRef
        ) == .success, let role = roleRef as? String {
            let singleLineRoles: Set<String> = [
                kAXTextFieldRole as String,
                kAXComboBoxRole as String,
                "AXSearchField"
            ]
            guard singleLineRoles.contains(role) else {
                return false
            }
        }

        var selectedTextRef: CFTypeRef?
        if AXUIElementCopyAttributeValue(
            axElement,
            kAXSelectedTextAttribute as CFString,
            &selectedTextRef
        ) == .success, let selectedText = selectedTextRef as? String, !selectedText.isEmpty {
            return true
        }

        var rangeRef: CFTypeRef?
        if AXUIElementCopyAttributeValue(
            axElement,
            kAXSelectedTextRangeAttribute as CFString,
            &rangeRef
        ) == .success, let rangeVal = rangeRef, CFGetTypeID(rangeVal) == AXValueGetTypeID() {
            let axRangeVal = rangeVal as! AXValue
            var cfRange = CFRange(location: 0, length: 0)
            if AXValueGetValue(axRangeVal, .cfRange, &cfRange), cfRange.length > 0 {
                return true
            }
        }

        return false
    }
}
