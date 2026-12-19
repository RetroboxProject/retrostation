package org.retrobox.retrostation

import android.app.Activity
import android.content.ActivityNotFoundException
import android.content.Intent
import android.net.Uri
import android.os.Environment
import android.provider.DocumentsContract
import android.util.Log
import java.io.File

/**
 * Asks the user for a folder with the picker of the system.
 *
 * The native code asks and then looks at the state now and then (it has no way to wait for an activity):
 * [start], then [state] until it is not [WAITING], then [result].
 *
 * The picker gives a content:// tree, and the native code wants a path. As the app has all files access
 * (see Storage), the folders of the internal storage and of the SD cards are turned into their paths;
 * anything else (the cloud, Downloads) cannot be read as a path and is refused.
 */
object FolderPicker {
    private const val TAG = "RetroStation"
    private const val REQUEST = 0x5246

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
    fun start(activity: Activity?): Boolean {
        if (activity == null) {
            fail("There is no screen to ask for the folder")
            return false
        }
        if (state == WAITING) {
            return true
        }

        state = WAITING
        result = ""

        activity.runOnUiThread {
            try {
                val intent = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE)
                @Suppress("DEPRECATION")
                activity.startActivityForResult(intent, REQUEST)
            } catch (e: ActivityNotFoundException) {
                fail("This device has no folder picker")
            }
        }
        return true
    }

    /** From the activity: true when the result was for the picker. */
    fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?): Boolean {
        if (requestCode != REQUEST) {
            return false
        }

        val uri = data?.data
        if (resultCode != Activity.RESULT_OK || uri == null) {
            reset()
            state = FAILED
            result = ""
            return true
        }

        val path = toPath(uri)
        if (path == null) {
            fail("Only the folders of the device and of its SD cards can be used")
        } else {
            result = path
            state = DONE
        }
        return true
    }

    private fun fail(reason: String) {
        Log.w(TAG, "Folder picker: $reason")
        result = reason
        state = FAILED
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
