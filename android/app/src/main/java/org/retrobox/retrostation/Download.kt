package org.retrobox.retrostation

import android.util.Log
import java.io.IOException
import java.io.OutputStream
import java.net.HttpURLConnection
import java.net.URL

/** A file of the network. When the connection is cut it goes on from where it was: a server can do it more than once in a big file. */
class Download(private val url: String, private val onProgress: (Int) -> Unit) {
    /** It ends as soon as it can, with an exception. */
    @Volatile
    var cancelled = false

    private class Refused(message: String) : Exception(message)

    private var done = 0L
    private var total = -1L
    private var version: String? = null // (of the file, so that the rest of another one is not taken for its own)

    /** Writes the file to [output]. It throws what went wrong: the last cut of a network that does not come back, or what it is no use to insist on. */
    fun writeTo(output: OutputStream) {
        var failures = 0
        while (true) {
            val before = done
            try {
                read(output)
                return
            } catch (e: IOException) {
                failures = if (done > before) 1 else failures + 1
                Log.w(TAG, "$url was cut at $done of $total, $failures in a row", e)
                if (failures > MAX_FAILURES) throw e
                Thread.sleep(1000L * failures)
            }
        }
    }

    private fun read(output: OutputStream) {
        val connection = URL(url).openConnection() as HttpURLConnection
        try {
            connection.connectTimeout = 15000
            connection.readTimeout = 30000
            connection.setRequestProperty("User-Agent", "RetroStation-Android")
            connection.setRequestProperty("Accept-Encoding", "identity") // (the lengths are the ones of the file)
            if (done > 0) {
                connection.setRequestProperty("Range", "bytes=$done-")
                version?.let { connection.setRequestProperty("If-Range", it) }
            }

            val code = connection.responseCode
            if (code >= 500) throw IOException("HTTP $code")
            if (code != if (done > 0) HttpURLConnection.HTTP_PARTIAL else HttpURLConnection.HTTP_OK)
                throw Refused(if (code == HttpURLConnection.HTTP_OK) "The file changed while it was downloaded" else "HTTP $code")

            val length = connection.contentLengthLong
            total = if (length < 0) -1 else done + length
            version = connection.getHeaderField("ETag")?.takeUnless { it.startsWith("W/") } ?: connection.getHeaderField("Last-Modified")

            val buffer = ByteArray(64 * 1024)
            connection.inputStream.use { input ->
                while (true) {
                    if (cancelled) throw Refused("Cancelled")
                    val count = input.read(buffer)
                    if (count < 0) break
                    write(output, buffer, count)
                    done += count
                    if (total > 0) onProgress((done * 100 / total).toInt())
                }
            }
            if (done == 0L || done < total) throw IOException("The connection was closed at $done of $total")
        } finally {
            connection.disconnect()
        }
    }

    /** (what cannot be written, with no space left, is not a matter of the network) */
    private fun write(output: OutputStream, buffer: ByteArray, count: Int) {
        try {
            output.write(buffer, 0, count)
        } catch (e: IOException) {
            throw Refused(e.message ?: e.toString())
        }
    }

    private companion object {
        const val TAG = "RetroStation"
        const val MAX_FAILURES = 6 // in a row, without a byte in between: some 20 seconds, besides what each one waits
    }
}
