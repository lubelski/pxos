import AppKit
import EventKit

/// This Mac's calendars through EventKit: every account it has (iCloud, Google and Exchange
/// added in Internet Accounts, subscribed calendars, On My Mac). Read only: nothing here saves
/// or removes an event. macOS has no read-only grant, so it asks for full access
/// (NSCalendarsFullAccessUsageDescription, and the calendars entitlement under the hardened
/// runtime); the prompt shows only when the person asks for it (requestAccess).
@MainActor
public final class EventKitSource: CalendarSource {
    private let store = EKEventStore()

    public init() {}

    public var access: CalendarAccess {
        switch EKEventStore.authorizationStatus(for: .event) {
        case .fullAccess: .granted
        case .notDetermined: .notDetermined
        case .restricted: .restricted
        case .denied, .writeOnly: .denied
        @unknown default: .denied
        }
    }

    public func requestAccess() async -> Bool {
        guard access == .notDetermined else { return access == .granted }
        let granted = (try? await store.requestFullAccessToEvents()) ?? false
        // Calendars and sources come in once access is granted.
        store.refreshSourcesIfNecessary()
        return granted
    }

    public func calendars() -> [CalendarChoice] {
        guard access == .granted else { return [] }
        return store.calendars(for: .event).map { c in
            let rgb = c.color?.usingColorSpace(.sRGB)
            return CalendarChoice(
                id: c.calendarIdentifier, title: c.title, account: c.source?.title ?? "Other",
                color: rgb.map { [Double($0.redComponent), Double($0.greenComponent), Double($0.blueComponent)] } ?? [0.5, 0.5, 0.5])
        }
    }

    public func occurrences(in calendarIDs: [String], from: Date, to: Date) -> [CalendarOccurrence] {
        guard access == .granted, !calendarIDs.isEmpty else { return [] }
        let wanted = Set(calendarIDs)
        let cals = store.calendars(for: .event).filter { wanted.contains($0.calendarIdentifier) }
        guard !cals.isEmpty else { return [] }
        // A span of four years at most per predicate; this window is 211 days. Repeating
        // events come back as their occurrences.
        let predicate = store.predicateForEvents(withStart: from, end: to, calendars: cals)
        return store.events(matching: predicate).map { e in
            CalendarOccurrence(
                calendarID: e.calendar.calendarIdentifier,
                key: e.eventIdentifier ?? e.calendarItemIdentifier,
                start: e.startDate, end: e.endDate, allDay: e.isAllDay,
                title: e.title ?? "", location: e.location ?? "")
        }
    }

    /// Calls `changed` when the calendars change (an edit on this Mac, or one an account
    /// brought in).
    public func observe(_ changed: @escaping @MainActor () -> Void) -> NSObjectProtocol {
        NotificationCenter.default.addObserver(forName: .EKEventStoreChanged, object: store, queue: .main) { _ in
            MainActor.assumeIsolated { changed() }
        }
    }
}
