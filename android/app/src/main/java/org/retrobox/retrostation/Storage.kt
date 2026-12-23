package org.retrobox.retrostation

import android.content.Context
import android.os.Environment
import java.io.File

/**
 * Where RetroStation keeps its settings and what it makes for itself (the home folder of the native side). What the user puts
 * in, the music or the themes, has a folder of its own that is chosen in the frontend (see Paths::setDataPath).
 *
 * It is the external folder of the app, that needs no permission. The first versions used /sdcard/RetroStation once they had
 * access to all the files: who has the settings there goes on with them.
 */
object Storage {
    private const val PREFS = "retrostation"
    private const val KEY_SHARED = "home_is_shared"

    fun home(context: Context): File {
        val shared = File(Environment.getExternalStorageDirectory(), "RetroStation")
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
}
