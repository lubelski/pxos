// Calls the PxOS desktop library from Swift: memos, categories, pairs and
// status through JSON decoded with Codable, the generation, and a
// listener started on a thread and stopped from another. Exits non-zero
// on the first thing that is wrong.
import Foundation
import PxOSDesktopC

struct Memo: Decodable { let id: String; let rev: Int; let category: String; let text: String }
struct Category: Decodable { let name: String; let on_device: Bool }
struct Status: Decodable { let desktop: String; let library: String; let sync: Int; let memos: Int; let pairs: Int }

func fail(_ what: String) -> Never {
    FileHandle.standardError.write("swift check failed: \(what): \(String(cString: pxos_last_error()))\n".data(using: .utf8)!)
    exit(1)
}

func json<T: Decodable>(_ p: UnsafeMutablePointer<CChar>?, _ type: T.Type) -> T {
    guard let p else { fail("no JSON") }
    defer { pxos_string_free(p) }
    let s = String(cString: p)
    guard let v = try? JSONDecoder().decode(T.self, from: Data(s.utf8)) else { fail("JSON \(s)") }
    return v
}

let dir = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : NSTemporaryDirectory() + "pxos-swift-check"
guard let store = pxos_store_open(dir) else { fail("open") }
defer { pxos_store_close(store) }

var idBytes = [CChar](repeating: 0, count: 9)
guard pxos_memo_add(store, "Café list\nCrème brûlée", &idBytes) == Int32(PXOS_OK) else { fail("add") }
let id = String(cString: idBytes)
guard pxos_category_add(store, "Kitchen") == Int32(PXOS_OK),
      pxos_memo_file(store, id, "Kitchen") == Int32(PXOS_OK) else { fail("file") }
let seen = pxos_generation(store)
guard pxos_memo_edit(store, id, "Café list\nCrème brûlée, twice") == Int32(PXOS_OK) else { fail("edit") }
guard pxos_wait_for_change(store, seen, 1000) > seen else { fail("generation") }

let memos = json(pxos_memos_json(store), [Memo].self)
guard let m = memos.first(where: { $0.id == id }), m.category == "Kitchen", m.text.hasSuffix("twice") else { fail("memos") }
let cats = json(pxos_categories_json(store), [Category].self)
guard cats.contains(where: { $0.name == "Kitchen" && !$0.on_device }) else { fail("categories") }
guard json(pxos_pairs_json(store), [[String: String]].self).isEmpty else { fail("pairs") }
let status = json(pxos_status_json(store), Status.self)
guard status.sync == Int(pxos_sync_version()), status.memos == memos.count else { fail("status") }

// A listener on a thread, stopped from this one.
guard let listener = pxos_listener_open(dir, 0, 0) else { fail("listener") }
let done = DispatchSemaphore(value: 0)
let port = pxos_listener_port(listener)
let thread = Thread {
    pxos_listener_run(listener, 0, { _, event in
        if let event { print("  event", String(cString: event)) }
    }, nil)
    done.signal()
}
thread.start()
Thread.sleep(forTimeInterval: 0.2)
pxos_listener_stop(listener)
guard done.wait(timeout: .now() + 5) == .success else { fail("stop") }
pxos_listener_free(listener)

print("swift check passed: library \(String(cString: pxos_library_version())), \(memos.count) memos, listened on \(port)")
