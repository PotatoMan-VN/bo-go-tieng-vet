import Foundation
import Cocoa
import Combine
import BoGoShared

public final class StatusBarController: NSObject {
    private let statusItem: NSStatusItem
    private let settings: BoGoSettings
    private let tapManager: EventTapManager
    private let onOpenSettings: () -> Void
    private var cancellables = Set<AnyCancellable>()

    public init(
        settings: BoGoSettings,
        tapManager: EventTapManager,
        onOpenSettings: @escaping () -> Void
    ) {
        self.statusItem = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
        self.settings = settings
        self.tapManager = tapManager
        self.onOpenSettings = onOpenSettings
        super.init()

        updateStatusButton()
        buildMenu()

        settings.objectWillChange
            .receive(on: DispatchQueue.main)
            .sink { [weak self] _ in
                DispatchQueue.main.async {
                    self?.updateStatusButton()
                    self?.buildMenu()
                }
            }
            .store(in: &cancellables)
    }

    public func refresh() {
        updateStatusButton()
        buildMenu()
    }

    private func updateStatusButton() {
        guard let button = statusItem.button else { return }
        let frontBundle = AccessibilityHelper.focusedBundleIdentifier()
        let active = settings.effectiveEnabled(for: frontBundle)
        let title: String
        if !active {
            title = "EN"
        } else if settings.wMode == .smart {
            title = "VI·W"
        } else {
            title = "VI"
        }

        let font = NSFont.monospacedSystemFont(ofSize: 12, weight: .semibold)
        let attrs: [NSAttributedString.Key: Any] = [
            .font: font
        ]
        button.attributedTitle = NSAttributedString(string: title, attributes: attrs)
        button.toolTip = active
            ? "BoGoTiengViet — Vietnamese Telex (\(settings.wMode.displayName))"
            : "BoGoTiengViet — English Passthrough"
    }

    private func buildMenu() {
        let menu = NSMenu()
        let frontBundle = AccessibilityHelper.focusedBundleIdentifier()
        let frontName = AccessibilityHelper.focusedApplicationName() ?? frontBundle ?? "Current App"
        let active = settings.effectiveEnabled(for: frontBundle)

        let toggleTitle = active
            ? "Mode: Vietnamese Telex (Switch to EN)"
            : "Mode: English (Switch to VI)"
        let toggleItem = NSMenuItem(
            title: toggleTitle,
            action: #selector(toggleMode),
            keyEquivalent: ""
        )
        toggleItem.target = self
        menu.addItem(toggleItem)

        if !AccessibilityHelper.isAccessibilityTrusted(prompt: false) {
            let axItem = NSMenuItem(
                title: "⚠ Grant Accessibility Permission...",
                action: #selector(requestAccessibility),
                keyEquivalent: ""
            )
            axItem.target = self
            menu.addItem(axItem)
        }

        menu.addItem(.separator())

        // W Typing Mode Submenu
        let wMenu = NSMenu()
        for mode in WMode.allCases {
            let item = NSMenuItem(
                title: mode.displayName,
                action: #selector(selectWMode(_:)),
                keyEquivalent: ""
            )
            item.target = self
            item.tag = mode.rawValue
            item.state = (settings.wMode == mode) ? .on : .off
            wMenu.addItem(item)
        }
        let wParent = NSMenuItem(title: "W Typing Mode", action: nil, keyEquivalent: "")
        wParent.submenu = wMenu
        menu.addItem(wParent)

        // Orthography Submenu
        let orthoMenu = NSMenu()
        for style in OrthographyStyle.allCases {
            let item = NSMenuItem(
                title: style.displayName,
                action: #selector(selectOrthography(_:)),
                keyEquivalent: ""
            )
            item.target = self
            item.tag = style.rawValue
            item.state = (settings.orthography == style) ? .on : .off
            orthoMenu.addItem(item)
        }
        let orthoParent = NSMenuItem(title: "Tone Placement", action: nil, keyEquivalent: "")
        orthoParent.submenu = orthoMenu
        menu.addItem(orthoParent)

        menu.addItem(.separator())

        let autoRestoreItem = NSMenuItem(
            title: "Auto-Restore English Words",
            action: #selector(toggleAutoRestore),
            keyEquivalent: ""
        )
        autoRestoreItem.target = self
        autoRestoreItem.state = settings.autoRestoreEnglish ? .on : .off
        menu.addItem(autoRestoreItem)

        let bracketItem = NSMenuItem(
            title: "Use [ and ] for ơ / ư",
            action: #selector(toggleBrackets),
            keyEquivalent: ""
        )
        bracketItem.target = self
        bracketItem.state = settings.bracketTelex ? .on : .off
        menu.addItem(bracketItem)

        let smartAppItem = NSMenuItem(
            title: "Remember Mode Per App",
            action: #selector(toggleSmartPerApp),
            keyEquivalent: ""
        )
        smartAppItem.target = self
        smartAppItem.state = settings.smartPerAppMode ? .on : .off
        menu.addItem(smartAppItem)

        if let frontBundle, frontBundle != Bundle.main.bundleIdentifier {
            let isExcluded = settings.excludedBundleIDs.contains(frontBundle)
            let excludeItem = NSMenuItem(
                title: isExcluded ? "Re-enable in \(frontName)" : "Exclude \(frontName) (Games/Raw)",
                action: #selector(toggleExcludeFrontApp(_:)),
                keyEquivalent: ""
            )
            excludeItem.target = self
            excludeItem.representedObject = frontBundle
            menu.addItem(excludeItem)
        }

        menu.addItem(.separator())

        let settingsItem = NSMenuItem(
            title: "Settings & Live Playground...",
            action: #selector(openSettings),
            keyEquivalent: ","
        )
        settingsItem.target = self
        menu.addItem(settingsItem)

        let quitItem = NSMenuItem(
            title: "Quit BoGoTiengViet",
            action: #selector(quitApp),
            keyEquivalent: "q"
        )
        quitItem.target = self
        menu.addItem(quitItem)

        statusItem.menu = menu
    }

    @objc private func toggleMode() {
        tapManager.toggleLanguageForCurrentApp()
        refresh()
    }

    @objc private func requestAccessibility() {
        _ = AccessibilityHelper.isAccessibilityTrusted(prompt: true)
        _ = tapManager.start()
        refresh()
    }

    @objc private func selectWMode(_ sender: NSMenuItem) {
        if let mode = WMode(rawValue: sender.tag) {
            settings.wMode = mode
        }
    }

    @objc private func selectOrthography(_ sender: NSMenuItem) {
        if let style = OrthographyStyle(rawValue: sender.tag) {
            settings.orthography = style
        }
    }

    @objc private func toggleAutoRestore() {
        settings.autoRestoreEnglish.toggle()
    }

    @objc private func toggleBrackets() {
        settings.bracketTelex.toggle()
    }

    @objc private func toggleSmartPerApp() {
        settings.smartPerAppMode.toggle()
    }

    @objc private func toggleExcludeFrontApp(_ sender: NSMenuItem) {
        guard let bundleID = sender.representedObject as? String else { return }
        if settings.excludedBundleIDs.contains(bundleID) {
            settings.excludedBundleIDs.remove(bundleID)
        } else {
            settings.excludedBundleIDs.insert(bundleID)
        }
        tapManager.syncEngineConfig()
        refresh()
    }

    @objc private func openSettings() {
        onOpenSettings()
    }

    @objc private func quitApp() {
        NSApplication.shared.terminate(nil)
    }
}
