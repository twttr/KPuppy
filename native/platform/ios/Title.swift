import SwiftUI

/** A title's page: on a phone one column, on a wide screen its episodes beside what it's about. */
struct TitleView: View {
    @ObservedObject var its: PageModel
    @ObservedObject var model: Model
    var passed: (Bool) -> Void = { _ in } // the name has gone up, out of sight
    @Environment(\.horizontalSizeClass) private var width
    @State private var chosen = -1        // the season; till one is chosen it's the next episode's
    @State private var folders = -1       // how often they had come before they were asked for
    @State private var showsFolders = false
    @State private var whole = false      // all of what it's about

    /** Of page.h. */
    static let play = 0, anew = 1, load = 2, toFolders = 3, follow = 4, seen = 5, good = 8
    static let episodePlay: Int32 = 0, episodeSeen: Int32 = 2, episodeSeason: Int32 = 3

    static func beside(_ width: CGFloat) -> Bool { width >= 900 }

    private var page: TitlePage { its.page }
    private var season: Int { page.seasons.indices.contains(chosen) ? chosen : page.episodes.indices.contains(page.next) ? page.episodes[page.next].season : 0 }

    var body: some View {
        GeometryReader { g in
            let whole = CGSize(width: g.size.width + g.safeAreaInsets.leading + g.safeAreaInsets.trailing, height: g.size.height + g.safeAreaInsets.top + g.safeAreaInsets.bottom)
            ZStack {
                Color.black.ignoresSafeArea()
                if TitleView.beside(whole.width) { two(whole) } else { one(whole, top: g.safeAreaInsets.top) }
                Over(model: model)
            }
        }
        .tint(accent)
        .preferredColorScheme(.dark)
        .onChange(of: page.times) { now in
            if folders >= 0, now != folders { showsFolders = true }
            folders = -1
        }
        .sheet(isPresented: $showsFolders) { FolderList(its: its, name: model.word(.bookmark)) }
        .background {
            Color.clear.sheet(isPresented: Binding(get: { page.offer != nil }, set: { if !$0 { tell_no_offer() } })) { OfferList(its: its) }
        }
    }

    // ---- as it lies

    private func one(_ whole: CGSize, top: CGFloat) -> some View {
        let hero = CGSize(width: whole.width, height: min(whole.width >= 600 ? 480 : 400, whole.height * 0.72)) // (on a phone's side the main button is in sight)
        let pad: CGFloat = width == .regular ? 32 : 16, aside = (whole.width - inner(whole)) / 2
        return ScrollViewReader { to in
            ScrollView {
                LazyVStack(alignment: .leading, spacing: 16) {
                    behind(hero, wide: false)
                        .overlay(alignment: .bottomLeading) { about(44).padding(.horizontal, pad + aside) }
                        .padding(.horizontal, -aside)
                        .background { GeometryReader { Color.clear.preference(key: Foot.self, value: $0.frame(in: .global).maxY) } }
                    VStack(alignment: .leading, spacing: 16) {
                        mainButton
                        actions
                        plot(.secondary)
                    }
                    .frame(maxWidth: 560, alignment: .leading).padding(.horizontal, pad)
                    beneath(pad, grid: false)
                }
                .padding(.bottom, 24)
            }
            .ignoresSafeArea(edges: .top)
            .onPreferenceChange(Foot.self) { passed($0 < top + 130) }
            .onChange(of: page.who) { who in if !who.isEmpty { withAnimation { to.scrollTo("likes", anchor: .bottom) } } }
        }
    }

    /** A phone on its side has the camera at one of them. */
    private func inner(_ whole: CGSize) -> CGFloat {
        let in_ = UIApplication.shared.delegate?.window??.safeAreaInsets ?? .zero
        return whole.width - in_.left - in_.right
    }

    private func two(_ whole: CGSize) -> some View {
        HStack(alignment: .bottom, spacing: 20) {
                ViewThatFits(in: .vertical) {
                    left
                    ScrollView(showsIndicators: false) { left }
                }
                .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .bottomLeading)
                if !page.episodes.isEmpty || !page.likes.isEmpty {
                    ScrollViewReader { to in
                        ScrollView {
                            LazyVStack(alignment: .leading, spacing: 14) { beneath(20, grid: page.episodes.isEmpty) }.padding(.vertical, 20)
                        }
                        .onChange(of: page.who) { who in if !who.isEmpty { withAnimation { to.scrollTo("likes", anchor: .bottom) } } }
                    }
                    .background(.ultraThinMaterial, in: RoundedRectangle(cornerRadius: 28, style: .continuous))
                    .clipShape(RoundedRectangle(cornerRadius: 28, style: .continuous))
                    .frame(maxWidth: .infinity).padding(.bottom, 4)
                }
            }
            .padding(.leading, 32).padding(.trailing, 20)
            .background { behind(whole, wide: true).ignoresSafeArea() } // (beside it, it would make the page as tall as the screen)
    }

    private var left: some View {
        VStack(alignment: .leading, spacing: 14) {
            about(68)
            plot(.primary)
            mainButton.frame(maxWidth: 340)
            actions.frame(maxWidth: 400)
        }
        .frame(maxWidth: 520, alignment: .leading).padding(.bottom, 12)
    }

    private struct Foot: PreferenceKey {
        static let defaultValue = -CGFloat.infinity // far up it's no longer there to tell
        static func reduce(value: inout CGFloat, nextValue: () -> CGFloat) { value = max(value, nextValue()) }
    }

    // ---- what it's about

    private func behind(_ size: CGSize, wide: Bool) -> some View {
        Picture(page.picture, size).id("\(page.picture) \(size)").overlay {
            if wide {
                LinearGradient(stops: [.init(color: .black.opacity(0.55), location: 0), .init(color: .clear, location: 0.6)], startPoint: .leading, endPoint: .trailing)
                LinearGradient(stops: [.init(color: .clear, location: 0.12), .init(color: .black, location: 0.84)], startPoint: .top, endPoint: .bottom)
            } else {
                LinearGradient(stops: [.init(color: .black.opacity(0.25), location: 0), .init(color: .clear, location: 0.3), .init(color: .clear, location: 0.45), .init(color: .black, location: 1)], startPoint: .top, endPoint: .bottom)
            }
        }
        .accessibilityHidden(true)
    }

    private func about(_ size: CGFloat) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            Text(page.name).font(.system(size: page.name.count > 24 ? 32 : size, weight: .heavy)).lineLimit(3).minimumScaleFactor(0.6).accessibilityAddTraits(.isHeader)
            Text(page.facts.joined(separator: " · ")).font(.subheadline).lineLimit(2)
            if !page.rates.isEmpty { Text(page.rates.joined(separator: "   ")).font(.subheadline.weight(.semibold)) }
        }
    }

    private var mainButton: some View {
        Button { tell_do(Int32(TitleView.play)) } label: {
            HStack(spacing: 10) {
                if let it = page.main {
                    Image(systemName: "play.fill")
                    Text(it.name).lineLimit(1).minimumScaleFactor(0.7)
                } else { ProgressView().tint(.black) }
            }
            .font(.body.weight(.semibold)).foregroundStyle(.black).padding(.horizontal, 16).frame(maxWidth: .infinity, minHeight: 54).background(.white, in: Capsule())
        }
        .buttonStyle(Pressed()).disabled(page.main == nil)
    }

    private var actions: some View {
        HStack(alignment: .top, spacing: 4) {
            ForEach(page.does) { it in
                Button { does(it.id) } label: { action(it.name, icon(it), it.on, it.id == TitleView.load && (0..<100).contains(page.got) ? page.got : nil) }.buttonStyle(Pressed())
            }
            if !page.votes.isEmpty {
                let mine = page.votes.first(where: \.on)
                Menu {
                    ForEach(page.votes) { it in
                        Button { tell_do(Int32(it.id)) } label: { Label(it.name, systemImage: it.id == TitleView.good ? "hand.thumbsup" : "hand.thumbsdown") }
                    }
                } label: { action(model.word(.rate), mine.map { $0.id == TitleView.good ? "hand.thumbsup.fill" : "hand.thumbsdown.fill" } ?? "hand.thumbsup", mine != nil, nil) }
            }
        }
        .frame(minHeight: 56, alignment: .top)
    }

    private func does(_ what: Int) {
        if what == TitleView.load { return tell_offer(-1) }
        if what == TitleView.toFolders { folders = page.times }
        tell_do(Int32(what))
    }

    private func icon(_ it: Does) -> String {
        switch it.id {
        case TitleView.load: return it.on ? "checkmark" : "arrow.down.to.line"
        case TitleView.toFolders: return it.on ? "bookmark.fill" : "bookmark"
        case TitleView.follow: return it.on ? "bell.fill" : "bell"
        default: return it.on ? "eye.fill" : "eye"
        }
    }

    private func action(_ name: String, _ icon: String, _ on: Bool, _ got: Int?) -> some View {
        VStack(spacing: 6) {
            Group {
                if let got { Text("\(got) %").font(.footnote.weight(.semibold)) } else { Image(systemName: icon).font(.system(size: 26)) }
            }
            .frame(height: 30)
            Text(name).font(.caption.weight(.medium)).lineLimit(2).multilineTextAlignment(.center)
        }
        .foregroundStyle(on ? accent : .white).frame(maxWidth: .infinity).contentShape(Rectangle())
    }

    /** Its beginning; pressed, all of it. */
    @ViewBuilder private func plot(_ style: HierarchicalShapeStyle) -> some View {
        if !page.plot.isEmpty {
            VStack(alignment: .leading, spacing: 8) {
                Text(page.plot).font(.subheadline).lineSpacing(3).lineLimit(whole ? nil : 4)
                if whole, !page.original.isEmpty { Text(page.original).font(.subheadline.weight(.semibold)) }
            }
            .foregroundStyle(style).contentShape(Rectangle())
            .onTapGesture { withAnimation { whole.toggle() } }.accessibilityAddTraits(.isButton)
        }
    }

    // ---- its episodes and what's like it

    @ViewBuilder private func beneath(_ pad: CGFloat, grid: Bool) -> some View {
        if !page.episodes.isEmpty {
            seasons.padding(.horizontal, pad).padding(.top, 8)
            ForEach(page.episodes.filter { $0.season == season }) { row($0).padding(.horizontal, pad) }
        }
        if !page.likes.isEmpty {
            Text(page.who.isEmpty ? model.word(.similar) : page.who).font(.title2.bold()).accessibilityAddTraits(.isHeader).padding(.horizontal, pad).padding(.top, 8)
            if grid {
                LazyVGrid(columns: [GridItem(.adaptive(minimum: 116), spacing: 12, alignment: .leading)], spacing: 12) { likes }.padding(.horizontal, pad).id("likes")
            } else {
                ScrollView(.horizontal, showsIndicators: false) { LazyHStack(spacing: 12) { likes }.padding(.horizontal, pad) }.id("likes")
            }
        }
    }

    private var likes: some View {
        ForEach(page.likes, id: \.id) { it in
            Button { tell_like(Int32(it.k), Int32(it.id)) } label: { Poster(cell: it, size: CGSize(width: 116, height: 174)) }.buttonStyle(Pressed())
        }
    }

    private var seasons: some View {
        HStack {
            Text(model.word(.episodes)).font(.title2.bold()).accessibilityAddTraits(.isHeader)
            Spacer()
            if page.seasons.indices.contains(season), !page.seasons[season].name.isEmpty {
                Menu {
                    Picker("", selection: Binding(get: { season }, set: { chosen = $0 })) { ForEach(page.seasons.indices, id: \.self) { Text(page.seasons[$0].name).tag($0) } }
                } label: {
                    HStack(spacing: 6) {
                        Text(page.seasons[season].name)
                        if page.seasons.count > 1 { Image(systemName: "chevron.down").font(.caption.weight(.bold)) }
                    }
                    .font(.subheadline.weight(.semibold)).foregroundStyle(.white).padding(.horizontal, 14).frame(minHeight: 36).background(Color(white: 0.17), in: Capsule())
                }
                .disabled(page.seasons.count < 2)
            }
        }
    }

    private func row(_ it: Episode) -> some View {
        HStack(spacing: 4) {
            Button { tell_episode(Int32(it.id), TitleView.episodePlay) } label: {
                HStack(spacing: 12) {
                    Picture(it.picture, CGSize(width: 128, height: 72)).id(it.picture).overlay(alignment: .bottom) {
                        if it.done >= 0 {
                            Capsule().fill(.white.opacity(0.32)).frame(width: 112, height: 4).overlay(alignment: .leading) { Capsule().fill(accent).frame(width: 112 * CGFloat(it.done) / 100) }.padding(.bottom, 7)
                        }
                    }
                    .clipShape(RoundedRectangle(cornerRadius: 10, style: .continuous))
                    VStack(alignment: .leading, spacing: 2) {
                        Text(it.name).font(.subheadline.weight(.semibold)).foregroundStyle(it.id == page.next ? accent : .white).lineLimit(3)
                        if !it.note.isEmpty { Text(it.note).font(.footnote).foregroundStyle(.secondary) }
                    }
                    .multilineTextAlignment(.leading)
                    Spacer(minLength: 0)
                }
                .contentShape(Rectangle())
            }
            .buttonStyle(Pressed())
            if page.loads {
                Button { tell_offer(Int32(it.id)) } label: {
                    Group {
                        if (0..<100).contains(it.got) { Text("\(it.got) %").font(.caption.weight(.semibold)).foregroundStyle(accent) }
                        else if it.got == 100 { Image(systemName: "checkmark").foregroundStyle(accent) }
                        else { Image(systemName: "arrow.down.to.line").foregroundStyle(.secondary) }
                    }
                    .frame(width: 44, height: 48).contentShape(Rectangle())
                }
                .buttonStyle(.plain).accessibilityLabel("\(model.word(.download)): \(it.name)")
            }
        }
        .contextMenu {
            Button { tell_episode(Int32(it.id), TitleView.episodePlay) } label: { Label(model.word(.play), systemImage: "play") }
            if page.loads { Button { tell_offer(Int32(it.id)) } label: { Label(model.word(.download), systemImage: "arrow.down.to.line") } }
            if page.marks { Button { tell_episode(Int32(it.id), TitleView.episodeSeen) } label: { Label(model.word(it.seen ? .unmark : .mark), systemImage: it.seen ? "eye.slash" : "eye") } }
            if page.seasons.indices.contains(it.season), !page.seasons[it.season].mark.isEmpty {
                Button { tell_episode(Int32(it.id), TitleView.episodeSeason) } label: { Label(page.seasons[it.season].mark, systemImage: "checklist") }
            }
        }
    }
}

// ---- over the page

private struct FolderList: View {
    @ObservedObject var its: PageModel
    let name: String

    var body: some View {
        Choice(name: name, lines: its.page.folders, press: tell_folder)
    }
}

private struct OfferList: View {
    @ObservedObject var its: PageModel

    var body: some View {
        Choice(name: its.page.offer?.name ?? "", lines: its.page.offer?.lines ?? [], press: tell_choose)
    }
}

/** Lines to choose from; those with an id other than 0 are ticked. None: they're awaited. */
private struct Choice: View {
    let name: String, lines: [Part], press: (Int32) -> Void

    var body: some View {
        NavigationStack {
            List(Array(lines.enumerated()), id: \.offset) { k, it in
                Button { press(Int32(k)) } label: {
                    HStack {
                        Text(it.name).foregroundStyle(.white)
                        Spacer()
                        if it.id != 0 { Image(systemName: "checkmark").foregroundStyle(accent) }
                    }
                }
            }
            .overlay { if lines.isEmpty { ProgressView() } }
            .navigationTitle(name).navigationBarTitleDisplayMode(.inline)
        }
        .presentationDetents([.medium, .large])
        .preferredColorScheme(.dark)
    }
}
