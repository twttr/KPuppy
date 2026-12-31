package com.kpuppy.app

import androidx.compose.animation.*
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveableStateHolder
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp

/** The rows and the menu, as Material has them. What's in them is [Views.shown]. */

private val dark = darkColorScheme(
    primary = Color(0xffffb59a), secondary = Color(0xffffb59a), inverseSurface = Color(0xfff1dfd9), inverseOnSurface = Color(0xff362f2c), onPrimary = Color(0xff5b1b00), secondaryContainer = Color(0xff6b3c2a), onSecondaryContainer = Color(0xffffdbce),
    background = Color(0xff17110f), onBackground = Color(0xfff1dfd9), surface = Color(0xff17110f), onSurface = Color(0xfff1dfd9), onSurfaceVariant = Color(0xffcdbab3),
    surfaceContainerLow = Color(0xff201815), surfaceContainer = Color(0xff251c19), surfaceContainerHigh = Color(0xff302623), surfaceContainerHighest = Color(0xff3b2f2a),
    surfaceVariant = Color(0xff3b2f2a), outline = Color(0xff9f8d86), outlineVariant = Color(0xff52433d), error = Color(0xffffb4ab), onError = Color(0xff560012),
)

/** Of app.h and page.h. */
private const val MY_PART = 6
private const val KEPT_PART = 7
private const val SETTINGS_PART = 8
internal const val PLAY = 0
internal const val ANEW = 1
internal const val LOAD = 2
internal const val FOLDERS = 3
internal const val FOLLOW = 4
internal const val SEEN = 5
internal const val GOOD = 8
internal const val BAD = 9
private const val REMOVE = 10

private val RAIL = 88.dp
private val BAR = 80.dp

/** What the menu and the system's bars take of the window, px. The app's own drawing gets the rest ([KPuppyActivity]). */
data class Taken(val left: Int, val top: Int, val right: Int, val bottom: Int)

@Composable
fun Screen(shown: Shown, take: (Taken?, Boolean) -> Unit) {
    MaterialTheme(colorScheme = dark) {
        BoxWithConstraints(Modifier.fillMaxSize()) {
            val large = maxWidth >= 600.dp
            val around = WindowInsets.systemBars.union(WindowInsets.displayCutout)
            val density = LocalDensity.current
            val side = LocalLayoutDirection.current
            val left = around.getLeft(density, side)
            val right = around.getRight(density, side)
            val top = around.getTop(density)
            val bottom = around.getBottom(density)
            val menu = with(density) { (if (large) RAIL else BAR).roundToPx() }
            val taken = if (!shown.bar || shown.covers) null else if (large) Taken(left + menu, top, right, bottom) else Taken(left, top, right, bottom + menu)
            LaunchedEffect(taken, shown.covers) { take(taken, shown.covers) }

            val room = with(density) {
                PaddingValues.Absolute(left.toDp() + if (large) RAIL else 0.dp, top.toDp(), right.toDp(), bottom.toDp() + if (large) 0.dp else BAR)
            }
            val places = rememberSaveableStateHolder() // how far each was scrolled
            AnimatedVisibility(shown.covers, enter = EnterTransition.None, exit = fadeOut()) {
                AnimatedContent(shown.page ?: shown.over, contentKey = ::number, transitionSpec = {
                    val way = if (depth(targetState) >= depth(initialState)) 1 else -1
                    (fadeIn() + slideInHorizontally { way * it / 8 }) togetherWith (fadeOut() + slideOutHorizontally { -way * it / 8 })
                }) { over ->
                    val bare = with(density) { PaddingValues.Absolute(left.toDp(), top.toDp(), right.toDp(), bottom.toDp()) }
                    places.SaveableStateProvider(number(over)) {
                        when (over) {
                            is TitlePage -> TitleScreen(over, shown.words, shown.casts != 0, bare)
                            is Grid -> GridScreen(over, shown, large, bare)
                            is Kept -> KeptScreen(over, shown, bare)
                            is Settings -> SettingsScreen(over, shown, bare)
                            else -> if (shown.grid != null) GridScreen(shown.grid, shown, large, room) else Rows(shown, large, room)
                        }
                    }
                }
            }
            shown.film?.let { FilmScreen(it, shown, with(density) { PaddingValues.Absolute(left.toDp(), top.toDp(), right.toDp(), bottom.toDp()) }) }
            if (shown.bar && large) Rail(shown, Modifier.align(Alignment.CenterStart))
            if (shown.bar && !large) Bar(shown, Modifier.align(Alignment.BottomCenter))
            if ((shown.covers || shown.film != null) && shown.said.isNotEmpty()) Said(shown.said, Modifier.align(Alignment.BottomCenter).padding(room).padding(16.dp))
            if (shown.covers && shown.busy) Box(Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.4f)).clickable(null, null) {}, Alignment.Center) { CircularProgressIndicator() }
            shown.held?.let { HeldMenu(it, shown) }
            if (Views.naming) NewFolder(shown)
        }
    }
}

/** What lies over the rows, as [Shown] has it: a title's page or one of [Listed]; that one's number is below 0. */
private fun number(over: Any?) = (over as? TitlePage)?.id ?: -((over as? Listed)?.id ?: 0)
private fun depth(over: Any?) = if (over is TitlePage) 1 + over.under.size else if (over is Listed) 1 else 0

/* ---- the menu ---- */

private val tabIcons = listOf(Icons.home, Icons.catalogue, Icons.person, Icons.search)

@Composable
private fun Bar(shown: Shown, modifier: Modifier) = NavigationBar(modifier) {
    shown.tabs.forEachIndexed { i, name ->
        NavigationBarItem(i == shown.tab, { Views.openTab(i) }, { Icon(tabIcons[i], null) }, label = { Text(name, maxLines = 1) })
    }
}

@Composable
private fun Rail(shown: Shown, modifier: Modifier) = NavigationRail(modifier.fillMaxHeight(), containerColor = MaterialTheme.colorScheme.background) {
    Column(Modifier.fillMaxHeight().width(RAIL).verticalScroll(rememberScrollState()), Arrangement.spacedBy(12.dp, Alignment.CenterVertically), Alignment.CenterHorizontally) {
        shown.tabs.forEachIndexed { i, name ->
            NavigationRailItem(i == shown.tab, { Views.openTab(i) }, { Icon(tabIcons[i], null) }, label = { Text(name, maxLines = 1) })
        }
    }
}

/* ---- the rows ---- */

@Composable
private fun Rows(shown: Shown, large: Boolean, room: PaddingValues) = Surface(Modifier.fillMaxSize(), color = MaterialTheme.colorScheme.background) {
    val pad = if (large) 24.dp else 16.dp
    key(shown.part) {
        val list = rememberLazyListState()
        var top by remember { mutableIntStateOf(Views.toTop) }
        LaunchedEffect(Views.toTop) {
            if (top != Views.toTop) list.animateScrollToItem(0)
            top = Views.toTop
        }
        val across = Modifier.padding(start = room.calculateLeftPadding(LayoutDirection.Ltr), end = room.calculateRightPadding(LayoutDirection.Ltr))
        Column(Modifier.padding(top = room.calculateTopPadding())) {
            Head(shown, across.padding(start = pad, end = 8.dp))
            LazyColumn(Modifier.fillMaxSize(), list, contentPadding = PaddingValues(bottom = room.calculateBottomPadding() + 16.dp)) {
                if (shown.beside.isNotEmpty()) item(contentType = 1) { Beside(shown, across.padding(horizontal = pad)) }
                if (shown.links.isNotEmpty()) item(contentType = 2) { Links(shown, across.padding(horizontal = pad)) }
                items(shown.rows, { it.row }, { 3 }) { RowOf(it, shown, large, pad, across, room) }
            }
        }
    }
}

@Composable
internal fun Head(shown: Shown, modifier: Modifier) = Row(modifier.fillMaxWidth().heightIn(min = 72.dp), verticalAlignment = Alignment.CenterVertically) {
    Text(shown.title, Modifier.weight(1f).semantics { heading() }, style = MaterialTheme.typography.headlineLarge)
    if (shown.tab == 0) IconButton({ Views.open(MY_PART) }) { Icon(Icons.person, shown.tabs.getOrNull(2)) }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun Beside(shown: Shown, modifier: Modifier) = SingleChoiceSegmentedButtonRow(modifier.widthIn(max = 560.dp).fillMaxWidth().padding(bottom = 8.dp)) {
    shown.beside.forEachIndexed { i, it ->
        SegmentedButton(it.part == shown.part, { if (it.part != shown.part) Views.open(it.part) }, SegmentedButtonDefaults.itemShape(i, shown.beside.size), icon = {}) {
            Text(it.name, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
    }
}

@Composable
private fun Links(shown: Shown, modifier: Modifier) = Surface(modifier.widthIn(max = 560.dp).padding(bottom = 8.dp), RoundedCornerShape(20.dp), MaterialTheme.colorScheme.surfaceContainer) {
    Column {
        for (it in shown.links) ListItem(
            { Text(it.name) }, Modifier.clickable { Views.open(it.part) },
            leadingContent = { Icon(if (it.part == KEPT_PART) Icons.download else if (it.part == SETTINGS_PART) Icons.settings else Icons.swap, null) },
            trailingContent = { Icon(Icons.next, null) }, colors = ListItemDefaults.colors(containerColor = Color.Transparent),
        )
    }
}

@Composable
private fun RowOf(row: Strip, shown: Shown, large: Boolean, pad: Dp, across: Modifier, room: PaddingValues) = Column(Modifier.padding(bottom = 12.dp)) {
    Row(across.padding(start = pad, end = 4.dp).fillMaxWidth().heightIn(min = 48.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(row.name, Modifier.weight(1f).semantics { heading() }, style = MaterialTheme.typography.titleLarge)
        if (row.whole) TextButton({ Views.all(row) }) {
            val all = shown.words.getOrElse(Word.ALL.ordinal) { "" }
            Text(all, Modifier.semantics { contentDescription = "$all: ${row.name}" })
        }
    }
    val ltr = LayoutDirection.Ltr
    LazyRow(
        contentPadding = PaddingValues(start = room.calculateLeftPadding(ltr) + pad, end = room.calculateRightPadding(ltr) + pad),
        horizontalArrangement = Arrangement.spacedBy(if (large) 16.dp else 12.dp),
    ) {
        val poster = if (large) 136.dp else 116.dp
        val frame = if (large) 350.dp else 300.dp
        if (row.waits) items(4) { Box(Modifier.size(if (row.wide) frame else poster, if (row.wide) frame * 9 / 16 else poster * 3 / 2).clip(RoundedCornerShape(12.dp)).background(MaterialTheme.colorScheme.surfaceContainer)) }
        else items(row.cells) {
            if (row.wide) Begun(row, it, frame, shown.words.getOrElse(Word.PLAY.ordinal) { "" })
            else if (it.id < 0 && it.picture.isEmpty()) Tile(row, it)
            else Poster(it, poster, Modifier.opens(row, it))
        }
    }
}

/** Pressed it opens; held, a title shows what can be done with it. */
private fun Modifier.opens(row: Strip, card: Cell) =
    if (card.id > 0) combinedClickable(onLongClick = { Views.menu(row, card) }) { Views.press(row, card) } else clickable { Views.press(row, card) }

@Composable
private fun Begun(row: Strip, card: Cell, width: Dp, play: String) = Column(Modifier.width(width).clip(RoundedCornerShape(16.dp)).opens(row, card)) {
    Box(Modifier.clip(RoundedCornerShape(16.dp))) {
        Picture(card.picture, card.name, width, width * 9 / 16)
        Box(Modifier.matchParentSize().background(Brush.verticalGradient(0.5f to Color.Transparent, 1f to Color.Black.copy(alpha = 0.6f))))
        Row(Modifier.align(Alignment.BottomStart).padding(start = 12.dp, end = 14.dp, bottom = 12.dp), Arrangement.spacedBy(12.dp), Alignment.CenterVertically) {
            Box(Modifier.size(40.dp).clip(CircleShape).background(MaterialTheme.colorScheme.primary).clickable { Views.play(row, card) }, Alignment.Center) { Icon(Icons.play, "$play: ${card.name}", tint = MaterialTheme.colorScheme.onPrimary) }
            if (card.done >= 0) LinearProgressIndicator({ card.done / 100f }, Modifier.fillMaxWidth(), trackColor = Color.White.copy(alpha = 0.32f), drawStopIndicator = {})
        }
    }
    Text(card.name, Modifier.padding(start = 2.dp, top = 8.dp), style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
    Text(card.note, Modifier.padding(start = 2.dp), color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
}

@Composable
internal fun Poster(card: Cell, width: Dp, opens: Modifier) = Box(Modifier.clip(RoundedCornerShape(12.dp)).then(opens)) {
    Picture(card.picture, card.name, width, width * 3 / 2, named = true)
    if (card.badge > 0) Badge(Modifier.align(Alignment.TopEnd).padding(8.dp).heightIn(min = 24.dp), MaterialTheme.colorScheme.error, MaterialTheme.colorScheme.onError) {
        Text("+${card.badge}", Modifier.padding(horizontal = 3.dp), style = MaterialTheme.typography.labelLarge)
    }
}

@Composable
private fun Tile(row: Strip, card: Cell) = Surface(Modifier.clip(RoundedCornerShape(16.dp)).opens(row, card), color = MaterialTheme.colorScheme.surfaceContainerHigh) {
    Column(Modifier.widthIn(min = 128.dp, max = 220.dp).heightIn(min = 72.dp).padding(horizontal = 16.dp, vertical = 12.dp), Arrangement.Center) {
        Text(card.name, style = MaterialTheme.typography.titleMedium, maxLines = 2, overflow = TextOverflow.Ellipsis)
        if (card.note.isNotEmpty()) Text(card.note, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium, maxLines = 1)
    }
}

/** named: its name stands there till the picture has come, and for the ear. */
@Composable
internal fun Picture(url: String, name: String, width: Dp, height: Dp, named: Boolean = false) {
    val key = with(LocalDensity.current) { Pictures.Key(url, width.roundToPx(), height.roundToPx()) }
    var shot by remember(key) { mutableStateOf<Pictures.Shot?>(null) }
    DisposableEffect(key) {
        val it = Pictures.use(key)
        shot = it
        onDispose { Pictures.leave(it) }
    }
    Box(Modifier.size(width, height).background(MaterialTheme.colorScheme.surfaceContainerHigh).semantics { if (named) contentDescription = name }) {
        val image = shot?.image
        if (image != null) Image(image, null, Modifier.fillMaxSize(), contentScale = ContentScale.Crop)
        else if (named) Text(name, Modifier.padding(10.dp), color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium, maxLines = 5, overflow = TextOverflow.Ellipsis)
    }
}

/* ---- over them ---- */

@Composable
private fun Said(words: String, modifier: Modifier) = Surface(modifier.widthIn(max = 560.dp).semantics { liveRegion = LiveRegionMode.Polite }, RoundedCornerShape(12.dp), MaterialTheme.colorScheme.inverseSurface, shadowElevation = 6.dp) {
    Text(words, Modifier.padding(16.dp), style = MaterialTheme.typography.bodyMedium)
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun HeldMenu(held: Held, shown: Shown) {
    var sure by remember { mutableStateOf<Part?>(null) } // it can't be taken back, so it's asked for twice
    val folders = remember { held.times } // how often they had come before they were asked for
    var asked by remember { mutableStateOf(false) }
    if (asked && shown.said.isNotEmpty()) LaunchedEffect(shown.said) { Views.closeMenu() } // there are none, or the cinema said something else
    // (half open it would take a second Back to close)
    ModalBottomSheet({ Views.closeMenu() }, sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)) {
        Column(Modifier.verticalScroll(rememberScrollState())) {
            Text(held.name, Modifier.padding(horizontal = 24.dp).padding(bottom = 12.dp), style = MaterialTheme.typography.titleLarge)
            if (!held.known || (asked && held.times == folders)) Box(Modifier.fillMaxWidth().padding(24.dp), Alignment.Center) { CircularProgressIndicator() }
            else if (asked) held.folders.forEachIndexed { k, (has, name) ->
                Line(name, if (has) Icons.check else Icons.bookmark) { Views.intoFolder(k) }
            } else for (it in held.does) Line(it.name, icons[it.part] ?: Icons.more) {
                if (it.part == REMOVE) sure = it
                else {
                    Views.choose(it.part)
                    if (it.part == FOLDERS) asked = true else Views.closeMenu()
                }
            }
        }
    }
    sure?.let {
        AlertDialog(
            { sure = null }, { TextButton({ Views.choose(it.part); Views.closeMenu() }) { Text(it.name) } }, dismissButton = { TextButton({ sure = null }) { Text(shown.words[Word.CANCEL.ordinal]) } },
            title = { Text(held.name) }, text = { Text(shown.words[Word.MARKS_GO.ordinal]) },
        )
    }
}

internal val icons: Map<Int, ImageVector> = mapOf(PLAY to Icons.play, ANEW to Icons.replay, FOLDERS to Icons.bookmark, FOLLOW to Icons.bell, SEEN to Icons.check, REMOVE to Icons.delete)

@Composable
internal fun Line(name: String, icon: ImageVector, does: () -> Unit) =
    ListItem({ Text(name) }, Modifier.clickable(onClick = does), leadingContent = { Icon(icon, null) }, colors = ListItemDefaults.colors(containerColor = Color.Transparent))

@Composable
private fun NewFolder(shown: Shown) {
    var name by remember { mutableStateOf("") }
    val close = { Views.naming = false }
    AlertDialog(
        close, { TextButton({ Views.newFolder(name); close() }, enabled = name.isNotBlank()) { Text(shown.words[Word.CREATE.ordinal]) } }, dismissButton = { TextButton(close) { Text(shown.words[Word.CANCEL.ordinal]) } },
        title = { Text(shown.words[Word.NEW_FOLDER.ordinal]) }, text = { OutlinedTextField(name, { name = it.take(60) }, label = { Text(shown.words[Word.FOLDER_NAME.ordinal]) }, singleLine = true) },
    )
}
