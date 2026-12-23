package org.retrobox.retrostation

import android.content.Context
import android.os.Environment
import java.io.File

/**
 * Where RetroStation keeps its settings and what it makes for itself (the home folder of the native side). What the user puts
 * in, the music or the themes, has a folder of its own that is chosen in the frontend (see Paths::setDataPath).
 *
 * It is the external folder of the app, that needs no permission. The first versions used /sdcard/RetroStation once they had
 * access to all the files: who has the settings there goes on with them, in /sdcard/retrostation.
 */
object Storage {
    private const val PREFS = "retrostation"
    private const val KEY_SHARED = "home_is_shared"

    private const val FOLDER = "retrostation"
    private const val OLD_FOLDER = "RetroStation"
    private const val MOVING_FOLDER = "retrostation.moving"

    fun home(context: Context): File {
        val shared = sharedFolder(Environment.getExternalStorageDirectory())
        val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)

        // (decided once: the settings do not change place because of a permission that is given later)
        if (!prefs.contains(KEY_SHARED)) {
            val used = Environment.isExternalStorageManager() && File(shared, ".emulationstation").isDirectory
            prefs.edit().putBoolean(KEY_SHARED, used).apply()
        }

        val isShared = prefs.getBoolean(KEY_SHARED, false) && Environment.isExternalStorageManager()
        val dir = if (isShared) shared else context.getExternalFilesDir(null) ?: context.filesDir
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
            val file = File(folder, ".emulationstation/$name")
            if (file.isFile) {
                file.writeText(file.readText().replace(old.path + "/", folder.path + "/"))
            }
        }
        return folder
    }
}
