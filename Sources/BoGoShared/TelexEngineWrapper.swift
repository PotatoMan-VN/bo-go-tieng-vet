import Foundation
import CVietTelexCore

public enum EngineAction: Equatable, Sendable {
    case passthrough
    case replace(backspaces: Int, text: String)
    case consumeOnly
}

public final class TelexEngine {
    private let handle: OpaquePointer
    private let lock = NSLock()

    public init() {
        guard let ptr = vt_engine_create() else {
            fatalError("Failed to allocate vt_engine_t")
        }
        self.handle = ptr
    }

    deinit {
        vt_engine_destroy(handle)
    }

    public func apply(config: vt_config_t) {
        lock.lock()
        defer { lock.unlock() }
        var c = config
        vt_engine_set_config(handle, &c)
    }

    public func apply(settings: BoGoSettings, enabledOverride: Bool? = nil) {
        apply(config: settings.toCConfig(enabledOverride: enabledOverride))
    }

    public func reset() {
        lock.lock()
        defer { lock.unlock() }
        vt_engine_reset(handle)
    }

    public func processKey(codepoint: UInt32, isBackspace: Bool = false) -> EngineAction {
        lock.lock()
        defer { lock.unlock() }
        let action = vt_engine_feed_key(handle, codepoint, isBackspace)
        return currentAction(from: action)
    }

    public func processLiteralW(uppercase: Bool) -> EngineAction {
        lock.lock()
        defer { lock.unlock() }
        let action = vt_engine_feed_literal_w(handle, uppercase)
        return currentAction(from: action)
    }

    public func escapeToRaw() -> EngineAction {
        lock.lock()
        defer { lock.unlock() }
        let action = vt_engine_escape_to_raw(handle)
        return currentAction(from: action)
    }

    public var composedWord: String {
        lock.lock()
        defer { lock.unlock() }
        guard let cStr = vt_engine_composed_word_utf8(handle) else { return "" }
        return String(cString: cStr)
    }

    public var rawWord: String {
        lock.lock()
        defer { lock.unlock() }
        guard let cStr = vt_engine_raw_word_utf8(handle) else { return "" }
        return String(cString: cStr)
    }

    public var hasActiveWord: Bool {
        lock.lock()
        defer { lock.unlock() }
        return vt_engine_has_active_word(handle)
    }

    private func currentAction(from action: vt_action_t) -> EngineAction {
        switch action {
        case VT_ACTION_PASSTHROUGH:
            return .passthrough
        case VT_ACTION_REPLACE:
            let bs = Int(vt_engine_result_backspaces(handle))
            let txt = vt_engine_result_text_utf8(handle).map { String(cString: $0) } ?? ""
            return .replace(backspaces: bs, text: txt)
        case VT_ACTION_CONSUME_ONLY:
            return .consumeOnly
        default:
            return .passthrough
        }
    }
}
