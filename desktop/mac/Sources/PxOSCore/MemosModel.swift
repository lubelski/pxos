import Foundation
import Observation

/// PxOS Desktop's window, without the window: the memo list, the memo being edited, the
/// category names, and memos kept twice. It follows the device's rules and words for Memos
/// (docs/memos.md, "Categories"). Every change goes to the store at once, through the
/// folder's lock; when PxOS Sync changes the store, `refreshIfChanged` reloads it without
/// moving what stayed the same or losing what is being typed.
@MainActor
@Observable
public final class MemosModel {
    /// What the list shows.
    public enum Showing: Hashable, Sendable {
        case all
        case category(String)
        case unfiled
    }

    /// One row of the list. A memo kept twice is one row, marked, for both its memos.
    public struct Row: Identifiable, Equatable, Sendable {
        public let id: String
        public let title: String
        public let preview: String
        public let category: String
        public let twoVersions: Bool
    }

    public enum PairTab: Hashable, Sendable {
        case thisMac, device
    }

    /// The device's limit on a memo's text, in bytes.
    public static let maxBytes = 4000
    public static let maxCategories = 15
    public static let maxNameCharacters = 15

    public let store: Store
    public private(set) var memos: [Memo] = []
    public private(set) var categories: [CategoryName] = []
    public private(set) var pairs: [MemoPair] = []
    public var showing: Showing = .all

    /// The memo open on the right: its id (for a memo kept twice, the device's memo's id).
    public private(set) var selection: String?
    /// The open memo's text as typed, saved by `save()`.
    public private(set) var draft = ""
    /// True while `draft` holds typing not yet saved.
    public private(set) var draftDirty = false
    /// Bumped by each keystroke, so a view can save a moment after typing stops.
    public private(set) var draftVersion = 0
    public var pairTab: PairTab = .thisMac
    /// The last thing that went wrong, in words, for the window to show.
    public var problem: String?

    private var seenGeneration: UInt64 = 0

    public init(store: Store) {
        self.store = store
        reload()
    }

    // MARK: - Reading

    /// Reloads when the other program saved since the last look. Cheap: one small file read.
    public func refreshIfChanged() {
        if store.generation != seenGeneration { reload() }
    }

    /// Reads the store again. What stayed the same is not reassigned, so nothing that did
    /// not change redraws; the memo being typed keeps its typing.
    public func reload() {
        seenGeneration = store.generation
        do {
            let m = try store.memos(), c = try store.categories(), p = try store.pairs()
            if m != memos { memos = m }
            if c != categories { categories = c }
            if p != pairs { pairs = p }
        } catch {
            problem = "\(error)"
            return
        }
        if case .category(let name) = showing, !categories.contains(where: { $0.name == name }) {
            // Deleted elsewhere: the device shows Unfiled, where its memos went.
            showing = .unfiled
        }
        guard let id = selection else { return }
        if let memo = memos.first(where: { $0.id == id }) {
            if !draftDirty && memo.text != draft { draft = memo.text }
        } else if !draftDirty {
            selection = nil
            draft = ""
        }
    }

    /// The list as it shows: memos in the category showing, in list order, a memo kept twice
    /// once.
    public var rows: [Row] {
        let copies = Set(pairs.map(\.desktop))
        let paired = Set(pairs.map(\.device))
        return memos.filter { !copies.contains($0.id) && shows($0) }.map { m in
            let rest = m.text.split(separator: "\n", maxSplits: 1, omittingEmptySubsequences: false)
            return Row(id: m.id, title: m.title, preview: rest.count > 1 ? String(rest[1].prefix(80)) : "",
                       category: m.category, twoVersions: paired.contains(m.id))
        }
    }

    private func shows(_ m: Memo) -> Bool {
        switch showing {
        case .all: true
        case .unfiled: m.category.isEmpty
        case .category(let name): m.category == name
        }
    }

    public var selectedMemo: Memo? { selection.flatMap { id in memos.first { $0.id == id } } }

    /// The pair the open memo belongs to.
    public var selectedPair: MemoPair? { selection.flatMap { id in pairs.first { $0.device == id || $0.desktop == id } } }

    /// One version of the open pair.
    public func version(_ tab: PairTab) -> Memo? {
        guard let p = selectedPair else { return nil }
        let id = tab == .thisMac ? p.desktop : p.device
        return memos.first { $0.id == id }
    }

    public func count(in category: String) -> Int { memos.filter { $0.category == category }.count }

    // MARK: - The memo open

    /// Opens a memo, saving the one open first. An emptied memo is thrown away on leaving,
    /// as the device's Done does.
    public func select(_ id: String?) {
        guard id != selection else { return }
        leaveMemo()
        selection = id
        draft = selectedMemo?.text ?? ""
        draftDirty = false
        pairTab = .thisMac
    }

    /// A new memo in the category showing (Unfiled under All), open and empty. It is in the
    /// store at once; while it is empty the library does not send it to the device.
    public func newMemo() {
        leaveMemo()
        do {
            let id = try store.addMemo("")
            let category: String
            switch showing {
            case .category(let name): category = name
            case .all, .unfiled: category = ""
            }
            if !category.isEmpty { try store.fileMemo(id, category: category) }
            reload()
            selection = id
            draft = ""
            draftDirty = false
        } catch {
            problem = "\(error)"
        }
    }

    /// Typing. Past the device's 4,000 bytes nothing more is taken, as on the device.
    public func edit(_ text: String) {
        var text = text
        while text.utf8.count > MemosModel.maxBytes { text.removeLast() }
        guard text != draft else { return }
        draft = text
        draftDirty = true
        draftVersion += 1
    }

    /// Saves what was typed. A sync session holding the store makes this wait, then try
    /// again later: the typing stays.
    public func save() {
        guard draftDirty, let id = selection else { return }
        do {
            try store.editMemo(id, text: draft)
            draftDirty = false
            reload()
        } catch StoreError.busy {
            // Kept dirty: the next save tries again.
        } catch {
            problem = "\(error)"
        }
    }

    private func leaveMemo() {
        save()
        guard let id = selection, let memo = memos.first(where: { $0.id == id }) else { return }
        if memo.text.isEmpty && selectedPair == nil {
            try? store.deleteMemo(id)
            reload()
        }
    }

    /// Files the open memo under a category, or Unfiled for "".
    public func setCategory(_ name: String) {
        guard let id = selection else { return }
        save()
        do {
            try store.fileMemo(id, category: name)
            reload()
        } catch {
            problem = "\(error)"
        }
    }

    public func deleteSelected() {
        guard let id = selection else { return }
        do {
            try store.deleteMemo(id)
            selection = nil
            draft = ""
            draftDirty = false
            reload()
        } catch {
            problem = "\(error)"
        }
    }

    // MARK: - Memos kept twice

    /// Keeps the version on the tab showing; the other memo is deleted, and the next sync
    /// deletes it on the device.
    public func keepVersion(_ tab: PairTab) {
        guard let p = selectedPair else { return }
        let keep = tab == .thisMac ? p.desktop : p.device
        do {
            try store.keepVersion(keep)
            selection = keep
            draft = memos.first { $0.id == keep }?.text ?? ""
            draftDirty = false
            reload()
        } catch {
            problem = "\(error)"
        }
    }

    /// Keeps both as two memos: the pair is forgotten.
    public func keepBoth() {
        guard let p = selectedPair else { return }
        do {
            try store.keepBoth(p.device)
            reload()
        } catch {
            problem = "\(error)"
        }
    }

    // MARK: - Categories, in the device's words

    public enum NameOutcome: Equatable, Sendable {
        case done
        /// The device's message, to show and go back to the name.
        case refused(String)
        /// Rename onto a name that exists: the question, then `merge(_:into:)` on yes.
        case askMerge(question: String, into: String)
    }

    /// New Category. An empty name, or only spaces, does nothing.
    public func addCategory(_ raw: String) -> NameOutcome {
        let name = raw.trimmingCharacters(in: .whitespaces)
        guard !name.isEmpty else { return .done }
        if categories.count >= MemosModel.maxCategories {
            return .refused("15 categories is the most. Delete one to make room.")
        }
        if let taken = takenName(name, except: nil) { return .refused("\(taken) exists. Choose another name.") }
        do {
            try store.addCategory(String(name.prefix(MemosModel.maxNameCharacters)))
            reload()
            return .done
        } catch {
            return .refused("\(error)")
        }
    }

    /// Rename Category. Onto a name another holds, asks to merge, as the device does.
    public func renameCategory(_ old: String, to raw: String) -> NameOutcome {
        let name = raw.trimmingCharacters(in: .whitespaces)
        guard !name.isEmpty, name != old else { return .done }
        if ["all", "unfiled"].contains(name.lowercased()) { return .refused("\(name) exists. Choose another name.") }
        if let other = categories.first(where: { $0.name.lowercased() == name.lowercased() && $0.name != old }) {
            let n = count(in: old)
            return .askMerge(question: "\(other.name) exists. Move \(old)'s \(memosWord(n)) into \(other.name)?",
                             into: other.name)
        }
        do {
            try store.renameCategory(old, to: String(name.prefix(MemosModel.maxNameCharacters)))
            if showing == .category(old) { showing = .category(name) }
            reload()
            return .done
        } catch {
            return .refused("\(error)")
        }
    }

    public func merge(_ from: String, into: String) {
        do {
            try store.mergeCategory(from, into: into)
            if showing == .category(from) { showing = .category(into) }
            reload()
        } catch {
            problem = "\(error)"
        }
    }

    /// Delete…'s question: "Delete Work? Its 3 memos move to Unfiled."
    public func deleteQuestion(_ name: String) -> String {
        let n = count(in: name)
        return n == 0 ? "Delete \(name)? It holds no memos." : "Delete \(name)? Its \(memosWord(n)) \(n == 1 ? "moves" : "move") to Unfiled."
    }

    public func deleteCategory(_ name: String) {
        do {
            try store.deleteCategory(name)
            if showing == .category(name) { showing = .unfiled }
            reload()
        } catch {
            problem = "\(error)"
        }
    }

    private func takenName(_ name: String, except: String?) -> String? {
        if ["all", "unfiled"].contains(name.lowercased()) { return name }
        return categories.first { $0.name.lowercased() == name.lowercased() && $0.name != except }?.name
    }

    private func memosWord(_ n: Int) -> String { n == 1 ? "1 memo" : "\(n) memos" }
}
