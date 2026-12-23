package org.retrobox.retrostation

import android.app.ActivityManager
import android.content.ActivityNotFoundException
import android.content.ClipData
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.media.MediaScannerConnection
import android.net.Uri
import android.provider.Settings
import android.util.Log
import android.view.InputDevice

/**
 * Runs the commands that the systems' `<command>` templates produce on Android.
 *
 *   android-launch <component>   starts an app by its component, "package/Activity" (see AppCatalog)
 *   android-am start <options>   starts an activity, with the options of the `am start` shell tool
 *   android-resume <package>     brings the app that is behind to the front (the emulator of the open game)
 *   android-kill <package>       ends the app that is behind (with root: force-stop; without it the system may ignore it)
 *   android-alive <package>       asks (as root) whether the app has a process: OK yes, NOT_FOUND no, FAILED if it cannot be known
 *   android-rebooter             opens the Switchroot Android Rebooter (org.switchroot.rebooter), if it is installed
 *   android-power-dialog         shows the power menu of Android (through the accessibility service, see PowerMenuService)
 *   android-permission <name>    OK when the user has given it (see Permissions); with "ask" after the name, opens where it is given
 *   android-allow-restricted     allows (as root) the settings that Android restricts for the apps that are not from a store
 *   android-keyboard             OK when there is a keyboard with letters, NOT_FOUND if not
 *   android-gallery              opens the default gallery of the system, as any app that is started (nothing is tracked)
 *   android-wallpaper            asks for a picture (with the app that the user chooses) for the wallpaper of the system
 *   android-app-info <component> opens the settings of the system about the app ("App info")
 *   android-uninstall <component> asks the system to uninstall the app (the user answers in a dialog of Android)
 *   android-scan <folder>        tells the gallery (the media of Android) to look at a folder again
 *   android-installed <component> OK while the app is installed, NOT_FOUND when it is gone
 *   android-root-test            asks for root ("id" as root, the root manager may ask the user): OK when it is given, FAILED if not
 *
 * The second form is the one the emulator documentation is written in (RetroArch, Dolphin, ...),
 * so a command can be copied from there as it is. Nothing is executed through a shell: the
 * options are turned into an Intent here (see AmArguments).
 *
 * Several commands can be given, separated by a word ";;": they are tried in order and the first that
 * starts is the one that runs (the 64 bit, 32 bit and store builds of an emulator have different
 * packages; the one that is installed is the one that starts).
 *
 * A value that starts with "rom-uri:" is the path of a game, which the emulator is given as a content
 * address of this app (RomProvider) with a permission to read it.
 */
class IntentLauncher(private val context: Context) {

    /** The package of the app that the last command that worked started ("" before any). */
    @Volatile
    var lastPackage: String = ""
        private set

    /** Returns [OK] when the activity was started, another code otherwise. Never waits. */
    fun run(command: String): Int {
        val words = ShellWords.split(command)
        if (words.isEmpty()) {
            return FAILED
        }

        // The alternatives, in order: the first that starts ends it
        val results = ArrayList<Int>()
        for (alternative in words.splitBy(ALTERNATIVE)) {
            val result = runOne(alternative)
            if (result == OK) {
                return OK
            }
            results += result
        }

        // "Not installed" is the answer only if that is all there was
        return results.firstOrNull { it != NOT_FOUND } ?: NOT_FOUND
    }

    private fun runOne(words: List<String>): Int {
        if (words.isEmpty()) {
            return FAILED
        }

        val args = words.drop(1)
        if (words[0] == "android-update") {
            val allowPrereleases = args.firstOrNull() == "1"
            val activity = Bridge.currentActivity() ?: return FAILED
            return AndroidUpdater.run(activity, allowPrereleases)
        }
        if (words[0] == COMMAND_PERMISSION) {
            return permission(args)
        }
        if (words[0] == COMMAND_ALLOW_RESTRICTED) {
            val result = RootShell.run("appops set ${context.packageName} ACCESS_RESTRICTED_SETTINGS allow", ROOT_TIMEOUT_SECONDS)
            return if (result?.first == 0) OK else FAILED
        }
        if (words[0] == COMMAND_KEYBOARD) {
            return if (hasKeyboard()) OK else NOT_FOUND
        }
        if (words[0] == COMMAND_RESUME) {
            return resume(args.firstOrNull())
        }
        if (words[0] == COMMAND_KILL) {
            return kill(args.firstOrNull())
        }
        if (words[0] == COMMAND_ALIVE) {
            return alive(args.firstOrNull())
        }
        if (words[0] == COMMAND_ROOT_TEST) {
            return rootTest()
        }
        if (words[0] == COMMAND_REBOOTER) {
            return openRebooter()
        }
        if (words[0] == COMMAND_POWER_DIALOG) {
            return powerDialog()
        }
        if (words[0] == COMMAND_GALLERY) {
            return gallery()
        }
        if (words[0] == COMMAND_WALLPAPER) {
            SystemWallpaper.pick(Bridge.currentActivity() ?: return FAILED)
            return OK
        }
        if (words[0] == COMMAND_SCAN) {
            MediaScannerConnection.scanFile(context, arrayOf(args.firstOrNull() ?: return FAILED), null, null)
            return OK
        }
        if (words[0] == COMMAND_APP_INFO) {
            return appScreen(args, Settings.ACTION_APPLICATION_DETAILS_SETTINGS)
        }
        if (words[0] == COMMAND_UNINSTALL) {
            return appScreen(args, Intent.ACTION_DELETE)
        }
        if (words[0] == COMMAND_INSTALLED) {
            return installed(args)
        }

        val romUris = ArrayList<Uri>()
        val intent: Intent? = when (words[0]) {
            COMMAND_LAUNCH -> intentForComponent(args)
            COMMAND_AM -> AmArguments.parse(args, romUris)
            else -> {
                Log.e(TAG, "Unknown command: ${words[0]}")
                null
            }
        }
        return if (intent == null) FAILED else start(intent, romUris)
    }

    private fun permission(args: List<String>): Int {
        val name = args.firstOrNull() ?: return FAILED
        if (args.getOrNull(1) != "ask") {
            return if (Permissions.given(context, name)) OK else DENIED
        }
        val activity = Bridge.currentActivity() ?: return FAILED
        return if (Permissions.ask(activity, name)) OK else NOT_FOUND
    }

    /** A keyboard to write with that is connected (or part of the device): the buttons of the device are one too, without letters. */
    private fun hasKeyboard(): Boolean = InputDevice.getDeviceIds().any { id ->
        val device = InputDevice.getDevice(id)
        device != null && !device.isVirtual && device.keyboardType == InputDevice.KEYBOARD_TYPE_ALPHABETIC
    }

    /** Opens the rebooter (reboot into another system, power off): NOT_FOUND when it is not installed. */
    private fun openRebooter(): Int {
        val intent = context.packageManager.getLaunchIntentForPackage(REBOOTER_PACKAGE) ?: return NOT_FOUND

        return try {
            context.startActivity(intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
            OK
        } catch (e: ActivityNotFoundException) {
            Log.e(TAG, "The rebooter cannot be started", e)
            NOT_FOUND
        } catch (e: SecurityException) {
            Log.e(TAG, "Not allowed to start the rebooter", e)
            DENIED
        }
    }

    /**
     * A screen of the system about an app, given as "package" or "package/Activity": its settings, or the question
     * whether to uninstall it (the answer is the user's, and the list of apps tells what it was). It is not a game
     * that starts, so [lastPackage] stays as it is.
     */
    private fun appScreen(args: List<String>, action: String): Int {
        val packageName = packageOf(args) ?: return FAILED
        val intent = Intent(action, Uri.fromParts("package", packageName, null))
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)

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

    /** OK while the package is installed (and visible to us), NOT_FOUND when it is gone. */
    private fun installed(args: List<String>): Int {
        val packageName = packageOf(args) ?: return FAILED
        return try {
            context.packageManager.getPackageInfo(packageName, 0)
            OK
        } catch (e: PackageManager.NameNotFoundException) {
            NOT_FOUND
        }
    }

    private fun packageOf(args: List<String>): String? {
        val name = args.firstOrNull()?.substringBefore('/') ?: return null
        return if (PACKAGE_NAME.matches(name)) name else null
    }

    /**
     * The gallery that the user has by default (com.android.gallery3d, the one of the vendor, ...), started like any other app:
     * no game session, no usage tracking and [lastPackage] stays as it is.
     */
    private fun gallery(): Int {
        val intent = Intent.makeMainSelectorActivity(Intent.ACTION_MAIN, Intent.CATEGORY_APP_GALLERY)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)

        return try {
            context.startActivity(intent)
            OK
        } catch (e: ActivityNotFoundException) {
            Log.e(TAG, "No gallery app to start", e)
            NOT_FOUND
        } catch (e: SecurityException) {
            Log.e(TAG, "Not allowed to start the gallery", e)
            DENIED
        }
    }

    /** The menu that the power key shows when it is held. DENIED when the user has not turned the service on. */
    private fun powerDialog(): Int {
        if (!PowerMenuService.isEnabled()) {
            return DENIED
        }
        return if (PowerMenuService.show()) OK else FAILED
    }

    /**
     * Brings an app that is running to the front as it was left. Its task is moved: opening the app by its icon puts its
     * first screen over the game in the emulators whose game is another activity. The icon is for when the task cannot be
     * known (it takes root).
     */
    private fun resume(packageName: String?): Int {
        if (packageName.isNullOrEmpty()) {
            return FAILED
        }

        return try {
            val task = taskOf(packageName)
            if (task != null) {
                (context.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager).moveTaskToFront(task, 0)
            } else {
                val intent = context.packageManager.getLaunchIntentForPackage(packageName) ?: return NOT_FOUND
                context.startActivity(intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
            }
            Log.i(TAG, "Brought $packageName back to the front (${if (task != null) "task $task" else "by its icon"})")
            OK
        } catch (e: ActivityNotFoundException) {
            Log.e(TAG, "$packageName cannot be opened", e)
            NOT_FOUND
        } catch (e: SecurityException) {
            Log.e(TAG, "Not allowed to bring $packageName back", e)
            DENIED
        }
    }

    /**
     * The task of an app, the one used last, or null. As root: "am stack list" has a line for each task, as
     * "taskId=12: package/.Activity bounds=..."
     */
    private fun taskOf(packageName: String): Int? {
        val tasks = RootShell.run("am stack list", ROOT_TIMEOUT_SECONDS)?.second ?: return null
        return Regex("taskId=(\\d+): ${Regex.escape(packageName)}/").find(tasks)?.groupValues?.get(1)?.toIntOrNull()
    }

    /**
     * Ends the processes of an app that is behind (the permission KILL_BACKGROUND_PROCESSES is a normal one). The
     * system does it when it likes: an app that is in front is not touched.
     */
    private fun kill(packageName: String?): Int {
        if (packageName.isNullOrEmpty()) {
            return FAILED
        }

        // With root the app is stopped for good (what "am force-stop" does). The system ignores the other way for an
        // emulator that has just been left: its process stays and the next game finds it still running.
        if (forceStopAsRoot(packageName)) {
            return OK
        }

        return try {
            val manager = context.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager
            manager.killBackgroundProcesses(packageName)
            Log.i(TAG, "Asked the system to end $packageName (without root it may not do it)")
            OK
        } catch (e: SecurityException) {
            Log.e(TAG, "Not allowed to end $packageName", e)
            DENIED
        }
    }

    /** Stops the app as root, with "am force-stop". False when there is no root, it was not granted, or it failed. */
    private fun forceStopAsRoot(packageName: String): Boolean {
        val result = asRoot("am force-stop", packageName) ?: return false
        Log.i(TAG, "Stopped $packageName as root: ${if (result.first == 0) "done" else "failed (${result.first}) ${result.second}"}")
        return result.first == 0
    }

    /** OK when this app can run commands as root: it asks the root manager, which may show its question to the user. */
    private fun rootTest(): Int {
        val result = RootShell.run("id", ROOT_ANSWER_TIMEOUT_SECONDS)
        val granted = result != null && result.first == 0 && result.second.contains("uid=0")
        Log.i(TAG, "Root: ${if (granted) "given" else "refused or not there"}")
        return if (granted) OK else FAILED
    }

    /** Whether the app has a process (as root, "pidof"): OK, NOT_FOUND when it has none, FAILED when it cannot be known. */
    private fun alive(packageName: String?): Int {
        if (packageName.isNullOrEmpty()) {
            return FAILED
        }

        val result = asRoot("pidof", packageName) ?: return FAILED
        return when {
            result.first == 0 && result.second.isNotEmpty() -> OK
            result.first == 1 -> NOT_FOUND // pidof: no process with that name
            else -> FAILED
        }
    }

    /**
     * Runs "<tool> <packageName>" as root, in the shell that is kept open (see RootShell), and returns the exit code
     * and the output, or null when there is no root, it was not granted or it did not answer in time. The package name
     * goes into a shell command: only what a package name can have is accepted.
     */
    private fun asRoot(tool: String, packageName: String): Pair<Int, String>? {
        if (!PACKAGE_NAME.matches(packageName)) {
            return null
        }

        return RootShell.run("$tool $packageName", ROOT_TIMEOUT_SECONDS)
    }

    private fun intentForComponent(args: List<String>): Intent? {
        val flat = args.firstOrNull()
        if (flat == null) {
            Log.e(TAG, "$COMMAND_LAUNCH needs a component (package/Activity)")
            return null
        }

        val component = ComponentName.unflattenFromString(flat)
        if (component == null) {
            Log.e(TAG, "$COMMAND_LAUNCH: '$flat' is not a component (package/Activity)")
            return null
        }

        return Intent(Intent.ACTION_MAIN)
            .addCategory(Intent.CATEGORY_LAUNCHER)
            .setComponent(component)
            .addFlags(Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED)
    }

    private fun start(intent: Intent, romUris: List<Uri>): Int {
        // The application context has no task of its own: a new one is needed to start anything
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)

        if (romUris.isNotEmpty()) {
            // The emulator that starts may read these games, and nobody else (the provider is not exported).
            // The permission goes with the addresses in the clip, wherever the emulator reads them from (the
            // data of the intent, or an extra), and ends with its task.
            intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
            val clip = ClipData.newRawUri("rom", romUris.first())
            romUris.drop(1).forEach { clip.addItem(ClipData.Item(it)) }
            intent.clipData = clip
        }

        return try {
            context.startActivity(intent)
            lastPackage = intent.component?.packageName ?: intent.`package` ?: ""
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
        const val COMMAND_RESUME = "android-resume"
        const val COMMAND_KILL = "android-kill"
        const val COMMAND_ROOT_TEST = "android-root-test"
        const val COMMAND_REBOOTER = "android-rebooter"
        const val COMMAND_POWER_DIALOG = "android-power-dialog"
        const val COMMAND_PERMISSION = "android-permission"
        const val COMMAND_ALLOW_RESTRICTED = "android-allow-restricted"
        const val COMMAND_KEYBOARD = "android-keyboard"
        const val COMMAND_GALLERY = "android-gallery"
        const val COMMAND_WALLPAPER = "android-wallpaper"
        const val COMMAND_SCAN = "android-scan"
        const val COMMAND_APP_INFO = "android-app-info"
        const val COMMAND_UNINSTALL = "android-uninstall"
        const val COMMAND_INSTALLED = "android-installed"
        private const val REBOOTER_PACKAGE = "org.switchroot.rebooter"
        const val COMMAND_ALIVE = "android-alive"
        private const val ALTERNATIVE = ";;"

        const val OK = 0
        const val FAILED = 1
        const val NOT_FOUND = 2
        const val DENIED = 3
        const val UP_TO_DATE = 4

        private const val TAG = "RetroStation"
        private const val ROOT_TIMEOUT_SECONDS = 10L
        private const val ROOT_ANSWER_TIMEOUT_SECONDS = 30L // the user has to answer the root manager
        private val PACKAGE_NAME = Regex("[A-Za-z0-9_]+(\\.[A-Za-z0-9_]+)+")
    }
}

/** The words between the occurrences of [separator] (the separator itself is not in any of them). */
private fun List<String>.splitBy(separator: String): List<List<String>> {
    val parts = ArrayList<List<String>>()
    var current = ArrayList<String>()
    for (word in this) {
        if (word == separator) {
            parts += current
            current = ArrayList()
        } else {
            current += word
        }
    }
    parts += current
    return parts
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

    private const val ROM_URI_PREFIX = "rom-uri:"

    /** The value as it is given: the path of a game with "rom-uri:" in front becomes its address (and is noted in [romUris]). */
    private fun value(text: String, romUris: MutableList<Uri>): String {
        if (!text.startsWith(ROM_URI_PREFIX)) {
            return text
        }
        val uri = RomProvider.uriFor(text.removePrefix(ROM_URI_PREFIX))
        romUris += uri
        return uri.toString()
    }

    @Suppress("CyclomaticComplexMethod", "LongMethod", "ReturnCount")
    fun parse(args: List<String>, romUris: MutableList<Uri> = ArrayList()): Intent? {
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
                option == "-d" -> data = Uri.parse(value(next() ?: return missing(option), romUris))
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
                    intent.putExtra(key, value(next() ?: return missing(option), romUris))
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
                    intent.putExtra(key, Uri.parse(value(next() ?: return missing(option), romUris)))
                }
                !option.startsWith("-") && data == null -> data = Uri.parse(value(option, romUris))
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
