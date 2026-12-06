import Foundation
import PxOSDesktopC

/// A memo as the library lists it. `category` is "" for Unfiled.
public struct Memo: Codable, Equatable, Identifiable, Sendable {
    public let id: String
    public let rev: Int
    public let category: String
    public let text: String

    public init(id: String, rev: Int, category: String, text: String) {
        self.id = id
        self.rev = rev
        self.category = category
        self.text = text
    }

    /// What lists show: the first line.
    public var title: String {
        let first = text.split(separator: "\n", maxSplits: 1, omittingEmptySubsequences: false).first.map(String.init) ?? ""
        return first
    }
}

/// A category name. `onDevice` is false for one the device has not had yet.
public struct CategoryName: Codable, Equatable, Identifiable, Sendable {
    public let name: String
    public let onDevice: Bool
    public var id: String { name }

    enum CodingKeys: String, CodingKey {
        case name
        case onDevice = "on_device"
    }
}

/// A memo kept twice: `device` holds the device's version, `desktop` this Mac's.
public struct MemoPair: Codable, Equatable, Sendable {
    public let device: String
    public let desktop: String
}

/// What a device last said, and how this Mac stands with it.
public struct DeviceStatus: Codable, Equatable, Sendable {
    public let store: String
    public let sync: Int
    public let firmware: String
    /// Seconds since 1970, by this Mac's clock, when a session with it last finished.
    public let lastSync: Int?
    public let since: Int
    /// Changes waiting for the device's next sync.
    public let pending: Int

    /// The firmware's build as people read it: the device sends it with its spaces as `_`.
    public var firmwareShown: String {
        firmware.isEmpty ? "Not said" : firmware.replacingOccurrences(of: "_", with: " ")
    }

    public init(store: String, sync: Int, firmware: String, lastSync: Int?, since: Int, pending: Int) {
        self.store = store
        self.sync = sync
        self.firmware = firmware
        self.lastSync = lastSync
        self.since = since
        self.pending = pending
    }

    enum CodingKeys: String, CodingKey {
        case store, sync, firmware, since, pending
        case lastSync = "last_sync"
    }
}

/// The device this Mac is paired with: its store when it paired, and when (seconds since 1970).
public struct PairedStatus: Codable, Equatable, Sendable {
    public let store: String
    public let since: Int

    public init(store: String, since: Int) {
        self.store = store
        self.since = since
    }
}

/// A backup of the whole device that this Mac keeps (docs/sync.md, "The backup").
public struct Backup: Codable, Equatable, Identifiable, Sendable {
    /// One app's records in it.
    public struct App: Codable, Equatable, Sendable {
        public let name: String
        public let records: Int

        public init(name: String, records: Int) {
            self.name = name
            self.records = records
        }
    }

    /// The device store it came from.
    public let store: String
    /// Its folder's name in `backups/<store>/`.
    public let folder: String
    /// When this Mac received it, seconds since 1970.
    public let received: Int
    /// The device's clock when it made it, as the device wrote it; "" when it had no good time.
    public let taken: String
    public let state: String
    public let apps: [App]
    public let settings: Bool
    public let categories: Bool
    public let bytes: Int
    public let path: String

    public var id: String { "\(store)/\(folder)" }
    public var receivedDate: Date { Date(timeIntervalSince1970: TimeInterval(received)) }

    /// Records held for an app, or nil when the backup has no file for it.
    public func records(_ app: String) -> Int? { apps.first { $0.name == app }?.records }

    public init(store: String, folder: String, received: Int, taken: String, state: String, apps: [App],
                settings: Bool, categories: Bool, bytes: Int, path: String) {
        self.store = store
        self.folder = folder
        self.received = received
        self.taken = taken
        self.state = state
        self.apps = apps
        self.settings = settings
        self.categories = categories
        self.bytes = bytes
        self.path = path
    }
}

/// A backup chosen to restore onto the device, waiting for its next syncs.
public struct RestoreChoice: Codable, Equatable, Sendable {
    public let store: String
    public let folder: String
    public let state: String
    /// When it was chosen, seconds since 1970.
    public let asked: Int

    public init(store: String, folder: String, state: String, asked: Int) {
        self.store = store
        self.folder = folder
        self.state = state
        self.asked = asked
    }
}

public struct StoreStatus: Codable, Equatable, Sendable {
    public let desktop: String
    /// The backup chosen to restore onto the device, or nil.
    public let restore: RestoreChoice?
    /// The device this Mac is paired with, or nil (never paired, or forgotten).
    public let paired: PairedStatus?
    public let library: String
    public let sync: Int
    public let generation: Int
    public let memos: Int
    public let pairs: Int
    public let devices: [DeviceStatus]

    /// The device that matters: the one paired, else the only one heard from.
    public var device: DeviceStatus? {
        if let p = paired, let d = devices.first(where: { $0.store == p.store }) { return d }
        return devices.count == 1 ? devices[0] : nil
    }
}

public enum StoreError: Error, Equatable, CustomStringConvertible {
    /// No such memo, category or pair.
    case notFound(String)
    /// A name not valid, taken, or past 15.
    case refused(String)
    /// A sync session held the folder past the store's wait: try again.
    case busy(String)
    case failed(String)

    public var description: String {
        switch self {
        case .notFound(let s), .refused(let s), .busy(let s), .failed(let s): s
        }
    }
}

/// The library's store: the shared folder, through the C interface. Every call goes through
/// the folder's lock, so PxOS Sync and PxOS Desktop can use one folder at once. One instance
/// is used from one thread at a time (the C interface's rule); the view models keep theirs on
/// the main actor.
public final class Store: @unchecked Sendable {
    private let handle: OpaquePointer
    public let folder: URL

    public static var libraryVersion: String { String(cString: pxos_library_version()) }
    public static var syncVersion: Int { Int(pxos_sync_version()) }

    public init(folder: URL) throws {
        guard let h = pxos_store_open(folder.path) else { throw StoreError.failed(Store.lastError) }
        handle = h
        self.folder = folder
    }

    deinit { pxos_store_close(handle) }

    static var lastError: String { String(cString: pxos_last_error()) }

    /// How long a change waits for a sync session before `.busy`.
    public func setWait(milliseconds: UInt32) { pxos_store_set_wait(handle, milliseconds) }

    private func check(_ code: Int32) throws {
        switch code {
        case Int32(PXOS_OK): return
        case Int32(PXOS_NOT_FOUND): throw StoreError.notFound(Store.lastError)
        case Int32(PXOS_REFUSED): throw StoreError.refused(Store.lastError)
        case Int32(PXOS_BUSY): throw StoreError.busy(Store.lastError)
        default: throw StoreError.failed(Store.lastError)
        }
    }

    private func decode<T: Decodable>(_ p: UnsafeMutablePointer<CChar>?, as: T.Type) throws -> T {
        guard let p else { throw StoreError.failed(Store.lastError) }
        defer { pxos_string_free(p) }
        return try JSONDecoder().decode(T.self, from: Data(String(cString: p).utf8))
    }

    public func memos() throws -> [Memo] { try decode(pxos_memos_json(handle), as: [Memo].self) }
    public func categories() throws -> [CategoryName] { try decode(pxos_categories_json(handle), as: [CategoryName].self) }
    public func pairs() throws -> [MemoPair] { try decode(pxos_pairs_json(handle), as: [MemoPair].self) }
    public func status() throws -> StoreStatus { try decode(pxos_status_json(handle), as: StoreStatus.self) }
    /// Every backup of the whole device kept, newest first.
    public func backups() throws -> [Backup] { try decode(pxos_backups_json(handle), as: [Backup].self) }
    /// Chooses a backup to restore onto the paired device: its next sync asks there, and the
    /// sync after a yes restores it.
    public func requestRestore(_ b: Backup) throws { try check(pxos_restore_request(handle, b.store, b.folder)) }
    /// Takes the choice back.
    public func cancelRestore() throws { try check(pxos_restore_cancel(handle)) }

    @discardableResult
    public func addMemo(_ text: String) throws -> String {
        var id = [CChar](repeating: 0, count: 9)
        try check(pxos_memo_add(handle, text, &id))
        return String(decoding: id.prefix(8).map { UInt8(bitPattern: $0) }, as: UTF8.self)
    }
    public func editMemo(_ id: String, text: String) throws { try check(pxos_memo_edit(handle, id, text)) }
    public func deleteMemo(_ id: String) throws { try check(pxos_memo_delete(handle, id)) }
    /// Files a memo under a category, or Unfiled for "".
    public func fileMemo(_ id: String, category: String) throws { try check(pxos_memo_file(handle, id, category)) }

    public func addCategory(_ name: String) throws { try check(pxos_category_add(handle, name)) }
    public func renameCategory(_ old: String, to new: String) throws { try check(pxos_category_rename(handle, old, new)) }
    public func mergeCategory(_ from: String, into: String) throws { try check(pxos_category_merge(handle, from, into)) }
    public func deleteCategory(_ name: String) throws { try check(pxos_category_delete(handle, name)) }

    /// Keeps memo `id` of its pair, deleting the other.
    public func keepVersion(_ id: String) throws { try check(pxos_pair_keep(handle, id)) }
    /// Keeps both memos of the pair `id` is in.
    public func keepBoth(_ id: String) throws { try check(pxos_pair_keep_both(handle, id)) }

    /// Forgets the paired device: it syncs with this Mac again only after pairing again.
    public func forgetDevice() throws { try check(pxos_forget_device(handle)) }

    /// What this Mac's own calendars hold for the device (docs/sync.md, "Outside calendars").
    public func outside() throws -> OutsideSummary { try decode(pxos_outside_json(handle), as: OutsideSummary.self) }

    /// Keeps `calendars` as what the device shows of this Mac's calendars, read-only: its next
    /// sync sends what changed. None clears them, on the device too. The generation moves only
    /// when something changed. `.busy` while a session holds the folder.
    public func saveOutside(_ calendars: [OutsideCalendarRead]) throws {
        guard let o = pxos_outside_new() else { throw StoreError.failed(Store.lastError) }
        for c in calendars {
            if pxos_outside_add_calendar(o, c.key, c.name) != Int32(PXOS_OK) { continue }
            for e in c.events {
                // An occurrence the device cannot hold (outside 2000 to 2099) is left out.
                _ = pxos_outside_add_event(o, e.key, e.start, e.end, e.title, e.location)
            }
        }
        try check(pxos_outside_save(handle, o))
    }

    /// Moves on every save, by either program.
    public var generation: UInt64 { pxos_generation(handle) }
}
