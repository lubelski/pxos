import PxOSCore
import SwiftUI

/// Edit Categories…, as the device has it: the names A to Z, and New, Rename and Delete…,
/// each change made as it is done; OK closes it, and there is no Cancel. The questions and
/// refusals use the device's words (MemosModel).
public struct CategoriesEditor: View {
    @Bindable var model: MemosModel
    @Environment(\.dismiss) private var dismiss
    @State private var chosen: String?
    @State private var naming: Naming?
    @State private var name = ""
    @State private var refusal: String?
    @State private var merging: (from: String, into: String, question: String)?
    @State private var deleting: String?

    enum Naming: Equatable {
        case new
        case rename(String)
    }

    public init(model: MemosModel, chosen: String? = nil) {
        self.model = model
        _chosen = State(initialValue: chosen)
    }

    public var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Edit Categories").font(.headline)
            List(selection: $chosen) {
                ForEach(model.categories) { c in
                    HStack {
                        Text(c.name)
                        Spacer()
                        Text(memosCount(c.name)).foregroundStyle(.secondary)
                    }
                    .tag(c.name)
                }
            }
            .listStyle(.bordered)
            .frame(minHeight: 200)
            HStack {
                Button("New…") { name = ""; naming = .new }
                Button("Rename…") { if let c = chosen { name = c; naming = .rename(c) } }
                    .disabled(chosen == nil)
                Button("Delete…") { deleting = chosen }
                    .disabled(chosen == nil)
                Spacer()
                Button("OK") { dismiss() }
                    .keyboardShortcut(.defaultAction)
            }
        }
        .padding(20)
        .frame(width: 360)
        .alert(naming == .new ? "New Category" : "Rename Category",
               isPresented: Binding(get: { naming != nil }, set: { if !$0 { naming = nil } })) {
            TextField("Name", text: Binding(get: { name }, set: { name = String($0.prefix(MemosModel.maxNameCharacters)) }))
            Button("OK") { commitName() }
            Button("Cancel", role: .cancel) { naming = nil }
        }
        .alert(refusal ?? "", isPresented: Binding(get: { refusal != nil }, set: { if !$0 { refusal = nil } })) {
            Button("OK") { refusal = nil }
        }
        .alert(merging?.question ?? "", isPresented: Binding(get: { merging != nil }, set: { if !$0 { merging = nil } })) {
            Button("Merge") {
                if let m = merging { model.merge(m.from, into: m.into); chosen = m.into }
                merging = nil
            }
            Button("Cancel", role: .cancel) { merging = nil }
        }
        .alert(deleting.map { model.deleteQuestion($0) } ?? "",
               isPresented: Binding(get: { deleting != nil }, set: { if !$0 { deleting = nil } })) {
            Button("Delete", role: .destructive) {
                if let d = deleting { model.deleteCategory(d); chosen = nil }
                deleting = nil
            }
            Button("Cancel", role: .cancel) { deleting = nil }
        }
    }

    private func memosCount(_ name: String) -> String {
        let n = model.count(in: name)
        return n == 1 ? "1 memo" : "\(n) memos"
    }

    private func commitName() {
        let outcome: MemosModel.NameOutcome
        switch naming {
        case .new: outcome = model.addCategory(name)
        case .rename(let old): outcome = model.renameCategory(old, to: name)
        case nil: return
        }
        let was = naming
        naming = nil
        switch outcome {
        case .done:
            if case .rename = was { chosen = name.trimmingCharacters(in: .whitespaces) }
        case .refused(let message):
            refusal = message
        case .askMerge(let question, let into):
            if case .rename(let old) = was { merging = (old, into, question) }
        }
    }
}
