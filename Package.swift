// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "BoGoTiengViet",
    platforms: [
        .macOS(.v13)
    ],
    products: [
        .executable(name: "BoGoTiengViet", targets: ["BoGoTiengViet"]),
        .executable(name: "BoGoTiengVietIM", targets: ["BoGoTiengVietIM"])
    ],
    targets: [
        .target(
            name: "CVietTelexCore",
            path: "Sources/CVietTelexCore",
            publicHeadersPath: "include",
            cSettings: [
                .headerSearchPath("include")
            ]
        ),
        .target(
            name: "BoGoShared",
            dependencies: ["CVietTelexCore"],
            path: "Sources/BoGoShared"
        ),
        .executableTarget(
            name: "BoGoTiengViet",
            dependencies: ["BoGoShared"],
            path: "Sources/BoGoMenuBar",
            linkerSettings: [
                .linkedFramework("AppKit"),
                .linkedFramework("SwiftUI"),
                .linkedFramework("Carbon"),
                .linkedFramework("ApplicationServices"),
                .linkedFramework("ServiceManagement")
            ]
        ),
        .executableTarget(
            name: "BoGoTiengVietIM",
            dependencies: ["BoGoShared"],
            path: "Sources/BoGoInputMethod",
            linkerSettings: [
                .linkedFramework("AppKit"),
                .linkedFramework("InputMethodKit"),
                .linkedFramework("Carbon"),
                .linkedFramework("ApplicationServices")
            ]
        ),
        .testTarget(
            name: "BoGoCoreTests",
            dependencies: ["BoGoShared"],
            path: "Tests/BoGoCoreTests"
        )
    ]
)
