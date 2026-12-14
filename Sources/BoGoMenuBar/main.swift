import SwiftUI
import AppKit
import BoGoShared

final class AppDelegate: NSObject, NSApplicationDelegate {
    private let settings = BoGoSettings.shared
    private let settingsViewModel = SettingsViewModel()
    private lazy var tapManager = EventTapManager(settings: settings)
    private var statusBarController: StatusBarController?
    private var settingsWindow: NSWindow?

    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(.accessory)

        statusBarController = StatusBarController(
            settings: settings,
            tapManager: tapManager,
            onOpenSettings: { [weak self] in
                self?.showSettingsWindow()
            }
        )

        tapManager.onStatusUpdate = { [weak self] in
            self?.statusBarController?.refresh()
        }

        let started = tapManager.start()
        if !started || !AccessibilityHelper.isAccessibilityTrusted(prompt: false) {
            showSettingsWindow()
        }
    }

    func showSettingsWindow() {
        if settingsWindow == nil {
            let view = SettingsView(
                settings: settings,
                viewModel: settingsViewModel,
                tapManager: tapManager
            )
            let hosting = NSHostingView(rootView: view)
            let window = NSWindow(
                contentRect: NSRect(x: 0, y: 0, width: 640, height: 470),
                styleMask: [.titled, .closable, .miniaturizable],
                backing: .buffered,
                defer: false
            )
            window.title = "BoGoTiengViet — Vietnamese Telex"
            window.contentView = hosting
            window.center()
            window.isReleasedWhenClosed = false
            self.settingsWindow = window
        }

        settingsWindow?.makeKeyAndOrderFront(nil)
        if #available(macOS 14.0, *) {
            NSApp.activate()
        } else {
            NSApp.activate(ignoringOtherApps: true)
        }
    }
}

let app = NSApplication.shared
let delegate = AppDelegate()
app.delegate = delegate
app.run()
