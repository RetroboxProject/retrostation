package org.retrobox.retrostation

import android.content.ActivityNotFoundException
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.util.Log
import java.io.File
import java.io.IOException

/**
 * Runs the commands that the systems' `<command>` templates produce on Android.
 *
 *   android-launch <stub>        starts the app that a *.androidapp stub points to (see AppCatalog)
 *   android-am start <options>   starts an activity, with the options of the `am start` shell tool
 *
 * The second form is the one the emulator documentation is written in (RetroArch, Dolphin, ...),
 * so a command can be copied from there as it is. Nothing is executed through a shell: the
 * options are turned into an Intent here (see AmArguments).
 */
class IntentLauncher(private val context: Context) {

    /** Returns [OK] when the activity was started, another code otherwise. Never waits. */
    fun run(command: String): Int {
        val words = ShellWords.split(command)
        if (words.isEmpty()) {
            return FAILED
        }

        val args = words.drop(1)
        val intent: Intent? = when (words[0]) {
            COMMAND_LAUNCH -> intentForStub(args)
            COMMAND_AM -> AmArguments.parse(args)
            else -> {
                Log.e(TAG, "Unknown command: ${words[0]}")
                null
            }
        }
        return if (intent == null) FAILED else start(intent)
    }

    private fun intentForStub(args: List<String>): Intent? {
        val path = args.firstOrNull()
        if (path == null) {
            Log.e(TAG, "$COMMAND_LAUNCH needs the path of a stub")
            return null
        }

        val line = try {
            File(path).readLines().firstOrNull { it.isNotBlank() }?.trim()
        } catch (e: IOException) {
            Log.e(TAG, "Cannot read the stub $path", e)
            null
        }

        val component = line?.let { ComponentName.unflattenFromString(it) }
        if (component == null) {
            Log.e(TAG, "The stub $path does not hold a component (package/Activity)")
            return null
        }

        return Intent(Intent.ACTION_MAIN)
            .addCategory(Intent.CATEGORY_LAUNCHER)
            .setComponent(component)
            .addFlags(Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED)
    }

    private fun start(intent: Intent): Int {
        // The application context has no task of its own: a new one is needed to start anything
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        return try {
            context.startActivity(intent)
            OK
        } catch (e: ActivityNotFoundException) {
            Log.e(TAG, "Nothing handles $intent", e)
            NOT_FOUND
        } catch (e: SecurityException) {
            Log.e(TAG, "Not allowed to start $intent", e)
            DENIED
        }
    }

    companion object {
        const val COMMAND_LAUNCH = "android-launch"
        const val COMMAND_AM = "android-am"

        const val OK = 0
        const val FAILED = 1
        const val NOT_FOUND = 2
        const val DENIED = 3

        private const val TAG = "RetroStation"
    }
}

/** Splits a command line the way a POSIX shell does: whitespace, quotes and backslashes. */
internal object ShellWords {
    private const val NO_QUOTE = '\u0000'

    fun split(line: String): List<String> {
        val words = ArrayList<String>()
        val current = StringBuilder()
        var inWord = false
        var quote = NO_QUOTE
        var i = 0

        while (i < line.length) {
            val c = line[i]
            when {
                quote == '\'' -> {
                    if (c == '\'') quote = NO_QUOTE else current.append(c)
                }
                quote == '"' -> {
                    if (c == '"') {
                        quote = NO_QUOTE
                    } else if (c == '\\' && i + 1 < line.length && line[i + 1] in "\"\\$`") {
                        i++
                        current.append(line[i])
                    } else {
                        current.append(c)
                    }
                }
                c == '\\' -> {
                    // ES escapes the characters that would upset a shell with a backslash
                    if (i + 1 < line.length) {
                        i++
                        current.append(line[i])
                    }
                    inWord = true
                }
                c == '\'' || c == '"' -> {
                    quote = c
                    inWord = true
                }
                c.isWhitespace() -> {
                    if (inWord) {
                        words += current.toString()
                        current.setLength(0)
                        inWord = false
                    }
                }
                else -> {
                    current.append(c)
                    inWord = true
                }
            }
            i++
        }

        if (inWord) {
            words += current.toString()
        }
        return words
    }
}

/**
 * The part of `am start` that emulator launch commands use. An option that is not known makes the
 * whole command fail (with a log line) instead of being ignored: a launch that silently loses an
 * extra, such as the ROM, is much harder to understand than one that does not start.
 */
internal object AmArguments {
    private const val TAG = "RetroStation"

    private val FLAG_OPTIONS = mapOf(
        "--activity-clear-top" to Intent.FLAG_ACTIVITY_CLEAR_TOP,
        "--activity-clear-task" to Intent.FLAG_ACTIVITY_CLEAR_TASK,
        "--activity-new-task" to Intent.FLAG_ACTIVITY_NEW_TASK,
        "--activity-single-top" to Intent.FLAG_ACTIVITY_SINGLE_TOP,
        "--activity-no-history" to Intent.FLAG_ACTIVITY_NO_HISTORY,
        "--activity-brought-to-front" to Intent.FLAG_ACTIVITY_BROUGHT_TO_FRONT,
        "--activity-reset-task-if-needed" to Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED,
    )

    // Options of the shell tool that mean nothing to an Intent
    private val IGNORED_OPTIONS = setOf("-W", "-D")

    @Suppress("CyclomaticComplexMethod", "LongMethod", "ReturnCount")
    fun parse(args: List<String>): Intent? {
        val options = if (args.firstOrNull() == "start" || args.firstOrNull() == "start-activity") {
            args.drop(1)
        } else {
            args
        }

        val intent = Intent()
        var action: String? = null
        var data: Uri? = null
        var type: String? = null
        var i = 0

        fun next(): String? = options.getOrNull(++i)

        while (i < options.size) {
            val option = options[i]
            when {
                option in IGNORED_OPTIONS -> Unit
                option in FLAG_OPTIONS -> intent.addFlags(FLAG_OPTIONS.getValue(option))
                option == "-a" -> action = next() ?: return missing(option)
                option == "-d" -> data = Uri.parse(next() ?: return missing(option))
                option == "-t" -> type = next() ?: return missing(option)
                option == "-c" -> intent.addCategory(next() ?: return missing(option))
                option == "-p" -> intent.setPackage(next() ?: return missing(option))
                option == "-n" -> {
                    val flat = next() ?: return missing(option)
                    intent.component = ComponentName.unflattenFromString(flat) ?: return invalid(option, flat)
                }
                option == "-f" -> {
                    val text = next() ?: return missing(option)
                    intent.addFlags(toInt(text) ?: return invalid(option, text))
                }
                option == "-e" || option == "--es" -> {
                    val key = next() ?: return missing(option)
                    intent.putExtra(key, next() ?: return missing(option))
                }
                option == "--esn" -> intent.putExtra(next() ?: return missing(option), null as String?)
                option == "--ez" -> {
                    val key = next() ?: return missing(option)
                    intent.putExtra(key, (next() ?: return missing(option)).toBoolean())
                }
                option == "--ei" -> {
                    val key = next() ?: return missing(option)
                    val text = next() ?: return missing(option)
                    intent.putExtra(key, toInt(text) ?: return invalid(option, text))
                }
                option == "--el" -> {
                    val key = next() ?: return missing(option)
                    val text = next() ?: return missing(option)
                    intent.putExtra(key, text.toLongOrNull() ?: return invalid(option, text))
                }
                option == "--ef" -> {
                    val key = next() ?: return missing(option)
                    val text = next() ?: return missing(option)
                    intent.putExtra(key, text.toFloatOrNull() ?: return invalid(option, text))
                }
                option == "--esa" -> {
                    val key = next() ?: return missing(option)
                    intent.putExtra(key, (next() ?: return missing(option)).split(",").toTypedArray())
                }
                option == "--eu" -> {
                    val key = next() ?: return missing(option)
                    intent.putExtra(key, Uri.parse(next() ?: return missing(option)))
                }
                !option.startsWith("-") && data == null -> data = Uri.parse(option)
                else -> return invalid(option, "unsupported option")
            }
            i++
        }

        if (data != null || type != null) {
            intent.setDataAndType(data, type)
        }
        // Like the shell tool: data without an action is a view request
        intent.action = action ?: if (data != null) Intent.ACTION_VIEW else null

        if (intent.component == null && intent.action == null) {
            Log.e(TAG, "android-am start needs a component (-n), an action (-a) or data")
            return null
        }
        return intent
    }

    private fun toInt(text: String): Int? =
        try {
            Integer.decode(text)
        } catch (e: NumberFormatException) {
            null
        }

    private fun missing(option: String): Intent? {
        Log.e(TAG, "android-am: $option needs a value")
        return null
    }

    private fun invalid(option: String, value: String): Intent? {
        Log.e(TAG, "android-am: $option cannot take '$value'")
        return null
    }
}
