import AVKit
import SwiftUI
import UIKit

/** The film that plays (platform/tell_film.c). Times in seconds; loud: of 100, the TV's it's on, -1: it can't be told; says: something is there in place of it (player.h); open: the list whose rows these are, or -1. */
struct Playing: Equatable {
    struct List: Equatable, Identifiable { let id: Int, name: String, now: String }
    struct Row: Equatable { let on: Bool, name: String, more: String }
    struct Also: Equatable { let list: Int, name: String, rows: [Row] }
    let title: String, label: String, picture: String, up: Bool, at: Int, length: Int, ends: String, paused: Bool, waits: Bool
    let says: Int, head: String, note: String, cast: String, loud: Int, subs: String, offer: String, next: Bool
    let lists: [List], open: Int, rows: [Row], also: Also?

    init(_ o: [String: Any]) {
        func s(_ name: String) -> String { o[name] as? String ?? "" }
        func n(_ name: String) -> Int { o[name] as? Int ?? 0 }
        func yes(_ name: String) -> Bool { o[name] as? Bool ?? false }
        func rows(_ a: Any?) -> [Row] { (a as? [[Any]] ?? []).map { Row(on: $0[0] as? Int ?? 0 != 0, name: $0[1] as? String ?? "", more: $0[2] as? String ?? "") } }
        title = s("title")
        label = s("label")
        picture = s("picture")
        up = yes("up")
        at = n("at")
        length = n("length")
        ends = s("ends")
        paused = yes("paused")
        waits = yes("waits")
        says = n("says")
        head = s("head")
        note = s("note")
        cast = s("cast")
        loud = o["loud"] as? Int ?? -1
        subs = s("subs")
        offer = s("offer")
        next = yes("next")
        lists = (o["lists"] as? [[Any]] ?? []).map { List(id: $0[0] as? Int ?? 0, name: $0[1] as? String ?? "", now: $0[2] as? String ?? "") }
        open = o["open"] as? Int ?? -1
        self.rows = rows(o["rows"])
        also = (o["also"] as? [String: Any]).map { Also(list: $0["list"] as? Int ?? 0, name: $0["name"] as? String ?? "", rows: rows($0["rows"])) }
    }
}

/** What's over the film, itself over SDL's view. Where no button of it is, a finger is SDL's: it shows and hides this, jumps, and changes the light and the sound (player.c). */
final class OverFilm: UIView {
    private static var it: OverFilm?
    fileprivate static var buttons: [CGRect] = [] // of all that takes a finger; iOS 18 doesn't tell by hitTest() whether SwiftUI has something there
    private let model: Model
    private var shows = false

    static func take(_ o: [String: Any], _ model: Model, in root: UIViewController) {
        let film = (o["film"] as? [String: Any]).map(Playing.init)
        if it == nil, film != nil { it = OverFilm(model, in: root) }
        it?.take(film)
    }

    private init(_ model: Model, in root: UIViewController) {
        self.model = model
        super.init(frame: root.view.bounds)
        autoresizingMask = [.flexibleWidth, .flexibleHeight]
        overrideUserInterfaceStyle = .dark
        let its = UIHostingController(rootView: PlayerView(model: model))
        its.view.backgroundColor = .clear
        its.view.frame = bounds
        its.view.autoresizingMask = autoresizingMask
        root.addChild(its)
        addSubview(its.view)
        root.view.addSubview(self)
        its.didMove(toParent: root)
        alpha = 0
    }

    required init?(coder: NSCoder) { nil }

    private func take(_ film: Playing?) {
        if let film, model.film != film { model.film = film }
        guard shows != (film != nil) else { return }
        shows = film != nil
        isHidden = false
        UIView.animate(withDuration: 0.2) { self.alpha = self.shows ? 1 : 0 } completion: { _ in
            self.isHidden = !self.shows
            if !self.shows { self.model.film = nil }
        }
    }

    override func hitTest(_ at: CGPoint, with event: UIEvent?) -> UIView? {
        shows && OverFilm.buttons.contains { $0.contains(at) } ? super.hitTest(at, with: event) : nil
    }

    // (what a button leaves unused isn't a finger on the film)
    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {}
    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {}
    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {}
    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {}
}

private struct Buttons: PreferenceKey {
    static let defaultValue: [CGRect] = []
    static func reduce(value: inout [CGRect], nextValue: () -> [CGRect]) { value += nextValue() }
}

private extension View {
    /** It takes a finger, which else is the film's. */
    func touched() -> some View { background { GeometryReader { Color.clear.preference(key: Buttons.self, value: [$0.frame(in: .global)]) } } }
}

/* Of player.h and film.h */
private let back = 0, pause = 1, earlier = 2, later = 3, next = 4, offer = 5, retry = 7, stay = 8, small = 9
let castIt = 6
private let saysNext = 2, saysFailed = 3
private let episodes = 4

func press(_ what: Int) { tell_player(Int32(what)) }

private func clock(_ s: Int) -> String { s >= 3600 ? String(format: "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60) : String(format: "%d:%02d", s / 60, s % 60) }

struct PlayerView: View {
    @ObservedObject var model: Model

    var body: some View {
        if let film = model.film {
            GeometryReader { g in
                let tall = g.size.height > g.size.width
                ZStack {
                    if !film.cast.isEmpty { away(film) }
                    if !film.cast.isEmpty, tall, film.says == 0 { remote(film, min(g.size.width, 640) - 40).touched() } else { over(film, tall, narrow: g.size.width < 500) }
                    if film.open >= 0 { panel(film, tall, g.size) }
                    Over(model: model).padding(.bottom, film.offer.isEmpty ? 0 : film.up ? 128 : 68) // (over that button)
                }
            }
            .foregroundStyle(.white).tint(accent).preferredColorScheme(.dark)
            .onPreferenceChange(Buttons.self) { OverFilm.buttons = $0 }
        }
    }

    // ---- over the film

    @ViewBuilder private func over(_ film: Playing, _ tall: Bool, narrow: Bool) -> some View {
        let seen = film.up || film.says != 0
        LinearGradient(stops: [.init(color: .black.opacity(0.6), location: 0), .init(color: .black.opacity(0.12), location: 0.4), .init(color: .black.opacity(0.72), location: 1)], startPoint: .top, endPoint: .bottom)
            .ignoresSafeArea().allowsHitTesting(false).opacity(seen ? 1 : 0).animation(.easeInOut(duration: 0.25), value: seen)
        if film.waits, film.says == 0 { ProgressView().controlSize(.large).allowsHitTesting(false) }
        ZStack {
            if seen {
                VStack(spacing: 0) {
                    top(film, narrow)
                    if narrow { names(film).frame(maxWidth: .infinity, alignment: .leading).padding(.top, 12) }
                    Spacer(minLength: 0)
                    if film.says == 0 {
                        if !film.cast.isEmpty, !film.note.isEmpty { Text(film.note).font(.subheadline).padding(.bottom, 8).allowsHitTesting(false) }
                        if film.length > 0 { Scrub(film: film, name: model.word(.place)).touched() }
                    }
                }
                .transition(.opacity)
                if film.says != 0 { says(film) } else if !film.waits { trio(film).transition(.opacity) }
            }
            if !film.offer.isEmpty {
                Button { press(offer) } label: { Text(film.offer).font(.headline).foregroundStyle(.black).padding(.horizontal, 22).frame(height: 48).background(.white, in: Capsule()) }
                    .buttonStyle(Pressed()).touched().padding(.bottom, film.up ? 76 : 16)
                    .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottomTrailing)
            }
        }
        .padding(.horizontal, 20).padding(.vertical, 12)
        .padding(.trailing, film.open >= 0 && !tall ? 340 : 0)
        .animation(.easeInOut(duration: 0.25), value: seen)
    }

    /** What plays: between the buttons, or under them where there's no room for it. */
    private func names(_ film: Playing) -> some View {
        VStack(alignment: .leading, spacing: 1) {
            if film.says == 0 {
                Text(film.title).font(.headline).lineLimit(1).accessibilityAddTraits(.isHeader)
                if !film.label.isEmpty { Text(film.label).font(.subheadline).foregroundStyle(.white.opacity(0.85)).lineLimit(1) }
            }
        }
        .allowsHitTesting(false)
    }

    private func top(_ film: Playing, _ narrow: Bool) -> some View {
        HStack(spacing: 12) {
            round("xmark", model.word(.back)) { press(back) }
            if !narrow { names(film) }
            Spacer(minLength: 0)
            round("airplayvideo", model.word(.toTv), lit: !film.cast.isEmpty) { press(castIt) }
            if film.says == 0 {
                if film.cast.isEmpty, !film.waits, AVPictureInPictureController.isPictureInPictureSupported() { round("pip.enter", model.word(.smallWindow)) { press(small) } }
                if let its = film.lists.first(where: { $0.id == episodes }) { round("list.bullet", its.name) { tell_list(Int32(episodes)) } }
                if film.next { round("forward.end.fill", model.word(.nextEpisode)) { press(next) } }
                if let first = film.lists.first(where: { $0.id != episodes }) { round("slider.horizontal.3", model.word(.soundAndPicture)) { tell_list(film.open >= 0 && film.open != episodes ? -1 : Int32(first.id)) } }
            }
        }
    }

    private func round(_ icon: String, _ name: String, _ size: CGFloat = 44, _ font: Font = .body.weight(.semibold), lit: Bool = false, _ does: @escaping () -> Void) -> some View {
        Button(action: does) { Image(systemName: icon).font(font).foregroundStyle(lit ? accent : .white).frame(width: size, height: size).modifier(Glassy(shape: Circle(), pressed: true)).contentShape(Circle()) }
            .buttonStyle(.plain).accessibilityLabel(name).touched()
    }

    private func trio(_ film: Playing) -> some View {
        HStack(spacing: 30) {
            if film.length > 0 { round("gobackward.10", model.word(.earlier), 56, .title2) { press(earlier) } }
            round(film.paused ? "play.fill" : "pause.fill", model.word(film.paused ? .play : .pause), 80, .largeTitle) { press(pause) }
            if film.length > 0 { round("goforward.10", model.word(.later), 56, .title2) { press(later) } }
        }
    }

    /** What's there in place of the film: the next episode is about to begin, or it broke off. */
    private func says(_ film: Playing) -> some View {
        VStack(spacing: 14) {
            Text(film.head).font(.title.bold()).lineLimit(3).accessibilityAddTraits(.isHeader)
            if !film.note.isEmpty { Text(film.note).font(.body) }
            if film.says == saysNext || film.says == saysFailed {
                Button { press(retry) } label: { Text(model.word(film.says == saysNext ? .playNow : .again)).font(.headline).foregroundStyle(.black).padding(.horizontal, 26).frame(height: 50).background(.white, in: Capsule()) }.buttonStyle(Pressed()).touched()
            } else { ProgressView().controlSize(.large) }
        }
        .multilineTextAlignment(.center).frame(maxWidth: 560)
    }

    // ---- while it's on a TV

    private func away(_ film: Playing) -> some View {
        GeometryReader { g in
            Picture(film.picture, g.size).id("\(film.picture) \(g.size)").blur(radius: 50).overlay(Color.black.opacity(0.55))
        }
        .background(.black).clipped().ignoresSafeArea().allowsHitTesting(false).accessibilityHidden(true)
    }

    private func remote(_ film: Playing, _ wide: CGFloat) -> some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 22) {
                HStack {
                    round("xmark", model.word(.back)) { press(back) }
                    Spacer()
                    Button { press(castIt) } label: { Label(film.cast, systemImage: "airplayvideo").font(.subheadline.weight(.semibold)).foregroundStyle(accent).lineLimit(1).frame(minHeight: 44) }
                }
                Picture(film.picture, CGSize(width: wide, height: wide * 9 / 16)).id(film.picture).clipShape(RoundedRectangle(cornerRadius: 22, style: .continuous)).accessibilityHidden(true)
                VStack(alignment: .leading, spacing: 4) {
                    Text(film.title).font(.title2.bold()).lineLimit(3).accessibilityAddTraits(.isHeader)
                    if !film.label.isEmpty { Text(film.label).foregroundStyle(.secondary) }
                    // (the subtitles aren't on the TV)
                    if !film.subs.isEmpty { Text(film.subs).padding(.top, 6) } else if !film.note.isEmpty { Text(film.note).font(.subheadline).foregroundStyle(.secondary).padding(.top, 6) }
                }
                if film.length > 0 { Scrub(film: film, name: model.word(.place)) }
                Group { if film.waits { ProgressView().controlSize(.large).frame(height: 80) } else { trio(film) } }.frame(maxWidth: .infinity)
                if !film.offer.isEmpty { Button { press(offer) } label: { Text(film.offer).font(.headline).foregroundStyle(.black).frame(maxWidth: .infinity).frame(height: 50).background(.white, in: Capsule()) }.buttonStyle(Pressed()) }
                LazyVGrid(columns: [GridItem(.flexible(), spacing: 10), GridItem(.flexible())], spacing: 10) {
                    ForEach(film.lists) { it in tile(it.name, it.now) { tell_list(Int32(it.id)) } }
                    if film.next { tile(model.word(.nextEpisode), "") { press(next) } }
                }
            }
            .frame(maxWidth: 600).padding(.horizontal, 20).padding(.vertical, 8).frame(maxWidth: .infinity)
        }
    }

    private func tile(_ name: String, _ now: String, _ does: @escaping () -> Void) -> some View {
        Button(action: does) {
            VStack(alignment: .leading, spacing: 2) {
                if !now.isEmpty { Text(name).font(.footnote).foregroundStyle(.secondary) }
                Text(now.isEmpty ? name : now.prefix(1).uppercased() + now.dropFirst()).font(.callout.weight(.semibold)).lineLimit(1)
            }
            .padding(.horizontal, 14).frame(maxWidth: .infinity, minHeight: 62, alignment: .leading)
            .background(.white.opacity(0.12), in: RoundedRectangle(cornerRadius: 18, style: .continuous))
        }
        .buttonStyle(Pressed())
    }

    // ---- what there is to choose from

    /** Voices, subtitles and qualities by tabs; the episodes alone. */
    private func panel(_ film: Playing, _ tall: Bool, _ size: CGSize) -> some View {
        let tabs = film.lists.filter { $0.id != episodes }, shape = RoundedRectangle(cornerRadius: 28, style: .continuous)
        // (a scrolled list takes all it's given)
        let line = { (it: Playing.Row) -> CGFloat in it.more.isEmpty ? 44 : 50 }
        let high = 64 + film.rows.map(line).reduce(0, +) + (film.also.map { 38 + CGFloat($0.rows.count) * 44 } ?? 0)
        return VStack(spacing: 0) {
            HStack {
                if film.open != episodes, tabs.count > 1 {
                    Picker(model.word(.soundAndPicture), selection: Binding(get: { film.open }, set: { tell_list(Int32($0)) })) { ForEach(tabs) { Text($0.name).tag($0.id) } }.pickerStyle(.segmented).labelsHidden()
                } else {
                    Text(film.lists.first { $0.id == film.open }?.name ?? "").font(.headline).accessibilityAddTraits(.isHeader)
                    Spacer()
                }
                Button { tell_list(-1) } label: { Image(systemName: "xmark").font(.footnote.weight(.bold)).frame(width: 36, height: 44).contentShape(Rectangle()) }.buttonStyle(.plain).accessibilityLabel(model.word(.close))
            }
            .padding(.leading, 16).padding(.trailing, 8).padding(.top, 8)
            ScrollViewReader { to in
                ScrollView {
                    LazyVStack(spacing: 0) {
                        ForEach(film.rows.indices, id: \.self) { k in choice(film.rows[k], film.open, k).id(k) }
                        if let also = film.also {
                            Text(also.name).font(.footnote.weight(.semibold)).foregroundStyle(.secondary).frame(maxWidth: .infinity, alignment: .leading).padding(.horizontal, 20).padding(.top, 18).padding(.bottom, 4)
                            ForEach(also.rows.indices, id: \.self) { k in choice(also.rows[k], also.list, k, looks: !also.rows.contains { $0.on }).id(1000 + k) }
                        }
                    }
                    .padding(.bottom, 12)
                }
                .onAppear { if let now = film.rows.firstIndex(where: \.on), now > 4 { to.scrollTo(now, anchor: .center) } }
            }
            .id(film.open)
        }
        .frame(width: tall ? min(size.width - 24, 480) : 320, height: min(high, tall ? size.height * 0.55 : size.height - 84))
        .background(Color.black.opacity(0.45), in: shape).modifier(Glassy(shape: shape)).clipShape(shape).touched()
        .padding(.trailing, tall ? 0 : 20).padding(.top, tall ? 0 : 68).padding(.bottom, 12)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: tall ? .bottom : .topTrailing)
    }

    /** looks: how the subtitles look, where a press goes on to the next of its values. */
    private func choice(_ it: Playing.Row, _ list: Int, _ k: Int, looks: Bool = false) -> some View {
        Button { tell_row(Int32(list), Int32(k)) } label: {
            HStack(spacing: 10) {
                if !looks { Image(systemName: "checkmark").font(.subheadline.weight(.bold)).foregroundStyle(accent).opacity(it.on ? 1 : 0).frame(width: 20).accessibilityHidden(true) }
                VStack(alignment: .leading, spacing: 1) {
                    Text(it.name).fontWeight(it.on ? .semibold : .regular).lineLimit(2)
                    if !looks, !it.more.isEmpty { Text(it.more).font(.footnote).foregroundStyle(.secondary) }
                }
                Spacer(minLength: 0)
                if looks { Text(it.more).foregroundStyle(accent) }
            }
            .multilineTextAlignment(.leading).padding(.horizontal, looks ? 20 : 16).padding(.vertical, 6).frame(minHeight: 44).contentShape(Rectangle())
        }
        .buttonStyle(.plain).accessibilityAddTraits(it.on ? .isSelected : [])
    }
}

/** iOS 26's own glass, and before that its older material. */
private struct Glassy<S: Shape>: ViewModifier {
    let shape: S
    var pressed = false

    @ViewBuilder func body(content: Content) -> some View {
        if #available(iOS 26, *) { content.glassEffect(pressed ? .regular.interactive() : .regular, in: shape) } else { content.background(.ultraThinMaterial, in: shape) }
    }
}

private struct Scrub: View {
    let film: Playing, name: String
    @State private var to: Double? // where a finger has it, and then till the film is there
    @State private var held = false

    var body: some View {
        let at = min(to ?? Double(film.at), Double(film.length))
        VStack(spacing: 2) {
            Slider(value: Binding(get: { at }, set: {
                if Int($0) != Int(to ?? -1) { press(stay) }
                to = $0
            }), in: 0...Double(max(1, film.length))) { began in
                held = began
                if !began, let to { tell_seek(Int32(to)) }
            }
            .tint(.white).accessibilityLabel(name).accessibilityValue(clock(Int(at)))
            HStack {
                Text(clock(Int(at)))
                Spacer()
                if !film.ends.isEmpty, !held { Text(film.ends).foregroundStyle(.white.opacity(0.7)).padding(.trailing, 6) }
                Text("−" + clock(max(0, film.length - Int(at))))
            }
            .font(.footnote.weight(.medium)).monospacedDigit().allowsHitTesting(false)
        }
        .onChange(of: film.at) { _ in if !held { to = nil } }
    }
}
