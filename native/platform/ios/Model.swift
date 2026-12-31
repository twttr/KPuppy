import SwiftUI

/** What's to be shown, as platform/tell.c tells it. */
struct Cell: Equatable {
    let k: Int, id: Int, badge: Int, done: Int
    let name: String, picture: String, note: String

    init(_ a: [Any]) {
        k = a[0] as? Int ?? 0
        id = a[1] as? Int ?? 0
        badge = a[2] as? Int ?? 0
        done = a[3] as? Int ?? -1
        name = a[4] as? String ?? ""
        picture = a[5] as? String ?? ""
        note = a[6] as? String ?? ""
    }
}

struct Strip: Equatable, Identifiable {
    let id: Int, name: String, waits: Bool, wide: Bool, whole: Bool, cells: [Cell] // id: the row's number

    init(_ o: [String: Any]) {
        id = o["row"] as? Int ?? 0
        name = o["name"] as? String ?? ""
        waits = o["waits"] as? Bool ?? false
        wide = o["wide"] as? Bool ?? false
        whole = o["whole"] as? Bool ?? false
        cells = (o["cells"] as? [[Any]] ?? []).map(Cell.init)
    }
}

struct Part: Equatable, Identifiable {
    let id: Int, name: String
    static func all(_ a: Any?) -> [Part] { (a as? [[Any]] ?? []).map { Part(id: $0[0] as? Int ?? 0, name: $0[1] as? String ?? "") } }
}

/** One of the menu's parts with its rows. Each keeps what it had, so it's there at once when it's gone back to. */
struct Shown: Equatable {
    var title = "", part = -1
    var beside: [Part] = [], links: [Part] = [], rows: [Strip] = []
}

struct Held: Equatable {
    let name: String, known: Bool, times: Int, does: [Part], folders: [Part] // a folder's id: 1: the title is in it

    init(_ o: [String: Any]) {
        name = o["name"] as? String ?? ""
        known = o["known"] as? Bool ?? false
        times = o["times"] as? Int ?? 0
        does = Part.all(o["does"])
        folders = Part.all(o["folders"])
    }
}

/** The place of a word among those told, as tell.c puts them. */
enum Word: Int { case all, cancel, create, newFolder, folderName, bookmark, marksGo }

final class Model: ObservableObject {
    @Published var tabs: [Shown] = Array(repeating: Shown(), count: 4)
    @Published var open: Int? // the tab whose rows are over what's drawn
    @Published var said = ""
    @Published var busy = false
    @Published var toTop = 0  // the open tab was pressed once more
    @Published private var words: [String] = []

    func word(_ w: Word) -> String { w.rawValue < words.count ? words[w.rawValue] : "" }

    func take(_ o: [String: Any], tab: Int, covers: Bool) {
        func set<T: Equatable>(_ at: ReferenceWritableKeyPath<Model, T>, _ to: T) { if self[keyPath: at] != to { self[keyPath: at] = to } }
        set(\.words, o["words"] as? [String] ?? [])
        set(\.said, covers ? o["said"] as? String ?? "" : "")
        set(\.busy, covers && o["busy"] as? Bool ?? false)
        if covers, tabs.indices.contains(tab) {
            set(\.tabs[tab], Shown(title: o["title"] as? String ?? "", part: o["part"] as? Int ?? -1, beside: Part.all(o["beside"]), links: Part.all(o["links"]),
                                   rows: (o["rows"] as? [[String: Any]] ?? []).map(Strip.init)))
        }
        set(\.open, covers ? tab : nil)
    }
}

/** The pictures the views show, which the app's own loader fetches and keeps on the disk. */
final class Shot: ObservableObject {
    @Published fileprivate(set) var image: UIImage?
    private let url: String, w: Int, h: Int
    private var asked = 0 // its number while it's awaited

    private static let kept: NSCache<NSString, UIImage> = {
        let c = NSCache<NSString, UIImage>()
        c.totalCostLimit = 80 << 20
        return c
    }()
    private static var awaited: [Int: Shot] = [:]
    private static var n = 0
    private var key: NSString { "\(w) \(h) \(url)" as NSString }

    init(_ url: String, _ size: CGSize) {
        self.url = url
        w = Int(size.width * UIScreen.main.scale)
        h = Int(size.height * UIScreen.main.scale)
        image = Shot.kept.object(forKey: key)
    }

    func want() {
        guard image == nil, asked == 0, !url.isEmpty else { return }
        image = Shot.kept.object(forKey: key)
        guard image == nil else { return }
        Shot.n += 1
        asked = Shot.n
        Shot.awaited[asked] = self
        bridge_want(Int32(asked), url, Int32(w), Int32(h))
    }

    func leave() {
        guard asked != 0, bridge_unwant(Int32(asked)) != 0 else { return }
        Shot.awaited[asked] = nil
        asked = 0
    }

    static func take(_ n: Int, _ image: CGImage?) {
        guard let it = awaited.removeValue(forKey: n) else { return }
        it.asked = 0
        guard let image else { return }
        let ready = UIImage(cgImage: image)
        kept.setObject(ready, forKey: it.key, cost: image.width * image.height * 4)
        it.image = ready
    }
}
