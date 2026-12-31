import SwiftUI

/** The rows of one of the menu's parts. What's in them is the model's. */

let accent = Color(red: 1, green: 0.604, blue: 0.463)

/** Of app.h. */
private let myPart = 6, keptPart = 7, settingsPart = 8

struct Rows: View {
    @ObservedObject var model: Model
    let tab: Int
    @Environment(\.horizontalSizeClass) private var width

    var body: some View {
        let open = model.open == tab
        ZStack {
            if open {
                Color.black.ignoresSafeArea()
                Group {
                    if let grid = shown.grid, grid.search { SearchView(shown: shown, grid: grid, model: model) }
                    else if large { part }
                    else {
                        NavigationStack {
                            part.navigationTitle(shown.title).toolbar {
                                ToolbarItem(placement: .navigationBarTrailing) { if tab == 0 { Button { scene_part(Int32(myPart)) } label: { Image(systemName: "person.fill") }.tint(.white).accessibilityLabel(model.tabs[2].title) } }
                            }
                        }
                    }
                }
                .id(shown.part)
                Over(model: model)
            }
        }
        .animation(.easeOut(duration: 0.2), value: open)
        .tint(accent)
        .preferredColorScheme(.dark)
    }

    @ViewBuilder private var part: some View { if let grid = shown.grid { GridView(grid: grid, model: model) { head } } else { rows } }

    private var rows: some View {
        ScrollViewReader { to in
            ScrollView {
                LazyVStack(alignment: .leading, spacing: 24) {
                    VStack(alignment: .leading, spacing: 24) { head }.id("top")
                    if !shown.links.isEmpty { links }
                    ForEach(shown.rows) { StripView(strip: $0, large: large, pad: pad, all: model.word(.all), play: model.word(.play)) }
                }
                .padding(.top, large || !shown.beside.isEmpty ? 12 : -12).padding(.bottom, 12) // (an empty head has its spacing all the same)
            }
            .onChange(of: model.toTop) { _ in withAnimation { to.scrollTo("top", anchor: .bottom) } }
        }
    }

    private var shown: Shown { model.tabs[tab] }
    private var large: Bool { width == .regular }
    private var pad: CGFloat { large ? 32 : 16 }

    @ViewBuilder private var head: some View {
        // (on an iPad the menu lies where the system's bar would have it)
        if large { HStack {
            Text(shown.title).font(.largeTitle.bold()).accessibilityAddTraits(.isHeader)
            Spacer()
            if tab == 0 { Account(name: model.tabs[2].title) }
        }
        .padding(.horizontal, pad) }
        if !shown.beside.isEmpty {
            Picker(shown.title, selection: Binding(get: { shown.part }, set: { if $0 != shown.part { scene_part(Int32($0)) } })) {
                ForEach(shown.beside) { Text($0.name).tag($0.id) }
            }
            .pickerStyle(.segmented).frame(maxWidth: 560).padding(.horizontal, pad)
        }
    }

    private var links: some View {
        VStack(spacing: 0) {
            ForEach(shown.links) { it in
                Button { scene_part(Int32(it.id)) } label: {
                    HStack(spacing: 14) {
                        Image(systemName: it.id == keptPart ? "arrow.down.circle" : it.id == settingsPart ? "gearshape" : "arrow.left.arrow.right").foregroundStyle(accent).frame(width: 28)
                        Text(it.name)
                        Spacer()
                        Image(systemName: "chevron.right").font(.footnote.weight(.semibold)).foregroundStyle(.tertiary)
                    }
                    .padding(.horizontal, 16).frame(minHeight: 50).contentShape(Rectangle())
                }
                .buttonStyle(Pressed())
                if it.id != shown.links.last?.id { Divider().padding(.leading, 58) }
            }
        }
        .background(Color(white: 0.11), in: RoundedRectangle(cornerRadius: 22, style: .continuous))
        .frame(maxWidth: 560).padding(.horizontal, pad)
    }

}

/** What's said, or awaited, over a screen. */
struct Over: View {
    @ObservedObject var model: Model

    @ViewBuilder var body: some View {
        if !model.said.isEmpty {
            Text(model.said).font(.subheadline.weight(.semibold)).multilineTextAlignment(.center).padding(.horizontal, 18).padding(.vertical, 12)
                .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 20, style: .continuous))
                .padding(20).frame(maxHeight: .infinity, alignment: .bottom).allowsHitTesting(false)
        }
        if model.busy {
            Color.black.opacity(0.4).ignoresSafeArea()
            ProgressView().controlSize(.large)
        }
    }
}

private struct Account: View {
    let name: String

    var body: some View {
        let open = { scene_part(Int32(myPart)) }
        let icon = Image(systemName: "person.fill").font(.body.weight(.semibold))
        if #available(iOS 26, *) {
            Button(action: open) { icon.frame(width: 44, height: 44).glassEffect(.regular.interactive(), in: .circle) }.buttonStyle(.plain).accessibilityLabel(name)
        } else {
            Button(action: open) { icon.frame(width: 44, height: 44).background(.regularMaterial, in: Circle()) }.buttonStyle(.plain).accessibilityLabel(name)
        }
    }
}

struct Pressed: ButtonStyle {
    func makeBody(configuration: Configuration) -> some View {
        configuration.label.scaleEffect(configuration.isPressed ? 0.97 : 1).opacity(configuration.isPressed ? 0.8 : 1).animation(.easeOut(duration: 0.15), value: configuration.isPressed)
    }
}

private struct StripView: View {
    let strip: Strip, large: Bool, pad: CGFloat, all: String, play: String

    var body: some View {
        let poster = CGSize(width: large ? 136 : 116, height: large ? 204 : 174), frame = CGSize(width: large ? 340 : 300, height: large ? 191 : 169)
        VStack(alignment: .leading, spacing: 10) {
            if strip.whole {
                Button { scene_all(Int32(strip.id)) } label: {
                    HStack(spacing: 4) {
                        name
                        Image(systemName: "chevron.right").font(.subheadline.weight(.bold)).foregroundStyle(.secondary)
                    }
                }
                .buttonStyle(.plain).accessibilityHint(all).padding(.horizontal, pad)
            } else { name.padding(.horizontal, pad) }
            ScrollView(.horizontal, showsIndicators: false) {
                LazyHStack(alignment: .top, spacing: large ? 16 : 12) {
                    if strip.waits {
                        ForEach(0..<4, id: \.self) { _ in
                            RoundedRectangle(cornerRadius: 14, style: .continuous).fill(Color(white: 0.11)).frame(width: strip.wide ? frame.width : poster.width, height: strip.wide ? frame.height : poster.height)
                        }
                    }
                    ForEach(strip.cells, id: \.k) { cell in
                        Button { press(cell) } label: {
                            if strip.wide { Begun(cell: cell, size: frame) }
                            else if cell.id < 0 && cell.picture.isEmpty { Tile(cell: cell) }
                            else { Poster(cell: cell, size: poster) }
                        }
                        .buttonStyle(Pressed()).background(Spot(strip: strip.id, cell: cell, picture: strip.wide ? frame : poster))
                        .overlay(alignment: .topLeading) {
                            if strip.wide {
                                Button { scene_play(Int32(strip.id), Int32(cell.k), Int32(cell.id)) } label: { Color.clear.frame(width: 64, height: 64).contentShape(Rectangle()) }
                                    .buttonStyle(.plain).padding(.top, frame.height - 64).accessibilityLabel("\(play): \(cell.name)")
                            }
                        }
                    }
                }
                .padding(.horizontal, pad)
            }
            .id(strip.waits) // (else the lazy row goes on showing the places that stood for its cards)
        }
    }

    private var name: some View { Text(strip.name).font(.title2.bold()).accessibilityAddTraits(.isHeader) }

    private func press(_ cell: Cell) {
        if scene_press(Int32(strip.id), Int32(cell.k), Int32(cell.id)) != 0 { Overlay.it?.nameFolder() }
    }
}

private struct Begun: View {
    let cell: Cell, size: CGSize

    var body: some View {
        VStack(alignment: .leading, spacing: 0) {
            Picture(cell.picture, size).id(cell.picture).overlay {
                LinearGradient(stops: [.init(color: .clear, location: 0.5), .init(color: .black.opacity(0.6), location: 1)], startPoint: .top, endPoint: .bottom)
            }
            .overlay(alignment: .bottomLeading) {
                HStack(spacing: 12) {
                    play
                    if cell.done >= 0 {
                        Capsule().fill(.white.opacity(0.32)).frame(height: 4).overlay(alignment: .leading) {
                            GeometryReader { Capsule().fill(accent).frame(width: $0.size.width * CGFloat(cell.done) / 100) }
                        }
                    }
                }
                .padding(.leading, 12).padding(.trailing, 14).padding(.bottom, 12)
            }
            .clipShape(RoundedRectangle(cornerRadius: 18, style: .continuous))
            Text(cell.name).font(.body.weight(.semibold)).lineLimit(1).padding(.top, 8).padding(.horizontal, 2)
            Text(cell.note).font(.subheadline).foregroundStyle(.secondary).lineLimit(1).padding(.horizontal, 2)
        }
        .frame(width: size.width).accessibilityElement(children: .combine)
    }

    @ViewBuilder private var play: some View {
        let icon = Image(systemName: "play.fill").font(.system(size: 16)).foregroundStyle(.white).frame(width: 40, height: 40)
        // shortcut: not Glass itself, of which a whole row over moving pictures would cost frames; try it once the phone it's for has iOS 26
        icon.background(.ultraThinMaterial, in: Circle())
    }
}

struct Poster: View {
    let cell: Cell, size: CGSize

    var body: some View {
        Picture(cell.picture, size, named: cell.name).id(cell.picture).clipShape(RoundedRectangle(cornerRadius: 14, style: .continuous)).overlay(alignment: .topTrailing) {
            if cell.badge > 0 {
                Text("+\(cell.badge)").font(.footnote.bold()).foregroundStyle(.white).padding(.horizontal, 8).frame(minHeight: 24)
                    .background(Color(red: 0.851, green: 0.149, blue: 0.227), in: Capsule()).padding(8)
            }
        }
        .accessibilityElement(children: .ignore).accessibilityLabel(cell.badge > 0 ? "\(cell.name), +\(cell.badge)" : cell.name)
    }
}

private struct Tile: View {
    let cell: Cell

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(cell.name).font(.body.weight(.semibold)).lineLimit(2)
            if !cell.note.isEmpty { Text(cell.note).font(.subheadline).foregroundStyle(.secondary) }
        }
        .padding(.horizontal, 16).padding(.vertical, 12).frame(minWidth: 128, maxWidth: 220, minHeight: 72, alignment: .leading).fixedSize()
        .background(Color(white: 0.17), in: RoundedRectangle(cornerRadius: 18, style: .continuous))
    }
}

/** named: its name stands there till the picture has come. With another address or size it's to be another view (.id), as the shot is the view's own. */
struct Picture: View {
    private let size: CGSize, named: String?
    @StateObject private var shot: Shot

    init(_ url: String, _ size: CGSize, named: String? = nil) {
        self.size = size
        self.named = named
        _shot = StateObject(wrappedValue: Shot(url, size))
    }

    var body: some View {
        Color(white: 0.13).overlay(alignment: .topLeading) {
            if let image = shot.image { Image(uiImage: image).resizable().aspectRatio(contentMode: .fill).frame(width: size.width, height: size.height) }
            else if let named { Text(named).font(.subheadline).foregroundStyle(.secondary).multilineTextAlignment(.leading).padding(10) }
        }
        .frame(width: size.width, height: size.height).clipped()
        .onAppear { shot.want() }.onDisappear { shot.leave() }
    }
}

/** Tells the menu of a held title whose place a finger is on. It draws nothing and takes no touch. */
struct Spot: UIViewRepresentable {
    final class Mark: UIView {
        var strip = 0, cell: Cell?, picture = CGSize.zero
    }
    let strip: Int, cell: Cell, picture: CGSize

    func makeUIView(context: Context) -> Mark {
        let v = Mark()
        v.isUserInteractionEnabled = false
        return v
    }

    func updateUIView(_ v: Mark, context: Context) {
        v.strip = strip
        v.cell = cell
        v.picture = picture
    }
}
