import PxOSCore
import SwiftUI

/// What clicking PxOS Sync's menu bar icon shows: its name and state, the device, and the
/// controls. One panel, made of the system's own controls (axiom 2); its lines keep their
/// room in every state, so nothing jumps when a session starts or ends (axiom 3).
public struct SyncPanel: View {
    @Bindable var model: SyncModel
    @Binding var animate: Bool
    @Binding var startAtLogin: Bool
    let loginNote: String?
    let now: Date
    let openDesktop: () -> Void
    let openVersions: () -> Void
    let quit: () -> Void
    let calendars: OutsideCalendarsModel?
    let openCalendars: () -> Void
    @State private var confirmingForget = false

    public init(model: SyncModel, animate: Binding<Bool>, startAtLogin: Binding<Bool>, loginNote: String? = nil,
                now: Date = Date(), openDesktop: @escaping () -> Void, openVersions: @escaping () -> Void,
                quit: @escaping () -> Void, calendars: OutsideCalendarsModel? = nil,
                openCalendars: @escaping () -> Void = {}) {
        self.model = model
        _animate = animate
        _startAtLogin = startAtLogin
        self.loginNote = loginNote
        self.now = now
        self.openDesktop = openDesktop
        self.openVersions = openVersions
        self.quit = quit
        self.calendars = calendars
        self.openCalendars = openCalendars
    }

    public var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .firstTextBaseline) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("PxOS Sync").font(.headline)
                    Text(model.stateLine).foregroundStyle(.secondary)
                    // Room kept for the counts in every state.
                    Text(model.progressLine ?? " ").font(.callout).foregroundStyle(.secondary)
                }
                Spacer()
                Toggle("Listen", isOn: Binding(get: { model.isListening }, set: { model.setListening($0) }))
                    .toggleStyle(.switch)
                    .labelsHidden()
                    .help("Listen for the device")
            }
            Divider()
            device
            Divider()
            VStack(alignment: .leading, spacing: 6) {
                Text("Calendars on the device").font(.subheadline.weight(.semibold))
                Text(calendars?.line ?? "None chosen").foregroundStyle(.secondary)
                Button("Choose Calendars…", action: openCalendars)
            }
            Divider()
            VStack(alignment: .leading, spacing: 8) {
                Button("Open PxOS Desktop", action: openDesktop)
                Toggle("Animate the icon during a sync", isOn: $animate)
                Toggle("Start at login", isOn: $startAtLogin)
                if let loginNote {
                    Text(loginNote).font(.callout).foregroundStyle(.secondary)
                }
            }
            Divider()
            HStack {
                Button("Versions…", action: openVersions)
                Spacer()
                Button("Quit PxOS Sync", action: quit)
            }
        }
        .padding(16)
        .frame(width: 340)
        .confirmationDialog("Forget this device?", isPresented: $confirmingForget) {
            Button("Forget") { try? model.forgetDevice() }
        } message: {
            Text("It syncs with this Mac again only after pairing again, with a new code. Its memos here stay.")
        }
    }

    @ViewBuilder private var device: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("The device").font(.subheadline.weight(.semibold))
            if let d = model.device {
                Grid(alignment: .leadingFirstTextBaseline, horizontalSpacing: 12, verticalSpacing: 4) {
                    GridRow {
                        Text("Firmware").foregroundStyle(.secondary)
                        Text(d.firmwareShown).textSelection(.enabled)
                    }
                    GridRow {
                        Text("Last synced").foregroundStyle(.secondary)
                        Text(model.lastSyncText(now: now))
                    }
                    GridRow {
                        Text("Waiting").foregroundStyle(.secondary)
                        Text(model.waitingText)
                    }
                }
                if let mismatch = model.versionMismatch {
                    Label(mismatch, systemImage: "exclamationmark.triangle")
                        .font(.callout)
                        .fixedSize(horizontal: false, vertical: true)
                }
            } else {
                Text("No device has synced with this Mac yet.").foregroundStyle(.secondary)
            }
            Label(model.pairedLine, systemImage: model.paired != nil ? "lock" : "lock.open")
                .font(.callout)
                .fixedSize(horizontal: false, vertical: true)
            Text(model.findLine)
                .font(.callout).foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
            if model.refusedAnother {
                Label("A device that is not paired tried to sync and was turned away.", systemImage: "hand.raised")
                    .font(.callout)
                    .fixedSize(horizontal: false, vertical: true)
            }
            if model.paired != nil {
                Button("Forget This Device…") { confirmingForget = true }
            }
        }
    }
}
