import Foundation
import Testing

@testable import PxOSCore

@MainActor
@Suite struct SyncModelTests {
    @Test func theStateLineFollowsTheSessionsEvents() throws {
        let store = try temporaryStore()
        let model = SyncModel(folder: store.folder, advertise: false, computerName: "Placeholder Mac")
        #expect(model.stateLine == "Not listening" && model.progressLine == nil)
        model.handle(.listening(port: 7820))
        #expect(model.stateLine == "Listening for the device")
        #expect(model.findLine == "The device finds this Mac as “Placeholder Mac” when you press Sync on it.")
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
        model.handle(.refused(store: "0a0a0a0a", reason: "busy"))
        #expect(!model.refusedAnother)
        model.handle(.refused(store: "0a0a0a0a", reason: "not_paired"))
        #expect(model.refusedAnother)
    }

    @Test func pairingFollowsTheListenersEvents() throws {
        let store = try temporaryStore()
        let model = SyncModel(folder: store.folder, advertise: false, computerName: "Placeholder Mac")
        #expect(model.pairing == .none && !model.pairing.isShown && model.paired == nil)
        #expect(model.pairedLine == "No device is paired. Press Sync on the device to pair it.")
        let request = SyncModel.PairingRequest(store: "5eed0001", firmware: "b80_1a2b3c4", replaces: false)
        model.handle(.pairRequested(store: "5eed0001", firmware: "b80_1a2b3c4", replaces: false))
        #expect(model.pairing == .asking(request) && model.pairing.isShown)
        #expect(model.stateLine == "Pairing with a device…")
        #expect(request.firmwareShown == "b80 1a2b3c4")
        // Not listening: nobody to hand the code to.
        #expect(!model.submitCode("482913"))
        model.handle(.pairEnded(paired: false, reason: "code"))
        #expect(model.pairing == .ended(paired: false,
                                        message: "The code did not match. Press Sync on the device for a new code."))
        model.dismissPairing()
        #expect(model.pairing == .none)
        #expect(SyncModel.pairingMessage(paired: true, reason: "paired") == "Paired. The device syncs with this Mac now.")
        #expect(SyncModel.pairingMessage(paired: false, reason: "timeout").hasPrefix("No code was typed"))
    }

    @Test func theDeviceLines() throws {
        let store = try temporaryStore()
        let model = SyncModel(folder: store.folder, advertise: false, computerName: "Placeholder Mac")
        #expect(model.device == nil && model.lastSyncText() == "Never" && model.waitingText == "Nothing waits for it")
        #expect(model.findLine == "Turn on Listen, and the device finds this Mac by itself.")
        let d = DeviceStatus(store: "5eed0001", sync: 1, firmware: "b57_1a2b3c4", lastSync: nil, since: 0, pending: 0)
        #expect(d.firmwareShown == "b57 1a2b3c4")
    }

    @Test func listeningStartsAndStops() throws {
        let store = try temporaryStore()
        let model = SyncModel(folder: store.folder, port: 0, computerName: "Placeholder Mac")
        model.setListening(true, allInterfaces: false)
        #expect(model.isListening && model.port != 0)
        // Advertised while it listens: on this Mac only, as it listens on this Mac only.
        #expect(model.isAdvertising && model.advertiseProblem == nil)
        model.setListening(false)
        #expect(model.state == .off && !model.isAdvertising)
    }
}

@Suite struct SyncAdvertiserTests {
    /// Published on this Mac only, so the test is heard nowhere else, and withdrawn.
    @Test func publishesAndWithdraws() throws {
        let a = try SyncAdvertiser(port: 7820, name: "Placeholder Mac", localOnly: true)
        #expect(a.isAdvertising)
        a.stop()
        #expect(!a.isAdvertising)
        #expect(SyncAdvertiser.serviceType == "_pxos-sync._tcp")
    }
}
