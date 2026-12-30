package org.retrobox.retrostation

import android.Manifest
import android.content.Context
import android.content.pm.PackageManager
import android.util.Log
import java.io.IOException

/**
 * Which apps are open, and the end of them, without root. It needs permissions that only adb gives, one by one:
 * "adb shell pm grant org.retrobox.retrostation android.permission.DUMP", and the same with PACKAGE_USAGE_STATS (the usage access of
 * the settings of the system is not enough for this) to read what the system says of its activities, and with SET_DEBUG_APP to
 * end an app.
 */
object RunningApps {
    const val CLOSED = -1
    private const val TAG = "RetroStation"
    private const val HEADER = "ACTIVITY MANAGER ACTIVITIES"
    private val TASK = Regex("""^\s*\* Task\{\S+ #(\d+) """)

    /** The task of the game that was started, once it is seen, and its package: the emulator may be opened again without the game. */
    private var game: Pair<String, Int>? = null
    @Volatile
    private var games = 0 // how many were started: what was asked before the last one says nothing of it

    fun isAllowed(context: Context): Boolean =
        listOf(Manifest.permission.DUMP, Manifest.permission.PACKAGE_USAGE_STATS, Manifest.permission.SET_DEBUG_APP).all {
            context.checkSelfPermission(it) == PackageManager.PERMISSION_GRANTED
        }

    /** A game is going to be started: what is seen of its emulator from here on is of this one. */
    @Synchronized
    fun forgetGame() {
        game = null
        games++
    }

    /** The task of the game that was started in [packageName], [CLOSED] when it is not there, or null when the system does not say. */
    fun taskOf(packageName: String): Int? {
        val asked = games
        val open = openTasks(packageName) ?: return null // (it takes a moment, and a game that starts does not wait for it)
        synchronized(this) {
            if (asked != games) return null
            val known = game?.takeIf { it.first == packageName }?.second ?: open.firstOrNull() ?: return CLOSED
            game = packageName to known
            return if (known in open) known else CLOSED
        }
    }

    /**
     * Forces an app to stop. The system does it to the one that is chosen to be debugged, as it has to start again for that. It is not
     * chosen any more right after.
     */
    fun stop(packageName: String): Boolean {
        val stopped = activityCommand("set-debug-app", packageName)
        activityCommand("clear-debug-app")
        return stopped
    }

    private fun activityCommand(vararg words: String): Boolean = try {
        val process = ProcessBuilder("cmd", "activity", *words).redirectErrorStream(true).start()
        process.outputStream.close()
        val answer = process.inputStream.bufferedReader().use { it.readText() }.trim()
        val done = process.waitFor() == 0
        if (!done) Log.e(TAG, "${words.joinToString(" ")} failed: $answer")
        done
    } catch (e: IOException) {
        Log.e(TAG, "${words.joinToString(" ")} cannot be run", e)
        false
    }

    /** (of all the apps: with "-p" and the package the system asks the app too, and waits seconds for one that is asleep behind) */
    private fun openTasks(packageName: String): List<Int>? = try {
        val process = ProcessBuilder("dumpsys", "activity", "activities").redirectErrorStream(true).start()
        process.inputStream.bufferedReader().useLines { openTasks(it, packageName) }
    } catch (e: IOException) {
        Log.e(TAG, "What is open cannot be read", e)
        null
    }

    /**
     * The tasks with a process, from the last used: one without it was ended, even if it is still in the recent ones. Each comes as
     * "* Task{id #12 ...}", and what is in it with "app=ProcessRecord{id 345:package/uid}". Null when it is not that what was answered.
     */
    internal fun openTasks(lines: Sequence<String>, packageName: String): List<Int>? {
        val process = Regex("""\bapp=ProcessRecord\{\S+ \d+:${Regex.escape(packageName)}[:/]""")
        val open = LinkedHashSet<Int>()
        var task: Int? = null
        var refused: String? = "nothing was answered"
        for (line in lines) {
            if (line.startsWith(HEADER)) refused = null else if (refused != null && line.isNotBlank()) refused = line
            TASK.find(line)?.let { task = it.groupValues[1].toInt() }
            if (process.containsMatchIn(line)) task?.let { open += it }
        }
        if (refused != null) Log.w(TAG, "What is open cannot be read: $refused")
        return if (refused == null) open.toList() else null
    }
}
