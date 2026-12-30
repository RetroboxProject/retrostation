package org.retrobox.retrostation

import android.util.Log
import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.TimeZone

/**
 * The file of [url] in [file]. When the connection is cut it goes on from where it was, and so does the next download when this one is
 * left: what is in the file is kept, with the date that the server gives it, which says if it is still the same one.
 * [onProgress] is told how much of it there is (0 to 100) and how it goes.
 */
class Download(private val url: String, private val file: File, private val onProgress: (Int, String) -> Unit) {
    @Volatile
    var cancelled = false
        private set

    @Volatile
    private var connection: HttpURLConnection? = null

    private class Refused(message: String) : Exception(message)

    private var done = file.length()
    private var total = -1L

    /** [run] ends as soon as it can, with an exception. */
    fun cancel() {
        cancelled = true
        connection?.disconnect()
    }

    /** It throws what went wrong: the last cut of a network that does not come back, or what it is no use to insist on. */
    fun run() {
        var failures = 0
        var most = done
        while (true) {
            try {
                read()
                return
            } catch (e: IOException) {
                if (cancelled) throw e
                failures = if (done > most) 1 else failures + 1
                most = maxOf(most, done)
                Log.w(TAG, "$url was cut at $done of $total, $failures in a row", e)
                if (failures > MAX_FAILURES) throw e
                tell(e.message ?: e.toString())
                Thread.sleep(1000L * failures)
            }
        }
    }

    private fun tell(how: String) {
        if (total > 0) onProgress((done * 100 / total).toInt(), "${done / MEGABYTE} / ${total / MEGABYTE} MB, $how")
    }

    private fun read() {
        val connection = URL(url).openConnection() as HttpURLConnection
        this.connection = connection
        try {
            connection.connectTimeout = TIMEOUT
            connection.readTimeout = TIMEOUT
            connection.setRequestProperty("User-Agent", "RetroStation-Android")
            connection.setRequestProperty("Accept-Encoding", "identity") // (the lengths are the ones of the file)
            if (done > 0) {
                connection.setRequestProperty("Range", "bytes=$done-")
                if (file.lastModified() > 0) connection.setRequestProperty("If-Range", httpDate(file.lastModified()))
            }

            when (val code = connection.responseCode) {
                HttpURLConnection.HTTP_OK -> done = 0 // (from the start: there was nothing, or it is another one)
                HttpURLConnection.HTTP_PARTIAL -> {}
                RANGE_NOT_SATISFIABLE -> {
                    if (connection.getHeaderField("Content-Range") == "bytes */$done") return // (it was whole already)
                    file.delete()
                    done = 0
                    throw IOException("HTTP $code")
                }
                else -> throw if (code >= 500) IOException("HTTP $code") else Refused("HTTP $code")
            }

            if (cancelled) throw Refused("Cancelled")
            val length = connection.contentLengthLong
            total = if (length < 0) -1 else done + length
            try {
                FileOutputStream(file, done > 0).use { copy(connection, it) }
            } finally {
                file.setLastModified(connection.lastModified) // (0 when it is not known)
            }
            if (done == 0L || done < total) throw IOException("The connection was closed")
        } finally {
            connection.disconnect()
        }
    }

    private fun copy(connection: HttpURLConnection, output: FileOutputStream) {
        val input = connection.inputStream
        val buffer = ByteArray(64 * 1024)
        var toldAt = System.nanoTime()
        var toldDone = done
        while (true) {
            val count = input.read(buffer)
            if (count < 0) return
            if (cancelled) throw Refused("Cancelled")

            try {
                output.write(buffer, 0, count)
            } catch (e: IOException) { // (with no space left: it is not a matter of the network)
                throw Refused(e.message ?: e.toString())
            }
            done += count

            val seconds = (System.nanoTime() - toldAt) / 1e9
            if (seconds >= 1 || done == total) {
                tell("%.1f MB/s".format(Locale.US, (done - toldDone) / MEGABYTE.toDouble() / seconds))
                toldAt = System.nanoTime()
                toldDone = done
            }
        }
    }

    private fun httpDate(time: Long): String =
        SimpleDateFormat("EEE, dd MMM yyyy HH:mm:ss 'GMT'", Locale.US).apply { timeZone = TimeZone.getTimeZone("GMT") }.format(Date(time))

    private companion object {
        const val TAG = "RetroStation"
        const val TIMEOUT = 15000 // ms without a byte: it is better to connect again
        const val MAX_FAILURES = 6 // in a row, without a byte in between
        const val MEGABYTE = 1024 * 1024
        const val RANGE_NOT_SATISFIABLE = 416
    }
}
