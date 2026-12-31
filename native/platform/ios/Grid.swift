import SwiftUI

/** Titles in a grid: the catalogue with its filters, the search, the channels, or a whole list. */
struct GridView<Head: View>: View {
    let grid: Grid
    @ObservedObject var model: Model
    @ViewBuilder var head: Head // what's over the titles and moves with them
    @Environment(\.horizontalSizeClass) private var width

    var body: some View {
        let large = width == .regular, pad: CGFloat = large ? 32 : 16, gap: CGFloat = large ? 16 : 12
        GeometryReader { g in
            let room = max(g.size.width - 2 * pad, 104), across = max(floor((room + gap) / ((large ? 136 : 104) + gap)), 1), cell = floor((room - gap * (across - 1)) / across)
            ScrollViewReader { to in
                ScrollView {
                    LazyVStack(alignment: .leading, spacing: 20) {
                        VStack(alignment: .leading, spacing: 20) { head }.id("top")
                        if !grid.filters.isEmpty { Filters(filters: grid.filters, pad: pad) }
                        LazyVGrid(columns: Array(repeating: GridItem(.fixed(cell), spacing: gap, alignment: .top), count: Int(across)), alignment: .leading, spacing: 18) {
                            ForEach(grid.cells, id: \.k) { it in
                                Button { _ = scene_press(-1, Int32(it.k), Int32(it.id)) } label: { if grid.channels { channel(it, cell) } else { title(it, cell) } }.buttonStyle(Pressed())
                                    .background(Spot(strip: -1, cell: it, picture: CGSize(width: cell, height: cell * 3 / 2)))
                            }
                        }
                        .padding(.horizontal, pad)
                        foot
                    }
                    .padding(.vertical, 12)
                }
                .onChange(of: grid.times) { _ in to.scrollTo("top", anchor: .bottom) }
                .onChange(of: model.toTop) { _ in withAnimation { to.scrollTo("top", anchor: .bottom) } }
            }
        }
    }

    private func title(_ it: Cell, _ width: CGFloat) -> some View {
        VStack(alignment: .leading, spacing: 0) {
            Poster(cell: it, size: CGSize(width: width, height: width * 3 / 2))
            Text(it.name).font(.footnote.weight(.semibold)).lineLimit(2).padding(.top, 6).accessibilityHidden(true)
            Text(it.note).font(.footnote).foregroundStyle(.secondary).lineLimit(1)
        }
        .multilineTextAlignment(.leading).frame(width: width, alignment: .leading)
    }

    private func channel(_ it: Cell, _ width: CGFloat) -> some View {
        VStack(spacing: 8) {
            Picture(it.picture, CGSize(width: 72, height: 72)).id(it.picture).clipShape(RoundedRectangle(cornerRadius: 10, style: .continuous))
            Text(it.name).font(.footnote.weight(.semibold)).lineLimit(2).multilineTextAlignment(.center)
        }
        .padding(12).frame(width: width, height: 148, alignment: .top).background(Color(white: 0.11), in: RoundedRectangle(cornerRadius: 18, style: .continuous))
    }

    /** The next page comes as it's neared; or what there is to say. */
    @ViewBuilder private var foot: some View {
        if grid.waits || grid.more {
            ProgressView().controlSize(.large).padding(24).frame(maxWidth: .infinity).id(grid.cells.count).onAppear { if grid.more { tell_more() } }
        } else if !grid.empty.isEmpty || grid.failed {
            VStack(spacing: 16) {
                Text(grid.empty).foregroundStyle(.secondary).multilineTextAlignment(.center)
                if grid.failed { Button(model.word(.again)) { tell_more() }.buttonStyle(.bordered).buttonBorderShape(.capsule) }
            }
            .padding(24).frame(maxWidth: .infinity)
        }
    }
}

private struct Filters: View {
    let filters: [Filter], pad: CGFloat
    private static let sort = 6 // of catalogue.h

    var body: some View {
        ScrollView(.horizontal, showsIndicators: false) {
            HStack(spacing: 8) {
                ForEach(filters) { it in
                    let on = it.now != 0 && it.id != Filters.sort
                    Menu {
                        Picker("", selection: Binding(get: { it.now }, set: { tell_filter(Int32(it.id), Int32($0)) })) { ForEach(it.options.indices, id: \.self) { Text(it.options[$0]).tag($0) } }
                    } label: {
                        HStack(spacing: 5) {
                            Text(it.name)
                            Image(systemName: "chevron.down").font(.caption2.weight(.bold))
                        }
                        .font(.subheadline.weight(.medium)).foregroundStyle(on ? .black : .white).padding(.horizontal, 14).frame(minHeight: 38).background(on ? .white : Color(white: 0.17), in: Capsule())
                    }
                }
            }
            .padding(.horizontal, pad)
        }
    }
}

/** The search has the system's own field; with nothing typed there's what was looked for lately, and the genres. */
struct SearchView: View {
    @Environment(\.horizontalSizeClass) private var width
    let shown: Shown, grid: Grid
    @ObservedObject var model: Model
    @State private var words: String

    init(shown: Shown, grid: Grid, model: Model) {
        self.shown = shown
        self.grid = grid
        self.model = model
        _words = State(initialValue: grid.looked)
    }

    var body: some View {
        NavigationStack {
            GridView(grid: grid, model: model) { if grid.looked.isEmpty { before } }
                .navigationTitle(shown.title)
                .searchable(text: $words, placement: .navigationBarDrawer(displayMode: .always), prompt: model.word(.hint))
                .autocorrectionDisabled()
        }
        .onChange(of: words) { tell_search($0) }
    }

    @ViewBuilder private var before: some View {
        if !grid.searched.isEmpty {
            VStack(alignment: .leading, spacing: 4) {
                Text(model.word(.searched)).font(.title2.bold()).accessibilityAddTraits(.isHeader)
                ForEach(grid.searched, id: \.self) { it in
                    Button { words = it } label: {
                        Label(it, systemImage: "clock.arrow.circlepath").foregroundStyle(.white, accent).frame(maxWidth: .infinity, minHeight: 48, alignment: .leading).contentShape(Rectangle())
                    }
                    .buttonStyle(Pressed())
                }
            }
            .padding(.horizontal, width == .regular ? 32 : 16)
        }
        ForEach(shown.rows) { row in
            VStack(alignment: .leading, spacing: 12) {
                Text(row.name).font(.title2.bold()).accessibilityAddTraits(.isHeader)
                LazyVGrid(columns: [GridItem(.adaptive(minimum: 150), spacing: 12)], spacing: 12) {
                    ForEach(row.cells, id: \.k) { it in
                        Button { _ = scene_press(Int32(row.id), Int32(it.k), Int32(it.id)) } label: {
                            Text(it.name).font(.body.weight(.semibold)).lineLimit(2).padding(.horizontal, 14).frame(maxWidth: .infinity, minHeight: 56, alignment: .leading)
                                .background(Color(white: 0.13), in: RoundedRectangle(cornerRadius: 16, style: .continuous))
                        }
                        .buttonStyle(Pressed())
                    }
                }
            }
            .padding(.horizontal, width == .regular ? 32 : 16)
        }
    }
}

/** What lies over the rows, but for a title's page. */
final class ListModel: ObservableObject {
    @Published var list: Listed
    init(_ list: Listed) { self.list = list }
}

struct ListView: View {
    @ObservedObject var its: ListModel
    @ObservedObject var model: Model

    var body: some View {
        ZStack {
            Color.black.ignoresSafeArea()
            switch its.list {
            case .grid(let it): GridView(grid: it, model: model) { EmptyView() }
            case .kept(let it): KeptView(kept: it, model: model)
            case .settings(let it): SettingsView(settings: it, model: model)
            }
            Over(model: model)
        }
        .tint(accent).preferredColorScheme(.dark)
    }
}
