import Foundation
import Testing

@testable import PxOSCore

@MainActor
@Suite struct SyncModelTests {
    @Test func theStateLineFollowsTheSessionsEvents() throws {
        let store = try temporaryStore()
        let model = SyncModel(folder: store.folder, addresses: ["192.0.2.24"])
        #expect(model.stateLine == "Not listening" && model.progressLine == nil)
        model.handle(.listening(port: 7820))
        #expect(model.stateLine == "Listening for the device")
        model.handle(.connected)
        #expect(model.stateLine == "Syncing…" && model.progressLine == "")
        model.handle(.received(changes: 3, categories: 2))
        #expect(model.progressLine == "3 from the device")
        model.handle(.writesSent(writes: 1))
        #expect(model.progressLine == "3 from the device, 1 to the device")
        #expect(model.isSyncing)
        model.handle(.done(received: 3, writes: 1, applied: 1, conflicts: 0, cut: false))
        #expect(!model.isSyncing && model.lastProblem == nil)
        model.handle(.failed(reason: "the device closed the session"))
        #expect(model.lastProblem == "the device closed the session")
        model.handle(.refused(store: "0a0a0a0a"))
        #expect(model.refusedAnother)
        #expect(model.deviceCommand == "sync 192.0.2.24:7820")
    }

    @Test func theDeviceLines() throws {
        let store = try temporaryStore()
        let model = SyncModel(folder: store.folder, addresses: [])
        #expect(model.device == nil && model.lastSyncText() == "Never" && model.waitingText == "Nothing waits for it")
        #expect(model.deviceCommand == "sync <this Mac's address>:7820")
        let d = DeviceStatus(store: "5eed0001", sync: 1, firmware: "b57_1a2b3c4", lastSync: nil, since: 0, pending: 0)
        #expect(d.firmwareShown == "b57 1a2b3c4")
    }

    @Test func listeningStartsAndStops() throws {
        let store = try temporaryStore()
        let model = SyncModel(folder: store.folder, port: 0, addresses: [])
        model.setListening(true, allInterfaces: false)
        #expect(model.isListening && model.port != 0)
        model.setListening(false)
        #expect(model.state == .off)
    }
}
