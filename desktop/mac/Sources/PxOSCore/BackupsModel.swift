import Foundation
import Observation

/// PxOS Desktop's Backups, without the window: every backup of the whole device this Mac
/// keeps, newest first, grouped by the device store they came from, and the one chosen. PxOS
/// Sync adds them as devices sync (docs/sync.md, "The backup"); `refreshIfChanged` picks them
/// up when the folder's generation moves.
@MainActor
@Observable
public final class BackupsModel {
    /// The backups of one device store.
    public struct Group: Identifiable, Equatable, Sendable {
        public let store: String
        /// The store the paired device has now.
        public let current: Bool
        public let backups: [Backup]
        public var id: String { store }
    }

    public private(set) var backups: [Backup] = []
    public var selection: Backup.ID?
    public var problem: String?
    /// The store of the device this Mac is paired with, or the only one heard from.
    public private(set) var currentStore: String?
    /// The backup chosen to restore onto the device, waiting for it.
    public private(set) var restoreChoice: RestoreChoice?

    private let store: Store?
    private var seenGeneration: UInt64 = .max

    public init(store: Store) {
        self.store = store
        reload()
    }

    /// For renders and tests: a fixed list, no store.
    public init(backups: [Backup], currentStore: String?, restoreChoice: RestoreChoice? = nil) {
        store = nil
        self.backups = backups
        self.currentStore = currentStore
        self.restoreChoice = restoreChoice
    }

    public func refreshIfChanged() {
        if let store, store.generation != seenGeneration { reload() }
    }

    public func reload() {
        guard let store else { return }
        seenGeneration = store.generation
        do {
            let b = try store.backups()
            if b != backups { backups = b }
            let status = try store.status()
            let s = status.device?.store
            if s != currentStore { currentStore = s }
            if status.restore != restoreChoice { restoreChoice = status.restore }
        } catch {
            problem = "\(error)"
        }
        if let s = selection, !backups.contains(where: { $0.id == s }) { selection = nil }
    }

    /// The current device's backups first, then any other store's, each newest first.
    public var groups: [Group] {
        var order: [String] = []
        for b in backups where !order.contains(b.store) { order.append(b.store) }
        order.sort { a, b in (a == currentStore) && (b != currentStore) }
        return order.map { s in Group(store: s, current: s == currentStore, backups: backups.filter { $0.store == s }) }
    }

    public var selected: Backup? { backups.first { $0.id == selection } }

    /// Whether `b` is the backup chosen to restore.
    public func isChosen(_ b: Backup) -> Bool {
        restoreChoice.map { $0.store == b.store && $0.folder == b.folder } ?? false
    }

    /// Chooses `b` to restore onto the device at its next syncs (it asks there first).
    public func chooseToRestore(_ b: Backup) {
        do {
            try store?.requestRestore(b)
            reload()
        } catch {
            problem = "\(error)"
        }
    }

    public func cancelRestore() {
        do {
            try store?.cancelRestore()
            reload()
        } catch {
            problem = "\(error)"
        }
    }

    /// "11 memos, 3 tasks, 0 events, 12 in Contacts": each app the backup holds, in the
    /// device's words; one of the device's card apps by its folder's name.
    public static func counts(_ b: Backup) -> String {
        b.apps.map { a in
            let noun: String
            switch a.name {
            case "memos": noun = a.records == 1 ? "memo" : "memos"
            case "tasks": noun = a.records == 1 ? "task" : "tasks"
            case "events": noun = a.records == 1 ? "event" : "events"
            case "app-state": noun = a.records == 1 ? "card app" : "card apps"
            default: noun = "in \(appName(a.name))"
            }
            return "\(a.records) \(noun)"
        }.joined(separator: ", ")
    }

    /// An app's name as the device shows it.
    public static func appName(_ app: String) -> String {
        switch app {
        case "memos": "Memos"
        case "tasks": "Tasks"
        case "events": "Datebook"
        case "app-state": "Card apps"
        // A card app's, from the name of its folder: "card-dog-walks" is "Dog walks".
        default: capitalized(app.hasPrefix("card-") ? String(app.dropFirst(5)) : app)
        }
    }

    private static func capitalized(_ key: String) -> String {
        let words = key.replacingOccurrences(of: "-", with: " ")
        return words.prefix(1).uppercased() + words.dropFirst()
    }
}
