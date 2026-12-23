package org.retrobox.retrostation

import android.app.Activity
import android.app.WallpaperManager
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.drawable.BitmapDrawable
import android.graphics.drawable.Drawable
import android.net.Uri
import android.util.Log
import java.io.File
import java.io.FileOutputStream
import java.util.concurrent.CountDownLatch
import kotlin.concurrent.thread

/**
 * The wallpaper of the system, as a file the C++ side can load (it has no way to ask for it).
 *
 * The file is named after the id of the wallpaper, so a new wallpaper is a new file and an old one is
 * never read again by mistake.
 *
 * It can be changed too: [pick] asks for a picture, with the app that the user chooses (a gallery, the files...).
 */
object SystemWallpaper {
    private const val TAG = "RetroStation"

    // More than a screen of the devices this runs on needs
    private const val MAX_SIDE = 1920

    private const val REQUEST = 0x5257

    // Open while the user chooses a picture and until it is the wallpaper: an [export] that is asked for meanwhile waits
    // for it, as nothing else tells the native side that there is a new one
    @Volatile
    private var change = CountDownLatch(0)

    /** Asks for the picture. The answer is for [onActivityResult]. */
    fun pick(activity: Activity) {
        change.countDown()
        change = CountDownLatch(1)

        val pictures = Intent(Intent.ACTION_GET_CONTENT).setType("image/*").addCategory(Intent.CATEGORY_OPENABLE)
        activity.runOnUiThread {
            @Suppress("DEPRECATION")
            activity.startActivityForResult(Intent.createChooser(pictures, null), REQUEST)
        }
    }

    /** From the activity: true when the result was for the picture. */
    fun onActivityResult(context: Context, requestCode: Int, resultCode: Int, data: Intent?): Boolean {
        if (requestCode != REQUEST) {
            return false
        }

        val picture = data?.data
        val done = change
        if (resultCode != Activity.RESULT_OK || picture == null) {
            done.countDown()
            return true
        }

        thread(name = "wallpaper") {
            set(context, picture)
            done.countDown()
        }
        return true
    }

    private fun set(context: Context, picture: Uri) {
        try {
            context.contentResolver.openInputStream(picture)?.use { WallpaperManager.getInstance(context).setStream(it) }
        } catch (e: Exception) {
            Log.e(TAG, "Wallpaper not changed", e)
        }
    }

    /**
     * Writes the wallpaper into [directory] (if it is not there already) and returns the path of the file,
     * or "" when there is none that can be read. Not from the thread of the interface: it can wait for the user.
     */
    fun export(context: Context, directory: String): String {
        change.await()

        val manager = WallpaperManager.getInstance(context)
        manager.forgetLoadedWallpaper() // (it keeps the last one that was read)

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
