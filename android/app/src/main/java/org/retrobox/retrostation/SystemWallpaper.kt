package org.retrobox.retrostation

import android.app.WallpaperManager
import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.drawable.BitmapDrawable
import android.graphics.drawable.Drawable
import android.util.Log
import java.io.File
import java.io.FileOutputStream

/**
 * The wallpaper of the system, as a file the C++ side can load (it has no way to ask for it).
 *
 * The file is named after the id of the wallpaper, so a new wallpaper is a new file and an old one is
 * never read again by mistake.
 */
object SystemWallpaper {
    private const val TAG = "RetroStation"

    // More than a screen of the devices this runs on needs
    private const val MAX_SIDE = 1920

    /**
     * Writes the wallpaper into [directory] (if it is not there already) and returns the path of the file,
     * or "" when there is none that can be read.
     */
    fun export(context: Context, directory: String): String {
        val manager = WallpaperManager.getInstance(context)

        val id = manager.getWallpaperId(WallpaperManager.FLAG_SYSTEM)
        val target = File(directory, "system-wallpaper.$id.jpg")
        if (target.isFile && target.length() > 0) {
            return target.absolutePath
        }

        val drawable = readDrawable(manager) ?: return ""
        val bitmap = toBitmap(drawable) ?: return ""

        return try {
            target.parentFile?.mkdirs()

            // an old one is not needed anymore
            File(directory).listFiles { file -> file.name.startsWith("system-wallpaper.") }?.forEach { it.delete() }

            val partial = File(directory, "system-wallpaper.$id.tmp")
            FileOutputStream(partial).use { bitmap.compress(Bitmap.CompressFormat.JPEG, 90, it) }
            if (partial.renameTo(target)) target.absolutePath else ""
        } catch (e: Exception) {
            Log.e(TAG, "Wallpaper not saved", e)
            ""
        }
    }

    // The wallpaper of the user needs a permission that may not be granted: the one of the system
    // that was installed with the device does not
    private fun readDrawable(manager: WallpaperManager): Drawable? {
        return try {
            manager.drawable
        } catch (e: SecurityException) {
            Log.w(TAG, "The wallpaper cannot be read, the one of the system is used: ${e.message}")
            try {
                manager.builtInDrawable
            } catch (e2: Exception) {
                null
            }
        } catch (e: Exception) {
            Log.w(TAG, "No wallpaper: ${e.message}")
            null
        }
    }

    private fun toBitmap(drawable: Drawable): Bitmap? {
        var width = drawable.intrinsicWidth
        var height = drawable.intrinsicHeight
        if (width <= 0 || height <= 0) {
            return null
        }

        val longest = maxOf(width, height)
        if (longest > MAX_SIDE) {
            width = width * MAX_SIDE / longest
            height = height * MAX_SIDE / longest
        }

        if (drawable is BitmapDrawable && drawable.bitmap != null && width == drawable.intrinsicWidth) {
            return drawable.bitmap
        }

        return try {
            val bitmap = Bitmap.createBitmap(maxOf(width, 1), maxOf(height, 1), Bitmap.Config.ARGB_8888)
            val canvas = Canvas(bitmap)
            drawable.setBounds(0, 0, canvas.width, canvas.height)
            drawable.draw(canvas)
            bitmap
        } catch (e: OutOfMemoryError) {
            null
        }
    }
}
