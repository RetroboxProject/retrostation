package org.retrobox.retrostation

import android.util.Log
import java.io.BufferedReader
import java.io.BufferedWriter
import java.io.IOException
import java.io.InputStreamReader
import java.io.OutputStreamWriter

/**
 * One root shell, kept open: every "su" makes the root manager show its notice (the toast "granted superuser
 * rights"), so the commands are written to the same shell instead of starting one for each. If the shell dies or does
 * not answer it is closed, and the next command opens a new one.
 */
object RootShell {
    private const val TAG = "RetroStation"
    private const val END_MARK = "__RETROSTATION_END__"
    private const val POLL_MILLIS = 20L

    private var process: Process? = null
    private var writer: BufferedWriter? = null
    private var reader: BufferedReader? = null

    /**
     * Runs a command and returns its exit code and output, or null when there is no root, it was not granted or the
     * shell did not answer in time (the first command of a shell waits for the user to answer the root manager).
     */
    @Synchronized
    fun run(command: String, timeoutSeconds: Long): Pair<Int, String>? {
        val input = ensureOpen() ?: return null
        val output = reader ?: return null

        try {
            input.write("$command; rc=\$?; echo; echo $END_MARK\$rc\n")
            input.flush()

            val deadline = System.nanoTime() + timeoutSeconds * 1_000_000_000L
            val text = StringBuilder()
            while (true) {
                while (output.ready()) {
                    val line = output.readLine() ?: return closeAfterFailure("the shell ended")
                    if (line.startsWith(END_MARK)) {
                        return Pair(line.removePrefix(END_MARK).trim().toIntOrNull() ?: 1, text.toString().trim())
                    }
                    if (text.isNotEmpty()) {
                        text.append('\n')
                    }
                    text.append(line)
                }

                if (process?.isAlive != true) {
                    return closeAfterFailure("the shell ended")
                }
                if (System.nanoTime() > deadline) {
                    return closeAfterFailure("no answer in $timeoutSeconds s (is the root request waiting for an answer?)")
                }
                Thread.sleep(POLL_MILLIS)
            }
        } catch (e: IOException) {
            return closeAfterFailure(e.message ?: "I/O error")
        }
    }

    private fun ensureOpen(): BufferedWriter? {
        if (process?.isAlive == true && writer != null) {
            return writer
        }

        close()
        return try {
            val started = ProcessBuilder("su").redirectErrorStream(true).start()
            process = started
            writer = BufferedWriter(OutputStreamWriter(started.outputStream))
            reader = BufferedReader(InputStreamReader(started.inputStream))
            writer
        } catch (e: IOException) {
            Log.i(TAG, "No root: ${e.message}")
            null
        }
    }

    private fun closeAfterFailure(reason: String): Pair<Int, String>? {
        Log.w(TAG, "Root shell closed: $reason")
        close()
        return null
    }

    private fun close() {
        try {
            process?.destroyForcibly()
        } catch (e: RuntimeException) {
            Log.w(TAG, "Root shell: ${e.message}")
        }
        process = null
        writer = null
        reader = null
    }
}
