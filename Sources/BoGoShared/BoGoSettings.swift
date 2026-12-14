import Foundation
import Combine
import CVietTelexCore

public enum WMode: Int, CaseIterable, Identifiable, Codable {
    case smart = 0
    case classic = 1
    case prefixOnly = 2

    public var id: Int { rawValue }

    public var displayName: String {
        switch self {
        case .smart:
            return "Smart W (Recommended)"
        case .classic:
            return "Classic Telex (w → ư)"
        case .prefixOnly:
            return "Prefix-Only W (aw / ow / uw)"
        }
    }

    public var descriptionText: String {
        switch self {
        case .smart:
            return "Standalone/initial w types 'w' (web, wifi, WASD, new, view), while aw/ow/uw still compose ă/ơ/ư and ww escapes to w."
        case .classic:
            return "Standalone w types ư (ws → ứ, ww → w), with automatic English w-word restoration."
        case .prefixOnly:
            return "Only transforms immediately preceding a, o, or u (aw, ow, uw, uow); standalone w always stays literal w."
        }
    }

    var cValue: vt_w_mode_t {
        switch self {
        case .smart: return VT_W_MODE_SMART
        case .classic: return VT_W_MODE_CLASSIC
        case .prefixOnly: return VT_W_MODE_PREFIX_ONLY
        }
    }
}

public enum OrthographyStyle: Int, CaseIterable, Identifiable, Codable {
    case modern = 0
    case traditional = 1

    public var id: Int { rawValue }

    public var displayName: String {
        switch self {
        case .modern: return "Modern (hoà, thuý, hoẻ)"
        case .traditional: return "Traditional (hòa, thúy, khỏe)"
        }
    }

    var cValue: vt_orthography_t {
        switch self {
        case .modern: return VT_ORTHO_MODERN
        case .traditional: return VT_ORTHO_TRADITIONAL
        }
    }
}

public enum ToggleShortcut: String, CaseIterable, Identifiable, Codable {
    case ctrlSpace = "ctrlSpace"
    case cmdShiftV = "cmdShiftV"
    case doubleOption = "doubleOption"

    public var id: String { rawValue }

    public var displayName: String {
        switch self {
        case .ctrlSpace: return "Control + Space (⌃Space)"
        case .cmdShiftV: return "Command + Shift + V (⌘⇧V)"
        case .doubleOption: return "Double-tap Option (⌥⌥)"
        }
    }
}

public final class BoGoSettings: ObservableObject {
    public static let shared = BoGoSettings()
    public static let suiteName = "vn.potatoman.bogotiengviet"
    public static let changedNotification = Notification.Name("vn.potatoman.bogotiengviet.settingsChanged")

    private enum Keys {
        static let isVietnameseEnabled = "isVietnameseEnabled"
        static let wMode = "wMode"
        static let orthography = "orthography"
        static let autoRestoreEnglish = "autoRestoreEnglish"
        static let bracketTelex = "bracketTelex"
        static let allowForeignConsonants = "allowForeignConsonants"
        static let quickTelex = "quickTelex"
        static let optionWLiteral = "optionWLiteral"
        static let smartPerAppMode = "smartPerAppMode"
        static let browserAutocompleteFix = "browserAutocompleteFix"
        static let terminalPacingFix = "terminalPacingFix"
        static let toggleShortcut = "toggleShortcut"
        static let perAppStates = "perAppStates"
        static let excludedBundleIDs = "excludedBundleIDs"
        static let senderPID = "senderPID"
    }

    private let defaults: UserDefaults
    private var isApplyingSync = false
    private let currentPID = ProcessInfo.processInfo.processIdentifier

    @Published public var isVietnameseEnabled: Bool { didSet { persistAndNotify() } }
    @Published public var wMode: WMode { didSet { persistAndNotify() } }
    @Published public var orthography: OrthographyStyle { didSet { persistAndNotify() } }
    @Published public var autoRestoreEnglish: Bool { didSet { persistAndNotify() } }
    @Published public var bracketTelex: Bool { didSet { persistAndNotify() } }
    @Published public var allowForeignConsonants: Bool { didSet { persistAndNotify() } }
    @Published public var quickTelex: Bool { didSet { persistAndNotify() } }
    @Published public var optionWLiteral: Bool { didSet { persistAndNotify() } }
    @Published public var smartPerAppMode: Bool { didSet { persistAndNotify() } }
    @Published public var browserAutocompleteFix: Bool { didSet { persistAndNotify() } }
    @Published public var terminalPacingFix: Bool { didSet { persistAndNotify() } }
    @Published public var toggleShortcut: ToggleShortcut { didSet { persistAndNotify() } }
    @Published public var perAppStates: [String: Bool] { didSet { persistAndNotify() } }
    @Published public var excludedBundleIDs: Set<String> { didSet { persistAndNotify() } }

    public init(defaults: UserDefaults? = nil) {
        let store = defaults ?? UserDefaults(suiteName: Self.suiteName) ?? .standard
        self.defaults = store

        self.isVietnameseEnabled = store.object(forKey: Keys.isVietnameseEnabled) as? Bool ?? true
        self.wMode = WMode(rawValue: store.integer(forKey: Keys.wMode)) ?? .smart
        self.orthography = OrthographyStyle(rawValue: store.integer(forKey: Keys.orthography)) ?? .modern
        self.autoRestoreEnglish = store.object(forKey: Keys.autoRestoreEnglish) as? Bool ?? true
        self.bracketTelex = store.object(forKey: Keys.bracketTelex) as? Bool ?? false
        self.allowForeignConsonants = store.object(forKey: Keys.allowForeignConsonants) as? Bool ?? false
        self.quickTelex = store.object(forKey: Keys.quickTelex) as? Bool ?? false
        self.optionWLiteral = store.object(forKey: Keys.optionWLiteral) as? Bool ?? true
        self.smartPerAppMode = store.object(forKey: Keys.smartPerAppMode) as? Bool ?? true
        self.browserAutocompleteFix = store.object(forKey: Keys.browserAutocompleteFix) as? Bool ?? true
        self.terminalPacingFix = store.object(forKey: Keys.terminalPacingFix) as? Bool ?? true
        self.toggleShortcut = ToggleShortcut(rawValue: store.string(forKey: Keys.toggleShortcut) ?? "") ?? .ctrlSpace
        self.perAppStates = store.dictionary(forKey: Keys.perAppStates) as? [String: Bool] ?? [:]
        let excludedArr = store.stringArray(forKey: Keys.excludedBundleIDs) ?? []
        self.excludedBundleIDs = Set(excludedArr)

        DistributedNotificationCenter.default().addObserver(
            self,
            selector: #selector(handleRemoteSettingsChanged(_:)),
            name: Self.changedNotification,
            object: nil
        )
    }

    deinit {
        DistributedNotificationCenter.default().removeObserver(self)
    }

    public func toCConfig(enabledOverride: Bool? = nil) -> vt_config_t {
        var cfg = vt_config_t()
        vt_engine_get_default_config(&cfg)
        cfg.enabled = enabledOverride ?? isVietnameseEnabled
        cfg.w_mode = wMode.cValue
        cfg.orthography = orthography.cValue
        cfg.auto_restore_english = autoRestoreEnglish
        cfg.bracket_telex = bracketTelex
        cfg.allow_foreign_consonants = allowForeignConsonants
        cfg.quick_telex = quickTelex
        return cfg
    }

    public func effectiveEnabled(for bundleID: String?) -> Bool {
        if let bundleID, excludedBundleIDs.contains(bundleID) {
            return false
        }
        if smartPerAppMode, let bundleID, let perApp = perAppStates[bundleID] {
            return perApp
        }
        return isVietnameseEnabled
    }

    public func setEffectiveEnabled(_ enabled: Bool, for bundleID: String?) {
        isVietnameseEnabled = enabled
        if smartPerAppMode, let bundleID {
            perAppStates[bundleID] = enabled
        }
    }

    public func resetToDefaults() {
        isApplyingSync = true
        isVietnameseEnabled = true
        wMode = .smart
        orthography = .modern
        autoRestoreEnglish = true
        bracketTelex = false
        allowForeignConsonants = false
        quickTelex = false
        optionWLiteral = true
        smartPerAppMode = true
        browserAutocompleteFix = true
        terminalPacingFix = true
        toggleShortcut = .ctrlSpace
        perAppStates = [:]
        excludedBundleIDs = []
        isApplyingSync = false
        persistAndNotify()
    }

    private func persistAndNotify() {
        guard !isApplyingSync else { return }
        defaults.set(isVietnameseEnabled, forKey: Keys.isVietnameseEnabled)
        defaults.set(wMode.rawValue, forKey: Keys.wMode)
        defaults.set(orthography.rawValue, forKey: Keys.orthography)
        defaults.set(autoRestoreEnglish, forKey: Keys.autoRestoreEnglish)
        defaults.set(bracketTelex, forKey: Keys.bracketTelex)
        defaults.set(allowForeignConsonants, forKey: Keys.allowForeignConsonants)
        defaults.set(quickTelex, forKey: Keys.quickTelex)
        defaults.set(optionWLiteral, forKey: Keys.optionWLiteral)
        defaults.set(smartPerAppMode, forKey: Keys.smartPerAppMode)
        defaults.set(browserAutocompleteFix, forKey: Keys.browserAutocompleteFix)
        defaults.set(terminalPacingFix, forKey: Keys.terminalPacingFix)
        defaults.set(toggleShortcut.rawValue, forKey: Keys.toggleShortcut)
        defaults.set(perAppStates, forKey: Keys.perAppStates)
        defaults.set(Array(excludedBundleIDs).sorted(), forKey: Keys.excludedBundleIDs)
        defaults.synchronize()

        DistributedNotificationCenter.default().postNotificationName(
            Self.changedNotification,
            object: nil,
            userInfo: [Keys.senderPID: currentPID],
            deliverImmediately: true
        )
    }

    @objc private func handleRemoteSettingsChanged(_ notification: Notification) {
        if let pid = notification.userInfo?[Keys.senderPID] as? Int32, pid == currentPID {
            return
        }
        DispatchQueue.main.async { [weak self] in
            self?.reloadFromDefaults()
        }
    }

    public func reloadFromDefaults() {
        defaults.synchronize()
        isApplyingSync = true
        defer { isApplyingSync = false }

        isVietnameseEnabled = defaults.object(forKey: Keys.isVietnameseEnabled) as? Bool ?? true
        wMode = WMode(rawValue: defaults.integer(forKey: Keys.wMode)) ?? .smart
        orthography = OrthographyStyle(rawValue: defaults.integer(forKey: Keys.orthography)) ?? .modern
        autoRestoreEnglish = defaults.object(forKey: Keys.autoRestoreEnglish) as? Bool ?? true
        bracketTelex = defaults.object(forKey: Keys.bracketTelex) as? Bool ?? false
        allowForeignConsonants = defaults.object(forKey: Keys.allowForeignConsonants) as? Bool ?? false
        quickTelex = defaults.object(forKey: Keys.quickTelex) as? Bool ?? false
        optionWLiteral = defaults.object(forKey: Keys.optionWLiteral) as? Bool ?? true
        smartPerAppMode = defaults.object(forKey: Keys.smartPerAppMode) as? Bool ?? true
        browserAutocompleteFix = defaults.object(forKey: Keys.browserAutocompleteFix) as? Bool ?? true
        terminalPacingFix = defaults.object(forKey: Keys.terminalPacingFix) as? Bool ?? true
        toggleShortcut = ToggleShortcut(rawValue: defaults.string(forKey: Keys.toggleShortcut) ?? "") ?? .ctrlSpace
        perAppStates = defaults.dictionary(forKey: Keys.perAppStates) as? [String: Bool] ?? [:]
        excludedBundleIDs = Set(defaults.stringArray(forKey: Keys.excludedBundleIDs) ?? [])
    }
}
