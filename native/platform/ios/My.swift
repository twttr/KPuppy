import SwiftUI

/** What's kept on the device: pressed it plays, or its download pauses and goes on, a swipe or a held one's menu deletes it. */
struct KeptView: View {
    let kept: Kept
    @ObservedObject var model: Model

    var body: some View {
        List {
            ForEach(kept.all) { it in
                Button { tell_kept(Int32(it.id), 0) } label: { row(it) }
                    .listRowBackground(Color.clear)
                    .swipeActions(edge: .trailing) { delete(it) }
                    .contextMenu { delete(it) }
            }
            Text(kept.room).id(kept.room).font(.footnote).foregroundStyle(.secondary).listRowBackground(Color.clear).listRowSeparator(.hidden)
        }
        .listStyle(.plain).scrollContentBackground(.hidden)
    }

    private func delete(_ it: Download) -> some View {
        Button(role: .destructive) { tell_kept(Int32(it.id), 1) } label: { Label(model.word(.delete), systemImage: "trash") }.tint(.red)
    }

    private func row(_ it: Download) -> some View {
        HStack(spacing: 14) {
            Picture(it.picture, CGSize(width: 60, height: 90)).id(it.picture).clipShape(RoundedRectangle(cornerRadius: 8, style: .continuous)).accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 3) {
                Text(it.name).font(.body.weight(.semibold)).lineLimit(2)
                Text(it.about).font(.footnote).foregroundStyle(.secondary).lineLimit(2)
                Text(it.state).font(.footnote).foregroundStyle(.secondary)
                if !it.there || (1..<100).contains(it.part) { ProgressView(value: Double(it.part), total: 100).tint(accent).padding(.top, 4) }
            }
            Spacer(minLength: 0)
            if it.there { Image(systemName: "play.fill").foregroundStyle(accent).frame(width: 32).accessibilityHidden(true) }
            if it.paused >= 0 { Image(systemName: it.paused != 0 ? "arrow.down.circle" : "pause.circle").font(.title2).foregroundStyle(accent).frame(width: 32).accessibilityLabel(model.word(it.paused != 0 ? .resume : .pause)) }
        }
        .foregroundStyle(.white).contentShape(Rectangle())
    }
}

struct SettingsView: View {
    let settings: Settings
    @ObservedObject var model: Model
    @State private var sure: Int? // the row that asks whether one is sure

    var body: some View {
        List {
            if !settings.user.isEmpty {
                Section {
                    Label {
                        VStack(alignment: .leading, spacing: 2) {
                            Text(settings.user).font(.body.weight(.semibold))
                            if !settings.until.isEmpty { Text(settings.until).font(.footnote).foregroundStyle(.secondary) }
                        }
                    } icon: { Image(systemName: "person.crop.circle.fill").font(.title).foregroundStyle(accent) }
                }
            }
            ForEach(settings.rows) { it in
                Section {
                    row(it).confirmationDialog(it.sure, isPresented: Binding(get: { sure == it.id }, set: { if !$0 { sure = nil } }), titleVisibility: .visible) {
                        Button(it.sure, role: .destructive) { set(it, 0) }
                        Button(model.word(.cancel), role: .cancel) {}
                    } message: { Text(it.sureAbout) }
                } footer: { if !it.leaves { Text(it.about) } }
            }
        }
        .listStyle(.insetGrouped).scrollContentBackground(.hidden)
    }

    private func set(_ it: Setting, _ k: Int) { tell_setting(Int32(it.id), Int32(k)) }

    @ViewBuilder private func row(_ it: Setting) -> some View {
        if it.leaves {
            Button(it.name, role: .destructive) { sure = it.id }
        } else if it.waits { // not told yet by the cinema, which a press asks anew
            Button { set(it, 0) } label: {
                HStack {
                    Text(it.name).foregroundStyle(.white)
                    Spacer()
                    ProgressView()
                }
            }
        } else if it.isSwitch {
            Toggle(it.name, isOn: Binding(get: { it.now != 0 }, set: { if $0 != (it.now != 0) { if it.sure.isEmpty { set(it, 0) } else { sure = it.id } } })).tint(.green)
        } else {
            Picker(it.name, selection: Binding(get: { it.now }, set: { set(it, $0) })) { ForEach(it.options.indices, id: \.self) { Text(it.options[$0]).tag($0) } }.pickerStyle(.menu)
        }
    }
}
