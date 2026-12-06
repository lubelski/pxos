// A probe for reading outside calendars on the Mac, read-only, through EventKit and the
// Contacts framework. It prints only counts and kinds: never a calendar's name, an event's
// title, place, note or attendee, nor a contact.
//
// By default it asks macOS for nothing: it reads the authorization status, which never
// shows a privacy prompt, and lists and counts only if access was given already. With
// --request it asks (requestFullAccessToEvents and friends), which shows the prompt; that
// is for a person at the Mac, never a headless run.
//
//   swiftc -O main.swift -o outside-calendars-check && ./outside-calendars-check [--request]
import Contacts
import EventKit
import Foundation

let request = CommandLine.arguments.contains("--request")
let store = EKEventStore()

func name(_ s: EKAuthorizationStatus) -> String {
    switch s {
    case .notDetermined: return "not-determined"
    case .restricted: return "restricted"
    case .denied: return "denied"
    case .fullAccess: return "full-access"
    case .writeOnly: return "write-only"
    @unknown default: return "unknown(\(s.rawValue))"
    }
}

func name(_ s: CNAuthorizationStatus) -> String {
    switch s {
    case .notDetermined: return "not-determined"
    case .restricted: return "restricted"
    case .denied: return "denied"
    case .authorized: return "authorized"
    @unknown default: return "unknown(\(s.rawValue))"
    }
}

func name(_ t: EKSourceType) -> String {
    switch t {
    case .local: return "local"
    case .exchange: return "exchange"
    case .calDAV: return "caldav"  // iCloud and Google accounts added in Internet Accounts
    case .mobileMe: return "mobileme"
    case .subscribed: return "subscribed"
    case .birthdays: return "birthdays"
    @unknown default: return "other(\(t.rawValue))"
    }
}

func name(_ t: EKCalendarType) -> String {
    switch t {
    case .local: return "local"
    case .calDAV: return "caldav"
    case .exchange: return "exchange"
    case .subscription: return "subscription"
    case .birthday: return "birthday"
    @unknown default: return "other(\(t.rawValue))"
    }
}

func wait(_ body: (@escaping (Bool, Error?) -> Void) -> Void) -> Bool {
    let done = DispatchSemaphore(value: 0)
    var granted = false
    body { ok, _ in granted = ok; done.signal() }
    done.wait()
    return granted
}

var events = EKEventStore.authorizationStatus(for: .event)
var reminders = EKEventStore.authorizationStatus(for: .reminder)
var contacts = CNContactStore.authorizationStatus(for: .contacts)
print("status events=\(name(events)) reminders=\(name(reminders)) contacts=\(name(contacts))")

if request {
    if events == .notDetermined { _ = wait { store.requestFullAccessToEvents(completion: $0) } }
    if reminders == .notDetermined { _ = wait { store.requestFullAccessToReminders(completion: $0) } }
    if contacts == .notDetermined { _ = wait { CNContactStore().requestAccess(for: .contacts, completionHandler: $0) } }
    events = EKEventStore.authorizationStatus(for: .event)
    reminders = EKEventStore.authorizationStatus(for: .reminder)
    contacts = CNContactStore.authorizationStatus(for: .contacts)
    print("after-request events=\(name(events)) reminders=\(name(reminders)) contacts=\(name(contacts))")
}

if events == .fullAccess {
    let calendars = store.calendars(for: .event)
    var bySource: [String: Int] = [:]
    for c in calendars { bySource["\(name(c.source.sourceType))/\(name(c.type))", default: 0] += 1 }
    print("calendars count=\(calendars.count) " + bySource.sorted { $0.key < $1.key }.map { "\($0.key)=\($0.value)" }.joined(separator: " "))

    // The window the design proposes, and the next 30 days the brief asks for.
    let now = Date()
    for (label, back, ahead) in [("next30", 0.0, 30.0), ("window-30-180", 30.0, 180.0)] {
        let start = now.addingTimeInterval(-back * 86400), end = now.addingTimeInterval(ahead * 86400)
        // predicateForEvents caps a span at four years; this is well under.
        let found = store.events(matching: store.predicateForEvents(withStart: start, end: end, calendars: nil))
        let allDay = found.filter(\.isAllDay).count
        let repeating = found.filter(\.hasRecurrenceRules).count
        let floating = found.filter { $0.timeZone == nil && !$0.isAllDay }.count
        let titleBytes = found.reduce(0) { $0 + ($1.title?.utf8.count ?? 0) }
        let noteBytes = found.reduce(0) { $0 + ($1.notes?.utf8.count ?? 0) }
        let locationBytes = found.reduce(0) { $0 + ($1.location?.utf8.count ?? 0) }
        let multiDay = found.filter { Calendar.current.dateComponents([.day], from: $0.startDate, to: $0.endDate).day ?? 0 >= 1 }.count
        print("events \(label) count=\(found.count) all_day=\(allDay) repeating_occurrences=\(repeating) floating=\(floating) multi_day=\(multiDay) title_bytes=\(titleBytes) note_bytes=\(noteBytes) location_bytes=\(locationBytes)")
    }
} else {
    print("events not read: access is \(name(events))" + (events == .notDetermined && !request ? "; --request would show the privacy prompt" : ""))
}

if reminders == .fullAccess {
    print("reminder-lists count=\(store.calendars(for: .reminder).count)")
}

if contacts == .authorized {
    let fetch = CNContactFetchRequest(keysToFetch: [CNContactIdentifierKey as CNKeyDescriptor])
    var n = 0
    try? CNContactStore().enumerateContacts(with: fetch) { _, _ in n += 1 }
    print("contacts count=\(n)")
}
