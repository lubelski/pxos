import Foundation
import Testing

@testable import PxOSCore

/// The simulator's device pairs and syncs with the listener run through the Swift core, with
/// no window: scripts/e2e.sh builds the simulator and sets PXOS_SIM to its runner. Without it
/// the test is skipped. The simulator's device pairs with a fixed code (--pair-code), which
/// the tests type here as a person would; its NVS, where it keeps the pairing, is kept beside
/// its flash.
@MainActor
@Suite struct EndToEndTests {
    nonisolated static let sim = ProcessInfo.processInfo.environment["PXOS_SIM"]

    static let code = "123456"

    @MainActor final class Events {
        var all: [ListenerEvent] = []
        var runner: ListenerRunner?
    }

    /// Runs the simulator once on `flash`, typing `commands` at its serial console, and
    /// returns its log.
    func runSimulator(flash: URL, commands: [String]) async throws -> String {
        let steps = ["0:WAIT:^ui: shown screen=launcher"] + commands + ["0:QUIT"]
        let p = Process()
        p.executableURL = URL(fileURLWithPath: EndToEndTests.sim!)
        p.arguments = ["--flash-dir", flash.path, "--keep-nvs", "--pair-code", EndToEndTests.code,
                       "--script", steps.joined(separator: ";")]
        let out = Pipe()
        p.standardOutput = out
        p.standardError = FileHandle.nullDevice
        try p.run()
        let data = await Task.detached { out.fileHandleForReading.readDataToEndOfFile() }.value
        p.waitUntilExit()
        #expect(p.terminationStatus == 0)
        return String(decoding: data, as: UTF8.self)
    }

    /// One session: the listener through ListenerRunner, the simulator's device syncing to it,
    /// the code typed when it asks to pair.
    func sync(store: Store, flash: URL) async throws -> (log: String, events: [ListenerEvent]) {
        let events = Events()
        let runner = try ListenerRunner(folder: store.folder, port: 0, allInterfaces: false, maxSessions: 1) {
            events.all.append($0)
            if case .pairRequested = $0 { _ = events.runner?.pairCode(EndToEndTests.code) }
        }
        events.runner = runner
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
        #expect(first.log.contains("ui: sync pair ok=1"))
        #expect(first.log.contains("ui: sync done step=8"))
        #expect(first.events.contains(.pairRequested(store: "5eed0001", firmware: "sim", replaces: false)))
        #expect(first.events.contains(.pairEnded(paired: true, reason: "paired")))
        #expect(try store.status().paired?.store == "5eed0001")
        #expect(first.events.contains(.hello(store: "5eed0001", sync: Store.syncVersion, firmware: "sim")))
        #expect(first.events.contains { if case .done(received: 9, _, _, _, cut: false) = $0 { true } else { false } })
        // And a backup of the whole device, kept by the library in the folder.
        #expect(first.log.contains(" backup=saved "))
        #expect(first.events.contains { if case .backup(saved: true, _) = $0 { true } else { false } })
        #expect(try store.backups().first?.store == "5eed0001")
        let model = MemosModel(store: store)
        #expect(model.memos.count == 9)
        #expect(model.categories.map(\.name) == ["Personal", "Work"])
        #expect(try store.status().devices.first?.firmware == "sim")

        // A memo made through the model, filed under Work, reaches the device.
        model.newMemo()
        model.edit("From this Mac")
        model.setCategory("Work")
        let second = try await sync(store: store, flash: flash)
        #expect(second.log.contains("ui: sync done step=8"))
        #expect(!second.log.contains("ui: sync pair "), "paired already: no code this time")
        let list = try await runSimulator(flash: flash, commands: ["100:SERIAL:memo list", "0:WAIT:^ui: memo list end"])
        #expect(list.contains(#"category="Work" text="From this Mac""#))
        #expect(try store.status().devices.first?.pending == 0)

        // A New Memo not typed in yet stays on this Mac: a sync then does not carry it.
        model.newMemo()
        let third = try await sync(store: store, flash: flash)
        #expect(third.log.contains("ui: sync done step=8"))
        let after = try await runSimulator(flash: flash, commands: ["100:SERIAL:memo list", "0:WAIT:^ui: memo list end"])
        #expect(after.contains("ui: memo list count=10"), "nine placeholders and the one typed, not the empty one")
    }

    /// Waits up to `seconds` for `condition`, on the main actor.
    func until(_ seconds: Double = 10, _ condition: () -> Bool) async throws -> Bool {
        for _ in 0..<Int(seconds * 20) {
            if condition() { return true }
            try await Task.sleep(for: .milliseconds(50))
        }
        return condition()
    }

    /// PxOS Sync, through SyncModel as the program runs it: a device asks to pair, the code is
    /// typed, and it syncs; a wrong code keeps nothing and changes nothing; a forgotten device is
    /// turned away.
    @Test(.enabled(if: EndToEndTests.sim != nil))
    func pxosSyncPairsByCodeAndForgets() async throws {
        let store = try temporaryStore()
        let model = SyncModel(folder: store.folder, port: 0, advertise: false)
        model.setListening(true, allInterfaces: false)
        #expect(model.isListening)
        let sync = ["100:SERIAL:sync 127.0.0.1:\(model.port)", "0:WAIT:^ui: sync (done|failed)"]
        let first = store.folder.appendingPathComponent("first-device")
        let run = Task { try await runSimulator(flash: first, commands: sync) }
        #expect(try await until { if case .asking = model.pairing { true } else { false } })
        #expect(model.submitCode("123 456"))
        let firstLog = try await run.value
        #expect(firstLog.contains("ui: sync done step=8"))
        #expect(try await until { model.pairing == .ended(paired: true, message: SyncModel.pairingMessage(paired: true, reason: "paired")) })
        model.dismissPairing()
        #expect(try await until { model.device?.store == "5eed0001" && model.paired != nil })
        let memos = try store.memos().count

        // Another device, and a code that does not match: nothing kept, nothing synced.
        let other = store.folder.appendingPathComponent("other-device")
        _ = try await runSimulator(flash: other, commands: [])
        try "pxos store\nid: 0a0a0a0a\n".write(to: other.appendingPathComponent("store/store.txt"),
                                               atomically: true, encoding: .utf8)
        let wrongRun = Task { try await runSimulator(flash: other, commands: sync) }
        #expect(try await until { if case .asking(let r) = model.pairing { r.replaces } else { false } })
        #expect(model.submitCode("000000"))
        let wrong = try await wrongRun.value
        #expect(wrong.contains("ui: sync failed step=1 reason=code"))
        #expect(try await until { if case .ended(paired: false, _) = model.pairing { true } else { false } })
        model.dismissPairing()
        #expect(try store.status().paired?.store == "5eed0001", "the first pairing kept")
        #expect(try store.memos().count == memos, "nothing changed")

        // Forgotten: the first device is turned away, and changes nothing.
        try model.forgetDevice()
        #expect(model.paired == nil)
        let forgotten = try await runSimulator(flash: first, commands: sync)
        #expect(forgotten.contains("ui: sync failed step=1 reason=not_paired"))
        #expect(try await until { model.refusedAnother })
        #expect(try store.memos().count == memos)
        model.setListening(false)
    }
}
