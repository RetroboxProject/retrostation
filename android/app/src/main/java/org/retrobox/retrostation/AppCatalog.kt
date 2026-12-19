package org.retrobox.retrostation

import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ResolveInfo
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.drawable.Drawable
import android.util.Log
import java.io.File
import java.io.FileOutputStream

/**
 * Mirrors the apps that have a launcher icon into the "apps" system, so that the existing C++
 * code (gamelists, tiles, themes) shows them without knowing about Android:
 *
 *   <appsDir>/<Label>.androidapp               one line: flattened component "package/Activity"
 *   <appsDir>/images/<Label>-image.png         the icon, in the layout the scraper media uses
 *
 * Running a stub is done by the "android-launch" command (see IntentLauncher).
 */
object AppCatalog {
    private const val TAG = "RetroStation"
    const val STUB_EXTENSION = ".androidapp"
    private const val ICON_SIZE = 192
    private val FORBIDDEN_IN_NAMES = Regex("[\\\\/:*?\"<>|\\p{Cntrl}]")

    private data class Entry(val stem: String, val component: String, val info: ResolveInfo)

    /** Brings [appsDir] in line with the installed apps. Returns how many apps it holds. */
    fun sync(context: Context, appsDir: File): Int {
        val imagesDir = File(appsDir, "images").also { it.mkdirs() }
        val entries = collect(context)

        val wantedStubs = HashSet<String>()
        val wantedIcons = HashSet<String>()

        for (entry in entries) {
            val stubName = entry.stem + STUB_EXTENSION
            val iconName = entry.stem + "-image.png"
            wantedStubs += stubName
            wantedIcons += iconName

            writeIfChanged(File(appsDir, stubName), entry.component + "\n")
            exportIcon(context, entry, File(imagesDir, iconName))
        }

        removeStale(appsDir, wantedStubs) { it.name.endsWith(STUB_EXTENSION) }
        removeStale(imagesDir, wantedIcons) { it.name.endsWith("-image.png") }
        return entries.size
    }

    private fun collect(context: Context): List<Entry> {
        val pm = context.packageManager
        val query = Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER)

        @Suppress("DEPRECATION") // the flags overload needs API 33, minSdk is 30
        val found = pm.queryIntentActivities(query, 0)

        val labelled = found
            .filter { it.activityInfo.packageName != context.packageName }
            .map { it to it.loadLabel(pm).toString().trim() }
            .sortedBy { it.second.lowercase() }

        // Two apps can share a label: the second one gets its package name, so stems stay unique
        val used = HashSet<String>()
        val entries = ArrayList<Entry>()
        for ((info, label) in labelled) {
            val pkg = info.activityInfo.packageName
            var stem = sanitize(label.ifEmpty { pkg })
            if (!used.add(stem.lowercase())) {
                stem = "$stem ($pkg)"
                used.add(stem.lowercase())
            }
            val component = ComponentName(pkg, info.activityInfo.name).flattenToString()
            entries += Entry(stem, component, info)
        }
        return entries
    }

    private fun sanitize(label: String): String =
        label.replace(FORBIDDEN_IN_NAMES, "_").trim().trimEnd('.').ifEmpty { "_" }

    private fun writeIfChanged(file: File, content: String) {
        if (file.exists() && file.readText() == content) {
            return
        }
        file.writeText(content)
    }

    private fun exportIcon(context: Context, entry: Entry, target: File) {
        val pm = context.packageManager
        val pkg = entry.info.activityInfo.packageName

        // An icon only changes when its app is updated: keep the file until then
        val updated = try {
            pm.getPackageInfo(pkg, 0).lastUpdateTime
        } catch (e: PackageManager.NameNotFoundException) {
            Log.w(TAG, "Package vanished while syncing: $pkg", e)
            return
        }
        if (target.exists() && target.lastModified() >= updated) {
            return
        }

        try {
            val bitmap = toBitmap(entry.info.loadIcon(pm))
            FileOutputStream(target).use { out ->
                bitmap.compress(Bitmap.CompressFormat.PNG, 100, out)
            }
            bitmap.recycle()
        } catch (e: java.io.IOException) {
            Log.w(TAG, "Could not export the icon of $pkg", e)
        }
    }

    private fun toBitmap(drawable: Drawable): Bitmap {
        val bitmap = Bitmap.createBitmap(ICON_SIZE, ICON_SIZE, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        drawable.setBounds(0, 0, ICON_SIZE, ICON_SIZE)
        drawable.draw(canvas)
        return bitmap
    }

    private fun removeStale(dir: File, wanted: Set<String>, isOurs: (File) -> Boolean) {
        val files = dir.listFiles() ?: return
        for (file in files) {
            if (file.isFile && isOurs(file) && file.name !in wanted) {
                file.delete()
            }
        }
    }
}
