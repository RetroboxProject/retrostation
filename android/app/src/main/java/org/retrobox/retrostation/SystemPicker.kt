package org.retrobox.retrostation

import android.app.Activity
import android.content.ActivityNotFoundException
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import android.os.Environment
import android.provider.DocumentsContract
import android.util.Log
import java.io.File
import java.io.IOException
import kotlin.concurrent.thread

/**
 * Asks the user for a folder or for a picture with the picker of the system.
 *
 * The native code asks and then looks at the state now and then (it has no way to wait for an activity):
 * [start], then [state] until it is not [WAITING], then [result].
 *
 * The picker gives a content:// tree, and the native code wants a path. As the app has all files access
 * (see Storage), the folders of the internal storage and of the SD cards are turned into their paths;
 * anything else (the cloud, Downloads) cannot be read as a path and is refused.
 * A picture can come from anywhere: the path is the one of a copy of it, that is there until the next one is asked for.
 */
object SystemPicker {
    private const val TAG = "RetroStation"
    private const val REQUEST_FOLDER = 0x5246
    private const val REQUEST_PICTURE = 0x5250

    // What the frontend can read; the others (the photos of some phones) are turned into the first one
    private val EXTENSIONS = mapOf("image/png" to "png", "image/jpeg" to "jpg", "image/gif" to "gif", "image/webp" to "webp")

    private const val EXTERNAL_STORAGE = "com.android.externalstorage.documents"

    const val IDLE = 0
    const val WAITING = 1
    const val DONE = 2
    const val FAILED = 3

    @Volatile
    private var state = IDLE

    @Volatile
    private var result = ""

    fun state(): Int = state

    /** The path when [state] is [DONE], the reason (in English) when it is [FAILED]. */
    fun result(): String = result

    /** Back to [IDLE]: the answer was taken. */
    fun reset() {
        state = IDLE
        result = ""
    }

    /** Opens the picker. False when it could not be opened (the state is then [FAILED]). */
    fun start(activity: Activity?, picture: Boolean): Boolean {
        if (activity == null) {
            fail("There is no screen to ask in")
            return false
        }
        if (state == WAITING) {
            return true
        }

        state = WAITING
        result = ""

        activity.runOnUiThread {
            try {
                val intent = if (picture) {
                    pictures()
                } else {
                    Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                }
                @Suppress("DEPRECATION")
                activity.startActivityForResult(intent, if (picture) REQUEST_PICTURE else REQUEST_FOLDER)
            } catch (e: ActivityNotFoundException) {
                fail("This device has no picker of files")
            }
        }
        return true
    }

    /** What asks for a picture, with the app that the user chooses: a gallery, the files... */
    fun pictures(): Intent =
        Intent.createChooser(Intent(Intent.ACTION_GET_CONTENT).setType("image/*").addCategory(Intent.CATEGORY_OPENABLE), null)

    /** From the activity: true when the result was for the picker. */
    fun onActivityResult(context: Context, requestCode: Int, resultCode: Int, data: Intent?): Boolean {
        if (requestCode != REQUEST_FOLDER && requestCode != REQUEST_PICTURE) {
            return false
        }

        val uri = data?.data
        if (resultCode != Activity.RESULT_OK || uri == null) {
            reset()
            state = FAILED
            result = ""
            return true
        }

        if (requestCode == REQUEST_PICTURE) {
            // (it may have to be downloaded: the state is still WAITING)
            thread(name = "picture") {
                try {
                    done(copyPicture(context, uri))
                } catch (e: Exception) {
                    fail(e.message ?: e.toString())
                }
            }
            return true
        }

        val path = toPath(uri)
        if (path == null) {
            fail("Only the folders of the device and of its SD cards can be used")
        } else {
            done(path)
        }
        return true
    }

    private fun done(path: String) {
        result = path
        state = DONE
    }

    private fun fail(reason: String) {
        Log.w(TAG, "Picker: $reason")
        result = reason
        state = FAILED
    }

    private fun copyPicture(context: Context, picture: Uri): String {
        val folder = File(context.cacheDir, "picked")
        folder.deleteRecursively()
        folder.mkdirs()

        val resolver = context.contentResolver
        val input = resolver.openInputStream(picture) ?: throw IOException("The picture cannot be read")
        val extension = resolver.getType(picture)?.let { EXTENSIONS[it] }
        val target = File(folder, "picture." + (extension ?: "png"))

        input.use { from ->
            target.outputStream().use { to ->
                if (extension != null) {
                    from.copyTo(to)
                } else {
                    val bitmap = BitmapFactory.decodeStream(from) ?: throw IOException("The picture cannot be read")
                    bitmap.compress(Bitmap.CompressFormat.PNG, 100, to)
                }
            }
        }
        return target.absolutePath
    }

    /** "primary:Roms" is /storage/emulated/0/Roms; "1234-ABCD:Roms" is /storage/1234-ABCD/Roms. */
    private fun toPath(tree: Uri): String? {
        if (tree.authority != EXTERNAL_STORAGE) {
            return null
        }

        val id = DocumentsContract.getTreeDocumentId(tree)
        val colon = id.indexOf(':')
        if (colon < 0) {
            return null
        }

        val volume = id.substring(0, colon)
        val relative = id.substring(colon + 1)

        val base = if (volume == "primary") {
            Environment.getExternalStorageDirectory()
        } else {
            File("/storage/$volume")
        }

        val folder = if (relative.isEmpty()) base else File(base, relative)
        return if (folder.isDirectory) folder.absolutePath else null
    }
}
