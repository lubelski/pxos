// swift-tools-version: 6.4
// The Mac programs for PxOS, on the Rust library in ../ through its C interface
// (../pxos-desktop-c). docs/mac-programs.md says what they are.
//
// The C interface comes in as an XCFramework that scripts/build-rust.sh makes in build/
// before any swift build or test: run the scripts, not swift directly, the first time.
import PackageDescription

let package = Package(
    name: "pxos-mac",
    platforms: [.macOS(.v27)],
    targets: [
        // The static Rust library and its header (pxos_desktop.h), as a module.
        .binaryTarget(name: "PxOSDesktopC", path: "build/PxOSDesktopC.xcframework"),
        // The view models over the C interface: the store, memos, categories, pairs, the
        // listener, versions. No UI, so it is tested without a window. Logic stays in Rust;
        // this stays thin, so a Linux or Windows front end is a port of the views only.
        .target(name: "PxOSCore", dependencies: ["PxOSDesktopC"]),
        // The SwiftUI views, in a library so the render tool can draw them.
        .target(name: "PxOSUI", dependencies: ["PxOSCore"]),
        // PxOS Desktop: the window that reads and edits memos.
        .executableTarget(name: "pxos-desktop", dependencies: ["PxOSCore", "PxOSUI"]),
        // PxOS Sync: the menu bar program that listens for the device and syncs.
        .executableTarget(name: "pxos-sync", dependencies: ["PxOSCore", "PxOSUI"]),
        // Draws the views to PNG files with sample memos, without a window on screen.
        .executableTarget(name: "PxOSRender", dependencies: ["PxOSCore", "PxOSUI"]),
        .testTarget(name: "PxOSCoreTests", dependencies: ["PxOSCore"]),
        // The views in real windows that are never shown: a window must survive layout
        // (its toolbar, its title bar) as the running program's does.
        .testTarget(name: "PxOSUITests", dependencies: ["PxOSCore", "PxOSUI"]),
    ]
)
