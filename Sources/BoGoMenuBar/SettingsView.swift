import SwiftUI
import AppKit
import ServiceManagement
import BoGoShared

public final class SettingsViewModel: ObservableObject {
    @Published public var axTrusted: Bool = AccessibilityHelper.isAccessibilityTrusted(prompt: false)
    @Published public var launchAtLogin: Bool = false
    @Published public var newBundleID: String = ""
    @Published public var installMessage: String? = nil
    public let playgroundModel = PlaygroundViewModel()

    public init() {
        if #available(macOS 13.0, *) {
            self.launchAtLogin = (SMAppService.mainApp.status == .enabled)
        }
    }

    public func refreshStatus() {
        axTrusted = AccessibilityHelper.isAccessibilityTrusted(prompt: false)
        if #available(macOS 13.0, *) {
            launchAtLogin = (SMAppService.mainApp.status == .enabled)
        }
    }

    public func setLaunchAtLogin(_ enabled: Bool) {
        if #available(macOS 13.0, *) {
            do {
                if enabled {
                    try SMAppService.mainApp.register()
                } else {
                    try SMAppService.mainApp.unregister()
                }
            } catch {
                // Keep UI synchronized with actual system registration state
            }
            launchAtLogin = (SMAppService.mainApp.status == .enabled)
        }
    }
}

public struct SettingsView: View {
    @ObservedObject var settings: BoGoSettings
    @ObservedObject var viewModel: SettingsViewModel
    let tapManager: EventTapManager

    public init(settings: BoGoSettings, viewModel: SettingsViewModel, tapManager: EventTapManager) {
        self.settings = settings
        self.viewModel = viewModel
        self.tapManager = tapManager
    }

    public var body: some View {
        TabView {
            generalTab
                .tabItem {
                    Label("General", systemImage: "gearshape")
                }

            wAndTelexTab
                .tabItem {
                    Label("W & Telex", systemImage: "keyboard")
                }

            appsTab
                .tabItem {
                    Label("Apps & Fixes", systemImage: "macwindow")
                }

            LivePlaygroundView(settings: settings, model: viewModel.playgroundModel)
                .tabItem {
                    Label("Playground", systemImage: "text.cursor")
                }
        }
        .frame(width: 640, height: 470)
        .onAppear {
            viewModel.refreshStatus()
        }
    }

    private var generalTab: some View {
        Form {
            Section("Permissions & Engine") {
                HStack {
                    Image(systemName: viewModel.axTrusted ? "checkmark.seal.fill" : "exclamationmark.triangle.fill")
                        .foregroundColor(viewModel.axTrusted ? .green : .orange)
                    VStack(alignment: .leading, spacing: 2) {
                        Text(viewModel.axTrusted ? "Accessibility Granted" : "Accessibility Permission Required")
                            .font(.headline)
                        Text(viewModel.axTrusted
                             ? "Global CGEventTap is active across all macOS apps with zero underline."
                             : "Needed for global keyboard interception outside this window.")
                            .font(.caption)
                            .foregroundColor(.secondary)
                    }
                    Spacer()
                    if !viewModel.axTrusted {
                        Button("Grant Access") {
                            _ = AccessibilityHelper.isAccessibilityTrusted(prompt: true)
                            _ = tapManager.start()
                            DispatchQueue.main.asyncAfter(deadline: .now() + 0.5) {
                                viewModel.refreshStatus()
                            }
                        }
                        .buttonStyle(.borderedProminent)
                    }
                }
            }

            Section("Language & Shortcut") {
                Toggle("Vietnamese Telex Enabled (VI)", isOn: $settings.isVietnameseEnabled)

                Picker("Toggle Shortcut", selection: $settings.toggleShortcut) {
                    ForEach(ToggleShortcut.allCases) { shortcut in
                        Text(shortcut.displayName).tag(shortcut)
                    }
                }

                if #available(macOS 13.0, *) {
                    Toggle("Launch at Login", isOn: Binding<Bool>(
                        get: { viewModel.launchAtLogin },
                        set: { newValue in viewModel.setLaunchAtLogin(newValue) }
                    ))
                }
            }

            Section("Optional InputMethodKit Input Source") {
                VStack(alignment: .leading, spacing: 6) {
                    Text("You can also install BoGoTiengVietIM.app into ~/Library/Input Methods/ to select BoGoTiengViet from macOS Input Sources.")
                        .font(.caption)
                        .foregroundColor(.secondary)
                    HStack {
                        Button("Install BoGoTiengVietIM...") {
                            installIMKitBundle()
                        }
                        if let installMessage = viewModel.installMessage {
                            Text(installMessage)
                                .font(.caption)
                                .foregroundColor(.secondary)
                        }
                    }
                }
            }

            Section {
                HStack {
                    Spacer()
                    Button("Reset All Settings to Default") {
                        settings.resetToDefaults()
                    }
                }
            }
        }
        .formStyle(.grouped)
    }

    private var wAndTelexTab: some View {
        Form {
            Section("Type 'w' in Vietnamese") {
                Picker("W Behavior", selection: $settings.wMode) {
                    ForEach(WMode.allCases) { mode in
                        Text(mode.displayName).tag(mode)
                    }
                }
                .pickerStyle(.radioGroup)

                Text(settings.wMode.descriptionText)
                    .font(.caption)
                    .foregroundColor(.secondary)

                VStack(alignment: .leading, spacing: 4) {
                    Text("Examples in current mode:")
                        .font(.caption.bold())
                    if settings.wMode == .smart {
                        Text("• w → w, www → www, web → web, wifi → wifi, new → new, swift → swift")
                        Text("• aw → ă (ăn), ow → ơ (mơ), uw → ư (tư), uow → ươ (được, trường)")
                        Text("• ww escapes: aww → aw, oww → ow, uoww → uow, uwoww → uow")
                    } else if settings.wMode == .classic {
                        Text("• w → ư, ws → ứ, wf → ừ, ww → w")
                        Text("• English w-words (web, wifi, new) auto-restore when enabled")
                    } else {
                        Text("• Only immediately preceding a/o/u becomes ă/ơ/ư; standalone w → w")
                    }
                }
                .font(.caption.monospaced())
                .foregroundColor(.secondary)

                Toggle("Option+W (⌥W) inserts locked literal 'w'", isOn: $settings.optionWLiteral)
            }

            Section("Telex & Orthography Rules") {
                Picker("Tone Placement", selection: $settings.orthography) {
                    ForEach(OrthographyStyle.allCases) { style in
                        Text(style.displayName).tag(style)
                    }
                }

                Toggle("Auto-restore English / invalid Vietnamese words", isOn: $settings.autoRestoreEnglish)
                Toggle("Use [ and ] for ơ and ư (disables literal brackets)", isOn: $settings.bracketTelex)
                Toggle("Quick Telex (cc→ch, gg→gi, kk→kh, nn→ng, pp→ph, qq→qu, tt→th)", isOn: $settings.quickTelex)
                Toggle("Allow f, j, w, z as initial consonants", isOn: $settings.allowForeignConsonants)
            }
        }
        .formStyle(.grouped)
    }

    private var appsTab: some View {
        Form {
            Section("macOS Built-in Bug Fixes") {
                Toggle("Fix Browser & Spotlight Autocomplete (Chrome, Safari, Arc, Spotlight, Excel)", isOn: $settings.browserAutocompleteFix)
                Toggle("Terminal Keystroke Pacing (Terminal, iTerm2, Warp, Ghostty, VS Code)", isOn: $settings.terminalPacingFix)
                Toggle("Smart Per-App Mode (remember VI / EN per application)", isOn: $settings.smartPerAppMode)
            }

            Section("Excluded Apps (Always English / Raw)") {
                HStack {
                    TextField("Bundle ID (e.g. com.riotgames.LeagueofLegends)", text: $viewModel.newBundleID)
                    Button("Add") {
                        let trimmed = viewModel.newBundleID.trimmingCharacters(in: .whitespacesAndNewlines)
                        if !trimmed.isEmpty {
                            settings.excludedBundleIDs.insert(trimmed)
                            viewModel.newBundleID = ""
                        }
                    }
                }

                if settings.excludedBundleIDs.isEmpty {
                    Text("No excluded apps. You can also exclude the active app from the menu bar.")
                        .font(.caption)
                        .foregroundColor(.secondary)
                } else {
                    ForEach(Array(settings.excludedBundleIDs).sorted(), id: \.self) { bundleID in
                        HStack {
                            Text(bundleID)
                                .font(.body.monospaced())
                            Spacer()
                            Button("Remove") {
                                settings.excludedBundleIDs.remove(bundleID)
                            }
                            .buttonStyle(.borderless)
                        }
                    }
                }
            }
        }
        .formStyle(.grouped)
    }

    private func installIMKitBundle() {
        let fm = FileManager.default
        let appDir = Bundle.main.bundleURL.deletingLastPathComponent()
        let candidates = [
            Bundle.main.bundleURL.appendingPathComponent("Contents/Resources/BoGoTiengVietIM.app"),
            appDir.appendingPathComponent("BoGoTiengVietIM.app")
        ]
        guard let src = candidates.first(where: { fm.fileExists(atPath: $0.path) }) else {
            viewModel.installMessage = "Run ./scripts/install-macos.sh to build & install BoGoTiengVietIM.app."
            return
        }
        let destDir = fm.homeDirectoryForCurrentUser.appendingPathComponent("Library/Input Methods")
        let dest = destDir.appendingPathComponent("BoGoTiengVietIM.app")
        do {
            try fm.createDirectory(at: destDir, withIntermediateDirectories: true)
            if fm.fileExists(atPath: dest.path) {
                try fm.removeItem(at: dest)
            }
            try fm.copyItem(at: src, to: dest)
            viewModel.installMessage = "Installed to ~/Library/Input Methods/. Re-login and add in System Settings → Keyboard → Input Sources."
        } catch {
            viewModel.installMessage = "Install failed: \(error.localizedDescription)"
        }
    }
}
