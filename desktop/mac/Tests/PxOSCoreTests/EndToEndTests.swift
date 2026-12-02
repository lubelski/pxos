import Foundation
import Testing

@testable import PxOSCore

/// The simulator's device syncs with the listener run through the Swift core, with no window:
/// scripts/e2e.sh builds the simulator and sets PXOS_SIM to its runner. Without it the test
/// is skipped.
@MainActor
@Suite struct EndToEndTests {
    nonisolated static let sim = ProcessInfo.processInfo.environment["PXOS_SIM"]

    @MainActor final class Events {
        var all: [ListenerEvent] = []
    }

    /// Runs the simulator once on `flash`, typing `commands` at its serial console, and
    /// returns its log.
    func runSimulator(flash: URL, commands: [String]) async throws -> String {
        let steps = ["0:WAIT:^ui: shown screen=launcher"] + commands + ["0:QUIT"]
        let p = Process()
        p.executableURL = URL(fileURLWithPath: EndToEndTests.sim!)
        p.arguments = ["--flash-dir", flash.path, "--script", steps.joined(separator: ";")]
        let out = Pipe()
        p.standardOutput = out
        p.standardError = FileHandle.nullDevice
        try p.run()
        let data = await Task.detached { out.fileHandleForReading.readDataToEndOfFile() }.value
        p.waitUntilExit()
        #expect(p.terminationStatus == 0)
        return String(decoding: data, as: UTF8.self)
    }

    /// One session: the listener through ListenerRunner, the simulator's device syncing to it.
    func sync(store: Store, flash: URL) async throws -> (log: String, events: [ListenerEvent]) {
        let events = Events()
        let runner = try ListenerRunner(folder: store.folder, port: 0, allInterfaces: false, maxSessions: 1) {
            events.all.append($0)
        }
        let log = try await runSimulator(flash: flash, commands: [
            "100:SERIAL:sync 127.0.0.1:\(runner.port)", "0:WAIT:^ui: sync (done|failed)",
        ])
        #expect(runner.wait(timeout: 10))
        try await Task.sleep(for: .milliseconds(200))  // the last events reach the main actor
        return (log, events.all)
    }

    @Test(.enabled(if: EndToEndTests.sim != nil))
    func theSimulatorsDeviceSyncsThroughTheSwiftCore() async throws {
        let store = try temporaryStore()
        let flash = store.folder.appendingPathComponent("simulator-flash")
        // First sync: the device's nine placeholder memos and its two categories come over.
        let first = try await sync(store: store, flash: flash)
        #expect(first.log.contains("ui: sync done step=5"))
        #expect(first.events.contains(.hello(store: "5eed0001", sync: Store.syncVersion, firmware: "sim")))
        #expect(first.events.contains { if case .done(received: 9, _, _, _, cut: false) = $0 { true } else { false } })
        let model = MemosModel(store: store)
        #expect(model.memos.count == 9)
        #expect(model.categories.map(\.name) == ["Personal", "Work"])
        #expect(try store.status().devices.first?.firmware == "sim")

        // A memo made through the model, filed under Work, reaches the device.
        model.newMemo()
        model.edit("From this Mac")
        model.setCategory("Work")
        let second = try await sync(store: store, flash: flash)
        #expect(second.log.contains("ui: sync done step=5"))
        let list = try await runSimulator(flash: flash, commands: ["100:SERIAL:memo list", "0:WAIT:^ui: memo list end"])
        #expect(list.contains(#"category="Work" text="From this Mac""#))
        #expect(try store.status().devices.first?.pending == 0)

        // A New Memo not typed in yet stays on this Mac: a sync then does not carry it.
        model.newMemo()
        let third = try await sync(store: store, flash: flash)
        #expect(third.log.contains("ui: sync done step=5"))
        let after = try await runSimulator(flash: flash, commands: ["100:SERIAL:memo list", "0:WAIT:^ui: memo list end"])
        #expect(after.contains("ui: memo list count=10"), "nine placeholders and the one typed, not the empty one")
    }

    /// PxOS Sync accepts the device it first met, turns another away before anything changes,
    /// and accepts it once the first is forgotten: through SyncModel, as the program runs it.
    @Test(.enabled(if: EndToEndTests.sim != nil))
    func pxosSyncAcceptsOneDeviceUntilForgotten() async throws {
        let store = try temporaryStore()
        let model = SyncModel(folder: store.folder, port: 0, advertise: false)
        model.setListening(true, allInterfaces: false)
        #expect(model.isListening)
        let sync = ["100:SERIAL:sync 127.0.0.1:\(model.port)", "0:WAIT:^ui: sync (done|failed)"]
        let first = store.folder.appendingPathComponent("first-device")
        let firstLog = try await runSimulator(flash: first, commands: sync)
        #expect(firstLog.contains("ui: sync done step=5"))
        try await Task.sleep(for: .milliseconds(300))
        #expect(model.device?.store == "5eed0001")
        let memos = try store.memos().count

        // Another device: a fresh store, given another store id.
        let other = store.folder.appendingPathComponent("other-device")
        _ = try await runSimulator(flash: other, commands: [])
        try "pxos store\nid: 0a0a0a0a\n".write(to: other.appendingPathComponent("store/store.txt"),
                                               atomically: true, encoding: .utf8)
        let refused = try await runSimulator(flash: other, commands: sync)
        #expect(refused.contains("ui: sync failed step=1 reason=other_device"))
        try await Task.sleep(for: .milliseconds(300))
        #expect(model.refusedAnother)
        #expect(try store.memos().count == memos, "nothing changed")

        try model.forgetDevice()
        let accepted = try await runSimulator(flash: other, commands: sync)
        #expect(accepted.contains("ui: sync done step=5"))
        try await Task.sleep(for: .milliseconds(300))
        #expect(model.device?.store == "0a0a0a0a")
        model.setListening(false)
    }
}
