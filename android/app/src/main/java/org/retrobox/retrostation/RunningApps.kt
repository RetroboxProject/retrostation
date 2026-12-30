package org.retrobox.retrostation

import android.util.Log
import java.io.IOException

/**
 * Which apps are open, without root: what the system says of its activities. It needs the usage access and the permission DUMP,
 * that only adb gives: "adb shell pm grant org.retrobox.retrostation android.permission.DUMP".
 */
object RunningApps {
    const val CLOSED = -1
    private const val TAG = "RetroStation"
    private const val HEADER = "ACTIVITY MANAGER ACTIVITIES"
    private val TASK = Regex("""^\s*\* Task\{\S+ #(\d+) """)

    /** The task of [packageName] that was used last and has a process, [CLOSED] when there is none, or null when the system does not say. */
    fun taskOf(packageName: String): Int? = try {
        val process = ProcessBuilder("dumpsys", "activity", "-p", packageName, "activities").redirectErrorStream(true).start()
        process.inputStream.bufferedReader().useLines { openTask(it, packageName) }
    } catch (e: IOException) {
        Log.e(TAG, "What is open cannot be read", e)
        null
    }

    /** (it has the tasks from the last used, as "* Task{id #12 ...}", and what is in each one, with "app=ProcessRecord{id 345:package/uid}") */
    internal fun openTask(lines: Sequence<String>, packageName: String): Int? {
        val open = Regex("""\bapp=ProcessRecord\{\S+ \d+:${Regex.escape(packageName)}[:/]""")
        var task: Int? = null
        var answered = false
        for (line in lines) {
            answered = answered || line.startsWith(HEADER)
            TASK.find(line)?.let { task = it.groupValues[1].toInt() }
            if (task != null && open.containsMatchIn(line)) return task
        }
        return if (answered) CLOSED else null
    }
}
