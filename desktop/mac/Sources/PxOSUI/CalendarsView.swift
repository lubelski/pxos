import PxOSCore
import SwiftUI

/// Choose Calendars, PxOS Sync's window for which of this Mac's calendars Datebook on the
/// device shows, read-only. Made of the system's own controls (axiom 2). Before access, one
/// line and the button that makes macOS ask; turned down, where to turn it on; then the
/// calendars by account, each a checkbox, all off until chosen. Its size is the same in every
/// state, so the window does not jump when access is given (axiom 3).
public struct CalendarsView: View {
    @Bindable var model: OutsideCalendarsModel
    let openPrivacySettings: () -> Void

    public init(model: OutsideCalendarsModel, openPrivacySettings: @escaping () -> Void = {}) {
        self.model = model
        self.openPrivacySettings = openPrivacySettings
    }

    public var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("The calendars you choose show in Datebook on the device, read-only. They are changed here, on this Mac.")
                .fixedSize(horizontal: false, vertical: true)
            switch model.access {
            case .notDetermined:
                ask
            case .denied, .restricted:
                denied
            case .granted:
                list
            }
        }
        .padding(16)
        .frame(width: 380, height: 420, alignment: .topLeading)
    }

    private var ask: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("PxOS Sync needs access to your calendars to read them. macOS asks you first.")
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
            Button("Allow Access to Calendars…") { Task { await model.requestAccess() } }
                .keyboardShortcut(.defaultAction)
            Spacer()
        }
    }

    private var denied: some View {
        VStack(alignment: .leading, spacing: 12) {
            Label(model.access == .restricted
                  ? "This Mac does not let PxOS Sync read calendars."
                  : "PxOS Sync may not read your calendars. Turn it on in System Settings, Privacy & Security, Calendars, then open this window again.",
                  systemImage: "calendar.badge.exclamationmark")
                .fixedSize(horizontal: false, vertical: true)
            if model.access == .denied {
                Button("Open Privacy & Security", action: openPrivacySettings)
            }
            Spacer()
        }
    }

    private var list: some View {
        VStack(alignment: .leading, spacing: 8) {
            if model.choices.isEmpty {
                Text("This Mac has no calendars. Add an account in System Settings, Internet Accounts.")
                    .foregroundStyle(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
                Spacer()
            } else {
                List {
                    ForEach(model.accounts, id: \.account) { group in
                        Section(group.account) {
                            ForEach(group.calendars) { c in
                                Toggle(isOn: Binding(get: { model.isChosen(c.id) }, set: { model.setChosen(c.id, $0) })) {
                                    HStack(spacing: 6) {
                                        Circle()
                                            .fill(Color(red: c.color[0], green: c.color[1], blue: c.color[2]))
                                            .frame(width: 10, height: 10)
                                        Text(c.title)
                                    }
                                }
                                .toggleStyle(.checkbox)
                            }
                        }
                    }
                }
                .listStyle(.inset)
            }
            // Room kept for both lines in every state.
            Text(footer).font(.callout).foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
                .frame(minHeight: 34, alignment: .topLeading)
        }
    }

    private var footer: String {
        let s = model.summary
        if model.chosen.isEmpty { return "None chosen. The device shows none." }
        var t = "\(s.events) \(s.events == 1 ? "event" : "events"), from \(OutsideWindow.daysBack) days ago to \(OutsideWindow.daysAhead) days ahead, go to the device at its next sync."
        if s.trimmed > 0 { t += " \(s.trimmed) farther ahead are left out: the device holds 4,000 at most." }
        if let p = model.problem { t += " Not kept: \(p)" }
        return t
    }
}
