import Foundation
import Testing

@testable import PxOSCore

/// This Mac's calendars for the device, read from a fake source: placeholder calendars and
/// events only.
@MainActor
@Suite struct OutsideCalendarsTests {
    /// Paris, so the tests read the same in any zone this Mac is in.
    static var paris: Calendar {
        var c = Calendar(identifier: .gregorian)
        c.timeZone = TimeZone(identifier: "Europe/Paris")!
        return c
    }

    static func at(_ y: Int, _ m: Int, _ d: Int, _ h: Int = 0, _ min: Int = 0) -> Date {
        paris.date(from: DateComponents(year: y, month: m, day: d, hour: h, minute: min))!
    }

    static let now = at(2026, 12, 5, 9, 41)

    static func source(access: CalendarAccess = .granted) -> FakeCalendarSource {
        FakeCalendarSource(
            access: access,
            choices: [
                CalendarChoice(id: "cal-home", title: "Home", account: "iCloud"),
                CalendarChoice(id: "cal-work", title: "Work", account: "Google"),
                CalendarChoice(id: "cal-team", title: "Team", account: "Google"),
            ],
            events: [
                CalendarOccurrence(calendarID: "cal-work", key: "standup", start: at(2026, 12, 8, 9, 30),
                                   end: at(2026, 12, 8, 9, 45), allDay: false, title: "Standup", location: "Room 4"),
                // All day, three days: EventKit's end is the moment after the last day.
                CalendarOccurrence(calendarID: "cal-work", key: "offsite", start: at(2026, 12, 10),
                                   end: at(2026, 12, 13), allDay: true, title: "Offsite", location: ""),
                CalendarOccurrence(calendarID: "cal-home", key: "train", start: at(2026, 12, 31, 22),
                                   end: at(2027, 1, 1, 6, 45), allDay: false, title: "Night train", location: ""),
                // Far ahead: outside the window.
                CalendarOccurrence(calendarID: "cal-home", key: "later", start: at(2027, 9, 1, 10),
                                   end: at(2027, 9, 1, 11), allDay: false, title: "Later", location: ""),
            ])
    }

    func model(_ source: FakeCalendarSource, _ store: Store?, _ defaults: UserDefaults) -> OutsideCalendarsModel {
        OutsideCalendarsModel(source: source, store: store, defaults: defaults, calendar: Self.paris, now: { Self.now })
    }

    func freshDefaults(_ name: String = #function) -> UserDefaults {
        let d = UserDefaults(suiteName: "pxos-tests-\(name)-\(UUID().uuidString)")!
        return d
    }

    @Test func theDevicesFormInThisMacsWallClock() {
        let cal = Self.paris
        let timed = OutsideWindow.deviceForm(Self.source().events[0], calendar: cal)
        #expect(timed.start == "2026-12-08 09:30" && timed.end == "2026-12-08 09:45")
        #expect(timed.key == "standup@2026-12-08 09:30" && timed.location == "Room 4")
        let allDay = OutsideWindow.deviceForm(Self.source().events[1], calendar: cal)
        #expect(allDay.start == "2026-12-10" && allDay.end == "2026-12-12")
        let night = OutsideWindow.deviceForm(Self.source().events[2], calendar: cal)
        #expect(night.start == "2026-12-31 22:00" && night.end == "2027-01-01 06:45")
        // The same moment in New York's wall clock.
        var ny = Calendar(identifier: .gregorian)
        ny.timeZone = TimeZone(identifier: "America/New_York")!
        #expect(OutsideWindow.deviceForm(Self.source().events[0], calendar: ny).start == "2026-12-08 03:30")
        let (from, to) = OutsideWindow.range(around: Self.now, calendar: cal)
        #expect(from == Self.at(2026, 11, 5) && to == Self.at(2027, 6, 4))
    }

    @Test func nothingIsAskedOrReadUntilThePersonAsks() async throws {
        let store = try temporaryStore()
        let source = Self.source(access: .notDetermined)
        let m = model(source, store, freshDefaults())
        m.refresh()
        #expect(source.asked == 0 && m.choices.isEmpty && m.line == "None chosen")
        #expect(try store.outside().calendars.isEmpty)
        await m.requestAccess()
        #expect(source.asked == 1 && m.access == .granted && m.choices.count == 3)
        // By account, then title.
        #expect(m.accounts.map(\.account) == ["Google", "iCloud"])
        #expect(m.accounts[0].calendars.map(\.title) == ["Team", "Work"])
    }

    @Test func turnedDownStaysSo() async throws {
        let source = Self.source(access: .notDetermined)
        source.answer = .denied
        let m = model(source, try temporaryStore(), freshDefaults())
        await m.requestAccess()
        #expect(m.access == .denied && m.choices.isEmpty)
    }

    @Test func chosenCalendarsAreKeptForTheDevice() throws {
        let store = try temporaryStore()
        let defaults = freshDefaults()
        let m = model(Self.source(), store, defaults)
        m.setChosen("cal-work", true)
        var s = try store.outside()
        #expect(s.calendars.map(\.name) == ["Work"] && s.events == 2)
        #expect(m.line == "1 of 3 calendars, 2 events")
        m.setChosen("cal-home", true)
        s = try store.outside()
        // The window leaves September out.
        #expect(s.calendars.map(\.name).sorted() == ["Home", "Work"] && s.events == 3)
        // Remembered: a new model reads the same choice.
        let again = model(Self.source(), store, defaults)
        #expect(again.isChosen("cal-home") && again.isChosen("cal-work") && !again.isChosen("cal-team"))
        // The same read again changes nothing, so the generation stays.
        let g = store.generation
        again.refresh()
        #expect(store.generation == g)
        // Unchosen: gone, and none chosen clears them.
        m.setChosen("cal-work", false)
        m.setChosen("cal-home", false)
        #expect(try store.outside().calendars.isEmpty)
    }

    @Test func aCalendarRemovedFromTheMacIsNoLongerChosen() throws {
        let store = try temporaryStore()
        let defaults = freshDefaults()
        let source = Self.source()
        let m = model(source, store, defaults)
        m.setChosen("cal-team", true)
        source.choices.removeAll { $0.id == "cal-team" }
        m.refresh()
        #expect(!m.isChosen("cal-team") && defaults.stringArray(forKey: "outsideCalendars") == [])
    }

    @Test func theListenersOutsideEventReads() {
        #expect(ListenerEvent(json: #"{"event":"outside","applied":true,"events":4,"reason":""}"#)
                == .outside(applied: true, events: 4, reason: ""))
    }
}
