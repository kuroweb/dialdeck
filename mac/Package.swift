// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "DialDeck",
    platforms: [.macOS(.v14)],
    targets: [
        // BLE link to the device, the deck wire format, the Orca bridge and plan usage.
        .target(name: "DialDeckKit"),
        // Menu bar app. Bundle it with scripts/build-app.sh: CoreBluetooth needs an Info.plist.
        .executableTarget(name: "DialDeck", dependencies: ["DialDeckKit"]),
        // Wire formats and Orca state mapping. Run with `swift test`.
        .testTarget(name: "DialDeckKitTests", dependencies: ["DialDeckKit"]),
    ],
    swiftLanguageModes: [.v5]
)
