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

/// The whole window, its title bar and toolbar too: the root hosted as a scene hosts it (an
/// NSHostingController bridging its toolbar and title, the unified toolbar style that
/// standardTitleBarStyle() asks for), and the window's frame view drawn, never shown.
@MainActor
func renderWindow<V: View>(_ name: String, _ view: V, size: CGSize, dark: Bool) async throws {
    let controller = NSHostingController(rootView: view)
    controller.sceneBridgingOptions = [.toolbars, .title]
    let appearance = NSAppearance(named: dark ? .darkAqua : .aqua)
    let window = NSWindow(contentRect: CGRect(origin: .zero, size: size),
                          styleMask: [.titled, .closable, .miniaturizable, .resizable], backing: .buffered, defer: false)
    window.appearance = appearance
    window.toolbarStyle = .unified
    window.contentViewController = controller
    window.setContentSize(size)
    guard let frameView = window.contentView?.superview else { return }
    for _ in 0..<3 {
        frameView.layoutSubtreeIfNeeded()
        try await Task.sleep(for: .milliseconds(100))
    }
    guard let bitmap = frameView.bitmapImageRepForCachingDisplay(in: frameView.bounds) else { return }
    frameView.cacheDisplay(in: frameView.bounds, to: bitmap)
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

/// Backups of the whole device as PxOS Sync keeps them, written straight into the sample
/// folder (backups/<store>/<received, UTC>/): placeholder records, the counts in the
/// manifest, a state of zeros' kin. Four of this device's over a week, one of an earlier
/// store's (a device erased since).
func addBackups(_ store: Store) throws {
    let utc = DateFormatter()
    utc.locale = Locale(identifier: "en_US_POSIX")
    utc.timeZone = TimeZone(secondsFromGMT: 0)
    utc.dateFormat = "yyyy-MM-dd-HHmmss'Z'"
    let base = 1_796_495_400  // 2026-12-05 18:30 UTC
    let samples: [(String, Int, Int, Int, Int, String)] = [
        ("5eed0001", base, 14, 3, 2, "2026-12-05T10:29:51"),
        ("5eed0001", base - 26 * 3600, 13, 3, 1, "2026-12-04T08:31:02"),
        ("5eed0001", base - 3 * 86400, 12, 3, 0, "2026-12-02T19:12:40"),
        ("5eed0001", base - 6 * 86400, 11, 2, 0, "2026-11-29T21:04:13"),
        ("0a0a0a0a", base - 9 * 86400, 9, 0, 0, ""),
    ]
    for (i, (storeId, received, memos, tasks, events, taken)) in samples.enumerated() {
        let dir = store.folder.appendingPathComponent("backups/\(storeId)/\(utc.string(from: Date(timeIntervalSince1970: TimeInterval(received))))")
        try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        func app(_ name: String, _ n: Int) throws {
            var t = "pxos snapshot: \(name), \(n) records\n\n"
            for k in 0..<n {
                let card = "id: \(String(format: "%08x", 0x100 + k))\nv: 1\nrev: 1\nhash: 0000000000000000\n\n\(name) \(k + 1)"
                t += "--- \(String(format: "%08x", 0x100 + k)), \(card.utf8.count) bytes ---\n\(card)\n"
            }
            t += "--- end ---\n"
            try t.write(to: dir.appendingPathComponent("\(name).txt"), atomically: true, encoding: .utf8)
        }
        try app("memos", memos)
        try app("tasks", tasks)
        try app("events", events)
        try "pxos settings\nauto-sleep: 2 minutes\n".write(to: dir.appendingPathComponent("settings.txt"), atomically: true, encoding: .utf8)
        try "pxos categories\nmemos: Personal\nmemos: Work\n".write(to: dir.appendingPathComponent("categories.txt"), atomically: true, encoding: .utf8)
        var m = "pxos snapshot 0\n"
        if !taken.isEmpty { m += "taken: \(taken)\n" }
        m += "store: \(storeId)\nstate: \(String(format: "%016x", 0x1000 + i))\n"
        m += "memos: \(memos) records\ntasks: \(tasks) records\nevents: \(events) records\nsettings: yes\ncategories: yes\n"
        try m.write(to: dir.appendingPathComponent("snapshot.txt"), atomically: true, encoding: .utf8)
    }
    // The device paired now is the first store.
    try "pxos device\nstore: 5eed0001\nsync: \(Store.syncVersion)\nfirmware: b140_1a2b3c4\nlast-sync: \(base)\n"
        .write(to: store.folder.appendingPathComponent("device-5eed0001.txt"), atomically: true, encoding: .utf8)
    try "pxos device\nstore: 0a0a0a0a\nsync: 3\nfirmware: b120_1a2b3c4\n"
        .write(to: store.folder.appendingPathComponent("device-0a0a0a0a.txt"), atomically: true, encoding: .utf8)
    let key = String(repeating: "0", count: 64)
    try "pxos pairing\nid: 0123456789abcdef\nstore: 5eed0001\nkey: \(key)\npaired: \(base)\n"
        .write(to: store.folder.appendingPathComponent("pairing.txt"), atomically: true, encoding: .utf8)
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
    // The same, as the window: its title bar with the name centered, and SwiftUI's toolbar.
    try await renderWindow("desktop-window", DesktopWindow(model: model, watchesStore: false, drawsSidebarSelection: true)
        .standardTitleBar("PxOS Desktop"), size: windowSize, dark: dark)

    // Backups: the list with one open, and none yet.
    let backupStore = try sampleStore("backups-\(suffix)")
    try addBackups(backupStore)
    let backups = BackupsModel(store: backupStore)
    backups.selection = backups.backups.first?.id
    try await render("desktop-backups", DesktopWindow(model: MemosModel(store: backupStore), backups: backups, section: .backups,
                                                      watchesStore: false, drawsSidebarSelection: true), size: windowSize, dark: dark)
    // One chosen to restore onto the device, waiting for its next sync.
    let chosen = backups.backups[1]
    try backupStore.requestRestore(chosen)
    let restoring = BackupsModel(store: backupStore)
    restoring.selection = chosen.id
    try await render("desktop-backups-restore-chosen", DesktopWindow(model: MemosModel(store: backupStore), backups: restoring,
                                                                     section: .backups, watchesStore: false,
                                                                     drawsSidebarSelection: true), size: windowSize, dark: dark)
    let noBackups = try sampleStore("no-backups-\(suffix)")
    try await render("desktop-backups-none", DesktopWindow(model: MemosModel(store: noBackups), section: .backups,
                                                           watchesStore: false, drawsSidebarSelection: true), size: windowSize, dark: dark)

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
    try await renderWindow("versions-window", VersionsView(report: VersionsReport(
        programs: programs, libraryVersion: Store.libraryVersion, syncVersion: Store.syncVersion, device: device))
        .standardTitleBar("PxOS Desktop"), size: CGSize(width: 420, height: 260), dark: dark)
}

// --- PxOS Sync: the panel in each state, and the menu bar icon ------------------------

/// A sample folder with a device that synced two hours before `renderNow`, as the library
/// leaves it after a session: what the device said, the pairing, and the agreed state. The
/// pairing's key is a placeholder of zeros.
let renderNow = Date(timeIntervalSince1970: 1_764_590_400)

@MainActor func syncSample(_ name: String, deviceSync: Int?, paired: Bool = true) throws -> SyncModel {
    let dir = folder(name)
    let store = try Store(folder: dir)
    _ = try store.addMemo("Shopping\nMilk, eggs")
    if let deviceSync {
        let last = Int(renderNow.timeIntervalSince1970) - 7200
        try "pxos device\nstore: 5eed0001\nsync: \(deviceSync)\nfirmware: b57_1a2b3c4\nlast-sync: \(last)\n"
            .write(to: dir.appendingPathComponent("device-5eed0001.txt"), atomically: true, encoding: .utf8)
        if paired {
            let key = String(repeating: "0", count: 64)
            try "pxos pairing\nid: 0123456789abcdef\nstore: 5eed0001\nkey: \(key)\npaired: \(last)\n"
                .write(to: dir.appendingPathComponent("pairing.txt"), atomically: true, encoding: .utf8)
        }
        try "pxos agreed 2\nstore: 5eed0001\nsince: 12\n"
            .write(to: dir.appendingPathComponent("agreed-5eed0001.txt"), atomically: true, encoding: .utf8)
    }
    // A placeholder name, never this Mac's, and nothing published.
    return SyncModel(folder: dir, advertise: false, computerName: "Placeholder Mac")
}

@MainActor
func panel(_ model: SyncModel, startAtLogin: Bool = false) -> some View {
    SyncPanel(model: model, animate: .constant(true), startAtLogin: .constant(startAtLogin), now: renderNow,
              openDesktop: {}, openVersions: {}, quit: {})
}

for dark in [true, false] {
    let suffix = dark ? "dark" : "light"
    let listening = try syncSample("sync-listening-\(suffix)", deviceSync: Store.syncVersion)
    listening.handle(.listening(port: 7820))
    try await render("sync-listening", panel(listening), dark: dark)

    let syncing = try syncSample("sync-syncing-\(suffix)", deviceSync: Store.syncVersion)
    for e: ListenerEvent in [.listening(port: 7820), .connected, .received(changes: 3, categories: 2), .writesSent(writes: 1)] {
        syncing.handle(e)
    }
    try await render("sync-syncing", panel(syncing), dark: dark)

    let off = try syncSample("sync-off-\(suffix)", deviceSync: Store.syncVersion)
    try await render("sync-not-listening", panel(off), dark: dark)

    let first = try syncSample("sync-first-run-\(suffix)", deviceSync: nil)
    first.handle(.listening(port: 7820))
    try await render("sync-first-run", panel(first), dark: dark)

    let older = try syncSample("sync-device-older-\(suffix)", deviceSync: 1)
    older.handle(.listening(port: 7820))
    try await render("sync-device-older", panel(older), dark: dark)

    let refused = try syncSample("sync-other-device-\(suffix)", deviceSync: Store.syncVersion)
    refused.handle(.listening(port: 7820))
    refused.handle(.refused(store: "0a0a0a0a", reason: "not_paired"))
    try await render("sync-other-device", panel(refused, startAtLogin: true), dark: dark)

    // A device synced before, then forgotten: not paired.
    let unpaired = try syncSample("sync-not-paired-\(suffix)", deviceSync: Store.syncVersion, paired: false)
    unpaired.handle(.listening(port: 7820))
    try await render("sync-not-paired", panel(unpaired), dark: dark)

    // Calendars on the device: the window before access, turned down, and with two
    // calendars chosen; and the panel's line for them. Placeholder calendars and events.
    let calSource = FakeCalendarSource(
        access: .granted,
        choices: [
            CalendarChoice(id: "work", title: "Work", account: "Google", color: [0.2, 0.5, 0.9]),
            CalendarChoice(id: "team", title: "Team rota", account: "Google", color: [0.9, 0.6, 0.1]),
            CalendarChoice(id: "home", title: "Home", account: "iCloud", color: [0.3, 0.7, 0.3]),
            CalendarChoice(id: "birthdays", title: "Birthdays", account: "Other", color: [0.6, 0.4, 0.8]),
        ],
        events: (0..<40).map { i in
            let start = renderNow.addingTimeInterval(Double(i) * 86400 + 9 * 3600)
            return CalendarOccurrence(calendarID: i % 3 == 0 ? "home" : "work", key: "e\(i)", start: start,
                                      end: start.addingTimeInterval(1800), allDay: false, title: "Placeholder \(i)", location: "")
        })
    let calDefaults = UserDefaults(suiteName: "pxos-render-calendars-\(suffix)")!
    calDefaults.removePersistentDomain(forName: "pxos-render-calendars-\(suffix)")
    let calStore = try Store(folder: folder("calendars-\(suffix)"))
    let chosen = OutsideCalendarsModel(source: calSource, store: calStore, defaults: calDefaults, now: { renderNow })
    chosen.setChosen("work", true)
    chosen.setChosen("home", true)
    try await renderWindow("calendars-chosen", CalendarsView(model: chosen).standardTitleBar("Choose Calendars"),
                           size: CGSize(width: 380, height: 420), dark: dark)
    let askDefaults = UserDefaults(suiteName: "pxos-render-calendars-ask-\(suffix)")!
    askDefaults.removePersistentDomain(forName: "pxos-render-calendars-ask-\(suffix)")
    let ask = OutsideCalendarsModel(source: FakeCalendarSource(access: .notDetermined), store: nil, defaults: askDefaults)
    try await renderWindow("calendars-ask", CalendarsView(model: ask).standardTitleBar("Choose Calendars"),
                           size: CGSize(width: 380, height: 420), dark: dark)
    let denied = OutsideCalendarsModel(source: FakeCalendarSource(access: .denied), store: nil, defaults: askDefaults)
    try await renderWindow("calendars-denied", CalendarsView(model: denied).standardTitleBar("Choose Calendars"),
                           size: CGSize(width: 380, height: 420), dark: dark)
    let withCalendars = try syncSample("sync-calendars-\(suffix)", deviceSync: Store.syncVersion)
    withCalendars.handle(.listening(port: 7820))
    try await render("sync-calendars", SyncPanel(model: withCalendars, animate: .constant(true), startAtLogin: .constant(false),
                                                  now: renderNow, openDesktop: {}, openVersions: {}, quit: {}, calendars: chosen),
                     dark: dark)

    // Pair a Device: a device asks (the first, then one that replaces another), the code
    // being typed, the exchange running, and how it ends.
    let asks = try syncSample("pair-asks-\(suffix)", deviceSync: nil, paired: false)
    asks.handle(.listening(port: 7820))
    asks.handle(.connected)
    asks.handle(.pairRequested(store: "5eed0001", firmware: "b80_1a2b3c4", replaces: false))
    try await render("pair-asking", PairingView(model: asks) {}, dark: dark)
    try await renderWindow("pair-window", PairingView(model: asks, code: "482913") {}
        .standardTitleBar("Pair a Device"), size: CGSize(width: 380, height: 230), dark: dark)
    try await render("sync-pairing-panel", panel(asks), dark: dark)
    let replaces = try syncSample("pair-replaces-\(suffix)", deviceSync: Store.syncVersion)
    replaces.handle(.pairRequested(store: "0a0a0a0a", firmware: "b80_1a2b3c4", replaces: true))
    try await render("pair-asking-replaces", PairingView(model: replaces, code: "4829") {}, dark: dark)
    let wrong = try syncSample("pair-wrong-\(suffix)", deviceSync: nil, paired: false)
    wrong.handle(.pairRequested(store: "5eed0001", firmware: "b80_1a2b3c4", replaces: false))
    wrong.handle(.pairEnded(paired: false, reason: "code"))
    try await render("pair-code-wrong", PairingView(model: wrong) {}, dark: dark)
    let done = try syncSample("pair-done-\(suffix)", deviceSync: Store.syncVersion)
    done.handle(.pairRequested(store: "5eed0001", firmware: "b80_1a2b3c4", replaces: false))
    done.handle(.pairEnded(paired: true, reason: "paired"))
    try await render("pair-paired", PairingView(model: done) {}, dark: dark)

    // Versions from PxOS Sync: both programs.
    let device = DeviceStatus(store: "5eed0001", sync: Store.syncVersion, firmware: "b57 1a2b3c4",
                              lastSync: nil, since: 0, pending: 0)
    try await render("versions-sync", VersionsView(report: VersionsReport(
        programs: [("PxOS Sync", "0.1 (64)"), ("PxOS Desktop", "0.1 (64)")], libraryVersion: Store.libraryVersion,
        syncVersion: Store.syncVersion, device: device)), dark: dark)
}

/// The menu bar icon's states on a light and a dark menu bar, at 4x: listening, not
/// listening, and eight steps of the turn during a sync.
@MainActor
func menuBarStrip() throws {
    let states: [(CGFloat, Bool)] = [(0, false), (0, true)] + (0..<8).map { (CGFloat($0) * .pi / 8, false) }
    let cell: CGFloat = 30, scale: CGFloat = 4
    let size = NSSize(width: cell * CGFloat(states.count) * scale, height: cell * 2 * scale)
    let bitmap = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: Int(size.width), pixelsHigh: Int(size.height),
                                  bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
                                  colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.saveGraphicsState()
    NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: bitmap)
    for (row, (bar, ink)) in [(NSColor(white: 0.94, alpha: 1), NSColor.black), (NSColor(white: 0.16, alpha: 1), NSColor.white)].enumerated() {
        bar.setFill()
        NSRect(x: 0, y: size.height - CGFloat(row + 1) * cell * scale, width: size.width, height: cell * scale).fill()
        for (i, (angle, dimmed)) in states.enumerated() {
            let icon = MenuBarIcon.image(angle: angle, dimmed: dimmed)
            let tinted = NSImage(size: icon.size, flipped: false) { r in
                icon.draw(in: r)
                ink.set()
                r.fill(using: .sourceAtop)
                return true
            }
            let x = (CGFloat(i) * cell + 6) * scale
            let y = size.height - CGFloat(row + 1) * cell * scale + 6 * scale
            tinted.draw(in: NSRect(x: x, y: y, width: 18 * scale, height: 18 * scale))
        }
    }
    NSGraphicsContext.restoreGraphicsState()
    let file = out.appendingPathComponent("menu-bar-icon.png")
    try bitmap.representation(using: .png, properties: [:])?.write(to: file)
    print("wrote \(file.path)")
}
try menuBarStrip()
