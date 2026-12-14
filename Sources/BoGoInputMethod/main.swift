import Cocoa
import InputMethodKit

let kConnectionName = "BoGoTiengVietIM_Connection"

guard let bundleIdentifier = Bundle.main.bundleIdentifier else {
    fatalError("BoGoTiengVietIM missing bundle identifier")
}

let imkServer = IMKServer(name: kConnectionName, bundleIdentifier: bundleIdentifier)

withExtendedLifetime(imkServer) {
    NSApplication.shared.run()
}
