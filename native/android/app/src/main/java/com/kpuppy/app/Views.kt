package com.kpuppy.app

import android.graphics.Bitmap
import android.os.Handler
import android.os.Looper
import android.util.LruCache
import androidx.annotation.Keep
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import org.json.JSONArray
import org.json.JSONObject
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit

/** What's to be shown, as platform/android/views.c tells it. [Screen] has how it looks. */
data class Cell(val k: Int, val id: Int, val badge: Int, val done: Int, val name: String, val picture: String, val note: String)
data class Strip(val row: Int, val name: String, val waits: Boolean, val wide: Boolean, val whole: Boolean, val cells: List<Cell>)
data class Part(val part: Int, val name: String)
data class Held(val name: String, val known: Boolean, val times: Int, val does: List<Part>, val folders: List<Pair<Boolean, String>>)
data class Does(val what: Int, val name: String, val on: Boolean)
/** done: of 100, where it was left; got: of 100, how much of it is on the device; -1: nothing. */
data class Episode(val k: Int, val season: Int, val done: Int, val seen: Boolean, val got: Int, val name: String, val note: String, val picture: String)
data class Season(val name: String, val mark: String)
data class Offer(val name: String, val lines: List<Pair<Boolean, String>>)
/** What may lie over the rows, but for a title's page. id: its number, 0: it's a part of the menu. */
sealed interface Listed { val id: Int }
/** part: of 100, how much of it is there, or where it was left. */
data class Download(val serial: Int, val there: Boolean, val part: Int, val name: String, val about: String, val state: String, val picture: String, val paused: Int = -1) // paused: -1: it can't be
data class Kept(override val id: Int, val name: String, val all: List<Download>, val room: String) : Listed
data class Setting(val row: Int, val name: String, val about: String, val waits: Boolean, val switch: Boolean, val leaves: Boolean, val now: Int, val options: List<String>, val sure: String, val sureAbout: String) // sure: asked before it is done, empty: nothing is
data class Settings(override val id: Int, val name: String, val user: String, val until: String, val rows: List<Setting>) : Listed
data class Filter(val f: Int, val name: String, val now: Int, val options: List<String>)
/** Titles in a grid. id: its number if it lies over the rows, 0: it's a part of the menu; times: another when other titles are wanted; empty: what's said in place of them; looked: the words of the search. */
data class Grid(
    override val id: Int, val times: Int, val search: Boolean, val channels: Boolean, val waits: Boolean, val more: Boolean, val failed: Boolean, val empty: String, val looked: String,
    val cells: List<Cell>, val filters: List<Filter>, val searched: List<String>, val name: String = "",
) : Listed
/** A title's. under: those it lies over, by their numbers; below 0 it's a [Listed]. */
data class TitlePage(
    val id: Int, val known: Boolean, val under: List<Int>, val name: String, val original: String, val picture: String, val plot: String, val facts: List<String>, val rates: List<String>,
    val main: List<Does>, val does: List<Does>, val votes: List<Does>, val more: List<Does>, val got: Int,
    val seasons: List<Season>, val next: Int, val marks: Boolean, val loads: Boolean, val episodes: List<Episode>,
    val people: List<Pair<Boolean, String>>, val who: String, val likes: List<Cell>, val times: Int, val folders: List<Pair<Boolean, String>>, val offer: Offer?,
)
data class ListOf(val list: Int, val name: String, val now: String)
data class Row3(val on: Boolean, val name: String, val more: String)
data class Also(val list: Int, val name: String, val rows: List<Row3>)
/** The film that plays. Times in seconds; loud: of 100, the TV's it's on, -1: it can't be told; says: something is there in place of it (player.h); open: the list whose rows these are, or -1. */
data class Playing(
    val title: String, val label: String, val picture: String, val up: Boolean, val at: Int, val length: Int, val ends: String, val paused: Boolean, val waits: Boolean,
    val says: Int, val head: String, val note: String, val cast: String, val loud: Int, val subs: String, val offer: String, val next: Boolean,
    val lists: List<ListOf>, val open: Int, val rows: List<Row3>, val also: Also?,
)
data class Shown(
    val covers: Boolean = false, val bar: Boolean = false, val busy: Boolean = false, val said: String = "",
    val tab: Int = 0, val tabs: List<String> = emptyList(), val words: List<String> = emptyList(),
    val title: String = "", val part: Int = -1, val beside: List<Part> = emptyList(), val links: List<Part> = emptyList(), val rows: List<Strip> = emptyList(),
    val held: Held? = null, val grid: Grid? = null, val over: Listed? = null, val page: TitlePage? = null, val casts: Int = 0, val film: Playing? = null,
)

/** The place of a word in [Shown.words], as views.c puts them. */
enum class Word { ALL, CANCEL, CREATE, NEW_FOLDER, FOLDER_NAME, BOOKMARK, MARKS_GO, EPISODES, SIMILAR, RATE, CAST, DIRECTOR, PLAY, DOWNLOAD, MARK, UNMARK, MORE, BACK, HINT, SEARCHED, AGAIN, DELETE, TO_TV, PAUSE, EARLIER, LATER, PLAY_NOW, CLOSE, SOUND_AND_PICTURE, LOUDNESS, PLACE, NEXT_EPISODE, RESUME, SMALL_WINDOW }

private fun <T> JSONArray?.each(of: (JSONArray, Int) -> T): List<T> = this?.let { a -> List(a.length()) { of(a, it) } } ?: emptyList()
private fun JSONObject.parts(name: String) = optJSONArray(name).each { a, i -> a.getJSONArray(i).let { Part(it.getInt(0), it.getString(1)) } }

private fun JSONArray.cell() = Cell(getInt(0), getInt(1), getInt(2), getInt(3), getString(4), getString(5), getString(6))
private fun JSONObject.said(name: String) = getJSONArray(name).each { a, i -> a.getString(i) }
private fun JSONObject.ticked(name: String) = getJSONArray(name).each { a, i -> a.getJSONArray(i).let { (it.getInt(0) != 0) to it.getString(1) } }
private fun JSONObject.does(name: String) = getJSONArray(name).each { a, i -> a.getJSONArray(i).let { Does(it.getInt(0), it.getString(1), it.getInt(2) != 0) } }
private fun page(o: JSONObject, under: List<Int>) = TitlePage(
    o.getInt("id"), o.getBoolean("known"), under, o.getString("name"), o.getString("original"), o.getString("picture"), o.getString("plot"), o.said("facts"), o.said("rates"),
    o.does("main"), o.does("does"), o.does("votes"), o.does("more"), o.getInt("got"),
    o.getJSONArray("seasons").each { a, i -> a.getJSONArray(i).let { Season(it.getString(0), it.getString(1)) } }, o.getInt("next"), o.getBoolean("marks"), o.getBoolean("loads"),
    o.getJSONArray("episodes").each { a, i -> a.getJSONArray(i).let { Episode(it.getInt(0), it.getInt(1), it.getInt(2), it.getInt(3) != 0, it.getInt(4), it.getString(5), it.getString(6), it.getString(7)) } },
    o.ticked("people"), o.getString("who"), o.getJSONArray("likes").each { a, i -> a.getJSONArray(i).cell() }, o.getInt("times"), o.ticked("folders"),
    o.optJSONObject("offer")?.let { Offer(it.getString("name"), it.ticked("lines")) },
)

private fun over(o: JSONObject, name: String): Listed? = o.optJSONObject("kept")?.let {
    Kept(it.getInt("id"), name, it.getJSONArray("all").each { a, i -> a.getJSONArray(i).let { d -> Download(d.getInt(0), d.getInt(1) != 0, d.getInt(2), d.getString(3), d.getString(4), d.getString(5), d.getString(6), d.getInt(7)) } }, it.getString("room"))
} ?: o.optJSONObject("settings")?.let {
    Settings(it.getInt("id"), name, it.getString("user"), it.getString("until"), it.getJSONArray("rows").each { a, i ->
        a.getJSONObject(i).let { s -> Setting(s.getInt("row"), s.getString("name"), s.getString("about"), s.getBoolean("waits"), s.getBoolean("switch"), s.getBoolean("leaves"), s.getInt("now"), s.said("options"), s.getString("sure"), s.getString("sureAbout")) }
    })
} ?: o.optJSONObject("grid")?.let { grid(it, name) }?.takeIf { it.id > 0 }

private fun grid(o: JSONObject, name: String) = Grid(
    o.getInt("id"), o.getInt("times"), o.getBoolean("search"), o.getBoolean("channels"), o.getBoolean("waits"), o.getBoolean("more"), o.getBoolean("failed"), o.getString("empty"), o.getString("looked"),
    o.getJSONArray("cells").each { a, i -> a.getJSONArray(i).cell() },
    o.getJSONArray("filters").each { a, i -> a.getJSONObject(i).let { Filter(it.getInt("f"), it.getString("name"), it.getInt("now"), it.said("options")) } }, o.said("searched"),
    name,
)

private fun JSONObject.rows() = optJSONArray("rows").each { a, i -> a.getJSONArray(i).let { Row3(it.getInt(0) != 0, it.getString(1), it.getString(2)) } }
private fun film(o: JSONObject) = Playing(
    o.getString("title"), o.getString("label"), o.getString("picture"), o.getBoolean("up"), o.getInt("at"), o.getInt("length"), o.getString("ends"), o.getBoolean("paused"), o.getBoolean("waits"),
    o.getInt("says"), o.getString("head"), o.getString("note"), o.getString("cast"), o.getInt("loud"), o.getString("subs"), o.getString("offer"), o.getBoolean("next"),
    o.getJSONArray("lists").each { a, i -> a.getJSONArray(i).let { ListOf(it.getInt(0), it.getString(1), it.getString(2)) } }, o.getInt("open"), o.rows(),
    o.optJSONObject("also")?.let { Also(it.getInt("list"), it.getString("name"), it.rows()) },
)

/** Between the thread of SDL's loop, on which all of the app's own code runs, and this system's, which has the views. */
@Keep
object Views {
    private const val GRID_ROW = -1 // of scene.h
    private val main = Handler(Looper.getMainLooper())
    private val done = LinkedBlockingQueue<() -> Unit>()
    var shown by mutableStateOf(Shown())
        internal set
    var naming by mutableStateOf(false)      // a new folder's name is asked for
    internal var lookedFor = ""              // what was typed last, till the app has it
    var toTop by mutableIntStateOf(0)        // the open part was chosen once more

    /** Called from the app's thread, below too. */
    @JvmStatic
    fun show(json: ByteArray) {
        val it = read(JSONObject(String(json)))
        main.post {
            shown = if (it.page != null) shown.copy(covers = true, bar = it.bar, busy = it.busy, said = it.said, tab = it.tab, tabs = it.tabs, words = it.words, casts = it.casts, held = null, page = it.page) // the rows stay under it
            else if (it.over != null) shown.copy(covers = true, bar = it.bar, busy = it.busy, said = it.said, tab = it.tab, tabs = it.tabs, words = it.words, casts = it.casts, held = it.held, over = it.over, page = null)
            else if (it.covers) it
            else shown.copy(covers = false, bar = it.bar, busy = it.busy, said = it.said, tab = it.tab, tabs = it.tabs, words = it.words, casts = it.casts, held = null, film = it.film) // what was there fades out
        }
    }

    internal fun read(o: JSONObject) = Shown(
        o.getBoolean("covers"), o.getBoolean("bar"), o.getBoolean("busy"), o.getString("said"), o.getInt("tab"),
        o.getJSONArray("tabs").each { a, i -> a.getString(i) }, o.getJSONArray("words").each { a, i -> a.getString(i) },
        o.optString("title"), o.optInt("part", -1), o.parts("beside"), o.parts("links"),
        o.optJSONArray("rows").each { a, i ->
            val r = a.getJSONObject(i)
            Strip(r.getInt("row"), r.getString("name"), r.getBoolean("waits"), r.getBoolean("wide"), r.getBoolean("whole"), r.getJSONArray("cells").each { c, k ->
                c.getJSONArray(k).cell()
            })
        },
        o.optJSONObject("held")?.let { h ->
            Held(h.getString("name"), h.getBoolean("known"), h.getInt("times"), h.parts("does"), h.ticked("folders"))
        },
        o.optJSONObject("grid")?.let { grid(it, o.optString("title")) }?.takeIf { it.id == 0 }, over(o, o.optString("title")),
        o.optJSONObject("page")?.let { page(it, o.getJSONArray("pages").each { a, i -> a.getInt(i) }.dropLast(1)) }, o.optInt("casts"), o.optJSONObject("film")?.let(::film),
    )

    /** What was pressed since is done here; if nothing was, it's waited for so long. */
    @JvmStatic
    fun await(ms: Int) {
        var next = if (ms > 0) done.poll(ms.toLong(), TimeUnit.MILLISECONDS) else done.poll()
        while (next != null) {
            next()
            next = done.poll()
        }
    }

    @JvmStatic
    fun picture(n: Int, bitmap: Bitmap?) {
        main.post { Pictures.take(n, bitmap) }
    }

    /** Has it done on the app's thread, where the functions at the end may be called. */
    private fun app(what: () -> Unit) = done.put(what)

    fun press(row: Strip, card: Cell) = app { if (press(row.row, card.k, card.id)) main.post { naming = true } }
    fun play(row: Strip, card: Cell) = app { play(row.row, card.k, card.id) }
    fun all(row: Strip) = app { whole(row.row) }
    fun open(part: Int) = app { part(part) }
    fun openTab(to: Int) = app { if (!tab(to)) main.post { toTop++ } }
    fun newFolder(name: String) = app { folder(name.toByteArray()) }
    fun menu(row: Strip, card: Cell) = app { hold(row.row, card.k, card.id) }
    fun closeMenu() = app { letGo() }
    fun choose(what: Int) = app { act(what) }
    fun intoFolder(k: Int) = app { inFolder(k) }
    fun back(page: TitlePage) = app { backTo(page.under.lastOrNull() ?: 0) }
    fun backFromGrid() = app { backTo(0) }
    fun choose(filter: Filter, option: Int) = app { filter(filter.f, option) }
    fun lookFor(words: String) {
        lookedFor = words
        app { search(words.toByteArray()) }
    }
    fun playKept(it: Download) = app { kept(it.serial, false) }
    fun removeKept(it: Download) = app { kept(it.serial, true) }
    fun set(it: Setting, k: Int) = app { setting(it.row, k) }
    fun goOn() = app { more() }
    fun press(card: Cell) = app { press(GRID_ROW, card.k, card.id) }
    fun menu(card: Cell) = app { hold(GRID_ROW, card.k, card.id) }
    fun ofPerson(k: Int) = app { person(k) }
    fun open(it: Cell) = app { like(it.k, it.id) }
    fun choose(it: Episode, what: Int) = app { episode(it.k, what) }
    fun offer(k: Int) = app { toOffer(k) }
    fun chooseOffered(k: Int) = app { offered(k) }
    fun noOffer() = app { offered(-1) }
    fun film(what: Int) = app { player(what) }
    fun openList(list: Int) = app { list(list) }
    fun chooseRow(list: Int, k: Int) = app { row(list, k) }
    fun seek(s: Int) = app { seekTo(s) }
    fun loud(part: Int) = app { loudness(part) }
    internal fun ask(n: Int, url: String, w: Int, h: Int) = app { want(n, url.toByteArray(), w, h) }
    internal fun askNoMore(n: Int) = app { if (unwant(n)) main.post { Pictures.take(n, null) } }

    @JvmStatic private external fun press(row: Int, k: Int, id: Int): Boolean
    @JvmStatic private external fun play(row: Int, k: Int, id: Int)
    @JvmStatic private external fun whole(row: Int)
    @JvmStatic private external fun part(to: Int)
    @JvmStatic private external fun tab(to: Int): Boolean
    @JvmStatic private external fun folder(name: ByteArray)
    @JvmStatic private external fun hold(row: Int, k: Int, id: Int)
    @JvmStatic private external fun letGo()
    @JvmStatic private external fun act(what: Int)
    @JvmStatic private external fun inFolder(k: Int)
    @JvmStatic private external fun filter(f: Int, option: Int)
    @JvmStatic private external fun search(words: ByteArray)
    @JvmStatic private external fun kept(serial: Int, remove: Boolean)
    @JvmStatic private external fun setting(row: Int, k: Int)
    @JvmStatic private external fun more()
    @JvmStatic private external fun backTo(page: Int)
    @JvmStatic private external fun person(k: Int)
    @JvmStatic private external fun like(k: Int, id: Int)
    @JvmStatic private external fun episode(k: Int, what: Int)
    @JvmStatic private external fun toOffer(k: Int)
    @JvmStatic private external fun offered(k: Int)
    @JvmStatic private external fun player(what: Int)
    @JvmStatic private external fun list(list: Int)
    @JvmStatic private external fun row(list: Int, k: Int)
    @JvmStatic private external fun seekTo(s: Int)
    @JvmStatic private external fun loudness(part: Int)
    @JvmStatic private external fun want(n: Int, url: ByteArray, w: Int, h: Int)
    @JvmStatic private external fun unwant(n: Int): Boolean
}

/** The pictures the views show, which the app's own loader fetches and keeps on the disk. All on the main thread. */
internal object Pictures {
    data class Key(val url: String, val w: Int, val h: Int)
    class Shot(val key: Key) {
        var image by mutableStateOf<ImageBitmap?>(null)
        var users = 0
        var asked = 0 // its number while it's awaited
        var again = false
    }

    private val kept = object : LruCache<Key, ImageBitmap>(80 shl 20) {
        override fun sizeOf(key: Key, value: ImageBitmap) = value.width * value.height * 4
    }
    private val used = HashMap<Key, Shot>()
    private val awaited = HashMap<Int, Shot>()
    private var n = 0

    fun use(key: Key): Shot = used.getOrPut(key) { Shot(key).also { it.image = kept.get(key) } }.also {
        it.users++
        ask(it)
    }

    private fun ask(it: Shot) {
        if (it.image != null || it.asked != 0 || it.key.url.isEmpty()) return
        it.asked = ++n
        awaited[n] = it
        Views.ask(n, it.key.url, it.key.w, it.key.h)
    }

    fun leave(it: Shot) {
        if (--it.users > 0) return
        if (it.asked != 0) Views.askNoMore(it.asked) else used.remove(it.key)
    }

    fun take(number: Int, bitmap: Bitmap?) {
        val it = awaited.remove(number) ?: return
        it.asked = 0
        bitmap?.asImageBitmap()?.let { image ->
            it.image = image
            kept.put(it.key, image)
        }
        if (it.users == 0) used.remove(it.key)
        else if (bitmap == null && !it.again) { // it was wanted again before it was dropped; a second failure stands
            it.again = true
            ask(it)
        }
    }
}
