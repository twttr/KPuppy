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
    var grid: Grid?
}

struct Filter: Equatable, Identifiable { let id: Int, name: String, now: Int, options: [String] }

/** Titles in a grid. id: its number, 0: it's a part of the menu; times: another when other titles are wanted; empty: what's said in place of them; looked: the words of the search. */
struct Grid: Equatable {
    let id: Int, times: Int, search: Bool, channels: Bool, waits: Bool, more: Bool, failed: Bool, empty: String, looked: String
    let cells: [Cell], filters: [Filter], searched: [String]

    init(_ o: [String: Any]) {
        func yes(_ name: String) -> Bool { o[name] as? Bool ?? false }
        id = o["id"] as? Int ?? 0
        times = o["times"] as? Int ?? 0
        search = yes("search")
        channels = yes("channels")
        waits = yes("waits")
        more = yes("more")
        failed = yes("failed")
        empty = o["empty"] as? String ?? ""
        looked = o["looked"] as? String ?? ""
        cells = (o["cells"] as? [[Any]] ?? []).map(Cell.init)
        filters = (o["filters"] as? [[String: Any]] ?? []).map { Filter(id: $0["f"] as? Int ?? 0, name: $0["name"] as? String ?? "", now: $0["now"] as? Int ?? 0, options: $0["options"] as? [String] ?? []) }
        searched = o["searched"] as? [String] ?? []
    }
}

/** part: of 100, how much of it is there, or where it was left. */
struct Download: Equatable, Identifiable {
    let id: Int, there: Bool, part: Int, name: String, about: String, state: String, picture: String, paused: Int // -1: it can't be

    init(_ a: [Any]) {
        id = a[0] as? Int ?? 0
        there = a[1] as? Int ?? 0 != 0
        part = a[2] as? Int ?? 0
        name = a[3] as? String ?? ""
        about = a[4] as? String ?? ""
        state = a[5] as? String ?? ""
        picture = a[6] as? String ?? ""
        paused = a[7] as? Int ?? -1
    }
}

struct Kept: Equatable { let id: Int, all: [Download], room: String }

struct Setting: Equatable, Identifiable {
    let id: Int, name: String, about: String, waits: Bool, isSwitch: Bool, leaves: Bool, now: Int, options: [String]
    let sure: String, sureAbout: String // asked before it's done; "": nothing is

    init(_ o: [String: Any]) {
        id = o["row"] as? Int ?? 0
        name = o["name"] as? String ?? ""
        about = o["about"] as? String ?? ""
        waits = o["waits"] as? Bool ?? false
        isSwitch = o["switch"] as? Bool ?? false
        leaves = o["leaves"] as? Bool ?? false
        sure = o["sure"] as? String ?? ""
        sureAbout = o["sureAbout"] as? String ?? ""
        now = o["now"] as? Int ?? 0
        options = o["options"] as? [String] ?? []
    }
}

struct Settings: Equatable { let id: Int, user: String, until: String, rows: [Setting] }

/** What may lie over the rows, but for a title's page. */
enum Listed: Equatable {
    case grid(Grid), kept(Kept), settings(Settings)

    var id: Int {
        switch self {
        case .grid(let it): return it.id
        case .kept(let it): return it.id
        case .settings(let it): return it.id
        }
    }

    init?(_ o: [String: Any]) {
        if let k = o["kept"] as? [String: Any] {
            self = .kept(Kept(id: k["id"] as? Int ?? 0, all: (k["all"] as? [[Any]] ?? []).map(Download.init), room: k["room"] as? String ?? ""))
        } else if let s = o["settings"] as? [String: Any] {
            self = .settings(Settings(id: s["id"] as? Int ?? 0, user: s["user"] as? String ?? "", until: s["until"] as? String ?? "", rows: (s["rows"] as? [[String: Any]] ?? []).map(Setting.init)))
        } else if let g = (o["grid"] as? [String: Any]).map(Grid.init), g.id > 0 {
            self = .grid(g)
        } else { return nil }
    }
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

struct Does: Equatable, Identifiable {
    let id: Int, name: String, on: Bool // id: of page.h
    static func all(_ a: Any?) -> [Does] { (a as? [[Any]] ?? []).map { Does(id: $0[0] as? Int ?? 0, name: $0[1] as? String ?? "", on: $0[2] as? Int ?? 0 != 0) } }
}

/** done: of 100, where it was left; got: of 100, how much of it is on the device; -1: nothing. */
struct Episode: Equatable, Identifiable {
    let id: Int, season: Int, done: Int, seen: Bool, got: Int
    let name: String, note: String, picture: String

    init(_ a: [Any]) {
        id = a[0] as? Int ?? 0
        season = a[1] as? Int ?? 0
        done = a[2] as? Int ?? -1
        seen = a[3] as? Int ?? 0 != 0
        got = a[4] as? Int ?? -1
        name = a[5] as? String ?? ""
        note = a[6] as? String ?? ""
        picture = a[7] as? String ?? ""
    }
}

struct Season: Equatable { let name: String, mark: String }
struct Offer: Equatable { let name: String, lines: [Part] } // a line's id: 1: it's what's chosen

/** A title's page. */
struct TitlePage: Equatable {
    let id: Int, known: Bool, name: String, original: String, picture: String, plot: String, facts: [String], rates: [String]
    let main: Does?, does: [Does], votes: [Does], more: [Does], got: Int
    let seasons: [Season], next: Int, marks: Bool, loads: Bool, episodes: [Episode]
    let people: [Part], who: String, likes: [Cell], times: Int, folders: [Part], offer: Offer? // a person's id: 1: they direct

    init(_ o: [String: Any]) {
        func text(_ name: String) -> String { o[name] as? String ?? "" }
        func number(_ name: String) -> Int { o[name] as? Int ?? -1 }
        func yes(_ name: String) -> Bool { o[name] as? Bool ?? false }
        id = number("id")
        known = yes("known")
        name = text("name")
        original = text("original")
        picture = text("picture")
        plot = text("plot")
        facts = o["facts"] as? [String] ?? []
        rates = o["rates"] as? [String] ?? []
        main = Does.all(o["main"]).first
        does = Does.all(o["does"])
        votes = Does.all(o["votes"])
        more = Does.all(o["more"])
        got = number("got")
        seasons = (o["seasons"] as? [[String]] ?? []).map { Season(name: $0[0], mark: $0[1]) }
        next = number("next")
        marks = yes("marks")
        loads = yes("loads")
        episodes = (o["episodes"] as? [[Any]] ?? []).map(Episode.init)
        people = Part.all(o["people"])
        who = text("who")
        likes = (o["likes"] as? [[Any]] ?? []).map(Cell.init)
        times = number("times")
        folders = Part.all(o["folders"])
        offer = (o["offer"] as? [String: Any]).map { Offer(name: $0["name"] as? String ?? "", lines: Part.all($0["lines"])) }
    }
}

/** The place of a word among those told, as tell.c puts them. */
enum Word: Int { case all, cancel, create, newFolder, folderName, bookmark, marksGo, episodes, similar, rate, cast, director, play, download, mark, unmark, more, back, hint, searched, again, delete, toTv, pause, earlier, later, playNow, close, soundAndPicture, loudness, place, nextEpisode, resume, smallWindow }

final class Model: ObservableObject {
    @Published var tabs: [Shown] = Array(repeating: Shown(), count: 4)
    @Published var open: Int? // the tab whose rows are over what's drawn
    @Published var said = ""
    @Published var busy = false
    @Published var film: Playing? // it fades out with what it had
    @Published var toTop = 0  // the open tab was pressed once more
    @Published private var words: [String] = []

    func word(_ w: Word) -> String { w.rawValue < words.count ? words[w.rawValue] : "" }

    /** page: a title's or a whole list is open, over the rows, which stay as they were. */
    func take(_ o: [String: Any], tab: Int, covers: Bool, page: Bool) {
        func set<T: Equatable>(_ at: ReferenceWritableKeyPath<Model, T>, _ to: T) { if self[keyPath: at] != to { self[keyPath: at] = to } }
        set(\.words, o["words"] as? [String] ?? [])
        set(\.said, covers || o["film"] != nil ? o["said"] as? String ?? "" : "")
        set(\.busy, covers && o["busy"] as? Bool ?? false)
        if page { return }
        if covers, tabs.indices.contains(tab) {
            set(\.tabs[tab], Shown(title: o["title"] as? String ?? "", part: o["part"] as? Int ?? -1, beside: Part.all(o["beside"]), links: Part.all(o["links"]),
                                   rows: (o["rows"] as? [[String: Any]] ?? []).map(Strip.init), grid: (o["grid"] as? [String: Any]).map(Grid.init)))
        }
        set(\.open, covers ? tab : nil)
    }
}

/** The pictures the views show, which the app's own loader fetches and keeps on the disk. */
final class Shot: ObservableObject {
    @Published fileprivate(set) var image: UIImage?
    private let url: String, w: Int, h: Int
    private var asked = 0 // its number while it's awaited
    private var seen = false, again = false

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
        seen = true
        guard image == nil, asked == 0, !url.isEmpty else { return }
        image = Shot.kept.object(forKey: key)
        guard image == nil else { return }
        Shot.n += 1
        asked = Shot.n
        Shot.awaited[asked] = self
        bridge_want(Int32(asked), url, Int32(w), Int32(h))
    }

    func leave() {
        seen = false
        guard asked != 0, bridge_unwant(Int32(asked)) != 0 else { return }
        Shot.awaited[asked] = nil
        asked = 0
    }

    static func take(_ n: Int, _ image: CGImage?) {
        guard let it = awaited.removeValue(forKey: n) else { return }
        it.asked = 0
        guard let image else {
            if it.seen, !it.again { it.again = true; it.want() } // (a second failure stands)
            return
        }
        let ready = UIImage(cgImage: image)
        kept.setObject(ready, forKey: it.key, cost: image.width * image.height * 4)
        it.image = ready
    }
}
