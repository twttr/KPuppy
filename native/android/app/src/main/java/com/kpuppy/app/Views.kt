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
data class Shown(
    val covers: Boolean = false, val bar: Boolean = false, val busy: Boolean = false, val said: String = "",
    val tab: Int = 0, val tabs: List<String> = emptyList(), val words: List<String> = emptyList(),
    val title: String = "", val part: Int = -1, val beside: List<Part> = emptyList(), val links: List<Part> = emptyList(), val rows: List<Strip> = emptyList(),
    val held: Held? = null,
)

/** The place of a word in [Shown.words], as views.c puts them. */
enum class Word { ALL, CANCEL, CREATE, NEW_FOLDER, FOLDER_NAME, BOOKMARK, MARKS_GO }

private fun <T> JSONArray?.each(of: (JSONArray, Int) -> T): List<T> = this?.let { a -> List(a.length()) { of(a, it) } } ?: emptyList()
private fun JSONObject.parts(name: String) = optJSONArray(name).each { a, i -> a.getJSONArray(i).let { Part(it.getInt(0), it.getString(1)) } }

/** Between the thread of SDL's loop, on which all of the app's own code runs, and this system's, which has the views. */
@Keep
object Views {
    private val main = Handler(Looper.getMainLooper())
    private val done = LinkedBlockingQueue<() -> Unit>()
    var shown by mutableStateOf(Shown())
        internal set
    var naming by mutableStateOf(false)      // a new folder's name is asked for
    var toTop by mutableIntStateOf(0)        // the open part was chosen once more

    /** Called from the app's thread, below too. */
    @JvmStatic
    fun show(json: ByteArray) {
        val it = read(JSONObject(String(json)))
        main.post { shown = if (it.covers) it else shown.copy(covers = false, bar = it.bar, busy = it.busy, said = it.said, tab = it.tab, tabs = it.tabs, held = null) } // what was there fades out
    }

    internal fun read(o: JSONObject) = Shown(
        o.getBoolean("covers"), o.getBoolean("bar"), o.getBoolean("busy"), o.getString("said"), o.getInt("tab"),
        o.getJSONArray("tabs").each { a, i -> a.getString(i) }, o.getJSONArray("words").each { a, i -> a.getString(i) },
        o.optString("title"), o.optInt("part", -1), o.parts("beside"), o.parts("links"),
        o.optJSONArray("rows").each { a, i ->
            val r = a.getJSONObject(i)
            Strip(r.getInt("row"), r.getString("name"), r.getBoolean("waits"), r.getBoolean("wide"), r.getBoolean("whole"), r.getJSONArray("cells").each { c, k ->
                c.getJSONArray(k).let { Cell(it.getInt(0), it.getInt(1), it.getInt(2), it.getInt(3), it.getString(4), it.getString(5), it.getString(6)) }
            })
        },
        o.optJSONObject("held")?.let { h ->
            Held(h.getString("name"), h.getBoolean("known"), h.getInt("times"), h.parts("does"), h.getJSONArray("folders").each { a, i -> a.getJSONArray(i).let { (it.getInt(0) != 0) to it.getString(1) } })
        },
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
    fun all(row: Strip) = app { whole(row.row) }
    fun open(part: Int) = app { part(part) }
    fun openTab(to: Int) = app { if (!tab(to)) main.post { toTop++ } }
    fun newFolder(name: String) = app { folder(name.toByteArray()) }
    fun menu(row: Strip, card: Cell) = app { hold(row.row, card.k, card.id) }
    fun closeMenu() = app { letGo() }
    fun choose(what: Int) = app { act(what) }
    fun intoFolder(k: Int) = app { inFolder(k) }
    internal fun ask(n: Int, url: String, w: Int, h: Int) = app { want(n, url.toByteArray(), w, h) }
    internal fun askNoMore(n: Int) = app { if (unwant(n)) main.post { Pictures.take(n, null) } }

    @JvmStatic private external fun press(row: Int, k: Int, id: Int): Boolean
    @JvmStatic private external fun whole(row: Int)
    @JvmStatic private external fun part(to: Int)
    @JvmStatic private external fun tab(to: Int): Boolean
    @JvmStatic private external fun folder(name: ByteArray)
    @JvmStatic private external fun hold(row: Int, k: Int, id: Int)
    @JvmStatic private external fun letGo()
    @JvmStatic private external fun act(what: Int)
    @JvmStatic private external fun inFolder(k: Int)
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
