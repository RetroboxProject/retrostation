package org.retrobox.retrostation

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Environment
import android.provider.Settings
import java.io.File

/**
 * Where RetroStation keeps its files.
 *
 * With "all files access" the root is a shared folder (/sdcard/RetroStation) that file managers,
 * a PC and other emulators can reach. Without it the app falls back to its own external folder,
 * which works from the first launch but is hidden from other apps on Android 11+.
 */
object Storage {
    private const val PREFS = "retrostation"
    private const val KEY_ASKED_FULL_ACCESS = "asked_full_access"

    fun root(context: Context): File {
        val dir = if (Environment.isExternalStorageManager()) {
            File(Environment.getExternalStorageDirectory(), "RetroStation")
        } else {
            context.getExternalFilesDir(null) ?: context.filesDir
        }
        dir.mkdirs()
        return dir
    }

    /** Folder of the "apps" system: one stub file per launcher app (see AppCatalog). */
    fun appsDir(root: File): File = File(root, "roms/apps").also { it.mkdirs() }

    /** Opens the system page that grants all files access, once: later launches stay quiet. */
    fun askFullAccessOnce(activity: Activity) {
        if (Environment.isExternalStorageManager()) {
            return
        }
        val prefs = activity.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        if (prefs.getBoolean(KEY_ASKED_FULL_ACCESS, false)) {
            return
        }
        prefs.edit().putBoolean(KEY_ASKED_FULL_ACCESS, true).apply()

        val intent = Intent(
            Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
            Uri.parse("package:${activity.packageName}"),
        )
        activity.startActivity(intent)
    }
}
