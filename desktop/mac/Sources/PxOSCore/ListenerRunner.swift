import Foundation
import PxOSDesktopC

/// One event from the listener, as the library reports it.
public enum ListenerEvent: Equatable, Sendable {
    case listening(port: Int)
    case connected
    case hello(store: String, sync: Int, firmware: String)
    case received(changes: Int, categories: Int)
    case writesSent(writes: Int)
    case results(applied: Int, refused: Int)
    case saved
    case acknowledged
    /// A device turned away at its hello, before anything changed: "not_paired", or "busy"
    /// (pairing paused for a few seconds after one that did not finish).
    case refused(store: String, reason: String)
    /// A device asks to pair: a person should type the code it shows (`pairCode`), or cancel.
    /// `replaces`: this Mac is paired with a device already, which a new pairing replaces.
    case pairRequested(store: String, firmware: String, replaces: Bool)
    /// A pairing ended: "paired", or "code", "cancelled", "timeout", "device_closed", "stopped",
    /// "error".
    case pairEnded(paired: Bool, reason: String)
    /// Step 6: the device's backup of itself kept (`saved`), or the newest kept holds it
    /// already.
    case backup(saved: Bool, bytes: Int)
    /// Step 7: the device restored the backup chosen, or would not (`reason`).
    case restore(applied: Bool, reason: String)
    /// Step 8: the device took this Mac's calendars (`applied`, `events` sent whole), or would
    /// not (`reason`).
    case outside(applied: Bool, events: Int, reason: String)
    case done(received: Int, writes: Int, applied: Int, conflicts: Int, cut: Bool)
    case failed(reason: String)

    /// Decodes the library's JSON event.
    public init?(json: String) {
        guard let data = json.data(using: .utf8),
              let o = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              let kind = o["event"] as? String
        else { return nil }
        func int(_ k: String) -> Int { o[k] as? Int ?? 0 }
        func str(_ k: String) -> String { o[k] as? String ?? "" }
        switch kind {
        case "listening": self = .listening(port: int("port"))
        case "connected": self = .connected
        case "hello": self = .hello(store: str("store"), sync: int("sync"), firmware: str("firmware"))
        case "received": self = .received(changes: int("changes"), categories: int("categories"))
        case "writes_sent": self = .writesSent(writes: int("writes"))
        case "results": self = .results(applied: int("applied"), refused: int("refused"))
        case "saved": self = .saved
        case "acknowledged": self = .acknowledged
        case "backup": self = .backup(saved: o["saved"] as? Bool ?? false, bytes: int("bytes"))
        case "restore": self = .restore(applied: o["applied"] as? Bool ?? false, reason: str("reason"))
        case "outside": self = .outside(applied: o["applied"] as? Bool ?? false, events: int("events"), reason: str("reason"))
        case "refused": self = .refused(store: str("store"), reason: str("reason"))
        case "pair_requested": self = .pairRequested(store: str("store"), firmware: str("firmware"),
                                                     replaces: o["replaces"] as? Bool ?? false)
        case "pair_ended": self = .pairEnded(paired: o["paired"] as? Bool ?? false, reason: str("reason"))
        case "done": self = .done(received: int("received"), writes: int("writes"), applied: int("applied"),
                                  conflicts: int("conflicts"), cut: o["cut"] as? Bool ?? false)
        case "failed": self = .failed(reason: str("reason"))
        default: return nil
        }
    }
}

/// The library's listener on a thread of its own: it waits for the device, runs each
/// session through the shared folder's lock, and sends each event to `onEvent` on the main
/// actor. What PxOS Sync runs, and what the end-to-end check drives.
public final class ListenerRunner: @unchecked Sendable {
    private let handle: OpaquePointer
    private let thread: Thread
    private let finished = Finished()
    public let port: Int

    /// Starts listening on `port` (0: any free one), on this Mac only unless `allInterfaces`.
    /// `maxSessions` 0 runs until `stop()`; a pairing and the session after it on one
    /// connection count as one. Only the paired device syncs.
    public init(folder: URL, port: UInt16, allInterfaces: Bool, maxSessions: UInt32 = 0,
                onEvent: @escaping @MainActor @Sendable (ListenerEvent) -> Void) throws {
        guard let h = pxos_listener_open(folder.path, port, allInterfaces ? 1 : 0) else {
            throw StoreError.failed(String(cString: pxos_last_error()))
        }
        handle = h
        self.port = Int(pxos_listener_port(h))
        let box = EventBox(onEvent)
        let done = finished
        let sendable = UnsafeHandle(h)
        thread = Thread {
            let context = Unmanaged.passRetained(box).toOpaque()
            pxos_listener_run(sendable.pointer, maxSessions, { context, json in
                guard let context, let json else { return }
                let box = Unmanaged<EventBox>.fromOpaque(context).takeUnretainedValue()
                if let event = ListenerEvent(json: String(cString: json)) { box.send(event) }
            }, context)
            Unmanaged<EventBox>.fromOpaque(context).release()
            done.mark()
        }
        thread.name = "PxOS listener"
        thread.start()
    }

    /// Ends listening after the session in hand.
    public func stop() { pxos_listener_stop(handle) }

    /// The code a person typed for the device asking to pair (spaces ignored). False when no
    /// device is waiting, or it is not six digits.
    public func pairCode(_ code: String) -> Bool { pxos_listener_pair_code(handle, code) == Int32(PXOS_OK) }

    /// The person cancelled the pairing request.
    public func cancelPairing() { pxos_listener_pair_cancel(handle) }

    /// Waits for the listener's thread to end, at most `timeout` seconds.
    @discardableResult
    public func wait(timeout: TimeInterval) -> Bool {
        finished.wait(timeout: timeout)
    }

    deinit {
        pxos_listener_stop(handle)
        finished.wait(timeout: .infinity)
        pxos_listener_free(handle)
    }
}

private struct UnsafeHandle: @unchecked Sendable {
    let pointer: OpaquePointer
    init(_ p: OpaquePointer) { pointer = p }
}

private final class EventBox: @unchecked Sendable {
    let onEvent: @MainActor @Sendable (ListenerEvent) -> Void
    init(_ f: @escaping @MainActor @Sendable (ListenerEvent) -> Void) { onEvent = f }
    func send(_ e: ListenerEvent) {
        let f = onEvent
        Task { @MainActor in f(e) }
    }
}

/// Whether the listener's thread has ended; waiting for it as often as wanted.
private final class Finished: @unchecked Sendable {
    private let condition = NSCondition()
    private var done = false

    func mark() {
        condition.lock()
        done = true
        condition.broadcast()
        condition.unlock()
    }

    func wait(timeout: TimeInterval) -> Bool {
        condition.lock()
        defer { condition.unlock() }
        let deadline = timeout.isInfinite ? Date.distantFuture : Date(timeIntervalSinceNow: timeout)
        while !done {
            if !condition.wait(until: deadline) { return done }
        }
        return true
    }
}
