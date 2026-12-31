package com.kpuppy.app

import androidx.compose.animation.animateContentSize
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListScope
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp

/** A title's page: on a phone one column, on a tablet its episodes beside what it's about. */

/** Of page.h. */
private const val EPISODE_PLAY = 0
private const val EPISODE_LOAD = 1
private const val EPISODE_SEEN = 2
private const val EPISODE_SEASON = 3

/** What lies over the page; the choice before a download is the page's own (offer). */
private sealed interface Over {
    data object Votes : Over
    data object People : Over
    data object Folders : Over
    data class Of(val k: Int) : Over // an episode's menu
}

@Composable
internal fun TitleScreen(page: TitlePage, words: List<String>, casts: Boolean, around: PaddingValues) = Surface(Modifier.fillMaxSize(), color = MaterialTheme.colorScheme.background) {
    fun word(w: Word) = words.getOrElse(w.ordinal) { "" }
    var over by remember { mutableStateOf<Over?>(null) }
    var folders by remember { mutableIntStateOf(-1) } // how often they had come before they were asked for
    LaunchedEffect(page.times) {
        if (folders >= 0 && page.times != folders) over = Over.Folders
        folders = -1
    }
    val does = { what: Int ->
        when (what) {
            LOAD -> Views.offer(-1)
            GOOD, BAD -> over = Over.Votes
            else -> {
                if (what == FOLDERS) folders = page.times
                Views.choose(what)
            }
        }
    }
    var chosen by rememberSaveable { mutableIntStateOf(-1) } // the season; till one is chosen it's the next episode's
    val season = if (chosen in page.seasons.indices) chosen else page.episodes.getOrNull(page.next)?.season ?: 0
    val list = rememberLazyListState()
    LaunchedEffect(page.who) { if (page.who.isNotEmpty()) list.animateScrollToItem(maxOf(0, list.layoutInfo.totalItemsCount - 1)) } // a person's titles are at the foot

    BoxWithConstraints(Modifier.fillMaxSize()) {
        val ltr = LayoutDirection.Ltr
        val sides = PaddingValues.Absolute(around.calculateLeftPadding(ltr), 0.dp, around.calculateRightPadding(ltr), 0.dp)
        val top = around.calculateTopPadding()
        val foot = around.calculateBottomPadding()
        val beside = maxWidth >= 840.dp
        val beneath: LazyListScope.(Dp, Modifier) -> Unit = { pad, across ->
            if (page.episodes.isNotEmpty()) {
                item(contentType = 3) { Seasons(page, season, word(Word.EPISODES), across.padding(horizontal = pad)) { chosen = it } }
                items(page.episodes.filter { it.season == season }, { it.k }, { 4 }) { EpisodeRow(it, page, word(Word.DOWNLOAD), across.padding(horizontal = pad - 8.dp)) { over = Over.Of(it.k) } }
            }
            if (page.likes.isNotEmpty()) item(contentType = 5) { Similar(page, word(Word.SIMILAR), across.padding(horizontal = pad)) }
            if (page.likes.isNotEmpty() && (page.episodes.isNotEmpty() || !beside)) item(contentType = 6) { Likes(page, pad, across) }
            else items(page.likes.chunked(4), contentType = { 7 }) { row -> // a film's have the whole side for them
                Row(across.padding(horizontal = pad).padding(bottom = 12.dp), Arrangement.spacedBy(12.dp)) {
                    for (it in row) BoxWithConstraints(Modifier.weight(1f)) { Poster(it, maxWidth, Modifier.clickable { Views.open(it) }) }
                    repeat(4 - row.size) { Spacer(Modifier.weight(1f)) }
                }
            }
        }
        if (beside) {
            Behind(page, maxWidth, maxHeight, wide = true)
            Row(Modifier.fillMaxSize().padding(sides)) {
                Box(Modifier.weight(1f).fillMaxHeight(), Alignment.BottomStart) {
                    Column(Modifier.widthIn(max = 560.dp).verticalScroll(rememberScrollState()).padding(start = 24.dp, end = 24.dp, top = top + 88.dp, bottom = foot + 28.dp), Arrangement.spacedBy(14.dp)) {
                        About(page, large = true)
                        Plot(page, MaterialTheme.colorScheme.onSurface)
                        Main(page, Modifier.widthIn(max = 380.dp).fillMaxWidth())
                        Actions(page, word(Word.RATE), Modifier.widthIn(max = 420.dp), does)
                    }
                }
                if (page.episodes.isNotEmpty() || page.likes.isNotEmpty()) Surface(Modifier.weight(1f).fillMaxHeight().padding(top = top + 16.dp, end = 16.dp, bottom = foot + 16.dp), RoundedCornerShape(28.dp), MaterialTheme.colorScheme.surfaceContainerLow.copy(alpha = 0.94f)) {
                    LazyColumn(Modifier.fillMaxSize(), list, PaddingValues(vertical = 16.dp)) { beneath(20.dp, Modifier) }
                }
            }
            Top(page, ::word, 0f, Modifier.padding(sides).padding(start = 8.dp, top = top + 8.dp), does, wide = true, casts) { over = Over.People }
        } else {
            val across = Modifier.padding(sides)
            val high = minOf(if (maxWidth >= 600.dp) 480.dp else 400.dp, maxHeight * 0.72f) // (on a phone's side the main button is in sight)
            val pad = if (maxWidth >= 600.dp) 24.dp else 16.dp
            LazyColumn(Modifier.fillMaxSize(), list, PaddingValues(bottom = foot + 24.dp)) {
                item(contentType = 0) {
                    Box(Modifier.fillMaxWidth().height(high)) {
                        Behind(page, this@BoxWithConstraints.maxWidth, high, wide = false)
                        Box(across.padding(horizontal = pad).align(Alignment.BottomStart)) { About(page, large = false) }
                    }
                }
                item(contentType = 1) {
                    Column(across.padding(horizontal = pad).padding(top = 16.dp).widthIn(max = 560.dp), Arrangement.spacedBy(16.dp)) {
                        Main(page, Modifier.fillMaxWidth())
                        Actions(page, word(Word.RATE), Modifier, does)
                        Plot(page, MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                }
                beneath(pad, across)
            }
            val gone by remember { derivedStateOf { list.firstVisibleItemIndex > 0 } }
            val shade by animateFloatAsState(if (gone) 1f else 0f, label = "the bar's ground")
            Box(Modifier.fillMaxWidth().background(MaterialTheme.colorScheme.surfaceContainer.copy(alpha = shade)).padding(sides).padding(top = top)) { Top(page, ::word, shade, Modifier, does, casts = casts) { over = Over.People } }
        }
    }

    val close = { over = null }
    when (val it = over) {
        null -> {}
        Over.Votes -> Sheet(word(Word.RATE), close) {
            for (v in page.votes) Line(v.name, if (v.what == GOOD) Icons.good else Icons.bad) { Views.choose(v.what); close() }
        }
        Over.People -> Sheet(word(Word.CAST), close) {
            if (page.who.isNotEmpty()) Line(word(Word.SIMILAR), Icons.catalogue) { Views.ofPerson(0); close() }
            page.people.forEachIndexed { k, (directs, name) -> Line(if (directs) "$name, ${word(Word.DIRECTOR)}" else name, Icons.person) { Views.ofPerson(k + 1); close() } }
        }
        Over.Folders -> Sheet(word(Word.BOOKMARK), close) {
            page.folders.forEachIndexed { k, (has, name) -> Line(name, if (has) Icons.check else Icons.bookmark) { Views.intoFolder(k) } }
        }
        is Over.Of -> page.episodes.getOrNull(it.k)?.let { e ->
            Sheet(e.name, close) {
                Line(word(Word.PLAY), Icons.play) { Views.choose(e, EPISODE_PLAY); close() }
                if (page.loads) Line(word(Word.DOWNLOAD), Icons.download) { Views.offer(e.k); close() }
                if (page.marks) Line(word(if (e.seen) Word.UNMARK else Word.MARK), Icons.check) { Views.choose(e, EPISODE_SEEN); close() }
                val mark = page.seasons.getOrNull(e.season)?.mark ?: ""
                if (mark.isNotEmpty()) Line(mark, Icons.check) { Views.choose(e, EPISODE_SEASON); close() }
            }
        }
    }
    page.offer?.let { offer ->
        Sheet(offer.name, { Views.noOffer() }) {
            if (offer.lines.isEmpty()) Box(Modifier.fillMaxWidth().padding(24.dp), Alignment.Center) { CircularProgressIndicator() }
            offer.lines.forEachIndexed { k, (now, name) ->
                ListItem({ Text(name) }, Modifier.clickable { Views.chooseOffered(k) }, trailingContent = { if (now) Icon(Icons.check, null) }, colors = ListItemDefaults.colors(containerColor = Color.Transparent))
            }
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun Sheet(name: String, close: () -> Unit, inside: @Composable ColumnScope.() -> Unit) = ModalBottomSheet(close, sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)) {
    Column(Modifier.verticalScroll(rememberScrollState())) {
        Text(name, Modifier.padding(horizontal = 24.dp).padding(bottom = 12.dp), style = MaterialTheme.typography.titleLarge)
        inside()
    }
}

/** Back, and what's done seldom. */
@Composable
private fun Top(page: TitlePage, word: (Word) -> String, shade: Float, modifier: Modifier, does: (Int) -> Unit, wide: Boolean = false, casts: Boolean, people: () -> Unit) = Row(modifier.fillMaxWidth().height(64.dp).padding(horizontal = 8.dp), Arrangement.spacedBy(if (wide) 8.dp else 0.dp), verticalAlignment = Alignment.CenterVertically) {
    val over = IconButtonDefaults.iconButtonColors(Color.Black.copy(alpha = 0.4f * (1 - shade)), Color.White)
    IconButton({ Views.back(page) }, Modifier.semantics { contentDescription = word(Word.BACK) }, colors = over) { Icon(Icons.back, null) }
    if (!wide) Text(page.name, Modifier.weight(1f).padding(horizontal = 12.dp).alpha(shade), style = MaterialTheme.typography.titleLarge, maxLines = 1, overflow = TextOverflow.Ellipsis)
    if (casts) IconButton({ Views.film(CAST_IT) }, Modifier.semantics { contentDescription = word(Word.TO_TV) }, colors = over) { Icon(Icons.cast, null) }
    if (page.more.isNotEmpty() || page.people.isNotEmpty()) Box {
        var open by remember { mutableStateOf(false) }
        IconButton({ open = true }, Modifier.semantics { contentDescription = word(Word.MORE) }, colors = over) { Icon(Icons.more, null) }
        DropdownMenu(open, { open = false }) {
            for (it in page.more) DropdownMenuItem({ Text(it.name) }, { open = false; does(it.what) }, leadingIcon = { Icon(if (it.what == ANEW) Icons.replay else Icons.tv, null) })
            if (page.people.isNotEmpty()) DropdownMenuItem({ Text(word(Word.CAST)) }, { open = false; people() }, leadingIcon = { Icon(Icons.person, null) })
        }
    }
}

/** The title's picture, dark where words lie over it. */
@Composable
private fun Behind(page: TitlePage, width: Dp, height: Dp, wide: Boolean) = Box(Modifier.size(width, height)) {
    val ground = MaterialTheme.colorScheme.background
    Picture(page.picture, page.name, width, height)
    if (wide) Box(Modifier.fillMaxSize().background(Brush.horizontalGradient(0f to Color.Black.copy(alpha = 0.55f), 0.6f to Color.Transparent)))
    Box(Modifier.fillMaxSize().background(if (wide) Brush.verticalGradient(0.12f to Color.Transparent, 0.84f to ground) else Brush.verticalGradient(0f to Color.Black.copy(alpha = 0.25f), 0.3f to Color.Transparent, 0.45f to Color.Transparent, 1f to ground)))
}

@Composable
private fun About(page: TitlePage, large: Boolean) = Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
    val type = MaterialTheme.typography
    val style = if (page.name.length > 24) type.headlineLarge else if (large) type.displayLarge else type.displayMedium
    Text(page.name, Modifier.semantics { heading() }, style = style, maxLines = 3, overflow = TextOverflow.Ellipsis)
    Text(page.facts.joinToString(" · "), style = type.bodyMedium, maxLines = 2, overflow = TextOverflow.Ellipsis)
    if (page.rates.isNotEmpty()) Text(page.rates.joinToString("   "), style = type.labelLarge)
}

@Composable
private fun Main(page: TitlePage, modifier: Modifier) = Button({ Views.choose(PLAY) }, modifier.height(56.dp), enabled = page.known) {
    val it = page.main.firstOrNull()
    if (it == null) CircularProgressIndicator(Modifier.size(24.dp), strokeWidth = 3.dp)
    else {
        Icon(Icons.play, null)
        Text(it.name, Modifier.padding(start = 8.dp), style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

/** Those under the main button, as icons with a word each. */
@Composable
private fun Actions(page: TitlePage, rate: String, modifier: Modifier, does: (Int) -> Unit) = Row(modifier.fillMaxWidth().heightIn(min = 72.dp), Arrangement.spacedBy(4.dp)) {
    val all = page.does + if (page.votes.isEmpty()) emptyList() else listOf(Does(page.votes.find { it.on }?.what ?: GOOD, rate, page.votes.any { it.on }))
    for (it in all) Column(Modifier.weight(1f).clip(RoundedCornerShape(16.dp)).clickable { does(it.what) }.padding(vertical = 4.dp), Arrangement.spacedBy(6.dp), Alignment.CenterHorizontally) {
        val scheme = MaterialTheme.colorScheme
        Box(Modifier.size(56.dp, 40.dp).background(if (it.on) scheme.secondaryContainer else scheme.surfaceContainerHighest, RoundedCornerShape(if (it.on) 12.dp else 20.dp)), Alignment.Center) {
            val tint = if (it.on) scheme.onSecondaryContainer else scheme.onSurface
            if (it.what == LOAD && page.got in 0..99) Percent(page.got, tint) else Icon(actionIcon(it), null, tint = tint)
        }
        Text(it.name, style = MaterialTheme.typography.labelMedium, textAlign = TextAlign.Center, maxLines = 2, overflow = TextOverflow.Ellipsis)
    }
}

private fun actionIcon(it: Does): ImageVector = when (it.what) {
    LOAD -> if (it.on) Icons.check else Icons.download
    GOOD -> Icons.good
    BAD -> Icons.bad
    else -> icons[it.what] ?: Icons.more
}

@Composable
private fun Percent(got: Int, tint: Color) = Text("$got %", color = tint, style = MaterialTheme.typography.labelMedium)

/** Its beginning; pressed, all of it. */
@Composable
private fun Plot(page: TitlePage, color: Color) {
    var all by rememberSaveable { mutableStateOf(false) }
    if (page.plot.isEmpty()) return
    Column(Modifier.animateContentSize().clip(RoundedCornerShape(8.dp)).clickable { all = !all }, Arrangement.spacedBy(8.dp)) {
        Text(page.plot, color = color, style = MaterialTheme.typography.bodyLarge, maxLines = if (all) Int.MAX_VALUE else 4, overflow = TextOverflow.Ellipsis)
        if (all && page.original.isNotEmpty()) Text(page.original, color = color, style = MaterialTheme.typography.labelLarge)
    }
}

/* ---- the episodes and what's like it ---- */

@Composable
private fun Seasons(page: TitlePage, season: Int, name: String, modifier: Modifier, choose: (Int) -> Unit) = Row(modifier.fillMaxWidth().padding(top = 12.dp).heightIn(min = 56.dp), Arrangement.SpaceBetween, Alignment.CenterVertically) {
    Text(name, Modifier.semantics { heading() }, style = MaterialTheme.typography.titleLarge)
    val now = page.seasons.getOrNull(season)?.name ?: ""
    if (now.isNotEmpty()) Box {
        var open by remember { mutableStateOf(false) }
        OutlinedButton({ open = true }, enabled = page.seasons.size > 1, shape = RoundedCornerShape(8.dp), contentPadding = PaddingValues(start = 16.dp, end = 8.dp)) {
            Text(now, color = MaterialTheme.colorScheme.onSurface)
            if (page.seasons.size > 1) Icon(Icons.down, null) else Spacer(Modifier.width(8.dp))
        }
        DropdownMenu(open, { open = false }) {
            page.seasons.forEachIndexed { i, it -> DropdownMenuItem({ Text(it.name) }, { open = false; choose(i) }, trailingIcon = { if (i == season) Icon(Icons.check, null) }) }
        }
    }
}

@Composable
private fun EpisodeRow(it: Episode, page: TitlePage, load: String, modifier: Modifier, menu: () -> Unit) {
    val scheme = MaterialTheme.colorScheme
    Row(modifier.fillMaxWidth().clip(RoundedCornerShape(16.dp)).background(if (it.k == page.next) scheme.surfaceContainerHigh else Color.Transparent).combinedClickable(onLongClick = menu) { Views.choose(it, EPISODE_PLAY) }.padding(8.dp), Arrangement.spacedBy(12.dp), Alignment.CenterVertically) {
        Box(Modifier.clip(RoundedCornerShape(10.dp))) {
            Picture(it.picture, it.name, 128.dp, 72.dp)
            if (it.done >= 0) LinearProgressIndicator({ it.done / 100f }, Modifier.align(Alignment.BottomCenter).padding(horizontal = 8.dp).padding(bottom = 7.dp).width(112.dp), trackColor = Color.White.copy(alpha = 0.32f), drawStopIndicator = {})
        }
        Column(Modifier.weight(1f), Arrangement.spacedBy(2.dp)) {
            Text(it.name, style = MaterialTheme.typography.titleSmall, maxLines = 3, overflow = TextOverflow.Ellipsis)
            if (it.note.isNotEmpty()) Text(it.note, color = scheme.onSurfaceVariant, style = MaterialTheme.typography.bodySmall)
        }
        if (page.loads) IconButton({ Views.offer(it.k) }, Modifier.semantics { contentDescription = "$load: ${it.name}" }) {
            if (it.got in 0..99) Percent(it.got, scheme.primary) else Icon(if (it.got == 100) Icons.check else Icons.download, null, tint = if (it.got == 100) scheme.primary else scheme.onSurfaceVariant)
        }
    }
}

@Composable
private fun Similar(page: TitlePage, similar: String, modifier: Modifier) =
    Text(page.who.ifEmpty { similar }, modifier.padding(top = 16.dp, bottom = 8.dp).semantics { heading() }, style = MaterialTheme.typography.titleLarge)

@Composable
private fun Likes(page: TitlePage, pad: Dp, across: Modifier) = LazyRow(across, contentPadding = PaddingValues(horizontal = pad), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
    items(page.likes) { Poster(it, 116.dp, Modifier.clickable { Views.open(it) }) }
}
