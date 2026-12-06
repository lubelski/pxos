import PxOSCore
import SwiftUI

/// PxOS Desktop's window: Memos and Backups on the left, Memos' list or the backups in the
/// middle, the memo or the backup on the right. It reads and edits; it says nothing about sync.
public struct DesktopWindow: View {
    /// What the sidebar shows.
    public enum Section: Hashable, Sendable {
        case memos, backups
    }

    @Bindable var model: MemosModel
    @State private var backups: BackupsModel
    @State private var section: Section
    @State private var editingCategories = false
    /// For renders: poll the store, or not.
    let watchesStore: Bool
    /// For renders: a list's selected row does not draw offscreen, so the sidebar's is drawn
    /// by hand (the recipes' "Selection" pitfall).
    let drawsSidebarSelection: Bool

    public init(model: MemosModel, backups: BackupsModel? = nil, section: Section = .memos, watchesStore: Bool = true,
                drawsSidebarSelection: Bool = false) {
        self.model = model
        _backups = State(initialValue: backups ?? BackupsModel(store: model.store))
        _section = State(initialValue: section)
        self.watchesStore = watchesStore
        self.drawsSidebarSelection = drawsSidebarSelection
    }

    public var body: some View {
        NavigationSplitView {
            Group {
            if drawsSidebarSelection {
                List {
                    sidebarRow("Memos", "note.text", .memos)
                    SwiftUI.Section {
                        sidebarRow("Backups", "externaldrive.badge.timemachine", .backups)
                    } header: {
                        // Offscreen, a sidebar's own colors draw as in light mode: set them.
                        Text("Device").foregroundStyle(Color(nsColor: .secondaryLabelColor))
                    }
                }
            } else {
                List(selection: Binding(get: { section }, set: { if let s = $0 { section = s } })) {
                    Label("Memos", systemImage: "note.text").tag(Section.memos)
                    SwiftUI.Section("Device") {
                        Label("Backups", systemImage: "externaldrive.badge.timemachine").tag(Section.backups)
                    }
                }
            }
            }
            .navigationSplitViewColumnWidth(min: 150, ideal: 170, max: 220)
        } content: {
            switch section {
            case .memos:
                MemoListPane(model: model, editingCategories: $editingCategories)
                    .navigationSplitViewColumnWidth(min: 240, ideal: 290, max: 420)
            case .backups:
                BackupListPane(model: backups)
                    .navigationSplitViewColumnWidth(min: 240, ideal: 290, max: 420)
            }
        } detail: {
            switch section {
            case .memos: MemoDetailPane(model: model, editingCategories: $editingCategories)
            case .backups: BackupDetailPane(model: backups)
            }
        }
        .sheet(isPresented: $editingCategories) { CategoriesEditor(model: model) }
        .alert("Something went wrong", isPresented: Binding(get: { model.problem != nil }, set: { if !$0 { model.problem = nil } })) {
            Button("OK") { model.problem = nil }
        } message: {
            Text(model.problem ?? "")
        }
        .task {
            // PxOS Sync changes the store from its own process: look twice a second, and
            // reload only when its generation moved.
            guard watchesStore else { return }
            while !Task.isCancelled {
                model.refreshIfChanged()
                backups.refreshIfChanged()
                try? await Task.sleep(for: .milliseconds(500))
            }
        }
    }
}

extension DesktopWindow {
    /// A sidebar row drawn for renders, its selection by hand.
    @ViewBuilder
    func sidebarRow(_ title: String, _ image: String, _ s: Section) -> some View {
        if s == section {
            Label(title, systemImage: image)
                .foregroundStyle(Color(nsColor: .labelColor))
                .listRowBackground(RoundedRectangle(cornerRadius: 6).fill(Color(nsColor: .unemphasizedSelectedContentBackgroundColor)).padding(.horizontal, 10))
        } else {
            Label(title, systemImage: image)
                .foregroundStyle(Color(nsColor: .labelColor))
        }
    }
}

/// The category popup's choices: what the list shows, or Edit Categories….
enum CategoryChoice: Hashable {
    case show(MemosModel.Showing)
    case edit
}

struct MemoListPane: View {
    @Bindable var model: MemosModel
    @Binding var editingCategories: Bool

    var body: some View {
        VStack(spacing: 0) {
            HStack {
                Picker("Category", selection: Binding<CategoryChoice>(
                    get: { .show(model.showing) },
                    set: { choice in
                        switch choice {
                        case .show(let s): model.showing = s
                        case .edit: editingCategories = true
                        }
                    }
                )) {
                    Text("All").tag(CategoryChoice.show(.all))
                    ForEach(model.categories) { c in
                        Text(c.name).tag(CategoryChoice.show(.category(c.name)))
                    }
                    Text("Unfiled").tag(CategoryChoice.show(.unfiled))
                    Divider()
                    Text("Edit Categories…").tag(CategoryChoice.edit)
                }
                .labelsHidden()
                .fixedSize()
                Spacer()
                Button("New Memo", systemImage: "square.and.pencil") { model.newMemo() }
                    .labelStyle(.iconOnly)
                    .help("New Memo")
                    .keyboardShortcut("n")
            }
            .padding(.horizontal, 12)
            .padding(.vertical, 8)
            Divider()
            List(selection: Binding(get: { model.selection }, set: { model.select($0) })) {
                ForEach(model.rows) { row in
                    MemoRow(row: row).tag(row.id)
                }
            }
            .listStyle(.inset)
        }
    }
}

struct MemoRow: View {
    let row: MemosModel.Row

    var body: some View {
        HStack(alignment: .firstTextBaseline) {
            VStack(alignment: .leading, spacing: 2) {
                Text(row.title.isEmpty ? "New Memo" : row.title)
                    .foregroundStyle(row.title.isEmpty ? .secondary : .primary)
                    .lineLimit(1)
                Text(row.preview.isEmpty ? " " : row.preview)
                    .font(.callout)
                    .foregroundStyle(.secondary)
                    .lineLimit(1)
            }
            Spacer(minLength: 8)
            if row.twoVersions {
                Text("2 versions")
                    .font(.caption)
                    .padding(.horizontal, 6)
                    .padding(.vertical, 2)
                    .background(.quaternary, in: Capsule())
            }
        }
        .padding(.vertical, 3)
    }
}

struct MemoDetailPane: View {
    @Bindable var model: MemosModel
    @Binding var editingCategories: Bool
    @State private var confirmingDelete = false

    var body: some View {
        if model.selectedPair != nil {
            PairPane(model: model)
        } else if model.selectedMemo != nil {
            editor
        } else {
            Text("No Memo Selected")
                .font(.title3)
                .foregroundStyle(.secondary)
                .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
    }

    private var editor: some View {
        VStack(spacing: 0) {
            HStack {
                Picker("Category", selection: Binding<String>(
                    get: { model.selectedMemo?.category ?? "" },
                    set: { model.setCategory($0) }
                )) {
                    Text("Unfiled").tag("")
                    ForEach(model.categories) { c in Text(c.name).tag(c.name) }
                }
                .fixedSize()
                Spacer()
                Button("Delete Memo…", systemImage: "trash") { confirmingDelete = true }
                    .labelStyle(.iconOnly)
                    .help("Delete Memo…")
            }
            .padding(.horizontal, 12)
            .padding(.vertical, 8)
            Divider()
            TextEditor(text: Binding(get: { model.draft }, set: { model.edit($0) }))
                .font(.body)
                .scrollContentBackground(.hidden)
                .padding(8)
        }
        // Saved a moment after typing stops, and on leaving the memo (MemosModel.select).
        .task(id: model.draftVersion) {
            try? await Task.sleep(for: .milliseconds(600))
            if !Task.isCancelled { model.save() }
        }
        .confirmationDialog("Delete this memo?", isPresented: $confirmingDelete) {
            Button("Delete", role: .destructive) { model.deleteSelected() }
        }
    }
}

/// A memo kept twice: the two versions on tabs, and the two ways to settle it. The panes are
/// the same on both tabs, so switching moves nothing but the text.
struct PairPane: View {
    @Bindable var model: MemosModel

    var body: some View {
        VStack(spacing: 0) {
            Picker("Version", selection: $model.pairTab) {
                Text("From this Mac").tag(MemosModel.PairTab.thisMac)
                Text("From the device").tag(MemosModel.PairTab.device)
            }
            .pickerStyle(.segmented)
            .labelsHidden()
            .fixedSize()
            .padding(.vertical, 8)
            Divider()
            let memo = model.version(model.pairTab)
            ScrollView {
                Text(memo?.text ?? "")
                    .textSelection(.enabled)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(13)
            }
            Divider()
            HStack {
                Text(memo.map { $0.category.isEmpty ? "Unfiled" : $0.category } ?? "")
                    .foregroundStyle(.secondary)
                Spacer()
                Button("Keep both as two memos") { model.keepBoth() }
                Button("Keep this version") { model.keepVersion(model.pairTab) }
                    .keyboardShortcut(.defaultAction)
            }
            .padding(12)
        }
    }
}
