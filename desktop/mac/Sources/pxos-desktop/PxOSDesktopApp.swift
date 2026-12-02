import PxOSCore
import PxOSUI
import SwiftUI

/// PxOS Desktop: a window that reads and edits the memos the device syncs, in the folder
/// PxOS Sync keeps (DataFolder). A regular app, with a Dock icon.
@main
struct PxOSDesktopApp: App {
    static let name = "PxOS Desktop"
    @State private var opened = Opened.open()

    var body: some Scene {
        Window(Self.name, id: "main") {
            Group {
                switch opened {
                case .model(let model):
                    DesktopWindow(model: model)
                case .failed(let message):
                    // A folder this version cannot read (another format) says why.
                    Text(message)
                        .padding(40)
                        .frame(maxWidth: 480)
                }
            }
            .frame(minWidth: 760, minHeight: 440)
            .standardTitleBar(Self.name)
        }
        .standardTitleBarStyle()
        .commands {
            CommandGroup(after: .appInfo) { VersionsCommand() }
            CommandGroup(replacing: .newItem) {
                Button("New Memo") { if case .model(let m) = opened { m.newMemo() } }
                    .keyboardShortcut("n")
            }
        }
        Window("Versions", id: "versions") {
            VersionsView(report: versions())
                .standardTitleBar(Self.name)
        }
        .windowResizability(.contentSize)
        .standardTitleBarStyle()
    }

    private func versions() -> VersionsReport {
        let device = (try? Store(folder: DataFolder.resolve()).status())?.devices.first
        return VersionsReport(programs: [(Self.name, VersionsReport.bundleVersion())],
                              libraryVersion: Store.libraryVersion, syncVersion: Store.syncVersion, device: device)
    }
}

struct VersionsCommand: View {
    @Environment(\.openWindow) private var openWindow
    var body: some View {
        Button("Versions…") { openWindow(id: "versions") }
    }
}

enum Opened {
    case model(MemosModel)
    case failed(String)

    @MainActor static func open() -> Opened {
        do {
            return .model(MemosModel(store: try Store(folder: DataFolder.resolve())))
        } catch {
            return .failed("PxOS Desktop cannot open its folder: \(error)")
        }
    }
}
