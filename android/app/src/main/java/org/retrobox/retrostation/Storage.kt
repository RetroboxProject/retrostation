package org.retrobox.retrostation

import android.content.Context
import android.os.Environment
import android.util.Log
import java.io.File
import java.io.IOException

/**
 * Where the native side has its files.
 *
 * Two folders, and they are not the same one:
 *
 *  - The settings (the home of the frontend, `--home`): the private storage of the app, and nothing else. No other app sees
 *    them, a file manager neither, and nothing of the app is read from anywhere else.
 *  - The folder of the app in the storage of the device (`--root`): the external folder of the app, under the name
 *    `retrostation` (Android/data/org.retrobox.retrostation/files/retrostation). What the frontend makes for itself and
 *    config/ (the drop-ins of systems.xml and emulators.xml) hang from it, and they are never anywhere else: it is not the
 *    shared folder of the device, so nothing of the app is left in /sdcard/retrostation.
 *
 * The data (the themes, the music, the wallpapers, and the pictures that are scraped) is the shared folder of the device,
 * `retrostation` in /sdcard, while the app has the access to all the files (it is where the person puts things: a file
 * manager gets there), and the folder of the app otherwise; another one can be chosen in the frontend (see
 * GuiAndroidSetup).
 *
 * The first versions had the settings in the external folder, or in /sdcard/RetroStation if they had access to all the files,
 * and everything else under .local/share/retrobox: what can be read is brought to where it is now, and the rest is left where
 * it is.
 */
object Storage {
    private const val PREFS = "retrostation"
    private const val KEY_SHARED = "home_is_shared"
    private const val SETTINGS = ".emulationstation"
    private const val TAG = "RetroStation"

    private const val FOLDER = "retrostation"
    private const val OLD_DATA = ".local/share/retrobox"
    private const val OLD_FOLDER = "RetroStation"
    private const val MOVING_FOLDER = "retrostation.moving"

    /** The settings of the frontend: the private storage of the app, and nothing else. */
    fun home(context: Context): File {
        val home = File(context.filesDir, "home")
        val settings = File(home, SETTINGS)
        if (!settings.isDirectory) {
            // (the first versions kept them outside, where a file manager saw them: they are brought in when they can be
            // read. When they cannot, they stay where they are and are not used again: nothing of the app is read from the
            // storage of the device)
            val old = File(legacy(context), SETTINGS)
            if (old.isDirectory) {
                // (under another name until it is whole, as it may be interrupted)
                val moving = File(home, "$SETTINGS.moving")
                try {
                    moving.deleteRecursively()
                    old.copyRecursively(moving)
                    if (moving.renameTo(settings)) {
                        old.deleteRecursively()
                    } else {
                        moving.deleteRecursively()
                    }
                } catch (e: IOException) {
                    Log.e(TAG, "The settings cannot be moved to the private storage", e)
                    moving.deleteRecursively()
                }
            }
        }
        home.mkdirs()
        return home
    }

    /**
     * The folder of the app in the storage of the device: what the frontend makes for itself and config/ hang from it.
     * It is always the external folder of the app, and not the shared one: the drop-ins of the consoles are read from
     * there, and they are not left anywhere of /sdcard.
     */
    fun root(context: Context): File {
        val root = File(context.getExternalFilesDir(null) ?: context.filesDir, FOLDER)

        // The versions before this one kept all of it (the data and what the frontend made for itself) under
        // .local/share/retrobox, in the folder of the app or in the private storage. It comes to the root itself, over
        // nothing: what the frontend made does not hang from a folder with a name in between any more, and there is no
        // "frontend" one left behind.
        for (base in listOf(legacy(context), home(context))) {
            val old = File(base, OLD_DATA)
            if (!old.isDirectory)
                continue

            merge(File(old, "frontend"), root)
            merge(old, root, setOf("frontend"))
        }

        root.mkdirs()

        // (the consoles were in the private folder in the version before this one: they come over with what was added in
        // their .d folders)
        val oldConfig = File(home(context), "$SETTINGS/config")
        if (oldConfig.isDirectory && !File(root, "config").exists())
            merge(oldConfig, File(root, "config"))

        // (what the frontend made for itself in the shared folder, in the versions that had it there: the tiles of Home. The
        // pictures that are scraped, the themes, the music and the wallpapers stay where they are: that is the folder of the
        // data, and what there is of them here goes to it when it is known, see GuiAndroidSetup::useDataFolder)
        if (Environment.isExternalStorageManager()) {
            val shared = sharedFolder(Environment.getExternalStorageDirectory())
            merge(File(shared, "home"), File(root, "home"))
            merge(File(shared, "tiles"), File(root, "home/tiles"))
        }

        return root
    }

    /**
     * What is in `from` goes into `to`, over nothing: what cannot go, or is there already, stays where it was. `from` is
     * taken out when nothing is left in it.
     */
    private fun merge(from: File, to: File, skip: Set<String> = emptySet()) {
        if (!from.isDirectory)
            return

        to.mkdirs()
        for (child in from.listFiles().orEmpty()) {
            val target = File(to, child.name)
            if (child.name in skip || (!target.exists() && child.renameTo(target)))
                continue

            // (another storage, or a folder that is in both)
            if (child.isDirectory) {
                merge(child, target)
            } else if (!target.exists()) {
                try {
                    child.copyTo(target)
                    child.delete()
                } catch (e: IOException) {
                    Log.e(TAG, "$child cannot be moved to $to", e)
                    target.delete()
                }
            }
        }

        from.delete()
    }

    /**
     * The data folder while the user has not chosen one: the shared folder of the device (what the person puts in, and
     * what the pictures that are scraped are kept in), while the app has the access to all the files, and the folder of
     * the app otherwise.
     */
    fun data(context: Context): File = if (Environment.isExternalStorageManager()) {
        sharedFolder(Environment.getExternalStorageDirectory())
    } else {
        root(context)
    }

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

    /** Where the versions before this one had their things (nothing is created here). */
    private fun legacy(context: Context): File =
        if (isShared(context) && Environment.isExternalStorageManager()) {
            sharedFolder(Environment.getExternalStorageDirectory())
        } else {
            context.getExternalFilesDir(null) ?: context.filesDir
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
