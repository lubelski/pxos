import PxOSCore
import SwiftUI

/// PxOS Sync's Pair a Device window, which opens by itself when a device asks to pair
/// (docs/mac-programs.md): the code the device's Sync screen shows, typed here, and how it
/// ended. Made of the system's own controls (axiom 2). The window keeps one size, its
/// message line holding its room, so nothing moves between asking and the end (axiom 3).
public struct PairingView: View {
    @Bindable var model: SyncModel
    let close: () -> Void
    @State private var code = ""
    @FocusState private var codeFocused: Bool

    public init(model: SyncModel, code: String = "", close: @escaping () -> Void) {
        self.model = model
        _code = State(initialValue: code)
        self.close = close
    }

    private var digits: String { String(code.filter(\.isNumber).prefix(6)) }

    public var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            switch model.pairing {
            case .asking(let request), .checking(let request):
                asking(request, checking: model.pairing != .asking(request))
            case .ended(let paired, let message):
                ended(paired: paired, message: message)
            case .none:
                Text("No device is asking to pair.").foregroundStyle(.secondary)
                Spacer(minLength: 0)
                HStack {
                    Spacer()
                    Button("OK", action: close).keyboardShortcut(.defaultAction)
                }
            }
        }
        .padding(20)
        .frame(width: 380, height: 230, alignment: .topLeading)
        .onDisappear {
            // Closed while the device waits: that is a cancel.
            if case .asking = model.pairing { model.cancelPairing() }
        }
    }

    @ViewBuilder private func asking(_ request: SyncModel.PairingRequest, checking: Bool) -> some View {
        Text("A PxOS device asks to sync with this Mac.").font(.headline)
        Text("Type the code its Sync screen shows.")
            .fixedSize(horizontal: false, vertical: true)
        HStack(alignment: .firstTextBaseline, spacing: 12) {
            TextField("Code", text: $code, prompt: Text("6 digits"))
                .font(.system(.title2, design: .monospaced))
                .frame(width: 140)
                .focused($codeFocused)
                .disabled(checking)
                .onChange(of: code) { _, new in
                    let only = String(new.filter(\.isNumber).prefix(6))
                    if only != new { code = only }
                }
                .onSubmit(pair)
            Text("Firmware \(request.firmwareShown)").font(.callout).foregroundStyle(.secondary)
        }
        // Room kept for this line whether it is said or not.
        Text(request.replaces ? "This replaces the pairing with the device that synced before." : " ")
            .font(.callout).foregroundStyle(.secondary)
            .fixedSize(horizontal: false, vertical: true)
        Spacer(minLength: 0)
        HStack {
            if checking { ProgressView().controlSize(.small) }
            Spacer()
            Button("Cancel") { model.cancelPairing() }
                .keyboardShortcut(.cancelAction)
            Button("Pair", action: pair)
                .keyboardShortcut(.defaultAction)
                .disabled(digits.count != 6 || checking)
        }
        .onAppear { codeFocused = true }
    }

    @ViewBuilder private func ended(paired: Bool, message: String) -> some View {
        Text(paired ? "Paired" : "Not paired").font(.headline)
        Label(message, systemImage: paired ? "checkmark.circle" : "exclamationmark.triangle")
            .fixedSize(horizontal: false, vertical: true)
        Spacer(minLength: 0)
        HStack {
            Spacer()
            Button("OK") {
                model.dismissPairing()
                close()
            }
            .keyboardShortcut(.defaultAction)
        }
    }

    private func pair() {
        guard digits.count == 6 else { return }
        model.submitCode(digits)
    }
}
