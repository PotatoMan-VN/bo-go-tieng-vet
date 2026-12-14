#if canImport(XCTest)
import XCTest
@testable import BoGoShared

final class BoGoCoreTests: XCTestCase {
    private func simulate(_ keys: String, settings: BoGoSettings) -> String {
        let engine = TelexEngine()
        engine.apply(settings: settings)
        var buffer = [Character]()

        for ch in keys {
            let action: EngineAction
            if ch == "\u{08}" {
                action = engine.processKey(codepoint: 0, isBackspace: true)
                switch action {
                case .passthrough:
                    if !buffer.isEmpty { buffer.removeLast() }
                case .replace(let bs, let text):
                    let drop = min(bs, buffer.count)
                    buffer.removeLast(drop)
                    buffer.append(contentsOf: text)
                case .consumeOnly:
                    break
                }
            } else if ch == "\u{1B}" {
                action = engine.escapeToRaw()
                if case .replace(let bs, let text) = action {
                    let drop = min(bs, buffer.count)
                    buffer.removeLast(drop)
                    buffer.append(contentsOf: text)
                }
            } else if ch == "\u{17}" {
                action = engine.processLiteralW(uppercase: false)
                switch action {
                case .passthrough:
                    buffer.append("w")
                case .replace(let bs, let text):
                    let drop = min(bs, buffer.count)
                    buffer.removeLast(drop)
                    buffer.append(contentsOf: text)
                case .consumeOnly:
                    break
                }
            } else if let scalar = ch.unicodeScalars.first {
                action = engine.processKey(codepoint: scalar.value, isBackspace: false)
                switch action {
                case .passthrough:
                    buffer.append(ch)
                case .replace(let bs, let text):
                    let drop = min(bs, buffer.count)
                    buffer.removeLast(drop)
                    buffer.append(contentsOf: text)
                case .consumeOnly:
                    break
                }
            }
        }

        return String(buffer)
    }

    private func makeSettings(wMode: WMode = .smart, ortho: OrthographyStyle = .modern) -> BoGoSettings {
        let suite = UserDefaults(suiteName: "vn.potatoman.bogotiengviet.tests.\(UUID().uuidString)")!
        let s = BoGoSettings(defaults: suite)
        s.resetToDefaults()
        s.wMode = wMode
        s.orthography = ortho
        return s
    }

    func testSmartWMode() {
        let s = makeSettings(wMode: .smart)
        XCTAssertEqual(
            simulate("w W www web wifi window wasd new view swift two ", settings: s),
            "w W www web wifi window wasd new view swift two "
        )
        XCTAssertEqual(
            simulate("awn trawng mow thowif tuw nhuw dduowcj truwowngf ", settings: s),
            "ăn trăng mơ thời tư như được trường "
        )
        XCTAssertEqual(
            simulate("aww oww uww uoww uwoww noww ", settings: s),
            "aw ow uw uow uow now "
        )
        XCTAssertEqual(
            simulate("a\u{17} o\u{17} u\u{17}", settings: s),
            "aw ow uw"
        )
    }

    func testClassicWModeAndAutoRestore() {
        let s = makeSettings(wMode: .classic)
        XCTAssertEqual(simulate("w ws wf wr wx wj ww", settings: s), "ư ứ ừ ử ữ ự w")
        XCTAssertEqual(simulate("web wifi new ", settings: s), "web wifi new ")
    }

    func testEnglishRestorationAndEnterPreservation() {
        let s = makeSettings(wMode: .smart)
        XCTAssertEqual(
            simulate("fix text next export string refresh right now , scroll down , cais now , uwowcs mow ", settings: s),
            "fix text next export string refresh right now , scroll down , cái nơ , ước mơ "
        )
        XCTAssertEqual(simulate("raw\nraw ", settings: s), "ră\nraw ")
    }

    func testOrthographyAndClusters() {
        let modern = makeSettings(ortho: .modern)
        XCTAssertEqual(simulate("hofa hoef thuys hofan giaf gif ginf gieengs quaf quys quow thuowr ", settings: modern),
                       "hoà hoè thuý hoàn già gì gìn giếng quà quý quơ thuở ")

        let trad = makeSettings(ortho: .traditional)
        XCTAssertEqual(simulate("hofa hoef thuys hofan ", settings: trad),
                       "hòa hòe thúy hoàn ")
    }

    func testMinimalPrefixDiffAndEscape() {
        let engine = TelexEngine()
        XCTAssertEqual(engine.processKey(codepoint: UnicodeScalar("d").value), .passthrough)
        XCTAssertEqual(engine.processKey(codepoint: UnicodeScalar("d").value), .replace(backspaces: 1, text: "đ"))
        XCTAssertEqual(engine.processKey(codepoint: UnicodeScalar("u").value), .passthrough)
        XCTAssertEqual(engine.processKey(codepoint: UnicodeScalar("o").value), .passthrough)
        XCTAssertEqual(engine.processKey(codepoint: UnicodeScalar("w").value), .replace(backspaces: 2, text: "ươ"))
        XCTAssertEqual(engine.processKey(codepoint: UnicodeScalar("c").value), .passthrough)
        XCTAssertEqual(engine.processKey(codepoint: UnicodeScalar("j").value), .replace(backspaces: 2, text: "ợc"))
        XCTAssertEqual(engine.composedWord, "được")
        XCTAssertEqual(engine.rawWord, "dduowcj")
        XCTAssertEqual(engine.escapeToRaw(), .replace(backspaces: 4, text: "dduowcj"))
    }
}
#endif
