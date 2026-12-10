import Foundation
import Testing

@testable import PxOSCore

/// Writes a backup of the whole device into the store's folder as PxOS Sync keeps one
/// (backups/<store>/<received, UTC>/), placeholder records, counts in its manifest.
func writeBackup(_ store: Store, storeId: String, folder: String, memos: Int, tasks: Int) throws {
    let dir = store.folder.appendingPathComponent("backups/\(storeId)/\(folder)")
    try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
    for (app, n) in [("memos", memos), ("tasks", tasks)] {
        var t = "pxos snapshot: \(app), \(n) records\n\n"
        for k in 0..<n {
            let card = "id: \(String(format: "%08x", k + 1))\nv: 1\nrev: 1\nhash: 0000000000000000\n\nx"
            t += "--- \(String(format: "%08x", k + 1)), \(card.utf8.count) bytes ---\n\(card)\n"
        }
        try (t + "--- end ---\n").write(to: dir.appendingPathComponent("\(app).txt"), atomically: true, encoding: .utf8)
    }
    try "pxos snapshot 0\ntaken: 2026-12-05T10:29:51\nstore: \(storeId)\nstate: 0000000000000001\nmemos: \(memos) records\ntasks: \(tasks) records\nsettings: no\n"
        .write(to: dir.appendingPathComponent("snapshot.txt"), atomically: true, encoding: .utf8)
}

@MainActor
@Suite struct BackupsModelTests {
    @Test func listsNewestFirstThePairedDevicesFirst() throws {
        let store = try temporaryStore()
        try writeBackup(store, storeId: "0a0a0a0a", folder: "2026-12-06-090000Z", memos: 9, tasks: 0)
        try writeBackup(store, storeId: "5eed0001", folder: "2026-12-04-090000Z", memos: 11, tasks: 1)
        try writeBackup(store, storeId: "5eed0001", folder: "2026-12-05-183000Z", memos: 12, tasks: 3)
        try "pxos device\nstore: 5eed0001\nsync: 4\nfirmware: b1\n"
            .write(to: store.folder.appendingPathComponent("device-5eed0001.txt"), atomically: true, encoding: .utf8)
        let model = BackupsModel(store: store)
        #expect(model.backups.map(\.folder) == ["2026-12-06-090000Z", "2026-12-05-183000Z", "2026-12-04-090000Z"])
        #expect(model.groups.map(\.store) == ["5eed0001", "0a0a0a0a"])
        #expect(model.groups[0].current && !model.groups[1].current)
        let newest = try #require(model.groups[0].backups.first)
        #expect(newest.received == 1_796_495_400)
        #expect(newest.taken == "2026-12-05T10:29:51")
        #expect(newest.records("tasks") == 3 && newest.records("events") == nil)
        #expect(BackupsModel.counts(newest) == "12 memos, 3 tasks")
        #expect(!newest.settings && newest.bytes > 0)
        #expect(newest.path.hasSuffix("backups/5eed0001/2026-12-05-183000Z"))
    }

    @Test func cardAppsGoByTheirFolders() {
        let b = Backup(store: "5eed0001", folder: "2026-12-05-183000Z", received: 0, taken: "", state: "0",
                       apps: [.init(name: "memos", records: 2), .init(name: "app-state", records: 1),
                              .init(name: "card-contacts", records: 12), .init(name: "card-dog-walks", records: 1)],
                       settings: false, categories: false, bytes: 0, path: "")
        #expect(BackupsModel.counts(b) == "2 memos, 1 card app, 12 in Contacts, 1 in Dog walks")
        #expect(BackupsModel.appName("card-dog-walks") == "Dog walks" && BackupsModel.appName("card-state") == "State")
    }

    @Test func aNewBackupShowsOnceTheFolderMoves() throws {
        let store = try temporaryStore()
        let model = BackupsModel(store: store)
        #expect(model.backups.isEmpty)
        try writeBackup(store, storeId: "5eed0001", folder: "2026-12-05-183000Z", memos: 1, tasks: 0)
        // A session moves the generation when it keeps a backup; any save does.
        try store.addMemo("x")
        model.refreshIfChanged()
        #expect(model.backups.count == 1)
        model.selection = model.backups[0].id
        #expect(model.selected?.folder == "2026-12-05-183000Z")
        #expect(BackupsModel.counts(model.backups[0]) == "1 memo, 0 tasks")
    }
}

@MainActor
@Suite struct RestoreChoiceTests {
    @Test func aBackupChosenToRestoreIsMarkedAndCanBeTakenBack() throws {
        let store = try temporaryStore()
        try writeBackup(store, storeId: "5eed0001", folder: "2026-12-05-183000Z", memos: 2, tasks: 0)
        try writeBackup(store, storeId: "5eed0001", folder: "2026-12-04-090000Z", memos: 1, tasks: 0)
        let model = BackupsModel(store: store)
        #expect(model.restoreChoice == nil)
        let older = model.backups[1]
        model.chooseToRestore(older)
        #expect(model.restoreChoice?.folder == "2026-12-04-090000Z" && model.restoreChoice?.state == "0000000000000001")
        #expect(model.isChosen(older) && !model.isChosen(model.backups[0]))
        #expect(try store.status().restore?.store == "5eed0001")
        model.cancelRestore()
        #expect(model.restoreChoice == nil && model.problem == nil)
        // A backup that is not there cannot be chosen.
        model.chooseToRestore(Backup(store: "5eed0001", folder: "2026-01-01-000000Z", received: 0, taken: "", state: "0",
                                     apps: [], settings: false, categories: false, bytes: 0, path: ""))
        #expect(model.problem != nil && model.restoreChoice == nil)
    }
}
