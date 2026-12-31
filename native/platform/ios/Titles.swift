import SwiftUI
import UIKit

/** A page's own part of what's told. */
final class PageModel: ObservableObject {
    @Published var page: TitlePage
    init(_ page: TitlePage) { self.page = page }
}

protocol Numbered: UIViewController { var id: Int { get } }

/** The titles' pages and the lists, the downloads and the settings, whose numbers are below 0, over the menu of tabs: the system's own stack of them, so a finger from the edge goes back. Under them is an empty one, through which the rows are seen. */
final class Titles: UINavigationController, UINavigationControllerDelegate {
    private let model: Model
    weak var holds: UIContextMenuInteractionDelegate? // has the menu of a held title
    private var told: [Int] = []
    fileprivate static let clear: UINavigationBarAppearance = {
        let it = UINavigationBarAppearance()
        it.configureWithTransparentBackground()
        return it
    }()

    init(_ model: Model) {
        self.model = model
        super.init(nibName: nil, bundle: nil)
        let empty = UIViewController()
        empty.view.backgroundColor = .clear
        viewControllers = [empty]
        delegate = self
        overrideUserInterfaceStyle = .dark
        view.backgroundColor = .clear
        view.isHidden = true
        view.isUserInteractionEnabled = false
        navigationBar.tintColor = .white
        navigationBar.scrollEdgeAppearance = Titles.clear
    }

    required init?(coder: NSCoder) { nil }

    private var pages: [Numbered] { viewControllers.compactMap { $0 as? Numbered } }

    /** ids: all that are open, the one on top last; page or list: that one's, if it's seen. */
    func take(_ ids: [Int], _ page: TitlePage?, _ list: Listed?, _ name: String, animated: Bool) {
        if let page, let its = pages.first(where: { $0.id == page.id }) as? PageScreen { its.take(page) }
        if let list, let its = pages.first(where: { $0.id == -list.id }) as? ListScreen { its.take(list) }
        // (what was closed by a finger is known here first; one that has never been seen is told of once it is)
        guard ids != told, ids.isEmpty || page != nil || list != nil else { return }
        told = ids
        let all: [UIViewController] = ids.compactMap { id in
            if let its = pages.first(where: { $0.id == id }) { return its }
            if let page, page.id == id { return PageScreen(page, model) }
            guard let list, -list.id == id else { return nil }
            let its = ListScreen(list, name, model)
            if let holds { its.view.addInteraction(UIContextMenuInteraction(delegate: holds)) }
            return its
        }
        if !ids.isEmpty { view.window?.endEditing(true) } // (the search is another controller's, and would keep its keyboard)
        view.isHidden = false
        view.isUserInteractionEnabled = !ids.isEmpty
        setViewControllers([viewControllers[0]] + all, animated: animated)
        if !animated { view.isHidden = ids.isEmpty }
    }

    func navigationController(_ c: UINavigationController, willShow page: UIViewController, animated: Bool) { setNavigationBarHidden(!(page is Numbered), animated: animated) }

    func navigationController(_ c: UINavigationController, didShow page: UIViewController, animated: Bool) {
        let now = pages.map(\.id)
        if now != told { // the button or a finger closed some
            told = now
            view.isUserInteractionEnabled = !now.isEmpty
            tell_back_to(Int32(now.last ?? 0))
        }
        view.isHidden = now.isEmpty
    }
}

final class ListScreen: UIHostingController<ListView>, Numbered {
    let id: Int
    private let its: ListModel

    init(_ list: Listed, _ name: String, _ model: Model) {
        id = -list.id
        its = ListModel(list)
        super.init(rootView: ListView(its: its, model: model))
        view.backgroundColor = .black
        navigationItem.title = name
        navigationItem.largeTitleDisplayMode = .never
        navigationItem.backButtonDisplayMode = .minimal
    }

    @MainActor required dynamic init?(coder: NSCoder) { nil }

    func take(_ list: Listed) { if its.list != list { its.list = list } }
}

final class PageScreen: UIHostingController<TitleView>, Numbered {
    let id: Int
    private let its: PageModel, model: Model
    private var menu: (more: [Does], people: [Part], who: String, beside: Bool)?

    init(_ page: TitlePage, _ model: Model) {
        id = page.id
        its = PageModel(page)
        self.model = model
        super.init(rootView: TitleView(its: its, model: model))
        rootView.passed = { [weak self] in
            let bar = $0 ? UINavigationBarAppearance() : Titles.clear
            self?.navigationItem.title = $0 ? self?.its.page.name : nil
            self?.navigationItem.scrollEdgeAppearance = bar
            self?.navigationItem.standardAppearance = bar
        }
        navigationItem.standardAppearance = Titles.clear // (the bar's own would cover the picture as soon as it's scrolled)
        view.backgroundColor = .black
        navigationItem.largeTitleDisplayMode = .never
        navigationItem.backButtonDisplayMode = .minimal
        navigationItem.leftItemsSupplementBackButton = true
        showMenu()
    }

    @MainActor required dynamic init?(coder: NSCoder) { nil }

    func take(_ page: TitlePage) {
        if its.page != page { its.page = page }
        showMenu()
    }

    override func viewDidLayoutSubviews() {
        super.viewDidLayoutSubviews()
        showMenu()
    }

    /** What's done seldom, and the people: at the right, or beside Back where the episodes are at the right. */
    private func showMenu() {
        let page = its.page, beside = TitleView.beside(view.bounds.width)
        if let menu, menu.more == page.more, menu.people == page.people, menu.who == page.who, menu.beside == beside { return }
        menu = (page.more, page.people, page.who, beside)
        var all: [UIMenuElement] = page.more.map { it in
            UIAction(title: it.name, image: UIImage(systemName: it.id == TitleView.anew ? "arrow.counterclockwise" : "film")) { _ in tell_do(Int32(it.id)) }
        }
        if !page.people.isEmpty {
            var people: [UIMenuElement] = page.people.enumerated().map { k, it in
                UIAction(title: it.name, subtitle: it.id != 0 ? model.word(.director) : nil) { _ in tell_person(Int32(k + 1)) }
            }
            if !page.who.isEmpty { people.insert(UIAction(title: model.word(.similar), image: UIImage(systemName: "rectangle.stack")) { _ in tell_person(0) }, at: 0) }
            all.append(UIMenu(title: model.word(.cast), image: UIImage(systemName: "person.2"), children: people))
        }
        let button = all.isEmpty ? nil : UIBarButtonItem(title: model.word(.more), image: UIImage(systemName: "ellipsis"), menu: UIMenu(children: all))
        let cast = UIBarButtonItem(title: model.word(.toTv), image: UIImage(systemName: "airplayvideo"), primaryAction: UIAction(title: model.word(.toTv), image: UIImage(systemName: "airplayvideo")) { _ in press(castIt) })
        let both = [button, cast].compactMap { $0 }
        navigationItem.leftBarButtonItems = beside ? both : nil
        navigationItem.rightBarButtonItems = beside ? nil : both
    }
}
