// Draws PxOS Desktop's window and the Versions window to PNG files with sample memos,
// without showing a window or taking focus. Run with scripts/render.sh; output goes to the
// folder given as the first argument, and the sample store to the second.
//
// The recipe: activation policy `.prohibited`, each view in an NSHostingView inside an
// NSWindow that is never ordered front, drawn with `cacheDisplay(in:to:)`.
import AppKit
import PxOSCore
import PxOSUI
import SwiftUI

let app = NSApplication.shared
app.setActivationPolicy(.prohibited)

let args = CommandLine.arguments.dropFirst()
let out = URL(fileURLWithPath: args.first ?? "build/renders", isDirectory: true)
let data = URL(fileURLWithPath: args.dropFirst().first ?? "build/render-data", isDirectory: true)
try? FileManager.default.removeItem(at: data)
try FileManager.default.createDirectory(at: out, withIntermediateDirectories: true)

@MainActor
func render<V: View>(_ name: String, _ view: V, size: CGSize? = nil, dark: Bool) async throws {
    let root = view.background(Color(nsColor: .windowBackgroundColor))
    let host = NSHostingView(rootView: root)
    let appearance = NSAppearance(named: dark ? .darkAqua : .aqua)
    host.appearance = appearance
    let fitting = size ?? host.fittingSize
    let window = NSWindow(contentRect: CGRect(origin: .zero, size: fitting), styleMask: [.titled, .resizable],
                          backing: .buffered, defer: false)
    window.appearance = appearance
    window.contentView = host
    host.frame = CGRect(origin: .zero, size: fitting)
    // Let SwiftUI settle its layout and state before drawing.
    for _ in 0..<3 {
        host.layoutSubtreeIfNeeded()
        try await Task.sleep(for: .milliseconds(100))
    }
    guard let bitmap = host.bitmapImageRepForCachingDisplay(in: host.bounds) else { return }
    host.cacheDisplay(in: host.bounds, to: bitmap)
    let file = out.appendingPathComponent("\(name)-\(dark ? "dark" : "light").png")
    try bitmap.representation(using: .png, properties: [:])?.write(to: file)
    print("wrote \(file.path)")
}

// --- Sample memos: placeholders only -------------------------------------------------

func folder(_ name: String) -> URL { data.appendingPathComponent(name, isDirectory: true) }

func sampleStore(_ name: String) throws -> Store {
    let store = try Store(folder: folder(name))
    for c in ["Personal", "Work", "Garden"] { try store.addCategory(c) }
    let memos: [(String, String)] = [
        ("Grocery list\nMilk, eggs, bread\nApples, coffee beans\nRice", "Personal"),
        ("Book ideas\nA lighthouse keeper who collects letters\nA map of a city that does not exist", ""),
        ("Meeting notes\nAgenda first, then actions\nNext meeting on Thursday", "Work"),
        ("Garden plan\nTomatoes by the fence\nHerbs in the window box", "Garden"),
        ("Packing for the trip\nPassport, tickets\nCharger and cable\nRain jacket", "Personal"),
        ("Q4 platform review\nRiley Chen to draft the summary\nOpen questions to the end", "Work"),
        ("Recipes to try\nLentil soup\nLemon cake", ""),
    ]
    for (text, category) in memos {
        let id = try store.addMemo(text)
        if !category.isEmpty { try store.fileMemo(id, category: category) }
    }
    return store
}

/// Adds a memo kept twice: the device's version and this Mac's, as a sync that kept both
/// leaves them (the pair written to the folder's pairs file, which the library reads).
func addPair(_ store: Store) throws -> String {
    let device = try store.addMemo("Weekend plan\nSaturday: market, then the hardware shop\nSunday: rest")
    try store.fileMemo(device, category: "Personal")
    let mac = try store.addMemo("Weekend plan\nSaturday: market\nSunday: visit Jordan Lee, bring the cake")
    try store.fileMemo(mac, category: "Personal")
    try "pxos desktop pairs\n\(device) \(mac)\n".write(
        to: store.folder.appendingPathComponent("pairs.txt"), atomically: true, encoding: .utf8)
    return device
}

let windowSize = CGSize(width: 1040, height: 640)

for dark in [true, false] {
    let suffix = dark ? "dark" : "light"
    // The window with a memo open.
    let store = try sampleStore("list-\(suffix)")
    _ = try addPair(store)
    let model = MemosModel(store: store)
    model.select(model.rows[0].id)
    try await render("desktop-memo", DesktopWindow(model: model, watchesStore: false, drawsSidebarSelection: true), size: windowSize, dark: dark)

    // A memo kept twice, on each tab.
    let pairStore = try sampleStore("pair-\(suffix)")
    let pairID = try addPair(pairStore)
    let pairModel = MemosModel(store: pairStore)
    pairModel.select(pairID)
    try await render("desktop-two-versions-this-mac", DesktopWindow(model: pairModel, watchesStore: false, drawsSidebarSelection: true),
                     size: windowSize, dark: dark)
    pairModel.pairTab = .device
    try await render("desktop-two-versions-device", DesktopWindow(model: pairModel, watchesStore: false, drawsSidebarSelection: true),
                     size: windowSize, dark: dark)

    // The list showing one category.
    let work = MemosModel(store: try sampleStore("work-\(suffix)"))
    work.showing = .category("Work")
    try await render("desktop-category-work", DesktopWindow(model: work, watchesStore: false, drawsSidebarSelection: true), size: windowSize, dark: dark)

    // A first run: nothing synced yet.
    let empty = MemosModel(store: try Store(folder: folder("empty-\(suffix)")))
    try await render("desktop-empty", DesktopWindow(model: empty, watchesStore: false, drawsSidebarSelection: true), size: windowSize, dark: dark)

    // Edit Categories.
    try await render("categories", CategoriesEditor(model: model, chosen: "Work"), dark: dark)

    // Versions: matching, the device older, and no device yet.
    let programs = [("PxOS Desktop", "0.1 (58)")]
    let device = DeviceStatus(store: "5eed0001", sync: Store.syncVersion, firmware: "b57 1a2b3c4",
                              lastSync: nil, since: 0, pending: 0)
    try await render("versions", VersionsView(report: VersionsReport(
        programs: programs, libraryVersion: Store.libraryVersion, syncVersion: Store.syncVersion, device: device)), dark: dark)
    let older = DeviceStatus(store: "5eed0001", sync: 1, firmware: "b49 9f8e7d6", lastSync: nil, since: 0, pending: 0)
    try await render("versions-device-older", VersionsView(report: VersionsReport(
        programs: programs, libraryVersion: Store.libraryVersion, syncVersion: Store.syncVersion, device: older)), dark: dark)
    try await render("versions-no-device", VersionsView(report: VersionsReport(
        programs: programs, libraryVersion: Store.libraryVersion, syncVersion: Store.syncVersion, device: nil)), dark: dark)
}
