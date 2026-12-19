package org.retrobox.retrostation

import android.content.Context
import android.content.res.AssetManager
import java.io.File

/**
 * Puts the resources of EmulationStation (fonts, images, sounds: the ":/name" files) where the
 * native code can open them as plain files.
 *
 * They travel inside the APK, in the folder "resources" of the assets, and are unpacked into the
 * private storage of the app. It is done again only after an install or an update.
 */
object ResourceInstaller {
    private const val ASSETS_DIR = "resources"
    private const val STAMP_FILE = ".installed"

    /** Returns the folder with the resources, unpacking them first when they are not up to date. */
    fun install(context: Context): File {
        val target = File(context.filesDir, ASSETS_DIR)
        val stamp = File(target, STAMP_FILE)
        val version = context.packageManager
            .getPackageInfo(context.packageName, 0).lastUpdateTime.toString()

        if (stamp.isFile && stamp.readText() == version) {
            return target
        }

        target.deleteRecursively()
        copy(context.assets, ASSETS_DIR, target)
        // Written last: a copy that was interrupted has no stamp and is done again
        stamp.writeText(version)
        return target
    }

    private fun copy(assets: AssetManager, path: String, destination: File) {
        val children = assets.list(path)
        if (!children.isNullOrEmpty()) {
            destination.mkdirs()
            for (name in children) {
                copy(assets, "$path/$name", File(destination, name))
            }
        } else {
            assets.open(path).use { input ->
                destination.outputStream().use { output -> input.copyTo(output) }
            }
        }
    }
}
