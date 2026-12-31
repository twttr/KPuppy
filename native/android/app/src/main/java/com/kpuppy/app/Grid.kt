package com.kpuppy.app

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.grid.*
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp

/** Titles in a grid: the catalogue with its filters, the search, the channels, and any whole list, which has a way back. */
@Composable
internal fun GridScreen(grid: Grid, shown: Shown, large: Boolean, room: PaddingValues) = Surface(Modifier.fillMaxSize(), color = MaterialTheme.colorScheme.background) {
    val ltr = LayoutDirection.Ltr
    val pad = if (large) 24.dp else 16.dp
    val left = room.calculateLeftPadding(ltr) + pad
    val right = room.calculateRightPadding(ltr) + pad
    val whole = grid.id > 0
    var chosen by remember { mutableStateOf<Int?>(null) } // the filter whose options are open
    key(if (whole) grid.id else shown.part) {
        val list = rememberLazyGridState()
        var times by rememberSaveable { mutableIntStateOf(grid.times) }
        var top by remember { mutableIntStateOf(Views.toTop) }
        LaunchedEffect(grid.times, Views.toTop) {
            if (times != grid.times) list.scrollToItem(0) else if (top != Views.toTop) list.animateScrollToItem(0)
            times = grid.times
            top = Views.toTop
        }
        val near by remember { derivedStateOf { list.layoutInfo.run { (visibleItemsInfo.lastOrNull()?.index ?: 0) > totalItemsCount - 16 } } }
        LaunchedEffect(near, grid.more, grid.waits, grid.cells.size) { if (near && grid.more && !grid.waits) Views.goOn() }

        Column(Modifier.padding(top = room.calculateTopPadding())) {
            if (grid.search) Field(grid, shown, Modifier.padding(start = left, end = right, top = 12.dp, bottom = 8.dp))
            else if (whole) Row(Modifier.padding(start = left - 12.dp, end = right).heightIn(min = 64.dp), verticalAlignment = Alignment.CenterVertically) {
                IconButton({ Views.backFromGrid() }) { Icon(Icons.back, shown.words.getOrNull(Word.BACK.ordinal)) }
                Text(grid.name, Modifier.padding(start = 4.dp).semantics { heading() }, style = MaterialTheme.typography.titleLarge, maxLines = 1, overflow = TextOverflow.Ellipsis)
            } else Head(shown, Modifier.padding(start = left, end = right))
            LazyVerticalGrid(
                GridCells.Adaptive(if (large) 136.dp else 104.dp), Modifier.fillMaxSize(), list,
                PaddingValues(start = left, end = right, bottom = room.calculateBottomPadding() + 16.dp), horizontalArrangement = Arrangement.spacedBy(if (large) 16.dp else 12.dp), verticalArrangement = Arrangement.spacedBy(16.dp),
            ) {
                fun line(key: String, content: @Composable () -> Unit) = item(key, { GridItemSpan(maxLineSpan) }, key) { content() }
                if (!whole && !grid.search && shown.beside.isNotEmpty()) line("head") { Beside(shown, Modifier) }
                if (grid.filters.isNotEmpty()) line("filters") { Filters(grid) { chosen = it } }
                if (grid.search && grid.looked.isEmpty()) {
                    if (grid.searched.isNotEmpty()) line("searched") { Searched(grid, shown) }
                    for (row in shown.rows) line("row ${row.row}") { Tiles(row) }
                } else {
                    items(grid.cells, { it.k }, contentType = { 0 }) { if (grid.channels) Channel(it) else Title(it) }
                    if (grid.waits) line("waits") { Box(Modifier.fillMaxWidth().padding(32.dp), Alignment.Center) { CircularProgressIndicator() } }
                    else if (grid.empty.isNotEmpty() || grid.failed) line("empty") {
                        Column(Modifier.fillMaxWidth().padding(vertical = 32.dp), Arrangement.spacedBy(16.dp), Alignment.CenterHorizontally) {
                            Text(grid.empty, color = MaterialTheme.colorScheme.onSurfaceVariant, textAlign = TextAlign.Center)
                            if (grid.failed) FilledTonalButton({ Views.goOn() }) { Text(shown.words[Word.AGAIN.ordinal]) }
                        }
                    }
                }
            }
        }
    }
    grid.filters.find { it.f == chosen }?.let { Options(it) { chosen = null } }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun Title(card: Cell) = BoxWithConstraints {
    Column(Modifier.clip(RoundedCornerShape(12.dp)).combinedClickable(onLongClick = { Views.menu(card) }) { Views.press(card) }) {
        Poster(card, this@BoxWithConstraints.maxWidth, Modifier)
        Text(card.name, Modifier.padding(top = 6.dp), style = MaterialTheme.typography.labelLarge, maxLines = 2, overflow = TextOverflow.Ellipsis)
        Text(card.note, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodySmall, maxLines = 1)
    }
}

@Composable
private fun Channel(card: Cell) = Surface({ Views.press(card) }, shape = RoundedCornerShape(16.dp), color = MaterialTheme.colorScheme.surfaceContainerHigh) {
    Column(Modifier.fillMaxWidth().height(148.dp).padding(12.dp), Arrangement.spacedBy(8.dp), Alignment.CenterHorizontally) {
        Box(Modifier.clip(RoundedCornerShape(8.dp))) { Picture(card.picture, card.name, 72.dp, 72.dp) }
        Text(card.name, style = MaterialTheme.typography.labelLarge, textAlign = TextAlign.Center, maxLines = 2, overflow = TextOverflow.Ellipsis)
    }
}

/* ---- the filters ---- */

private const val SORT = 6 // of catalogue.h

@Composable
private fun Filters(grid: Grid, open: (Int) -> Unit) = Row(Modifier.horizontalScroll(rememberScrollState()), Arrangement.spacedBy(8.dp)) {
    for (it in grid.filters) FilterChip(it.now != 0 && it.f != SORT, { open(it.f) }, { Text(it.name) }, trailingIcon = { Icon(Icons.down, null, Modifier.size(18.dp)) })
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun Options(filter: Filter, close: () -> Unit) = ModalBottomSheet(close, sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)) {
    LazyColumn(state = rememberLazyListState(maxOf(0, filter.now - 2))) {
        itemsIndexed(filter.options) { k, name ->
            ListItem(
                { Text(name) }, Modifier.clickable { Views.choose(filter, k); close() }, colors = ListItemDefaults.colors(containerColor = Color.Transparent),
                trailingContent = { if (k == filter.now) Icon(Icons.check, null, tint = MaterialTheme.colorScheme.primary) },
            )
        }
    }
}

/* ---- the search ---- */

@Composable
private fun Field(grid: Grid, shown: Shown, modifier: Modifier) {
    val focus = LocalFocusManager.current
    val hint = shown.words.getOrElse(Word.HINT.ordinal) { "" }
    var words by rememberSaveable { mutableStateOf(grid.looked) }
    LaunchedEffect(grid.looked) { if (grid.looked != words && Views.lookedFor != words) words = grid.looked } // one of the last searches was chosen
    TextField(
        words, { words = it.take(75); Views.lookFor(words) }, modifier.widthIn(max = 640.dp).fillMaxWidth().semantics { contentDescription = hint }, singleLine = true, shape = RoundedCornerShape(28.dp),
        placeholder = { Text(hint) }, leadingIcon = { Icon(Icons.search, null) },
        trailingIcon = { if (words.isNotEmpty()) IconButton({ words = ""; Views.lookFor("") }) { Icon(Icons.close, shown.words.getOrNull(Word.CANCEL.ordinal)) } },
        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Search), keyboardActions = KeyboardActions(onSearch = { focus.clearFocus() }),
        colors = TextFieldDefaults.colors(focusedIndicatorColor = Color.Transparent, unfocusedIndicatorColor = Color.Transparent, focusedContainerColor = MaterialTheme.colorScheme.surfaceContainerHigh, unfocusedContainerColor = MaterialTheme.colorScheme.surfaceContainerHigh),
    )
}

@Composable
private fun Searched(grid: Grid, shown: Shown) = Column {
    Text(shown.words[Word.SEARCHED.ordinal], Modifier.padding(top = 8.dp, bottom = 4.dp).semantics { heading() }, style = MaterialTheme.typography.titleLarge)
    for (it in grid.searched) Line(it, Icons.replay) { Views.lookFor(it) }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun Tiles(row: Strip) = Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
    Text(row.name, Modifier.semantics { heading() }, style = MaterialTheme.typography.titleLarge)
    FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp)) { for (it in row.cells) SuggestionChip({ Views.press(row, it) }, { Text(it.name) }) }
}
