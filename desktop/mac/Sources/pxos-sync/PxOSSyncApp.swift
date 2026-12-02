import AppKit
import PxOSCore
import PxOSUI
import ServiceManagement
import SwiftUI

/// PxOS Sync, in the menu bar: it listens for the device and syncs, and has to be running for
/// the device to sync. No Dock icon (LSUIElement). Its panel shows its state, the device and
/// the controls; Versions… opens the Versions window.
@main
struct PxOSSyncApp: App {
    static let name = "PxOS Sync"
    @State private var model: SyncModel
    @State private var animator = IconAnimator()
    @State private var login = LoginItem()
    @AppStorage("animateIcon") private var animate = true
    @AppStorage("listening") private var listening = true

    init() {
        let model = SyncModel(folder: DataFolder.resolve())
        // Listening is on unless the person turned it off.
        if UserDefaults.standard.object(forKey: "listening") as? Bool ?? true { model.setListening(true) }
        _model = State(initialValue: model)
    }

    var body: some Scene {
        MenuBarExtra {
            SyncPanelHost(model: model, animate: $animate, listening: $listening, login: login)
        } label: {
            Image(nsImage: MenuBarIcon.image(angle: animator.angle, dimmed: !model.isListening))
                .onChange(of: model.isSyncing && animate, initial: true) { _, on in animator.run(on) }
                .help(model.stateLine)
        }
        .menuBarExtraStyle(.window)
        Window("Versions", id: "versions") {
            VersionsView(report: versions())
                .standardTitleBar(Self.name)
        }
        .windowResizability(.contentSize)
    }

    private func versions() -> VersionsReport {
        VersionsReport(
            programs: [(Self.name, VersionsReport.bundleVersion()), ("PxOS Desktop", DesktopApp.version())],
            libraryVersion: Store.libraryVersion, syncVersion: Store.syncVersion, device: model.device)
    }
}

/// The panel, with what only the running program has: the window opener, the login item,
/// and remembering the listen switch.
struct SyncPanelHost: View {
    @Bindable var model: SyncModel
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
            quit: { NSApp.terminate(nil) })
            .onChange(of: model.isListening) { _, on in listening = on }
            .onAppear {
                model.refreshStatus()
                model.addresses = LocalAddresses.current()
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
