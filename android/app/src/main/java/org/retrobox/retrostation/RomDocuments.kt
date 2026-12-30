package org.retrobox.retrostation

import android.database.Cursor
import android.database.MatrixCursor
import android.net.Uri
import android.os.CancellationSignal
import android.os.ParcelFileDescriptor
import android.provider.DocumentsContract
import android.provider.DocumentsContract.Document
import android.provider.DocumentsContract.Path
import android.provider.DocumentsProvider
import java.io.File
import java.io.FileNotFoundException

/**
 * Hands a game to the emulators that only take a document, as the picker of the system gives them (Flycast), and not any other
 * content:// address (see RomProvider, for the rest).
 *
 * The document is in the tree of its folder, and the emulator can read the whole of it: the tracks of a .gdi or a .cue are
 * there. The ID of a document is its path. Only the system may ask for one that this app gave no access to, and it is told
 * of none: nothing of this is in the picker.
 */
class RomDocuments : DocumentsProvider() {

    override fun onCreate(): Boolean = true

    override fun queryRoots(projection: Array<out String>?): Cursor = MatrixCursor(projection ?: emptyArray())

    override fun queryDocument(documentId: String, projection: Array<out String>?): Cursor =
        rowsOf(listOf(fileOf(documentId)), projection)

    override fun queryChildDocuments(parentDocumentId: String, projection: Array<out String>?, sortOrder: String?): Cursor =
        rowsOf(fileOf(parentDocumentId).listFiles().orEmpty().toList(), projection)

    override fun openDocument(documentId: String, mode: String, signal: CancellationSignal?): ParcelFileDescriptor {
        if (mode != "r") {
            throw SecurityException("The games are read only")
        }
        return ParcelFileDescriptor.open(fileOf(documentId), ParcelFileDescriptor.MODE_READ_ONLY)
    }

    override fun isChildDocument(parentDocumentId: String, documentId: String): Boolean =
        File(documentId).canonicalFile.startsWith(File(parentDocumentId).canonicalFile)

    /** The folders from the one of the tree to the document: an emulator looks for the other files of a game with it. */
    override fun findDocumentPath(parentDocumentId: String?, childDocumentId: String): Path {
        val steps = generateSequence(fileOf(childDocumentId)) { if (it.path == parentDocumentId) null else it.parentFile }
        return Path(null, steps.map { it.path }.toList().asReversed())
    }

    private fun rowsOf(files: List<File>, projection: Array<out String>?): Cursor {
        val columns = projection ?: COLUMNS
        val rows = MatrixCursor(columns, files.size)
        for (file in files) {
            rows.addRow(columns.map {
                when (it) {
                    Document.COLUMN_DOCUMENT_ID -> file.path
                    Document.COLUMN_DISPLAY_NAME -> file.name
                    Document.COLUMN_MIME_TYPE -> if (file.isDirectory) Document.MIME_TYPE_DIR else RomProvider.typeOf(file)
                    Document.COLUMN_SIZE -> file.length()
                    Document.COLUMN_LAST_MODIFIED -> file.lastModified()
                    Document.COLUMN_FLAGS -> 0
                    else -> null
                }
            })
        }
        return rows
    }

    private fun fileOf(documentId: String): File = RomProvider.shared(documentId) ?: throw FileNotFoundException(documentId)

    companion object {
        private const val AUTHORITY = "org.retrobox.retrostation.documents"
        private val COLUMNS = arrayOf(Document.COLUMN_DOCUMENT_ID, Document.COLUMN_DISPLAY_NAME, Document.COLUMN_MIME_TYPE,
            Document.COLUMN_SIZE, Document.COLUMN_LAST_MODIFIED, Document.COLUMN_FLAGS)

        fun uriFor(path: String): Uri =
            DocumentsContract.buildDocumentUriUsingTree(DocumentsContract.buildTreeDocumentUri(AUTHORITY, File(path).parent), path)

        /** What the emulator is given access to with a game: the tree of its folder if it goes as a document, or else the game. */
        fun accessOf(uri: Uri): Uri =
            if (DocumentsContract.isTreeUri(uri)) DocumentsContract.buildTreeDocumentUri(uri.authority, DocumentsContract.getTreeDocumentId(uri)) else uri
    }
}
