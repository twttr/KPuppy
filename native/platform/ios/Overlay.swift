import SwiftUI
import UIKit

/** The rows and the system's own menu of tabs over what SDL draws, which is seen and touched where these have nothing. */
final class Overlay: UIView, UITabBarControllerDelegate, UIContextMenuInteractionDelegate {
    private(set) static var it: Overlay?
    private let model = Model()
    private let menu = UITabBarController()
    private var pages: [UIViewController] = []
    private lazy var titles = Titles(model)
    private var told = -1             // the tab the app says is open
    private var shows = false

    /* The menu of a held title */
    private var held: Held?
    private var mark: Spot.Mark?      // whose it is
    private var waits: (([UIMenuElement]) -> Void)?
    private var folders = 0           // how often they had come before they were asked for
    private var preview: UITargetedPreview?

    private static var root: UIViewController? { UIApplication.shared.delegate?.window??.rootViewController }

    static func take(_ json: Data) {
        guard let o = try? JSONSerialization.jsonObject(with: json) as? [String: Any] else { return }
        let bar = o["bar"] as? Bool ?? false, covers = o["covers"] as? Bool ?? false
        if it == nil {
            guard bar || covers || o["film"] != nil, let root else { return }
            it = Overlay(in: root)
        }
        it?.take(o, bar: bar, covers: covers)
        if let it, let root { OverFilm.take(o, it.model, in: root) }
    }

    static func take(_ n: Int, _ image: CGImage?) { Shot.take(n, image) }

    private init(in root: UIViewController) {
        super.init(frame: root.view.bounds)
        autoresizingMask = [.flexibleWidth, .flexibleHeight]
        overrideUserInterfaceStyle = .dark
        pages = (0..<4).map { i in
            let p = UIHostingController(rootView: Rows(model: model, tab: i))
            p.view.backgroundColor = .clear
            p.view.addInteraction(UIContextMenuInteraction(delegate: self))
            return p
        }
        menu.delegate = self
        menu.view.backgroundColor = .clear
        menu.view.tintColor = UIColor(accent)
        root.addChild(menu)
        menu.view.frame = bounds
        menu.view.autoresizingMask = autoresizingMask
        addSubview(menu.view)
        root.view.addSubview(self) // (in the window itself no menu would open: it needs a controller above it)
        menu.didMove(toParent: root)
        titles.holds = self
        root.addChild(titles)
        titles.view.frame = bounds
        titles.view.autoresizingMask = autoresizingMask
        addSubview(titles.view)
        titles.didMove(toParent: root)
    }

    required init?(coder: NSCoder) { nil }

    // ---- what's told

    private static let icons = ["house.fill", "rectangle.stack.badge.play", "person.fill", "magnifyingglass"]
    private var names: [String] = []

    private func take(_ o: [String: Any], bar: Bool, covers: Bool) {
        let tab = o["tab"] as? Int ?? 0
        name(o["tabs"] as? [String] ?? [])
        let open = o["pages"] as? [Int] ?? []
        model.take(o, tab: tab, covers: covers, page: !open.isEmpty)
        titles.take(open, (o["page"] as? [String: Any]).map(TitlePage.init), Listed(o), o["title"] as? String ?? "", animated: shows)
        menu.view.accessibilityElementsHidden = !open.isEmpty
        backgroundColor = covers ? .black : .clear // (else the drawn screen that was there shows through as the rows fade in)
        if tab != told, pages.indices.contains(tab) {
            told = tab
            if menu.selectedIndex != tab { menu.selectedIndex = tab }
        }
        if (bar || covers) != shows {
            shows = bar || covers
            isHidden = false
            UIView.animate(withDuration: 0.2) { self.alpha = self.shows ? 1 : 0 } completion: { _ in self.isHidden = !self.shows }
        }
        held = (o["held"] as? [String: Any]).map(Held.init)
        showHeld()
    }

    private func name(_ all: [String]) {
        guard all != names, all.count == pages.count else { return } // (the language can be changed)
        names = all
        if #available(iOS 18, *) {
            menu.tabs = pages.enumerated().map { i, page in
                i == 3 ? UISearchTab { _ in page } : UITab(title: all[i], image: UIImage(systemName: Overlay.icons[i]), identifier: "\(i)") { _ in page }
            }
            menu.tabs[3].title = all[3]
        } else {
            for (i, page) in pages.enumerated() { page.tabBarItem = UITabBarItem(title: all[i], image: UIImage(systemName: Overlay.icons[i]), tag: i) }
            menu.viewControllers = pages
        }
        if pages.indices.contains(told) { menu.selectedIndex = told }
    }

    // ---- touched

    override func hitTest(_ at: CGPoint, with event: UIEvent?) -> UIView? {
        guard shows, let v = super.hitTest(at, with: event) else { return nil }
        if model.busy { return self }
        if v.isDescendant(of: titles.view) { return v }
        // the menu's own; all else is the rows', or what's drawn under them
        let page = pages.first { v.isDescendant(of: $0.view) || $0.view.isDescendant(of: v) }
        return page == nil && v !== self || model.open != nil ? v : nil
    }

    // What these leave unused would go on to the view they lie in, which is SDL's, and be a finger on what's drawn.
    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) {}
    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) {}
    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) {}
    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) {}

    private func chosen(_ i: Int) -> Bool {
        if scene_to_tab(Int32(i)) != 0 {
            told = i
            return true
        }
        if model.open == i { model.toTop += 1 }
        return false
    }

    @available(iOS 18, *)
    func tabBarController(_ c: UITabBarController, shouldSelectTab tab: UITab) -> Bool { c.tabs.firstIndex(of: tab).map(chosen) ?? false }

    func tabBarController(_ c: UITabBarController, shouldSelect page: UIViewController) -> Bool {
        if #available(iOS 18, *) { return true } // (it's asked too, after the one above)
        return pages.firstIndex(of: page).map(chosen) ?? false
    }

    private func show(_ a: UIAlertController) {
        guard let root = Overlay.root, root.presentedViewController == nil else { return }
        a.view.tintColor = UIColor(accent)
        if let from = a.popoverPresentationController, let mark {
            from.sourceView = mark
            from.sourceRect = mark.bounds
        }
        root.present(a, animated: true)
    }

    func nameFolder() {
        let a = UIAlertController(title: model.word(.newFolder), message: nil, preferredStyle: .alert)
        a.addTextField {
            $0.placeholder = self.model.word(.folderName)
            $0.autocapitalizationType = .sentences
        }
        a.addAction(UIAlertAction(title: model.word(.cancel), style: .cancel))
        a.addAction(UIAlertAction(title: model.word(.create), style: .default) { [weak a] _ in scene_folder(a?.textFields?.first?.text ?? "") })
        show(a)
    }

    // ---- held

    func contextMenuInteraction(_ its: UIContextMenuInteraction, configurationForMenuAtLocation at: CGPoint) -> UIContextMenuConfiguration? {
        guard model.open != nil, !model.busy, let page = its.view, let mark = Overlay.mark(page, page.convert(at, to: nil)), let cell = mark.cell, cell.id > 0 else { return nil }
        self.mark = mark
        held = nil
        folders = -1
        preview = lifted(mark, in: page)
        tell_hold(Int32(mark.strip), Int32(cell.k), Int32(cell.id))
        return UIContextMenuConfiguration(identifier: nil, previewProvider: nil) { _ in
            UIMenu(title: cell.name, children: [UIDeferredMenuElement.uncached { done in
                self.waits = done
                self.showHeld()
            }])
        }
    }

    private static func mark(_ v: UIView, _ at: CGPoint) -> Spot.Mark? {
        if let m = v as? Spot.Mark { return m.bounds.contains(m.convert(at, from: nil)) ? m : nil }
        for s in v.subviews.reversed() { if let m = mark(s, at) { return m } }
        return nil
    }

    /** Only the picture rises, not the whole screen the interaction is on. */
    private func lifted(_ mark: Spot.Mark, in page: UIView) -> UITargetedPreview? {
        let all = mark.convert(mark.bounds, to: page)
        let its = CGRect(origin: all.origin, size: CGSize(width: min(all.width, mark.picture.width), height: min(all.height, mark.picture.height)))
        guard its.width > 0, let shot = page.resizableSnapshotView(from: its, afterScreenUpdates: false, withCapInsets: .zero) else { return nil }
        let how = UIPreviewParameters()
        how.backgroundColor = .clear
        how.visiblePath = UIBezierPath(roundedRect: CGRect(origin: .zero, size: its.size), cornerRadius: 16)
        return UITargetedPreview(view: shot, parameters: how, target: UIPreviewTarget(container: page, center: CGPoint(x: its.midX, y: its.midY)))
    }

    func contextMenuInteraction(_ its: UIContextMenuInteraction, configuration: UIContextMenuConfiguration, highlightPreviewForItemWithIdentifier id: NSCopying) -> UITargetedPreview? { preview }
    func contextMenuInteraction(_ its: UIContextMenuInteraction, configuration: UIContextMenuConfiguration, dismissalPreviewForItemWithIdentifier id: NSCopying) -> UITargetedPreview? { nil }

    func contextMenuInteraction(_ its: UIContextMenuInteraction, willPerformPreviewActionForMenuWith c: UIContextMenuConfiguration, animator: UIContextMenuInteractionCommitAnimating) {
        guard let mark, let cell = mark.cell else { return }
        animator.addCompletion { _ = scene_press(Int32(mark.strip), Int32(cell.k), Int32(cell.id)) }
    }

    /** Of page.h. */
    private static let foldersLine = 3, removeLine = 10
    private static let lineIcons = [0: "play", 1: "arrow.counterclockwise", 3: "bookmark", 4: "bell", 5: "eye", 10: "trash"]

    /** What has been told of the held title since: the lines of its menu, or the folders to choose from. */
    private func showHeld() {
        guard let held else { return }
        if held.known, let done = waits {
            waits = nil
            done(held.does.map(line))
        }
        guard folders >= 0, held.times != folders else { return }
        folders = -1
        let a = UIAlertController(title: held.name, message: model.word(.bookmark), preferredStyle: .actionSheet)
        for (k, f) in held.folders.enumerated() {
            a.addAction(UIAlertAction(title: f.id != 0 ? "✓  \(f.name)" : f.name, style: .default) { _ in tell_folder(Int32(k)) })
        }
        a.addAction(UIAlertAction(title: model.word(.cancel), style: .cancel))
        show(a)
    }

    private func line(_ it: Part) -> UIMenuElement {
        let a = UIAction(title: it.name, image: UIImage(systemName: Overlay.lineIcons[it.id] ?? "circle")) { _ in
            if it.id == Overlay.foldersLine { self.folders = self.held?.times ?? 0 }
            tell_do(Int32(it.id))
        }
        guard it.id == Overlay.removeLine else { return a }
        a.attributes = .destructive // it can't be taken back, so it's asked for twice
        a.subtitle = model.word(.marksGo)
        return UIMenu(title: it.name, image: a.image, options: .destructive, children: [a])
    }
}

// ---- for C (bridge.h)

// (as a String what was cut in the middle of a letter is mended)
@_cdecl("look_show")
func lookShow(_ json: UnsafePointer<CChar>) { Overlay.take(Data(String(cString: json).utf8)) }

@_cdecl("look_picture")
func lookPicture(_ n: Int32, _ image: UnsafeRawPointer?) { Overlay.take(Int(n), image.map { Unmanaged<CGImage>.fromOpaque($0).takeUnretainedValue() }) }
