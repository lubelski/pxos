import Foundation
import Testing

@testable import PxOSCore

/// A store in a fresh temporary folder, never the real one.
func temporaryStore(_ name: String = #function) throws -> Store {
    let folder = FileManager.default.temporaryDirectory
        .appendingPathComponent("pxos-mac-tests-\(ProcessInfo.processInfo.processIdentifier)-\(UUID().uuidString)")
    return try Store(folder: folder)
}

/// Marks two memos as kept twice, as a sync that kept both would. Written straight to the
/// folder's pairs file, which is what the library reads.
func markPair(_ store: Store, device: String, desktop: String) throws {
    try "pxos desktop pairs\n\(device) \(desktop)\n".write(
        to: store.folder.appendingPathComponent("pairs.txt"), atomically: true, encoding: .utf8)
}

@MainActor
@Suite struct MemosModelTests {
    @Test func storeRoundTrip() throws {
        let store = try temporaryStore()
        let id = try store.addMemo("Shopping\nMilk")
        try store.addCategory("Errands")
        try store.fileMemo(id, category: "Errands")
        #expect(try store.memos() == [Memo(id: id, rev: 2, category: "Errands", text: "Shopping\nMilk")])
        #expect(try store.categories().map(\.name) == ["Errands"])
        #expect(throws: StoreError.self) { try store.addCategory("errands") }
        #expect(throws: StoreError.self) { try store.editMemo("0000abcd", text: "x") }
        #expect(try store.status().sync == Store.syncVersion)
    }

    @Test func newMemoGoesInTheCategoryShowingAndAnEmptyOneIsThrownAway() throws {
        let store = try temporaryStore()
        try store.addCategory("Work")
        let model = MemosModel(store: store)
        model.showing = .category("Work")
        model.newMemo()
        let first = try #require(model.selection)
        #expect(model.selectedMemo?.category == "Work")
        // Left empty: thrown away, as the device's Done does.
        model.newMemo()
        #expect(model.memos.first { $0.id == first } == nil)
        model.edit("Call the plumber")
        model.save()
        model.showing = .all
        #expect(model.rows.map(\.title) == ["Call the plumber"])
        // Under All, a new memo is Unfiled.
        model.newMemo()
        #expect(model.selectedMemo?.category == "")
    }

    @Test func typingIsKeptWhenTheOtherProgramChangesTheStore() throws {
        let store = try temporaryStore()
        let a = try store.addMemo("Plan")
        let b = try store.addMemo("Notes")
        let model = MemosModel(store: store)
        model.select(a)
        model.edit("Plan, half typed")
        // PxOS Sync, through its own handle, changes the other memo and this one.
        let other = try Store(folder: store.folder)
        try other.editMemo(b, text: "Notes, from the device")
        try other.editMemo(a, text: "Plan, from the device")
        model.refreshIfChanged()
        #expect(model.draft == "Plan, half typed", "the typing stays")
        #expect(model.memos.first { $0.id == b }?.text == "Notes, from the device", "the rest updates")
        let rowsBefore = model.rows.map(\.id)
        model.refreshIfChanged()
        #expect(model.rows.map(\.id) == rowsBefore, "nothing moves")
        // Not typing: the open memo shows the change.
        model.save()
        try other.editMemo(a, text: "Plan, changed again")
        model.refreshIfChanged()
        #expect(model.draft == "Plan, changed again")
    }

    @Test func aMemoKeptTwiceIsOneRowWithTwoVersions() throws {
        let store = try temporaryStore()
        let device = try store.addMemo("Plan: the device")
        let mac = try store.addMemo("Plan: this Mac")
        try markPair(store, device: device, desktop: mac)
        let model = MemosModel(store: store)
        #expect(model.rows.count == 1)
        #expect(model.rows[0].twoVersions && model.rows[0].id == device)
        model.select(device)
        #expect(model.version(.thisMac)?.text == "Plan: this Mac")
        #expect(model.version(.device)?.text == "Plan: the device")
        model.keepVersion(.thisMac)
        #expect(model.memos.map(\.id) == [mac])
        #expect(model.selection == mac && model.pairs.isEmpty)
    }

    @Test func keepBothForgetsThePair() throws {
        let store = try temporaryStore()
        let device = try store.addMemo("A")
        let mac = try store.addMemo("B")
        try markPair(store, device: device, desktop: mac)
        let model = MemosModel(store: store)
        model.select(device)
        model.keepBoth()
        #expect(model.pairs.isEmpty && model.rows.count == 2)
    }

    @Test func categoriesFollowTheDevicesRulesAndWords() throws {
        let store = try temporaryStore()
        let model = MemosModel(store: store)
        #expect(model.addCategory("Personal") == .done)
        #expect(model.addCategory("work") == .done)
        #expect(model.addCategory("  ") == .done)
        #expect(model.addCategory("PERSONAL") == .refused("Personal exists. Choose another name."))
        #expect(model.addCategory("Unfiled") == .refused("Unfiled exists. Choose another name."))
        model.newMemo()
        model.edit("A")
        model.setCategory("work")
        #expect(model.deleteQuestion("work") == "Delete work? Its 1 memo moves to Unfiled.")
        #expect(model.deleteQuestion("Personal") == "Delete Personal? It holds no memos.")
        // Rename onto a name that exists asks to merge.
        #expect(model.renameCategory("work", to: "personal")
            == .askMerge(question: "Personal exists. Move work's 1 memo into Personal?", into: "Personal"))
        model.showing = .category("work")
        model.merge("work", into: "Personal")
        #expect(model.showing == .category("Personal"), "what showed it follows it")
        #expect(model.selectedMemo?.category == "Personal")
        model.deleteCategory("Personal")
        #expect(model.showing == .unfiled && model.selectedMemo?.category == "")
        for i in 1...15 { _ = model.addCategory("C\(i)") }
        #expect(model.addCategory("Sixteen") == .refused("15 categories is the most. Delete one to make room."))
    }

    @Test func aMemoHoldsAtMost4000Bytes() throws {
        let store = try temporaryStore()
        let model = MemosModel(store: store)
        model.newMemo()
        model.edit(String(repeating: "é", count: 3000))
        #expect(model.draft.utf8.count <= MemosModel.maxBytes)
    }

    @Test func versionsSayWhichSideIsNewer() {
        #expect(VersionsReport.mismatch(mac: 2, device: 2) == nil)
        #expect(VersionsReport.mismatch(mac: 2, device: nil) == nil)
        #expect(VersionsReport.mismatch(mac: 2, device: 1)?.hasPrefix(
            "The device speaks sync version 1 and this Mac 2, so the device is older. Nothing was synced or changed.") == true)
        #expect(VersionsReport.mismatch(mac: 2, device: 3)?.contains("so this Mac is older") == true)
    }

    @Test func listenerEventsDecode() {
        #expect(ListenerEvent(json: #"{"event":"received","changes":3,"categories":2}"#) == .received(changes: 3, categories: 2))
        #expect(ListenerEvent(json: #"{"event":"hello","store":"5eed0001","sync":2,"firmware":"b57"}"#)
            == .hello(store: "5eed0001", sync: 2, firmware: "b57"))
        #expect(ListenerEvent(json: "nonsense") == nil)
    }
}
