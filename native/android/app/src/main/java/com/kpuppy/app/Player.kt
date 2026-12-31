package com.kpuppy.app

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.scale
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.semantics.*
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/** What's over the film. Where nothing of it is, a finger is SDL's: it shows and hides this, jumps, and changes the light and the sound (player.c). */

/** Of player.h and film.h. */
private const val BACK = 0
private const val PAUSE = 1
private const val EARLIER = 2
private const val LATER = 3
private const val NEXT = 4
private const val OFFER = 5
internal const val CAST_IT = 6
private const val RETRY = 7
private const val STAY = 8
private const val SAYS_NEXT = 2
private const val SAYS_FAILED = 3
private const val EPISODES = 4

private val PANEL = 320.dp

@Composable
internal fun FilmScreen(film: Playing, shown: Shown, around: PaddingValues) = BoxWithConstraints(Modifier.fillMaxSize()) {
    fun word(w: Word) = shown.words.getOrElse(w.ordinal) { "" }
    val tall = maxHeight > maxWidth
    val away = film.cast.isNotEmpty()
    val beside = film.open >= 0 && !tall // the panel has a side of its own
    if (away) Away(film, maxWidth, maxHeight, tall)
    CompositionLocalProvider(LocalContentColor provides Color.White) {
        if (away && tall && film.says == 0) Remote(film, shown.casts != 0, ::word, Modifier.padding(around))
        else {
            val room = Modifier.fillMaxSize().padding(around).padding(end = if (beside) PANEL else 0.dp)
            AnimatedVisibility(film.up || film.says != 0, enter = fadeIn(), exit = fadeOut()) {
                Box(Modifier.fillMaxSize().background(Brush.verticalGradient(0f to Color.Black.copy(alpha = 0.6f), 0.4f to Color.Black.copy(alpha = 0.12f), 1f to Color.Black.copy(alpha = 0.72f))))
                Box(room) {
                    Top(film, shown.casts != 0, this@BoxWithConstraints.maxWidth < 500.dp, ::word, Modifier.align(Alignment.TopCenter))
                    if (film.says != 0) Says(film, ::word, Modifier.align(Alignment.Center))
                    else {
                        if (!film.waits) Trio(film, ::word, Modifier.align(Alignment.Center))
                        Column(Modifier.align(Alignment.BottomCenter).padding(horizontal = 24.dp).padding(bottom = 12.dp)) {
                            if (away && film.note.isNotEmpty()) Text(film.note, Modifier.padding(bottom = 8.dp), style = MaterialTheme.typography.bodyMedium)
                            if (film.length > 0) Scrub(film, ::word)
                        }
                    }
                }
            }
            if (film.waits && film.says == 0) CircularProgressIndicator(Modifier.align(Alignment.Center))
            val lift by animateDpAsState(if (film.up) 104.dp else 24.dp, label = "over the bar")
            if (film.offer.isNotEmpty()) Box(room) { Button({ Views.film(OFFER) }, Modifier.align(Alignment.BottomEnd).padding(end = 24.dp, bottom = lift).heightIn(min = 48.dp)) { Text(film.offer) } }
        }
        if (film.open >= 0) Panel(
            film, ::word, tall, around,
            if (tall) Modifier.align(Alignment.BottomCenter).fillMaxWidth().heightIn(max = maxHeight * 0.6f) else Modifier.align(Alignment.CenterEnd).width(PANEL + around.calculateRightPadding(LayoutDirection.Ltr)).fillMaxHeight(),
        )
    }
}

/** The film is on a TV: here is a picture of it. */
@Composable
private fun Away(film: Playing, width: Dp, height: Dp, tall: Boolean) = Surface(Modifier.fillMaxSize(), color = MaterialTheme.colorScheme.background) {
    if (!tall) Picture(film.picture, film.title, width, height)
}

@Composable
private fun Top(film: Playing, casts: Boolean, narrow: Boolean, word: (Word) -> String, modifier: Modifier) = Column(modifier.fillMaxWidth().padding(horizontal = 8.dp).padding(top = 8.dp)) {
    Buttons(film, casts, narrow, word)
    if (narrow) Names(film, Modifier.padding(horizontal = 16.dp, vertical = 8.dp))
}

/** What plays: between the buttons, or under them where there's no room for it. */
@Composable
private fun Names(film: Playing, modifier: Modifier) = Column(modifier) {
    if (film.says != 0) return@Column
    Text(film.title, Modifier.semantics { heading() }, style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
    if (film.label.isNotEmpty()) Text(film.label, color = Color(0xffdcdce0), style = MaterialTheme.typography.bodyMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
}

@Composable
private fun Buttons(film: Playing, casts: Boolean, narrow: Boolean, word: (Word) -> String) = Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
    Press(Icons.back, word(Word.BACK), BACK)
    if (narrow) Spacer(Modifier.weight(1f)) else Names(film, Modifier.weight(1f).padding(horizontal = 8.dp))
    if (casts) CastButton(film.cast, word)
    if (film.says != 0) return@Row
    film.lists.find { it.list == EPISODES }?.let { IconButton({ Views.openList(EPISODES) }) { Icon(Icons.list, it.name) } }
    if (film.next) Press(Icons.skip, word(Word.NEXT_EPISODE), NEXT)
    film.lists.find { it.list != EPISODES }?.let { IconButton({ Views.openList(it.list) }) { Icon(Icons.tune, word(Word.SOUND_AND_PICTURE)) } }
}

@Composable
private fun CastButton(tv: String, word: (Word) -> String) = if (tv.isEmpty()) Press(Icons.cast, word(Word.TO_TV), CAST_IT)
else TextButton({ Views.film(CAST_IT) }) {
    Icon(Icons.cast, word(Word.TO_TV))
    Text(tv, Modifier.padding(start = 8.dp).widthIn(max = 200.dp), maxLines = 1, overflow = TextOverflow.Ellipsis)
}

@Composable
private fun Press(icon: ImageVector, name: String, what: Int) = IconButton({ Views.film(what) }) { Icon(icon, name) }

@Composable
private fun Trio(film: Playing, word: (Word) -> String, modifier: Modifier) = Row(modifier, Arrangement.spacedBy(32.dp), Alignment.CenterVertically) {
    if (film.length > 0) Ten(false, word(Word.EARLIER), EARLIER)
    FilledIconButton({ Views.film(PAUSE) }, Modifier.size(80.dp), shape = RoundedCornerShape(26.dp)) {
        Icon(if (film.paused) Icons.play else Icons.pause, word(if (film.paused) Word.PLAY else Word.PAUSE), Modifier.size(38.dp))
    }
    if (film.length > 0) Ten(true, word(Word.LATER), LATER)
}

@Composable
private fun Ten(later: Boolean, name: String, what: Int) = IconButton({ Views.film(what) }, Modifier.size(56.dp).semantics { contentDescription = name }) {
    Box(contentAlignment = Alignment.Center) {
        Icon(Icons.replay, null, Modifier.size(40.dp).scale(if (later) -1f else 1f, 1f))
        Text("10", Modifier.padding(top = 5.dp).clearAndSetSemantics { }, fontSize = 11.sp, fontWeight = FontWeight.Bold)
    }
}

private fun clock(s: Int) = if (s >= 3600) "%d:%02d:%02d".format(s / 3600, s / 60 % 60, s % 60) else "%d:%02d".format(s / 60, s % 60)

@Composable
private fun Scrub(film: Playing, word: (Word) -> String) = Column {
    var to by remember { mutableFloatStateOf(-1f) } // where a finger has it, and then till the film is there
    var held by remember { mutableStateOf(false) }
    LaunchedEffect(film.at) { if (!held) to = -1f }
    val at = if (to >= 0) to else film.at.toFloat()
    val name = word(Word.PLACE)
    Slider(
        at.coerceIn(0f, film.length.toFloat()),
        {
            held = true
            if (it.toInt() != to.toInt()) Views.film(STAY)
            to = it
        },
        Modifier.semantics {
            contentDescription = name
            stateDescription = clock(at.toInt())
        },
        onValueChangeFinished = {
            held = false
            Views.seek(to.toInt())
        }, valueRange = 0f..film.length.toFloat(),
    )
    Row {
        val style = MaterialTheme.typography.labelLarge.copy(fontFeatureSettings = "tnum")
        Text(clock(at.toInt()), Modifier.weight(1f), style = style)
        if (film.ends.isNotEmpty() && !held) Text(film.ends, Modifier.padding(end = 12.dp), color = Color.White.copy(alpha = 0.7f), style = style)
        Text("−" + clock(maxOf(0, film.length - at.toInt())), style = style)
    }
}

/** What's there in place of the film: the next episode is about to begin, or it broke off. */
@Composable
private fun Says(film: Playing, word: (Word) -> String, modifier: Modifier) = Column(modifier.widthIn(max = 560.dp).padding(horizontal = 24.dp), Arrangement.spacedBy(16.dp), Alignment.CenterHorizontally) {
    Text(film.head, Modifier.semantics { heading() }, style = MaterialTheme.typography.headlineMedium, textAlign = TextAlign.Center, maxLines = 3, overflow = TextOverflow.Ellipsis)
    if (film.note.isNotEmpty()) Text(film.note, style = MaterialTheme.typography.bodyLarge, textAlign = TextAlign.Center)
    when (film.says) {
        SAYS_NEXT, SAYS_FAILED -> Button({ Views.film(RETRY) }) { Text(word(if (film.says == SAYS_NEXT) Word.PLAY_NOW else Word.AGAIN)) }
        else -> CircularProgressIndicator()
    }
}

/** On a screen held upright, while the film is on a TV. */
@Composable
private fun Remote(film: Playing, casts: Boolean, word: (Word) -> String, modifier: Modifier) = Column(modifier.fillMaxSize().verticalScroll(rememberScrollState()).wrapContentWidth().widthIn(max = 640.dp).padding(horizontal = 20.dp, vertical = 8.dp), Arrangement.spacedBy(20.dp)) {
    Row(Modifier.fillMaxWidth(), Arrangement.SpaceBetween, Alignment.CenterVertically) {
        Press(Icons.back, word(Word.BACK), BACK)
        if (casts) CastButton(film.cast, word)
    }
    BoxWithConstraints(Modifier.clip(RoundedCornerShape(24.dp))) { Picture(film.picture, film.title, maxWidth, maxWidth * 9 / 16) }
    Column {
        Text(film.title, Modifier.semantics { heading() }, style = MaterialTheme.typography.headlineSmall, maxLines = 3, overflow = TextOverflow.Ellipsis)
        if (film.label.isNotEmpty()) Text(film.label, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyLarge)
        val under = film.subs.ifEmpty { film.note } // the subtitles aren't on the TV
        if (under.isNotEmpty()) Text(under, Modifier.padding(top = 8.dp), color = if (film.subs.isEmpty()) MaterialTheme.colorScheme.onSurfaceVariant else Color.White, style = MaterialTheme.typography.bodyLarge)
    }
    if (film.length > 0) Scrub(film, word)
    if (film.waits) CircularProgressIndicator(Modifier.align(Alignment.CenterHorizontally).size(80.dp).padding(16.dp)) else Trio(film, word, Modifier.align(Alignment.CenterHorizontally))
    if (film.offer.isNotEmpty()) Button({ Views.film(OFFER) }, Modifier.fillMaxWidth().heightIn(min = 48.dp)) { Text(film.offer) }
    if (film.loud >= 0) Row(verticalAlignment = Alignment.CenterVertically) {
        val name = word(Word.LOUDNESS)
        var to by remember(film.loud) { mutableFloatStateOf(film.loud.toFloat()) }
        Icon(Icons.sound, null, Modifier.padding(end = 12.dp))
        Slider(to, { to = it; Views.loud(it.toInt()) }, Modifier.semantics { contentDescription = name }, valueRange = 0f..100f)
    }
    val tiles = film.lists.map { Triple(it.name, it.now) { Views.openList(it.list) } } + if (film.next) listOf(Triple(word(Word.NEXT_EPISODE), "") { Views.film(NEXT) }) else emptyList()
    Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
        for (two in tiles.chunked(2)) Row(Modifier.height(IntrinsicSize.Max), Arrangement.spacedBy(10.dp)) {
            for ((name, now, press) in two) Surface(press, Modifier.weight(1f).fillMaxHeight().heightIn(min = 64.dp), shape = RoundedCornerShape(18.dp), color = MaterialTheme.colorScheme.surfaceContainerHigh) {
                Column(Modifier.padding(horizontal = 14.dp, vertical = 12.dp), Arrangement.Center) {
                    if (now.isNotEmpty()) Text(name, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodySmall)
                    Text(now.replaceFirstChar { it.uppercase() }.ifEmpty { name }, style = MaterialTheme.typography.titleMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
                }
            }
            if (two.size == 1) Spacer(Modifier.weight(1f))
        }
    }
}

/** Voices, subtitles and qualities by tabs; the episodes alone. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun Panel(film: Playing, word: (Word) -> String, tall: Boolean, around: PaddingValues, modifier: Modifier) = Surface(
    modifier, if (tall) RoundedCornerShape(topStart = 28.dp, topEnd = 28.dp) else RoundedCornerShape(topStart = 28.dp, bottomStart = 28.dp), MaterialTheme.colorScheme.surfaceContainer,
) {
    val end = if (tall) 0.dp else around.calculateRightPadding(LayoutDirection.Ltr)
    Column(Modifier.padding(top = if (tall) 12.dp else around.calculateTopPadding() + 12.dp, end = end)) {
        val tabs = film.lists.filter { it.list != EPISODES }
        val episodes = film.open == EPISODES
        Row(Modifier.padding(start = 24.dp, end = 8.dp), verticalAlignment = Alignment.CenterVertically) {
            Text(if (episodes) film.lists.find { it.list == EPISODES }?.name ?: "" else word(Word.SOUND_AND_PICTURE), Modifier.weight(1f).semantics { heading() }, style = MaterialTheme.typography.titleLarge)
            IconButton({ Views.openList(-1) }) { Icon(Icons.close, word(Word.CLOSE)) }
        }
        if (!episodes && tabs.size > 1) PrimaryTabRow(tabs.indexOfFirst { it.list == film.open }.coerceAtLeast(0), containerColor = Color.Transparent) {
            for (it in tabs) Tab(it.list == film.open, { Views.openList(it.list) }, text = { Text(it.name, maxLines = 1, overflow = TextOverflow.Ellipsis) })
        }
        key(film.open) {
            LazyColumn(state = rememberLazyListState((film.rows.indexOfFirst { it.on } - 2).coerceAtLeast(0)), contentPadding = PaddingValues(top = 8.dp, bottom = around.calculateBottomPadding() + 16.dp)) {
                itemsIndexed(film.rows) { k, it -> Choice(it, film.open, k) }
                film.also?.let { also ->
                    item { Text(also.name, Modifier.padding(start = 24.dp, end = 24.dp, top = 20.dp, bottom = 4.dp).semantics { heading() }, color = MaterialTheme.colorScheme.primary, style = MaterialTheme.typography.titleSmall) }
                    itemsIndexed(also.rows) { k, it -> if (also.rows.any { it.on }) Choice(it, also.list, k) else Look(it, also.list, k) }
                }
            }
        }
    }
}

@Composable
private fun Choice(it: Row3, list: Int, k: Int) = Row(
    Modifier.fillMaxWidth().selectable(it.on, role = Role.RadioButton) { Views.chooseRow(list, k) }.heightIn(min = 48.dp).padding(horizontal = 24.dp, vertical = 6.dp), Arrangement.spacedBy(12.dp), Alignment.CenterVertically,
) {
    Box(Modifier.size(20.dp)) { if (it.on) Icon(Icons.check, null, tint = MaterialTheme.colorScheme.primary) }
    Column {
        Text(it.name, fontWeight = if (it.on) FontWeight.SemiBold else null, style = MaterialTheme.typography.bodyLarge, maxLines = 2, overflow = TextOverflow.Ellipsis)
        if (it.more.isNotEmpty()) Text(it.more, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium)
    }
}

/** How the subtitles look: a press goes on to the next of its values. */
@Composable
private fun Look(it: Row3, list: Int, k: Int) = Row(Modifier.fillMaxWidth().clickable { Views.chooseRow(list, k) }.heightIn(min = 48.dp).padding(horizontal = 24.dp), Arrangement.spacedBy(12.dp), Alignment.CenterVertically) {
    Text(it.name, Modifier.weight(1f), style = MaterialTheme.typography.bodyLarge)
    Text(it.more, color = MaterialTheme.colorScheme.primary, style = MaterialTheme.typography.bodyLarge)
}
