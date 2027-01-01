package com.kpuppy.app

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListScope
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp

/** What's gone to from "My list": what's kept on the device, and the settings. */
@Composable
private fun Listed(name: String, shown: Shown, room: PaddingValues, content: LazyListScope.() -> Unit) = Surface(Modifier.fillMaxSize(), color = MaterialTheme.colorScheme.background) {
    LazyColumn(Modifier.fillMaxSize(), contentPadding = room, horizontalAlignment = Alignment.CenterHorizontally) {
        item {
            Row(Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(horizontal = 4.dp).heightIn(min = 64.dp), verticalAlignment = Alignment.CenterVertically) {
                IconButton({ Views.backFromGrid() }) { Icon(Icons.back, shown.words.getOrNull(Word.BACK.ordinal)) }
                Text(name, Modifier.padding(start = 4.dp).semantics { heading() }, style = MaterialTheme.typography.titleLarge)
            }
        }
        content()
    }
}

/** It can't be taken back, so it's asked for twice. */
@Composable
private fun Sure(does: String, about: String, shown: Shown, close: () -> Unit, press: () -> Unit) = AlertDialog(
    close, { TextButton({ press(); close() }) { Text(does) } }, dismissButton = { TextButton(close) { Text(shown.words[Word.CANCEL.ordinal]) } }, title = { Text(does) }, text = { Text(about) },
)

@Composable
internal fun KeptScreen(kept: Kept, shown: Shown, room: PaddingValues) {
    var away by remember { mutableStateOf<Download?>(null) }
    val delete = shown.words.getOrElse(Word.DELETE.ordinal) { "" }
    Listed(kept.name, shown, room) {
        items(kept.all, { it.serial }) {
            Row(Modifier.widthIn(max = 720.dp).fillMaxWidth().clickable { Views.playKept(it) }.padding(start = 16.dp, end = 4.dp, top = 8.dp, bottom = 8.dp), Arrangement.spacedBy(14.dp), Alignment.CenterVertically) {
                Box(Modifier.clip(RoundedCornerShape(8.dp))) { Picture(it.picture, it.name, 64.dp, 96.dp) }
                Column(Modifier.weight(1f), Arrangement.spacedBy(3.dp)) {
                    Text(it.name, style = MaterialTheme.typography.titleMedium, maxLines = 2, overflow = TextOverflow.Ellipsis)
                    Text(it.about, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodySmall, maxLines = 2, overflow = TextOverflow.Ellipsis)
                    Text(it.state, color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodySmall)
                    if (!it.there || it.part in 1..99) LinearProgressIndicator({ it.part / 100f }, Modifier.fillMaxWidth().padding(top = 4.dp), drawStopIndicator = {})
                }
                if (it.paused >= 0) Icon(if (it.paused != 0) Icons.download else Icons.pause, shown.words.getOrNull((if (it.paused != 0) Word.RESUME else Word.PAUSE).ordinal), tint = MaterialTheme.colorScheme.primary)
                IconButton({ away = it }) { Icon(Icons.delete, "$delete: ${it.name}") }
            }
        }
        item { Text(kept.room, Modifier.widthIn(max = 720.dp).fillMaxWidth().padding(16.dp), color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium) }
    }
    away?.let { Sure(delete, listOf(it.name, it.about).filter(String::isNotEmpty).joinToString("\n"), shown, { away = null }) { Views.removeKept(it) } }
}

@Composable
internal fun SettingsScreen(settings: Settings, shown: Shown, room: PaddingValues) {
    var chosen by remember { mutableStateOf<Int?>(null) } // the row whose options are open
    var sure by remember { mutableStateOf<Setting?>(null) } // what's asked about
    val clear = ListItemDefaults.colors(containerColor = Color.Transparent)
    Listed(settings.name, shown, room) {
        if (settings.user.isNotEmpty()) item {
            Surface(Modifier.padding(horizontal = 16.dp, vertical = 8.dp).widthIn(max = 688.dp).fillMaxWidth(), RoundedCornerShape(20.dp), MaterialTheme.colorScheme.surfaceContainer) {
                ListItem({ Text(settings.user) }, supportingContent = { Text(settings.until) }, leadingContent = { Icon(Icons.person, null) }, colors = clear)
            }
        }
        items(settings.rows, { it.row }) {
            val wide = Modifier.widthIn(max = 720.dp).fillMaxWidth()
            when {
                it.leaves -> ListItem({ Text(it.name, color = MaterialTheme.colorScheme.error) }, wide.clickable { sure = it }, colors = clear)
                it.switch && !it.waits -> ListItem(
                    { Text(it.name) }, wide.toggleable(it.now != 0, role = Role.Switch) { _ -> if (it.sure.isEmpty()) Views.set(it, 0) else sure = it }, supportingContent = { Text(it.about) },
                    trailingContent = { Switch(it.now != 0, null) }, colors = clear,
                )
                // (what the cinema hasn't told yet is asked for anew by a press)
                else -> ListItem({ Text(it.name) }, wide.clickable { if (it.waits) Views.set(it, 0) else chosen = it.row }, supportingContent = { Text(if (it.waits) "…" else it.options.getOrElse(it.now) { "" }) }, colors = clear)
            }
        }
    }
    settings.rows.find { it.row == chosen }?.let { Options(it) { chosen = null } }
    sure?.let { Sure(it.sure, it.sureAbout, shown, { sure = null }) { Views.set(it, 0) } }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun Options(it: Setting, close: () -> Unit) = ModalBottomSheet(close, sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)) {
    Column(Modifier.verticalScroll(rememberScrollState())) {
        Text(it.name, Modifier.padding(horizontal = 16.dp).semantics { heading() }, style = MaterialTheme.typography.titleLarge)
        Text(it.about, Modifier.padding(horizontal = 16.dp, vertical = 8.dp), color = MaterialTheme.colorScheme.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium)
        it.options.forEachIndexed { k, name ->
            ListItem(
                { Text(name) }, Modifier.clickable { Views.set(it, k); close() }, leadingContent = { RadioButton(k == it.now, null) }, colors = ListItemDefaults.colors(containerColor = Color.Transparent),
            )
        }
    }
}
