import AppKit
import PxOSCore
import PxOSUI
import SwiftUI
import Testing

/// The Mac programs' windows survive layout. Each window's real root view is hosted the way a
/// SwiftUI scene hosts it (an NSHostingController that bridges its toolbar and title to the
/// window, the unified toolbar style the scenes ask for) in a real NSWindow that is never
/// ordered front. Then the layout passes and the changes a running program sees are driven:
/// a store changed by another process (a sync), a selection, a pair appearing, a category, a
/// resize, the appearance.
///
/// The check: the window's toolbar is set once, by SwiftUI, and never taken away. Until
/// 2026-12-01 the title bar code removed it from inside SwiftUI's layout and SwiftUI put it
/// straight back in the same pass; on screen the re-added toolbar grew the window inside a
/// constraints pass and AppKit ended the program. Hidden, that does not throw, so the test
/// counts what happens to the toolbar instead.
@MainActor
@Suite struct WindowLayoutTests {
    /// Records every change to its toolbar.
    final class RecordingWindow: NSWindow {
        var toolbarSets: [Bool] = []  // true: one installed, false: removed
        override var toolbar: NSToolbar? {
            get { super.toolbar }
            set {
                toolbarSets.append(newValue != nil)
                super.toolbar = newValue
            }
        }
    }

    /// A window as a scene would make it, holding `root`, never shown.
    func window<V: View>(_ root: V) -> (RecordingWindow, NSHostingController<V>) {
        _ = NSApplication.shared
        let controller = NSHostingController(rootView: root)
        controller.sceneBridgingOptions = [.toolbars, .title]
        let w = RecordingWindow(contentRect: CGRect(x: 0, y: 0, width: 900, height: 600),
                                styleMask: [.titled, .closable, .miniaturizable, .resizable],
                                backing: .buffered, defer: true)
        w.isReleasedWhenClosed = false
        w.toolbarStyle = .unified  // what standardTitleBarStyle() asks of the scene
        w.contentViewController = controller
        return (w, controller)
    }

    /// The passes a window on screen goes through, a few times, with the run loop turning.
    func settle(_ w: NSWindow, _ view: NSView) {
        for _ in 0..<4 {
            view.needsUpdateConstraints = true
            view.needsLayout = true
            w.updateConstraintsIfNeeded()
            w.layoutIfNeeded()
            w.displayIfNeeded()
            RunLoop.main.run(until: Date().addingTimeInterval(0.02))
        }
    }

    /// The toolbar was set at most once, to SwiftUI's, and never removed.
    func expectToolbarLeftAlone(_ w: RecordingWindow, _ what: String) {
        let removals = w.toolbarSets.filter { !$0 }.count
        #expect(removals == 0, "\(what): the toolbar was removed \(removals) time(s)")
        #expect(w.toolbarSets.count <= 1, "\(what): the toolbar was set \(w.toolbarSets.count) times")
    }

    @Test func pxosDesktopsWindowKeepsItsToolbarThroughUse() throws {
        let folder = FileManager.default.temporaryDirectory
            .appendingPathComponent("pxos-ui-tests-\(ProcessInfo.processInfo.processIdentifier)-\(UUID().uuidString)")
        let store = try Store(folder: folder)
        try store.addCategory("Placeholder")
        let first = try store.addMemo("Placeholder memo\nA line")
        let model = MemosModel(store: store)
        let root = DesktopWindow(model: model, watchesStore: false)
            .frame(minWidth: 760, minHeight: 440)
            .standardTitleBar("PxOS Desktop")
        let (w, c) = window(root)
        settle(w, c.view)
        #expect(w.toolbar != nil, "SwiftUI's split view has a toolbar to manage")
        let height = w.frame.size.height

        // A sync from another process: new memos and a category, then a reload.
        let other = try Store(folder: folder)
        for i in 1...9 { _ = try other.addMemo("Placeholder from the device \(i)") }
        try other.addCategory("Another")
        model.refreshIfChanged()
        settle(w, c.view)
        // A selection, an edit, a category for it.
        model.select(first)
        settle(w, c.view)
        model.edit("Placeholder memo\nA line\nAnother line")
        model.setCategory("Placeholder")
        settle(w, c.view)
        // A pair appearing (two versions of one memo), selected.
        let desktopCopy = try other.addMemo("Placeholder memo, the Mac's version")
        try "pxos desktop pairs\n\(first) \(desktopCopy)\n".write(
            to: folder.appendingPathComponent("pairs.txt"), atomically: true, encoding: .utf8)
        model.reload()
        model.select(first)
        settle(w, c.view)
        // A resize, and the appearance changing under it.
        w.setContentSize(CGSize(width: 1100, height: 700))
        settle(w, c.view)
        w.appearance = NSAppearance(named: .darkAqua)
        settle(w, c.view)
        model.select(nil)
        settle(w, c.view)

        expectToolbarLeftAlone(w, "PxOS Desktop")
        #expect(w.title == "PxOS Desktop")
        #expect(w.frame.size.height >= height, "the window did not lose its toolbar's height")
        w.close()
        try? FileManager.default.removeItem(at: folder)
    }

    @Test func theVersionsWindowKeepsItsBar() throws {
        let report = VersionsReport(programs: [("PxOS Desktop", "1.0 (1)"), ("PxOS Sync", "1.0 (1)")],
                                    libraryVersion: Store.libraryVersion, syncVersion: Store.syncVersion, device: nil)
        let (w, c) = window(VersionsView(report: report).standardTitleBar("PxOS Sync"))
        settle(w, c.view)
        w.appearance = NSAppearance(named: .darkAqua)
        settle(w, c.view)
        expectToolbarLeftAlone(w, "Versions")
        #expect(w.title == "PxOS Sync")
        w.close()
    }

    /// Pair a Device through a request, the code, and its end: the window's content changes
    /// under SwiftUI's bar, which stays.
    @Test func thePairingWindowKeepsItsBar() throws {
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent("pxos-pair-window-\(UUID())")
        let model = SyncModel(folder: folder, advertise: false, computerName: "Placeholder Mac")
        model.handle(.pairRequested(store: "5eed0001", firmware: "b80", replaces: false))
        let (w, c) = window(PairingView(model: model, code: "482913") {}.standardTitleBar("Pair a Device"))
        settle(w, c.view)
        model.handle(.pairEnded(paired: false, reason: "code"))
        settle(w, c.view)
        model.dismissPairing()
        settle(w, c.view)
        expectToolbarLeftAlone(w, "Pair a Device")
        #expect(w.title == "Pair a Device")
        w.close()
        try? FileManager.default.removeItem(at: folder)
    }
}
