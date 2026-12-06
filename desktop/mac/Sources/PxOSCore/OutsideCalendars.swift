import Foundation

// This Mac's own calendars, shown read-only in Datebook on the device (docs/sync.md, "Outside
// calendars"; docs/mac-programs.md, "Calendars on the device"). PxOS Sync holds the access: it
// reads the calendars the person chose (EventKit, EventKitSource.swift), turns each occurrence
// in the window into the device's wall-clock form, and keeps them through the library, whose
// next sync sends what changed. Nothing here logs a calendar's name, an event's title or a
// place.

/// What the library keeps for the device: its state, and each calendar's event count.
public struct OutsideSummary: Codable, Equatable, Sendable {
    public struct Calendar: Codable, Equatable, Sendable {
        public let id: String
        public let name: String
        public let events: Int
    }
    public let state: String
    public let events: Int
    /// Events left out to stay under the device's limits (4,000, or 1 MB), the farthest first.
    public let trimmed: Int
    public let calendars: [Calendar]

    public static let none = OutsideSummary(state: String(repeating: "0", count: 16), events: 0, trimmed: 0, calendars: [])
}

/// A calendar as read, in the device's form: what Store.saveOutside keeps.
public struct OutsideCalendarRead: Equatable, Sendable {
    public let key: String
    public let name: String
    public var events: [OutsideEventRead]

    public init(key: String, name: String, events: [OutsideEventRead]) {
        self.key = key
        self.name = name
        self.events = events
    }
}

/// One occurrence: `start` and `end` as Datebook writes them, "2026-12-08 09:30" in this
/// Mac's wall clock, or a day alone for one all day (the end its last day).
public struct OutsideEventRead: Equatable, Sendable {
    public let key: String
    public let start: String
    public let end: String
    public let title: String
    public let location: String

    public init(key: String, start: String, end: String, title: String, location: String) {
        self.key = key
        self.start = start
        self.end = end
        self.title = title
        self.location = location
    }
}

/// Whether this program may read the calendars.
public enum CalendarAccess: Equatable, Sendable {
    /// Never asked: asking shows macOS's prompt.
    case notDetermined
    case granted
    /// Turned down, or limited to adding events: only System Settings changes it.
    case denied
    /// Not this person's to give (a managed Mac).
    case restricted
}

/// A calendar the Mac has, for the picker.
public struct CalendarChoice: Equatable, Identifiable, Sendable {
    public let id: String
    public let title: String
    /// The account it comes through ("iCloud", "Google", "On My Mac").
    public let account: String
    /// Its color, as red, green and blue from 0 to 1.
    public let color: [Double]

    public init(id: String, title: String, account: String, color: [Double] = [0.5, 0.5, 0.5]) {
        self.id = id
        self.title = title
        self.account = account
        self.color = color
    }
}

/// One occurrence as the source gives it, before it is put in the device's form.
public struct CalendarOccurrence: Equatable, Sendable {
    public let calendarID: String
    /// Stays the same from one read to the next for this occurrence.
    public let key: String
    public let start: Date
    public let end: Date
    public let allDay: Bool
    public let title: String
    public let location: String

    public init(calendarID: String, key: String, start: Date, end: Date, allDay: Bool, title: String, location: String) {
        self.calendarID = calendarID
        self.key = key
        self.start = start
        self.end = end
        self.allDay = allDay
        self.title = title
        self.location = location
    }
}

/// Where calendars come from: EventKit in the program, a fake in the tests and renders.
@MainActor
public protocol CalendarSource: AnyObject {
    var access: CalendarAccess { get }
    /// Shows macOS's prompt when access was never asked for; true when granted.
    func requestAccess() async -> Bool
    func calendars() -> [CalendarChoice]
    /// Every occurrence in the chosen calendars touching `from` to `to`, repeats expanded.
    func occurrences(in calendarIDs: [String], from: Date, to: Date) -> [CalendarOccurrence]
}

/// The window the device is sent: 30 days back, 180 ahead (outside.rs's WINDOW_DAYS_*).
public enum OutsideWindow {
    public static let daysBack = 30
    public static let daysAhead = 180

    public static func range(around now: Date, calendar: Calendar) -> (Date, Date) {
        let today = calendar.startOfDay(for: now)
        let from = calendar.date(byAdding: .day, value: -daysBack, to: today) ?? today
        let to = calendar.date(byAdding: .day, value: daysAhead + 1, to: today) ?? today
        return (from, to)
    }

    /// An occurrence in the device's form, in `calendar`'s time zone (this Mac's): a timed
    /// one's start and end to the minute; an all-day one's first and last day (EventKit's end
    /// is the moment after it, so the last day is the one a second before).
    public static func deviceForm(_ o: CalendarOccurrence, calendar: Calendar) -> OutsideEventRead {
        func day(_ d: Date) -> String {
            let c = calendar.dateComponents([.year, .month, .day], from: d)
            return String(format: "%04d-%02d-%02d", c.year ?? 2000, c.month ?? 1, c.day ?? 1)
        }
        func time(_ d: Date) -> String {
            let c = calendar.dateComponents([.hour, .minute], from: d)
            return day(d) + String(format: " %02d:%02d", c.hour ?? 0, c.minute ?? 0)
        }
        let start: String, end: String
        if o.allDay {
            start = day(o.start)
            end = max(start, day(max(o.start, o.end.addingTimeInterval(-1))))
        } else {
            start = time(o.start)
            end = max(start, time(o.end))
        }
        return OutsideEventRead(key: "\(o.key)@\(start)", start: start, end: end, title: o.title, location: o.location)
    }
}

/// The calendars the person chose, read and kept for the device. Off until a calendar is
/// chosen; access is asked for only when the person asks (Allow Access to Calendars…), never
/// at launch.
@MainActor
@Observable
public final class OutsideCalendarsModel {
    public private(set) var access: CalendarAccess
    public private(set) var choices: [CalendarChoice] = []
    public private(set) var chosen: Set<String>
    /// What the library keeps for the device now.
    public private(set) var summary: OutsideSummary = .none
    /// Why the last read could not be kept, if it could not.
    public private(set) var problem: String?

    private let source: CalendarSource
    private let store: Store?
    private let defaults: UserDefaults
    private let calendar: Calendar
    private let now: () -> Date
    static let chosenKey = "outsideCalendars"

    public init(source: CalendarSource, store: Store?, defaults: UserDefaults = .standard,
                calendar: Calendar = .current, now: @escaping () -> Date = Date.init) {
        self.source = source
        self.store = store
        self.defaults = defaults
        self.calendar = calendar
        self.now = now
        access = source.access
        chosen = Set(defaults.stringArray(forKey: Self.chosenKey) ?? [])
        if access == .granted { choices = Self.sorted(source.calendars()) }
        summary = (try? store?.outside()) ?? .none
    }

    /// The accounts in order, each with its calendars A to Z.
    public var accounts: [(account: String, calendars: [CalendarChoice])] {
        var order: [String] = []
        var by: [String: [CalendarChoice]] = [:]
        for c in choices {
            if by[c.account] == nil { order.append(c.account) }
            by[c.account, default: []].append(c)
        }
        return order.map { ($0, by[$0] ?? []) }
    }

    /// For the panel: "2 of 5 calendars, 412 events", or that none is chosen.
    public var line: String {
        let n = choices.isEmpty ? chosen.count : choices.filter { chosen.contains($0.id) }.count
        if n == 0 { return "None chosen" }
        let cals = choices.isEmpty ? "\(n) \(n == 1 ? "calendar" : "calendars")" : "\(n) of \(choices.count) calendars"
        return "\(cals), \(summary.events) \(summary.events == 1 ? "event" : "events")"
    }

    public func requestAccess() async {
        _ = await source.requestAccess()
        access = source.access
        if access == .granted {
            choices = Self.sorted(source.calendars())
            refresh()
        }
    }

    public func isChosen(_ id: String) -> Bool { chosen.contains(id) }

    public func setChosen(_ id: String, _ on: Bool) {
        if on { chosen.insert(id) } else { chosen.remove(id) }
        defaults.set(chosen.sorted(), forKey: Self.chosenKey)
        refresh()
    }

    /// Reads the chosen calendars again and keeps them for the device: at launch, when the
    /// calendars change (EKEventStoreChanged), at midnight and every few minutes. Without
    /// access nothing is read, and what was kept stays (the device keeps showing it).
    public func refresh() {
        access = source.access
        guard access == .granted, let store else { return }
        choices = Self.sorted(source.calendars())
        let known = Set(choices.map(\.id))
        let ids = choices.map(\.id).filter { chosen.contains($0) }
        let (from, to) = OutsideWindow.range(around: now(), calendar: calendar)
        let found = source.occurrences(in: ids, from: from, to: to)
        var read: [OutsideCalendarRead] = ids.compactMap { id in
            choices.first { $0.id == id }.map { OutsideCalendarRead(key: $0.id, name: $0.title, events: []) }
        }
        for o in found {
            guard let i = read.firstIndex(where: { $0.key == o.calendarID }) else { continue }
            read[i].events.append(OutsideWindow.deviceForm(o, calendar: calendar))
        }
        // A calendar removed from the Mac is no longer chosen.
        if !chosen.isSubset(of: known) {
            chosen.formIntersection(known)
            defaults.set(chosen.sorted(), forKey: Self.chosenKey)
        }
        do {
            try store.saveOutside(read)
            problem = nil
        } catch {
            problem = "\(error)"
        }
        summary = (try? store.outside()) ?? summary
    }

    static func sorted(_ c: [CalendarChoice]) -> [CalendarChoice] {
        c.sorted { a, b in
            let x = a.account.localizedStandardCompare(b.account)
            if x != .orderedSame { return x == .orderedAscending }
            return a.title.localizedStandardCompare(b.title) == .orderedAscending
        }
    }
}

/// Calendars in memory, for the tests and the renders: placeholder data, never the Mac's.
@MainActor
public final class FakeCalendarSource: CalendarSource {
    public var access: CalendarAccess
    /// What requestAccess turns `access` into (the person's answer to the prompt).
    public var answer: CalendarAccess
    public var choices: [CalendarChoice]
    public var events: [CalendarOccurrence]
    public private(set) var asked = 0

    public init(access: CalendarAccess = .granted, answer: CalendarAccess = .granted, choices: [CalendarChoice] = [],
                events: [CalendarOccurrence] = []) {
        self.access = access
        self.answer = answer
        self.choices = choices
        self.events = events
    }

    public func requestAccess() async -> Bool {
        asked += 1
        if access == .notDetermined { access = answer }
        return access == .granted
    }

    public func calendars() -> [CalendarChoice] { access == .granted ? choices : [] }

    public func occurrences(in calendarIDs: [String], from: Date, to: Date) -> [CalendarOccurrence] {
        guard access == .granted else { return [] }
        return events.filter { calendarIDs.contains($0.calendarID) && $0.end >= from && $0.start < to }
    }
}
