package org.retrobox.retrostation

import android.content.ContentProvider
import android.content.ContentValues
import android.database.Cursor
import android.database.MatrixCursor
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.provider.OpenableColumns
import android.webkit.MimeTypeMap
import java.io.File
import java.io.FileNotFoundException

/**
 * Hands a game to the emulator that is started for it, as a content:// address.
 *
 * Most emulators cannot read a path of the shared storage (they do not have access to all the files),
 * but they do open what they are given as an address. The provider is not exported: nobody can use it
 * unless this app gave them the address with a temporary permission (see IntentLauncher), which is
 * for that one file, read only.
 */
class RomProvider : ContentProvider() {

    override fun onCreate(): Boolean = true

    override fun getType(uri: Uri): String? {
        return typeOf(fileOf(uri) ?: return null)
    }

    override fun query(
        uri: Uri,
        projection: Array<out String>?,
        selection: String?,
        selectionArgs: Array<out String>?,
        sortOrder: String?,
    ): Cursor? {
        val file = fileOf(uri) ?: return null

        // The name and the size are what an emulator asks for: it decides what it is from the extension
        val columns = projection?.map { it } ?: listOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE)
        val row = columns.map {
            when (it) {
                OpenableColumns.DISPLAY_NAME -> file.name
                OpenableColumns.SIZE -> file.length()
                else -> null
            }
        }

        return MatrixCursor(columns.toTypedArray(), 1).apply { addRow(row) }
    }

    override fun openFile(uri: Uri, mode: String): ParcelFileDescriptor {
        if (mode != "r") {
            throw SecurityException("The games are read only")
        }
        val file = fileOf(uri) ?: throw FileNotFoundException(uri.toString())
        return ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY)
    }

    override fun insert(uri: Uri, values: ContentValues?): Uri? = throw UnsupportedOperationException()

    override fun update(uri: Uri, values: ContentValues?, selection: String?, selectionArgs: Array<out String>?): Int =
        throw UnsupportedOperationException()

    override fun delete(uri: Uri, selection: String?, selectionArgs: Array<out String>?): Int =
        throw UnsupportedOperationException()

    /** The file an address is for: only a plain one. */
    private fun fileOf(uri: Uri): File? = uri.path?.let { shared(it) }?.takeIf { it.isFile }

    companion object {
        const val AUTHORITY = "org.retrobox.retrostation.rom"
        private const val STORAGE_ROOT = "/storage/"
        private const val DEFAULT_TYPE = "application/octet-stream"

        /** The file or folder of a path, if it is there and in the shared storage (a ".." or a link cannot lead out of it). */
        fun shared(path: String): File? = File(path).takeIf { it.exists() && it.canonicalPath.startsWith(STORAGE_ROOT) }

        fun typeOf(file: File): String =
            MimeTypeMap.getSingleton().getMimeTypeFromExtension(file.extension.lowercase()) ?: DEFAULT_TYPE

        /** The address of a game: the path is in the address, so the last part is the name of the file. */
        fun uriFor(path: String): Uri =
            Uri.Builder()
                .scheme("content")
                .authority(AUTHORITY)
                .encodedPath(Uri.encode(path, "/"))
                .build()
    }
}
