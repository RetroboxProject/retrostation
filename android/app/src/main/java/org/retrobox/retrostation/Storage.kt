package org.retrobox.retrostation

import android.content.Context
import android.os.Environment
import android.util.Log
import java.io.File
import java.io.IOException

/**
 * Where the native side has its files.
 *
 * Its home folder has the settings, the logs and what the frontend makes for itself. It is in the private storage of the app:
 * no other app sees it, a file manager neither (without root). What the user puts in, the music or the themes, is in the data
 * folder: one that is chosen in the frontend (see GuiAndroidSetup) or, until then, one in the external folder of the app.
 *
 * The first versions had everything in the external folder, or in /sdcard/RetroStation if they had access to all the files:
 * the settings go to the private storage from there, and the data stays where it was.
 */
object Storage {
    private const val PREFS = "retrostation"
    private const val KEY_SHARED = "home_is_shared"
    private const val SETTINGS = ".emulationstation"
    private const val TAG = "RetroStation"

    private const val FOLDER = "retrostation"
    private const val OLD_FOLDER = "RetroStation"
    private const val MOVING_FOLDER = "retrostation.moving"

    fun home(context: Context): File {
        val home = File(context.filesDir, "home")
        val settings = File(home, SETTINGS)
        if (settings.isDirectory) {
            return home
        }

        val before = external(context)
        if (isShared(context) && !Environment.isExternalStorageManager()) {
            return before // (the settings are where they cannot be read now: they are moved when they can)
        }

        val old = File(before, SETTINGS)
        if (old.isDirectory) {
            // (under another name until it is whole, as it may be interrupted)
            val moving = File(home, "$SETTINGS.moving")
            try {
                moving.deleteRecursively()
                old.copyRecursively(moving)
            } catch (e: IOException) {
                Log.e(TAG, "The settings cannot be moved to the private storage", e)
                return before
            }
            if (!moving.renameTo(settings)) {
                return before
            }
            old.deleteRecursively()
        }
        home.mkdirs()
        return home
    }

    /** The data folder while the user has not chosen one. */
    fun data(context: Context): File = File(external(context), ".local/share/retrobox")

    /** Whether the first versions used the shared folder (decided once: nothing changes place for a permission given later). */
    private fun isShared(context: Context): Boolean {
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        if (!prefs.contains(KEY_SHARED)) {
            val used = Environment.isExternalStorageManager() &&
                File(sharedFolder(Environment.getExternalStorageDirectory()), SETTINGS).isDirectory
            prefs.edit().putBoolean(KEY_SHARED, used).apply()
        }
        return prefs.getBoolean(KEY_SHARED, false)
    }

    private fun external(context: Context): File {
        val dir = if (isShared(context) && Environment.isExternalStorageManager()) {
            sharedFolder(Environment.getExternalStorageDirectory())
        } else {
            context.getExternalFilesDir(null) ?: context.filesDir
        }
        dir.mkdirs()
        return dir
    }

    /**
     * The shared folder, with its name in lower case. The storage of Android may not tell one case from the other, and then
     * a rename that changes nothing else does nothing: it goes through another name (and goes on from it if it was left there).
     */
    internal fun sharedFolder(storage: File): File {
        val folder = File(storage, FOLDER)
        val old = File(storage, OLD_FOLDER)
        val moving = File(storage, MOVING_FOLDER)

        val names = storage.list().orEmpty()
        if (FOLDER in names || (OLD_FOLDER !in names && MOVING_FOLDER !in names)) {
            return folder
        }
        if (MOVING_FOLDER !in names && !old.renameTo(moving)) {
            return old
        }
        if (!moving.renameTo(folder)) {
            return moving
        }

        // (the folders that were chosen may be inside it)
        for (name in listOf("es_settings.cfg", "es_systems.cfg")) {
            val file = File(folder, "$SETTINGS/$name")
            if (file.isFile) {
                file.writeText(file.readText().replace(old.path + "/", folder.path + "/"))
            }
        }
        return folder
    }
}
