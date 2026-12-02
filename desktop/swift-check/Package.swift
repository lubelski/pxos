// swift-tools-version:5.9
// A check that Swift can link and call the PxOS desktop library, the way
// the Mac programs will: the static library and its header as an
// XCFramework (made by ../pxos-desktop-c/check/check.sh), a binary target,
// and a Swift program on top.
import PackageDescription

let package = Package(
    name: "PxOSDesktopSwiftCheck",
    platforms: [.macOS(.v13)],
    targets: [
        .binaryTarget(name: "PxOSDesktopC", path: "PxOSDesktopC.xcframework"),
        .executableTarget(name: "pxos-desktop-swift-check", dependencies: ["PxOSDesktopC"]),
    ]
)
