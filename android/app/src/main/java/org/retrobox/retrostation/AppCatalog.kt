package org.retrobox.retrostation

import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.Canvas
import android.util.LruCache
import java.util.concurrent.atomic.AtomicInteger

/**
 * The apps that have a launcher icon, asked to PackageManager when they are needed, like any
 * home screen does. Nothing is written to disk.
 *
 * C++ reaches this through Bridge: the list, one icon at a time (raw RGBA, ready for a texture),
 * and a version number that changes whenever an app is installed, removed or changed.
 */
object AppCatalog {
    /** [stamp] is when the package was last updated: what changes when its icon may have. */
    data class Entry(val component: String, val label: String, val stamp: Long)

    const val ICON_SIZE = 192
    private const val ICON_CACHE_BYTES = 32 * 1024 * 1024

    private val version = AtomicInteger(0)

    @Volatile
    private var cachedList: Pair<Int, List<Entry>>? = null

    private val icons = object : LruCache<String, ByteArray>(ICON_CACHE_BYTES) {
        override fun sizeOf(key: String, value: ByteArray): Int = value.size
    }

    fun version(): Int = version.get()

    /** Called when the installed apps changed: whatever was cached may be wrong now. */
    fun markChanged() {
        version.incrementAndGet()
        icons.evictAll()
    }

    /** Called when the system wants memory back. The icons are easy to build again. */
    fun trim() {
        icons.evictAll()
    }

    /** Launcher apps sorted by label, this app left out. */
    fun list(context: Context): List<Entry> {
        val current = version.get()
        cachedList?.let { (cachedVersion, entries) ->
            if (cachedVersion == current) {
                return entries
            }
        }

        val pm = context.packageManager
        val query = Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER)

        @Suppress("DEPRECATION") // the flags overload needs API 33, minSdk is 30
        val found = pm.queryIntentActivities(query, 0)

        val entries = found
            .filter { it.activityInfo.packageName != context.packageName }
            .map {
                val component = ComponentName(it.activityInfo.packageName, it.activityInfo.name)
                Entry(component.flattenToString(), cleanLabel(it.loadLabel(pm).toString()), updateStamp(pm, it.activityInfo.packageName))
            }
            .sortedBy { it.label.lowercase() }

        cachedList = current to entries
        return entries
    }

    /**
     * The icon of [component] as [size] x [size] RGBA bytes (not premultiplied), or null when the
     * app is gone. The result is shared with the cache: do not change it.
     */
    fun iconPixels(context: Context, component: String, size: Int): ByteArray? {
        val key = "$component@$size"
        icons.get(key)?.let { return it }

        val name = ComponentName.unflattenFromString(component) ?: return null
        val drawable = try {
            context.packageManager.getActivityIcon(name)
        } catch (e: PackageManager.NameNotFoundException) {
            return null
        }

        val bitmap = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
        drawable.setBounds(0, 0, size, size)
        drawable.draw(Canvas(bitmap))

        val argb = IntArray(size * size)
        bitmap.getPixels(argb, 0, size, 0, 0, size, size)
        bitmap.recycle()

        val rgba = ByteArray(argb.size * 4)
        for (i in argb.indices) {
            val p = argb[i]
            rgba[i * 4] = (p shr 16).toByte()
            rgba[i * 4 + 1] = (p shr 8).toByte()
            rgba[i * 4 + 2] = p.toByte()
            rgba[i * 4 + 3] = (p ushr 24).toByte()
        }

        icons.put(key, rgba)
        return rgba
    }

    private fun updateStamp(pm: PackageManager, packageName: String): Long =
        try {
            pm.getPackageInfo(packageName, 0).lastUpdateTime
        } catch (e: PackageManager.NameNotFoundException) {
            0L
        }

    // The bridge sends "component<TAB>stamp<TAB>label" lines: the label may not hold a tab or a line break
    private fun cleanLabel(label: String): String =
        label.replace(Regex("[\\t\\r\\n]"), " ").trim()
}
