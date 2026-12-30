/* The rows and the menu's bar as UIKit's own views, on an iPhone. See views.h. */
#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>
#include <SDL.h>
#include <stdlib.h>

#include "app.h"
#include "log.h"
#include "menu.h"
#include "platform.h"
#include "views.h"
#include "words.h"

enum { MARGIN = 16, POSTER_W = 125, POSTER_H = 188, WAITING = 4 /* cards of a row that isn't known yet */ };

/* The cinema's words may have been cut in the middle of a letter. */
static NSString *text(const char *s)
{
    size_t n = strlen(s);
    for (int cut = 0; cut < 4 && (size_t)cut <= n; cut++) {
        NSString *t = [[NSString alloc] initWithBytes:s length:n - (size_t)cut encoding:NSUTF8StringEncoding];
        if (t) return t;
    }
    return @"";
}

static UIColor *grey(float white) { return [UIColor colorWithWhite:white alpha:1]; }

static UILabel *label(UIFontTextStyle style, UIFontWeight weight, int lines)
{
    UILabel *l = [UILabel new];
    CGFloat size = [UIFontDescriptor preferredFontDescriptorWithTextStyle:style].pointSize;
    l.font = [UIFont systemFontOfSize:size weight:weight];
    l.textColor = UIColor.whiteColor;
    l.numberOfLines = lines;
    return l;
}

/* ---- pictures ---- */

static NSCache<NSString *, UIImage *> *kept;
static NSMutableDictionary<NSNumber *, NSString *> *asked; /* by their number, what they're kept as */

@interface Picture : UICollectionViewCell {
@public
    UIImageView *image;
    UILabel *name, *badge;
    NSString *url, *key; /* key: the same with its size, as one title may be shown in two */
}
@end

@implementation Picture
- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];
    image = [[UIImageView alloc] initWithFrame:self.contentView.bounds];
    image.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    image.contentMode = UIViewContentModeScaleAspectFill;
    image.clipsToBounds = YES;
    [self.contentView addSubview:image];
    self.isAccessibilityElement = YES;
    self.accessibilityTraits = UIAccessibilityTraitButton;
    return self;
}
- (void)show:(UIImage *)i
{
    image.image = i;
    name.hidden = i != nil;
}
/* Its picture, if it's there; else it's asked for. */
- (void)want
{
    UIImage *there = key ? [kept objectForKey:key] : nil;
    [self show:there];
    if (there || !key || [asked allKeysForObject:key].count) return;
    static int count;
    CGFloat dense = UIScreen.mainScreen.scale;
    asked[@(++count)] = key;
    job_image(url.UTF8String, TAG_VIEWS, count, 0, (int)(self.bounds.size.width * dense), (int)(self.bounds.size.height * dense), 2);
}
/* It's out of sight: what still waits is taken back. */
- (void)leave
{
    for (NSNumber *n in key ? [asked allKeysForObject:key] : @[]) if (job_drop(TAG_VIEWS, n.intValue, 0)) [asked removeObjectForKey:n];
}
- (void)of:(NSString *)address
{
    url = address;
    key = address.length ? [NSString stringWithFormat:@"%d %@", (int)self.bounds.size.width, address] : nil;
}
@end

@interface Poster : Picture
@end

@implementation Poster
- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];
    image.layer.cornerRadius = 10;
    image.layer.cornerCurve = kCACornerCurveContinuous;
    name = label(UIFontTextStyleSubheadline, UIFontWeightSemibold, 5);
    badge = label(UIFontTextStyleFootnote, UIFontWeightBold, 1);
    badge.textAlignment = NSTextAlignmentCenter;
    badge.backgroundColor = [UIColor colorWithRed:214 / 255.0 green:48 / 255.0 blue:62 / 255.0 alpha:1];
    badge.layer.cornerRadius = 11;
    badge.clipsToBounds = YES;
    [self.contentView addSubview:name];
    [self.contentView addSubview:badge];
    return self;
}
- (void)layoutSubviews
{
    [super layoutSubviews];
    CGSize all = self.bounds.size;
    UIFont *font = [UIFont systemFontOfSize:[UIFontDescriptor preferredFontDescriptorWithTextStyle:UIFontTextStyleSubheadline].pointSize weight:UIFontWeightSemibold];
    for (NSString *w in [name.text componentsSeparatedByString:@" "]) /* a long word is written smaller, not broken; (letters stand wider apart in a smaller font) */
        while (font.pointSize > 6 && ceil([w sizeWithAttributes:@{ NSFontAttributeName: font }].width) + 1 > all.width - 20) font = [font fontWithSize:font.pointSize - 0.5];
    name.font = font;
    CGSize words = [name sizeThatFits:CGSizeMake(all.width - 20, all.height - 20)];
    name.frame = CGRectMake(10, all.height - 10 - words.height, all.width - 20, words.height);
    CGFloat w = [badge sizeThatFits:all].width + 14;
    badge.frame = CGRectMake(all.width - w - 6, 6, w, 22);
}
/* c: its id, name, address and new episodes; NULL: not known yet. k: its place, which gives a tile its colour. */
- (void)be:(NSArray *)c at:(NSInteger)k
{
    static const unsigned char colours[][3] = { { 124, 45, 58 }, { 58, 70, 140 }, { 36, 105, 100 }, { 140, 84, 38 }, { 92, 56, 128 }, { 66, 98, 52 } };
    const unsigned char *p = colours[k % 6];
    int fresh = [c[3] intValue], tile = c && [c[0] intValue] < 0 && ![c[2] length];
    [self of:c[2]];
    name.text = c[1];
    badge.text = [NSString stringWithFormat:@"+%d", fresh];
    badge.hidden = !fresh;
    image.backgroundColor = tile ? [UIColor colorWithRed:p[0] / 255.0 green:p[1] / 255.0 blue:p[2] / 255.0 alpha:1] : grey(0.13);
    self.accessibilityLabel = fresh ? [NSString stringWithFormat:@"%@, +%d", c[1], fresh] : c[1];
    [self want];
    [self setNeedsLayout];
}
- (void)setHighlighted:(BOOL)on
{
    [super setHighlighted:on];
    [UIView animateWithDuration:0.15 delay:0 options:UIViewAnimationOptionBeginFromCurrentState | UIViewAnimationOptionAllowUserInteraction animations:^{
        self.contentView.transform = on ? CGAffineTransformMakeScale(0.96, 0.96) : CGAffineTransformIdentity;
    } completion:nil];
}
@end

@interface Shade : UIView
@end
@implementation Shade
+ (Class)layerClass { return CAGradientLayer.class; }
@end

/* The first title, large at the top. */
@interface Top : Picture {
@public
    UILabel *title, *facts;
}
@end

@implementation Top
- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];
    Shade *shade = [[Shade alloc] initWithFrame:self.contentView.bounds];
    shade.autoresizingMask = image.autoresizingMask;
    ((CAGradientLayer *)shade.layer).colors = @[ (id)UIColor.clearColor.CGColor, (id)grey(0).CGColor ];
    ((CAGradientLayer *)shade.layer).locations = @[ @0.35, @1 ];
    title = label(UIFontTextStyleTitle1, UIFontWeightBold, 2);
    facts = label(UIFontTextStyleFootnote, UIFontWeightMedium, 2);
    facts.textColor = [UIColor colorWithWhite:1 alpha:0.75];
    UIStackView *words = [[UIStackView alloc] initWithArrangedSubviews:@[ title, facts ]];
    words.axis = UILayoutConstraintAxisVertical;
    words.spacing = 4;
    words.translatesAutoresizingMaskIntoConstraints = NO;
    [self.contentView addSubview:shade];
    [self.contentView addSubview:words];
    UILayoutGuide *safe = self.contentView.safeAreaLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[
        [words.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor constant:MARGIN],
        [words.trailingAnchor constraintLessThanOrEqualToAnchor:safe.trailingAnchor constant:-MARGIN],
        [words.bottomAnchor constraintEqualToAnchor:self.contentView.bottomAnchor constant:-8] ]];
    return self;
}
@end

@interface Heading : UICollectionReusableView {
@public
    UILabel *name;
}
@end

@implementation Heading
- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];
    name = label(UIFontTextStyleTitle3, UIFontWeightBold, 1);
    name.frame = self.bounds;
    name.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    name.accessibilityTraits = UIAccessibilityTraitHeader;
    [self addSubview:name];
    return self;
}
@end

/* ---- the screen ---- */

@interface Views : UIView <UICollectionViewDataSource, UICollectionViewDelegate, UITabBarDelegate> {
@public
    UICollectionView *list;
    UITabBar *bar;
    UILabel *said;
    UIActivityIndicatorView *busy;
    NSArray *top;                     /* the title at the top: its id, name, address, facts, row; nil: there's none */
    NSArray<NSArray *> *sections;     /* the row, its name, its cards */
    int part, covers;
    Page *held;                       /* what the open menu is about */
    int folders_seen;
    void (^menu_waits)(NSArray<UIMenuElement *> *); /* for the cinema to have told of the title */
    CADisplayLink *pace;
    CFTimeInterval moved, before;
    unsigned frames, late;
    double worst;
}
@end

static Views *views;

static UIViewController *under(void) { return UIApplication.sharedApplication.delegate.window.rootViewController; }

static void present(UIAlertController *a)
{
    if (!under().presentedViewController) [under() presentViewController:a animated:YES completion:nil];
}

static UIAlertAction *cancel(void) { return [UIAlertAction actionWithTitle:text(T("Отмена")) style:UIAlertActionStyleCancel handler:nil]; }

@implementation Views

- (instancetype)initWithFrame:(CGRect)frame
{
    self = [super initWithFrame:frame];
    self.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    part = -1;
    __weak Views *me = self;
    UICollectionViewCompositionalLayout *layout = [[UICollectionViewCompositionalLayout alloc] initWithSectionProvider:^(NSInteger i, id<NSCollectionLayoutEnvironment> around) {
        return [me section:i in:around.container.contentSize];
    }];
    list = [[UICollectionView alloc] initWithFrame:self.bounds collectionViewLayout:layout];
    list.autoresizingMask = self.autoresizingMask;
    list.backgroundColor = UIColor.blackColor;
    list.contentInsetAdjustmentBehavior = UIScrollViewContentInsetAdjustmentNever; /* the picture goes under the camera */
    list.showsVerticalScrollIndicator = NO;
    list.dataSource = self;
    list.delegate = self;
    list.hidden = YES;
    [list registerClass:Poster.class forCellWithReuseIdentifier:@"poster"];
    [list registerClass:Top.class forCellWithReuseIdentifier:@"top"];
    [list registerClass:Heading.class forSupplementaryViewOfKind:UICollectionElementKindSectionHeader withReuseIdentifier:@"heading"];
    bar = [UITabBar new];
    bar.delegate = self;
    bar.tintColor = UIColor.whiteColor;
    bar.hidden = YES;
    UITabBarAppearance *look = [UITabBarAppearance new];
    [look configureWithDefaultBackground];
    bar.standardAppearance = bar.scrollEdgeAppearance = look;
    said = label(UIFontTextStyleSubheadline, UIFontWeightSemibold, 4);
    said.textAlignment = NSTextAlignmentCenter;
    said.backgroundColor = grey(0.17);
    said.layer.cornerRadius = 16;
    said.clipsToBounds = YES;
    said.hidden = YES;
    busy = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleLarge];
    busy.color = UIColor.whiteColor;
    for (UIView *v in @[ list, bar, said, busy ]) [self addSubview:v];
    return self;
}

/* What it doesn't cover is for what's drawn under it; nothing is while the list is up. */
- (UIView *)hitTest:(CGPoint)at withEvent:(UIEvent *)event
{
    UIView *v = [super hitTest:at withEvent:event];
    return v == self && !covers ? nil : v;
}

/* What these leave unused would go on to the view they lie in, which is SDL's, and be a finger on what's drawn. */
- (void)touchesBegan:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event { }
- (void)touchesMoved:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event { }
- (void)touchesEnded:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event { }
- (void)touchesCancelled:(NSSet<UITouch *> *)touches withEvent:(UIEvent *)event { }

- (void)layoutSubviews
{
    [super layoutSubviews];
    CGSize all = self.bounds.size;
    /* (iOS 18 gives the height without what's under the system's line at the foot) */
    CGFloat h = fmax([bar sizeThatFits:all].height, (self.traitCollection.verticalSizeClass == UIUserInterfaceSizeClassCompact ? 32 : 49) + self.safeAreaInsets.bottom);
    bar.frame = CGRectMake(0, all.height - h, all.width, h);
    list.contentInset = UIEdgeInsetsMake(0, 0, h + 12, 0);
    CGSize words = [said sizeThatFits:CGSizeMake(all.width - 80, all.height)];
    said.frame = CGRectMake((all.width - words.width - 32) / 2, all.height - h - words.height - 40, words.width + 32, words.height + 24);
    busy.center = CGPointMake(all.width / 2, all.height / 2);
}

- (void)safeAreaInsetsDidChange
{
    [super safeAreaInsetsDidChange];
    [list.collectionViewLayout invalidateLayout];
    [self setNeedsLayout];
}

- (NSCollectionLayoutSection *)section:(NSInteger)i in:(CGSize)all
{
    BOOL first = top && !i;
    UIEdgeInsets safe = self.safeAreaInsets;
    NSCollectionLayoutSize *full = [NSCollectionLayoutSize sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1] heightDimension:[NSCollectionLayoutDimension fractionalHeightDimension:1]];
    CGFloat high = fmin(all.width * 0.8 + safe.top, self.bounds.size.height * 0.62);
    NSCollectionLayoutSize *size = [NSCollectionLayoutSize sizeWithWidthDimension:first ? [NSCollectionLayoutDimension fractionalWidthDimension:1] : [NSCollectionLayoutDimension absoluteDimension:POSTER_W]
                                                                  heightDimension:[NSCollectionLayoutDimension absoluteDimension:first ? high : POSTER_H]];
    NSCollectionLayoutGroup *group = [NSCollectionLayoutGroup horizontalGroupWithLayoutSize:size subitems:@[ [NSCollectionLayoutItem itemWithLayoutSize:full] ]];
    NSCollectionLayoutSection *s = [NSCollectionLayoutSection sectionWithGroup:group];
    s.contentInsetsReference = UIContentInsetsReferenceNone;
    if (first) return s;
    s.interGroupSpacing = 12;
    s.contentInsets = NSDirectionalEdgeInsetsMake(8, MARGIN + safe.left, 20, MARGIN + safe.right);
    s.orthogonalScrollingBehavior = UICollectionLayoutSectionOrthogonalScrollingBehaviorContinuous;
    __weak Views *me = self;
    s.visibleItemsInvalidationHandler = ^(NSArray<id<NSCollectionLayoutVisibleItem>> *items, CGPoint at, id<NSCollectionLayoutEnvironment> around) { [me moves]; };
    NSCollectionLayoutSize *line = [NSCollectionLayoutSize sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1] heightDimension:[NSCollectionLayoutDimension estimatedDimension:28]];
    s.boundarySupplementaryItems = @[ [NSCollectionLayoutBoundarySupplementaryItem boundarySupplementaryItemWithLayoutSize:line elementKind:UICollectionElementKindSectionHeader alignment:NSRectAlignmentTop] ];
    return s;
}

/* ---- what's in it ---- */

- (NSArray *)row:(NSInteger)i { return top ? i ? sections[i - 1] : nil : sections[i]; }
- (NSArray *)card:(NSIndexPath *)at { NSArray *c = [self row:at.section][2]; return at.item < (NSInteger)c.count ? c[at.item] : nil; }

- (NSInteger)numberOfSectionsInCollectionView:(UICollectionView *)v { return (NSInteger)sections.count + (top != nil); }
- (NSInteger)collectionView:(UICollectionView *)v numberOfItemsInSection:(NSInteger)i
{
    NSArray *row = [self row:i];
    return !row ? 1 : [row[3] boolValue] ? WAITING : (NSInteger)[row[2] count];
}

- (UICollectionViewCell *)collectionView:(UICollectionView *)v cellForItemAtIndexPath:(NSIndexPath *)at
{
    if ([self row:at.section]) {
        Poster *p = [v dequeueReusableCellWithReuseIdentifier:@"poster" forIndexPath:at];
        [p be:[self card:at] at:at.item];
        return p;
    }
    Top *t = [v dequeueReusableCellWithReuseIdentifier:@"top" forIndexPath:at];
    [t of:top[2]];
    t->title.text = t.accessibilityLabel = top[1];
    t->facts.text = t.accessibilityValue = top[3];
    [t want];
    return t;
}

- (UICollectionReusableView *)collectionView:(UICollectionView *)v viewForSupplementaryElementOfKind:(NSString *)kind atIndexPath:(NSIndexPath *)at
{
    Heading *h = [v dequeueReusableSupplementaryViewOfKind:kind withReuseIdentifier:@"heading" forIndexPath:at];
    h->name.text = [self row:at.section][1];
    return h;
}

/* (one that was made ready ahead may have got its picture since, or lost its place in the queue) */
- (void)collectionView:(UICollectionView *)v willDisplayCell:(UICollectionViewCell *)cell forItemAtIndexPath:(NSIndexPath *)at { [(Picture *)cell want]; }
- (void)collectionView:(UICollectionView *)v didEndDisplayingCell:(UICollectionViewCell *)cell forItemAtIndexPath:(NSIndexPath *)at 
{
    Picture *p = (Picture *)cell;
    for (UICollectionViewCell *c in v.visibleCells) if (c != cell && [((Picture *)c)->key isEqual:p->key]) return; /* the same title is in another row, too */
    [p leave];
}

- (void)take:(NSString *)key
{
    for (UICollectionViewCell *c in list.visibleCells) {
        Picture *p = (Picture *)c;
        if ([p->key isEqual:key]) [p show:[kept objectForKey:key]];
    }
}

/* ---- pressed ---- */

/* The row, the place in it and the id of what's there. */
- (BOOL)find:(NSIndexPath *)at row:(int *)row k:(int *)k id:(int *)number
{
    NSArray *r = [self row:at.section], *c = r ? [self card:at] : top;
    if (!c) return NO;
    *row = [r ? r[0] : top[4] intValue];
    *k = (int)at.item;
    *number = [c[0] intValue];
    return YES;
}

- (void)collectionView:(UICollectionView *)v didSelectItemAtIndexPath:(NSIndexPath *)at
{
    int row, k, number;
    [v deselectItemAtIndexPath:at animated:NO];
    if (![self find:at row:&row k:&k id:&number] || !scene_press(row, k, number)) return;
    UIAlertController *a = [UIAlertController alertControllerWithTitle:text(T("Новая папка закладок")) message:nil preferredStyle:UIAlertControllerStyleAlert];
    [a addTextFieldWithConfigurationHandler:^(UITextField *f) {
        f.placeholder = text(T("Название папки"));
        f.autocapitalizationType = UITextAutocapitalizationTypeSentences;
    }];
    __weak UIAlertController *its = a;
    [a addAction:cancel()];
    [a addAction:[UIAlertAction actionWithTitle:text(T("Создать")) style:UIAlertActionStyleDefault handler:^(UIAlertAction *x) { scene_folder(its.textFields.firstObject.text.UTF8String ?: ""); }]];
    present(a);
}

- (NSArray<UIMenuElement *> *)actions
{
    NSMutableArray *all = [NSMutableArray new];
    int what[PAGE_ACTIONS];
    Page *p = held;
    for (int i = 0, n = page_menu(p, what); i < n; i++) {
        static NSString *const icons[PAGE_ACTIONS] = { [PLAY] = @"play", [ANEW] = @"arrow.counterclockwise", [FOLDERS] = @"bookmark", [FOLLOW] = @"bell", [SEEN] = @"eye", [REMOVE] = @"trash" };
        int does = what[i];
        char s[200];
        page_menu_says(p, does, s, sizeof s);
        UIAction *a = [UIAction actionWithTitle:text(s) image:[UIImage systemImageNamed:icons[does] ?: @"circle"] identifier:nil handler:^(UIAction *x) {
            if (views->held != p) return;
            page_do(p, does);
            A.dirty = 1;
        }];
        if (does == REMOVE) { /* it can't be taken back, so it's asked for twice */
            a.attributes = UIMenuElementAttributesDestructive;
            UIMenu *sure = [UIMenu menuWithTitle:a.title image:a.image identifier:nil options:UIMenuOptionsDestructive children:@[ a ]];
            a.subtitle = text(T("Отметки о просмотре тоже пропадут"));
            [all addObject:sure];
        } else [all addObject:a];
    }
    return all;
}

- (UIContextMenuConfiguration *)collectionView:(UICollectionView *)v contextMenuConfigurationForItemsAtIndexPaths:(NSArray<NSIndexPath *> *)those point:(CGPoint)at
{
    int row, k, number;
    if (those.count != 1 || ![self find:those[0] row:&row k:&k id:&number]) return nil;
    Page *p = scene_hold(row, k, number);
    if (!p) return nil;
    held = p;
    folders_seen = p->folders_times;
    menu_waits = nil;
    NSString *name = text(p->t.it.title);
    return [UIContextMenuConfiguration configurationWithIdentifier:those[0] previewProvider:nil actionProvider:^(NSArray<UIMenuElement *> *suggested) {
        UIDeferredMenuElement *later = [UIDeferredMenuElement elementWithUncachedProvider:^(void (^done)(NSArray<UIMenuElement *> *)) {
            views->menu_waits = done;
            [views menu];
        }];
        return [UIMenu menuWithTitle:name children:@[ later ]];
    }];
}

- (void)collectionView:(UICollectionView *)v willPerformPreviewActionForMenuWithConfiguration:(UIContextMenuConfiguration *)its animator:(id<UIContextMenuInteractionCommitAnimating>)animator
{
    NSIndexPath *at = (NSIndexPath *)its.identifier;
    [animator addCompletion:^{ [views collectionView:views->list didSelectItemAtIndexPath:at]; }];
}

/* What the held title's page has got since: the lines of its menu, or the folders to choose from. */
- (void)menu
{
    if (!held) return;
    if (menu_waits && held->t.it.detailed) {
        void (^done)(NSArray<UIMenuElement *> *) = menu_waits;
        menu_waits = nil;
        done([self actions]);
    }
    if (held->folders_times == folders_seen) return;
    folders_seen = held->folders_times;
    UIAlertController *a = [UIAlertController alertControllerWithTitle:text(held->t.it.title) message:text(T("В закладки")) preferredStyle:UIAlertControllerStyleActionSheet];
    Page *p = held;
    for (int k = 0; k < p->folders_n; k++) {
        NSString *name = text(p->folders[k].title);
        [a addAction:[UIAlertAction actionWithTitle:p->folders[k].has ? [@"✓  " stringByAppendingString:name] : name style:UIAlertActionStyleDefault handler:^(UIAlertAction *x) {
            if (views->held != p || k >= p->folders_n) return;
            page_folder(p, k);
            A.dirty = 1;
        }]];
    }
    [a addAction:cancel()];
    present(a);
}

/* ---- the menu's bar ---- */

- (void)tabs
{
    static NSString *const icons[PARTS] = { [SEARCH_PART] = @"magnifyingglass", [HOME_PART] = @"house.fill", [MOVIE_PART] = @"film", [SERIAL_PART] = @"play.rectangle.on.rectangle" };
    NSMutableArray *all = [NSMutableArray new];
    for (int i = 0; i < MENU_TABS; i++) [all addObject:[[UITabBarItem alloc] initWithTitle:text(part_name(menu_tabs[i])) image:[UIImage systemImageNamed:icons[menu_tabs[i]]] tag:menu_tabs[i]]];
    [all addObject:[[UITabBarItem alloc] initWithTitle:text(T("Ещё")) image:[UIImage systemImageNamed:@"ellipsis"] tag:PARTS]];
    if (!bar.items || ![[bar.items valueForKey:@"title"] isEqual:[all valueForKey:@"title"]]) bar.items = all; /* (the language can be changed) */
    UITabBarItem *now = bar.items.lastObject;
    for (UITabBarItem *i in bar.items) if (i.tag == A.part) now = i;
    if (bar.selectedItem != now) bar.selectedItem = now;
}

- (void)tabBar:(UITabBar *)b didSelectItem:(UITabBarItem *)i
{
    if (i.tag != PARTS) {
        if (i.tag != A.part) scene_part((int)i.tag);
        else if (covers) [list setContentOffset:CGPointZero animated:YES];
        return;
    }
    [self tabs]; /* the mark stays where one is, till one of these is chosen */
    UIAlertController *a = [UIAlertController alertControllerWithTitle:nil message:nil preferredStyle:UIAlertControllerStyleActionSheet];
    for (int k = 0; k < MENU_OTHERS; k++) {
        int to = menu_others[k];
        if (part_there(to)) [a addAction:[UIAlertAction actionWithTitle:text(menu_other_name(to)) style:UIAlertActionStyleDefault handler:^(UIAlertAction *x) { scene_part(to); }]];
    }
    [a addAction:cancel()];
    present(a);
}

/* ---- how evenly it moves ---- */

/* It's called with each step of a list. To the log: the frames that came late while they were moving. */
- (void)moves
{
    moved = CACurrentMediaTime();
    if (pace) return;
    frames = late = 0;
    before = worst = 0;
    pace = [CADisplayLink displayLinkWithTarget:self selector:@selector(frame:)];
    [pace addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}

- (void)scrollViewDidScroll:(UIScrollView *)v { [self moves]; }

- (void)frame:(CADisplayLink *)its
{
    double gap = before ? its.timestamp - before : 0, due = its.duration;
    before = its.timestamp;
    if (gap > 0) frames++;
    if (gap > due * 1.5) late++;
    worst = fmax(worst, gap);
    if (CACurrentMediaTime() - moved < 0.2) return;
    if (frames > 30) say("views: scrolled, frames %u, late %u, the longest %.1f ms", frames, late, worst * 1000);
    [pace invalidate];
    pace = nil;
}

@end

/* ---- views.h ---- */

int views_there(void)
{
    static int phone = -1;
    if (phone < 0) phone = platform_small();
    return phone;
}

static NSArray *card(const Cell *c) { return @[ @(c->id), text(c->name), text(c->picture), @(c->badge) ]; }

/* s is copied, as the rows can change before the list asks for its cards. */
static void fill(const Scene *s)
{
    NSMutableArray *all = [NSMutableArray new];
    for (int i = 0; i < s->n; i++) {
        const Section *of = &s->s[i];
        NSMutableArray *cards = [NSMutableArray new];
        for (int k = 0; k < of->n; k++) {
            Cell c = scene_cell(of->row, k);
            [cards addObject:card(&c)];
        }
        [all addObject:@[ @(of->row), text(of->name), cards, @(of->waits != 0) ]];
    }
    NSArray *top = s->row < 0 ? nil : @[ @(s->top.id), text(s->top.name), text(s->top.picture), text(s->facts), @(s->row) ];
    BOOL other = views->part != s->part;
    if (other || ![views->sections isEqual:all] || !(views->top == top || [views->top isEqual:top])) {
        views->sections = all;
        views->top = top;
        [views->list reloadData];
    }
    if (!other) return;
    views->part = s->part;
    [views->list.collectionViewLayout invalidateLayout];
    views->list.contentOffset = CGPointZero;
}

void views_show(const Scene *s, int bar, const char *said, int busy)
{
    @autoreleasepool {
        if (!views) {
            if (!s && !bar) return;
            kept = [NSCache new];
            kept.totalCostLimit = 80 << 20;
            asked = [NSMutableDictionary new];
            views = [[Views alloc] initWithFrame:under().view.bounds];
            [under().view addSubview:views]; /* (in the window itself no menu would open: it needs a controller above it) */
        }
        if (s) fill(s);
        [views menu];
        if (bar) [views tabs];
        views->bar.hidden = !bar;
        if (views->covers != (s != NULL)) {
            UICollectionView *list = views->list;
            views->covers = s != NULL;
            list.hidden = NO;
            list.userInteractionEnabled = s != NULL;
            if (s) list.alpha = 0;
            [UIView animateWithDuration:0.2 animations:^{ list.alpha = s != NULL; } completion:^(BOOL done) { list.hidden = !views->covers; }];
        }
        NSString *words = text(said);
        if (![words isEqual:views->said.text ?: @""]) {
            views->said.text = words;
            [views setNeedsLayout];
            if (words.length) UIAccessibilityPostNotification(UIAccessibilityAnnouncementNotification, words);
        }
        views->said.hidden = !words.length;
        views.userInteractionEnabled = !busy;
        if (busy) [views->busy startAnimating];
        else [views->busy stopAnimating];
    }
}

/* What a list does while a finger moves it comes in a mode of its own. */
void views_wait(int ms)
{
    @autoreleasepool {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, ms / 1000.0, true);
        while (CFRunLoopRunInMode((__bridge CFStringRef)UITrackingRunLoopMode, 0, true) == kCFRunLoopRunHandledSource) continue;
    }
}

static void freed(void *info, const void *data, size_t size) { free((void *)data); }

void views_take(Result *r)
{
    @autoreleasepool {
        NSString *key = asked[@(r->a)];
        [asked removeObjectForKey:@(r->a)];
        if (!key || !r->rgba) return;
        size_t w = (size_t)r->w, h = (size_t)r->h;
        CGDataProviderRef from = CGDataProviderCreateWithData(NULL, r->rgba, w * h * 4, freed);
        r->rgba = NULL;
        CGColorSpaceRef colours = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGImageRef image = CGImageCreate(w, h, 8, 32, w * 4, colours, (CGBitmapInfo)kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big, from, NULL, false, kCGRenderingIntentDefault);
        if (image) [kept setObject:[UIImage imageWithCGImage:image] forKey:key cost:w * h * 4];
        CGImageRelease(image);
        CGColorSpaceRelease(colours);
        CGDataProviderRelease(from);
        [views take:key];
    }
}
