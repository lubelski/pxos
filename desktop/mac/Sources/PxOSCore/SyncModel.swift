import Foundation
import Observation

/// PxOS Sync without the menu bar: whether it listens, what a session in progress has done,
/// and what the device last said. The listener accepts only the device it first met
/// (until Forget This Device), on all of this Mac's networks, since the device comes over
/// Wi-Fi.
@MainActor
@Observable
public final class SyncModel {
    public enum State: Equatable, Sendable {
        /// The switch is off: nothing listens.
        case off
        case listening
        /// A session in progress: what the device sent, and what went to it, once known.
        case syncing(fromDevice: Int?, toDevice: Int?)
        /// Listening could not start (the port in use, say).
        case cannotListen(String)
    }

    /// The port the device syncs to: `sync <address>:7820`.
    public static let defaultPort: UInt16 = 7820

    public private(set) var state: State = .off
    /// What the device that matters last said, and how this Mac stands with it.
    public private(set) var device: DeviceStatus?
    /// A device other than the one accepted tried to sync since PxOS Sync started.
    public private(set) var refusedAnother = false
    /// Why the last session did not finish, in the library's words; nil after one that did.
    public private(set) var lastProblem: String?
    /// The port listened on (the one asked for, or the one given for 0).
    public private(set) var port: UInt16
    /// This Mac's addresses, for the device's sync command.
    public var addresses: [String]

    public let folder: URL
    private var runner: ListenerRunner?

    public init(folder: URL, port: UInt16 = SyncModel.defaultPort, addresses: [String] = LocalAddresses.current()) {
        self.folder = folder
        self.port = port
        self.addresses = addresses
        refreshStatus()
    }

    public var isListening: Bool {
        switch state {
        case .listening, .syncing: true
        case .off, .cannotListen: false
        }
    }

    public var isSyncing: Bool {
        if case .syncing = state { return true }
        return false
    }

    /// Turns listening on or off. Off ends after the session in hand.
    public func setListening(_ on: Bool, allInterfaces: Bool = true) {
        if on {
            guard runner == nil else { return }
            do {
                let r = try ListenerRunner(folder: folder, port: port, allInterfaces: allInterfaces, oneDevice: true) {
                    [weak self] event in self?.handle(event)
                }
                runner = r
                port = UInt16(r.port)
                state = .listening
            } catch {
                state = .cannotListen("\(error)")
            }
        } else {
            runner?.stop()
            runner = nil
            state = .off
        }
    }

    /// One listener event: the state line and counts follow the session's progress.
    public func handle(_ event: ListenerEvent) {
        switch event {
        case .listening:
            if !isSyncing { state = .listening }
        case .connected, .hello:
            if !isSyncing { state = .syncing(fromDevice: nil, toDevice: nil) }
        case .received(let changes, _):
            if case .syncing(_, let to) = state { state = .syncing(fromDevice: changes, toDevice: to) }
        case .writesSent(let writes):
            if case .syncing(let from, _) = state { state = .syncing(fromDevice: from, toDevice: writes) }
        case .results, .saved, .acknowledged:
            break
        case .refused:
            refusedAnother = true
        case .done:
            lastProblem = nil
            finishSession()
        case .failed(let reason):
            lastProblem = reason
            finishSession()
        }
    }

    private func finishSession() {
        state = runner == nil ? .off : .listening
        refreshStatus()
    }

    public func refreshStatus() {
        device = (try? Store(folder: folder).status())?.device
    }

    /// Forgets the accepted device: the next device that syncs is accepted.
    public func forgetDevice() throws {
        try Store(folder: folder).forgetDevice()
        refusedAnother = false
        refreshStatus()
    }

    // MARK: - Words for the panel

    /// "Listening for the device", "Syncing…", "Not listening".
    public var stateLine: String {
        switch state {
        case .off: "Not listening"
        case .listening: "Listening for the device"
        case .syncing: "Syncing…"
        case .cannotListen: "Cannot listen"
        }
    }

    /// "3 from the device, 1 to the device", as the session's events arrive; nil otherwise.
    public var progressLine: String? {
        switch state {
        case .syncing(let from, let to):
            [from.map { "\($0) from the device" }, to.map { "\($0) to the device" }]
                .compactMap { $0 }.joined(separator: ", ")
        case .cannotListen(let why): why
        default: nil
        }
    }

    /// What the device runs to sync with this Mac.
    public var deviceCommand: String {
        "sync \(addresses.first ?? "<this Mac's address>"):\(port)"
    }

    /// "Today, 14:02", "3 days ago", or "Never".
    public func lastSyncText(now: Date = Date()) -> String {
        guard let t = device?.lastSync else { return "Never" }
        let f = RelativeDateTimeFormatter()
        f.unitsStyle = .full
        return f.localizedString(for: Date(timeIntervalSince1970: TimeInterval(t)), relativeTo: now)
    }

    /// "Nothing waits for it", "1 change waits for it", "3 changes wait for it".
    public var waitingText: String {
        switch device?.pending ?? 0 {
        case 0: "Nothing waits for it"
        case 1: "1 change waits for it"
        case let n: "\(n) changes wait for it"
        }
    }

    /// When the device speaks another sync version: which side is older, and that nothing
    /// was synced or changed.
    public var versionMismatch: String? {
        VersionsReport.mismatch(mac: Store.syncVersion, device: device?.sync)
    }
}
