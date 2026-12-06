import AppKit
import PxOSCore
import PxOSUI
import ServiceManagement
import SwiftUI

/// PxOS Sync, in the menu bar: it listens for the device and syncs, and has to be running for
/// the device to sync. No Dock icon (LSUIElement). Its panel shows its state, the device and
/// the controls; Versions… opens the Versions window. When a device asks to pair, the Pair a
/// Device window opens by itself for the code the device shows.
@main
struct PxOSSyncApp: App {
    static let name = "PxOS Sync"
    @State private var model: SyncModel
    @State private var calendars: OutsideCalendarsModel
    @State private var calendarWatch: CalendarWatch
    @State private var animator = IconAnimator()
    @State private var login = LoginItem()
    @AppStorage("animateIcon") private var animate = true
    @AppStorage("listening") private var listening = true

    init() {
        let model = SyncModel(folder: DataFolder.resolve())
        // Listening is on unless the person turned it off.
        if UserDefaults.standard.object(forKey: "listening") as? Bool ?? true { model.setListening(true) }
        _model = State(initialValue: model)
        // This Mac's calendars for the device: nothing is asked for at launch; read again only
        // once the person has given access and chosen a calendar.
        let source = EventKitSource()
        let calendars = OutsideCalendarsModel(source: source, store: try? Store(folder: model.folder))
        _calendars = State(initialValue: calendars)
        _calendarWatch = State(initialValue: CalendarWatch(source: source, model: calendars))
    }

    var body: some Scene {
        MenuBarExtra {
            SyncPanelHost(model: model, calendars: calendars, animate: $animate, listening: $listening, login: login)
        } label: {
            MenuBarLabel(model: model, animator: animator, animate: animate)
        }
        .menuBarExtraStyle(.window)
        Window("Pair a Device", id: "pair") {
            PairingHost(model: model)
                .standardTitleBar("Pair a Device")
        }
        .windowResizability(.contentSize)
        .standardTitleBarStyle()
        Window("Choose Calendars", id: "calendars") {
            CalendarsView(model: calendars) {
                if let u = URL(string: "x-apple.systempreferences:com.apple.settings.PrivacySecurity.extension?Privacy_Calendars") {
                    NSWorkspace.shared.open(u)
                }
            }
            .standardTitleBar("Choose Calendars")
            .onAppear { calendars.refresh() }
        }
        .windowResizability(.contentSize)
        .standardTitleBarStyle()
        Window("Versions", id: "versions") {
            VersionsView(report: versions())
                .standardTitleBar(Self.name)
        }
        .windowResizability(.contentSize)
        .standardTitleBarStyle()
    }

    private func versions() -> VersionsReport {
        VersionsReport(
            programs: [(Self.name, VersionsReport.bundleVersion()), ("PxOS Desktop", DesktopApp.version())],
            libraryVersion: Store.libraryVersion, syncVersion: Store.syncVersion, device: model.device)
    }
}

/// The menu bar icon, which also opens the Pair a Device window when a device asks to pair:
/// the label is always there, so it hears the model when the panel is closed.
struct MenuBarLabel: View {
    @Bindable var model: SyncModel
    let animator: IconAnimator
    let animate: Bool
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        Image(nsImage: MenuBarIcon.image(angle: animator.angle, dimmed: !model.isListening))
            .onChange(of: model.isSyncing && animate, initial: true) { _, on in animator.run(on) }
            .onChange(of: model.pairing.isShown) { _, shown in
                if shown {
                    NSApp.activate()
                    openWindow(id: "pair")
                }
            }
            .help(model.stateLine)
    }
}

/// The pairing window's content, closing its window when the person is done.
struct PairingHost: View {
    @Bindable var model: SyncModel
    @Environment(\.dismissWindow) private var dismissWindow

    var body: some View {
        PairingView(model: model) { dismissWindow(id: "pair") }
    }
}

/// The panel, with what only the running program has: the window opener, the login item,
/// and remembering the listen switch.
struct SyncPanelHost: View {
    @Bindable var model: SyncModel
    let calendars: OutsideCalendarsModel
    @Binding var animate: Bool
    @Binding var listening: Bool
    let login: LoginItem
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        SyncPanel(
            model: model, animate: $animate,
            startAtLogin: Binding(get: { login.isOn }, set: { login.set($0) }),
            loginNote: login.note,
            openDesktop: { DesktopApp.open() },
            openVersions: {
                NSApp.activate()
                openWindow(id: "versions")
            },
            quit: { NSApp.terminate(nil) },
            calendars: calendars,
            openCalendars: {
                NSApp.activate()
                openWindow(id: "calendars")
            })
            .onChange(of: model.isListening) { _, on in listening = on }
            .onAppear { model.refreshStatus() }
    }
}

/// Reads the chosen calendars again when they change, at midnight, and every 15 minutes, so
/// the device's next sync carries what the Mac's calendars hold now.
@MainActor
final class CalendarWatch {
    private var observer: NSObjectProtocol?
    private var dayObserver: NSObjectProtocol?
    private var timer: Timer?

    init(source: EventKitSource, model: OutsideCalendarsModel) {
        model.refresh()
        observer = source.observe { model.refresh() }
        dayObserver = NotificationCenter.default.addObserver(forName: .NSCalendarDayChanged, object: nil, queue: .main) { _ in
            MainActor.assumeIsolated { model.refresh() }
        }
        timer = Timer.scheduledTimer(withTimeInterval: 15 * 60, repeats: true) { _ in
            MainActor.assumeIsolated { model.refresh() }
        }
    }
}

/// Start at login, through SMAppService: off by default, changed only by the switch, and read
/// back after each change. Never registered by anything else.
@MainActor
@Observable
final class LoginItem {
    private(set) var isOn = SMAppService.mainApp.status == .enabled
    private(set) var note: String?

    func set(_ on: Bool) {
        do {
            if on { try SMAppService.mainApp.register() } else { try SMAppService.mainApp.unregister() }
        } catch {
            note = "Could not change it: \(error.localizedDescription)"
        }
        let status = SMAppService.mainApp.status
        isOn = status == .enabled
        if status == .requiresApproval {
            note = "Allow PxOS Sync in System Settings, General, Login Items."
        } else if note?.hasPrefix("Could not") != true {
            note = nil
        }
    }
}

/// PxOS Desktop, found by its bundle id, or beside this program.
enum DesktopApp {
    static let bundleID = "dev.lubelski.pxos-desktop"

    static func url() -> URL? {
        if let u = NSWorkspace.shared.urlForApplication(withBundleIdentifier: bundleID) { return u }
        let beside = Bundle.main.bundleURL.deletingLastPathComponent().appendingPathComponent("PxOS Desktop.app")
        return FileManager.default.fileExists(atPath: beside.path) ? beside : nil
    }

    static func open() {
        guard let u = url() else { return }
        NSWorkspace.shared.openApplication(at: u, configuration: NSWorkspace.OpenConfiguration())
    }

    static func version() -> String {
        guard let u = url(), let b = Bundle(url: u) else { return "Not found" }
        return VersionsReport.bundleVersion(b)
    }
}
