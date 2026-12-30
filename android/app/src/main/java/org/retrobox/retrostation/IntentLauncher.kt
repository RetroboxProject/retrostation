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
 *   android-launch <component>   starts an app by its component, "package/Activity" (see AppCatalog), or by its package alone
 *   android-am start <options>   starts an activity, with the options of the `am start` shell tool
 *   android-resume <package>     brings the app that is behind to the front (the emulator of the open game)
 *   android-fresh <command>      one of the two above, as root and with the app closed first if it was open: most emulators do not take
 *                                another game while they have one (RetroArch closes itself, or hangs)
 *   android-kill <package>       asks the system to end the app that is behind (it may ignore it)
 *   android-stop <package>       ends the app as root, and waits until it is gone: FAILED if it is not
 *   android-alive <package>      asks (as root) whether the app is open: OK yes, NOT_FOUND no, FAILED if it cannot be known
 *   android-rebooter             opens the Switchroot Android Rebooter (org.switchroot.rebooter), if it is installed
 *   android-power-dialog         shows the power menu of Android (through the accessibility service, see PowerMenuService)
 *   android-permission <name>    OK when the user has given it (see Permissions); with "ask" after the name, opens where it is given
 *   android-allow-restricted     allows (as root) the settings that Android restricts for the apps that are not from a store
 *   android-keyboard             OK when there is a keyboard with letters, NOT_FOUND if not
 *   android-gallery              opens the default gallery of the system, as any app that is started (nothing is tracked)
 *   android-wallpaper            asks for a picture (with the app that the user chooses) for the wallpaper of the system
 *   android-app-info <component> opens the settings of the system about the app ("App info")
 *   android-update <0|1>         downloads and installs the new version of this app, with the prereleases or not (see AndroidUpdater)
 *   android-install <package> <url> the same with another app. Both wait for the user to answer Android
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
        if (words[0] == COMMAND_UPDATE) {
            return AndroidUpdater.update(context, args.firstOrNull() == "1")
        }
        if (words[0] == COMMAND_INSTALL) {
            return AndroidUpdater.install(context, packageOf(args) ?: return FAILED, args.getOrNull(1) ?: return FAILED)
        }
        if (words[0] == COMMAND_INSTALL_CANCEL) {
            AndroidUpdater.cancel()
            return OK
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
        if (words[0] == COMMAND_STOP) {
            return stop(args.firstOrNull())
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

        val fresh = words[0] == COMMAND_FRESH
        val command = if (fresh) args else words
        val romUris = ArrayList<Uri>()
        val intent: Intent? = when (command.firstOrNull()) {
            COMMAND_LAUNCH -> intentForComponent(command.drop(1))
            COMMAND_AM -> {
                if (!hasMinVersion(command)) return NOT_FOUND
                RunningApps.forgetGame()
                AmArguments.parse(command.drop(1), romUris)
            }
            else -> {
                Log.e(TAG, "Unknown command: $command")
                null
            }
        }
        if (intent == null) {
            return FAILED
        }
        if (fresh) {
            stop(intent.component?.packageName ?: intent.`package`)
        }
        return start(intent, romUris)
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

    /** What "--min-version" asks for, if it is there: the version (the code of it) of the app that the command starts. */
    private fun hasMinVersion(command: List<String>): Boolean {
        val valueOf = { option: String -> command.getOrNull(command.indexOf(option).takeIf { it >= 0 }?.plus(1) ?: -1) }
        val version = valueOf(AmArguments.MIN_VERSION)?.toLongOrNull() ?: return true
        return try {
            context.packageManager.getPackageInfo(valueOf("-n").orEmpty().substringBefore('/'), 0).longVersionCode >= version
        } catch (e: PackageManager.NameNotFoundException) {
            false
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
     * Brings an app that is open to the front as it was left. Its task is moved: opening the app by its icon puts its
     * first screen over the game in the emulators whose game is another activity. NOT_FOUND when the app is not open any more:
     * there is no game to go back to.
     */
    private fun resume(packageName: String?): Int {
        if (packageName.isNullOrEmpty()) {
            return FAILED
        }

        return try {
            val task = openTaskOf(packageName) ?: return FAILED
            if (task == CLOSED) {
                return NOT_FOUND
            }
            (context.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager).moveTaskToFront(task, 0)
            Log.i(TAG, "Brought $packageName back to the front (task $task)")
            OK
        } catch (e: SecurityException) {
            Log.e(TAG, "Not allowed to bring $packageName back", e)
            DENIED
        }
    }

    /**
     * The task in which an app is open, the one used last; CLOSED when it is not, null when it cannot be known.
     *
     * It is open when it has a process and a task. A process alone is one that Android keeps for a while after the app was
     * closed, and a task alone is one whose app was ended. The process may have a name of its own ("package:something").
     */
    private fun openTaskOf(packageName: String): Int? =
        if (Permissions.given(context, "running")) RunningApps.taskOf(packageName) else openTaskAsRoot(packageName)

    /** "am stack list" has a line for each task, as "taskId=12: package/.Activity bounds=..." */
    private fun openTaskAsRoot(packageName: String): Int? {
        val output = asRoot(packageName) { "if ${hasProcess(it)}; then am stack list; else echo $NO_PROCESS; fi" }?.second ?: return null
        if (output.contains(NO_PROCESS)) {
            return CLOSED
        }
        if (!output.contains("taskId=")) {
            return null
        }
        return Regex("taskId=(\\d+): ${Regex.escape(packageName)}/").find(output)?.groupValues?.get(1)?.toIntOrNull() ?: CLOSED
    }

    /** The shell condition that an app has a process. */
    private fun hasProcess(packageName: String): String = "ps -A -o NAME | grep -qE '^${packageName.replace(".", "\\.")}(:|$)'"

    /** Asks the system to end the processes of an app that is behind: it does it when it likes, and only those of an app that is not in front. */
    private fun kill(packageName: String?): Int {
        if (packageName.isNullOrEmpty()) {
            return FAILED
        }

        return try {
            val manager = context.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager
            manager.killBackgroundProcesses(packageName)
            Log.i(TAG, "Asked the system to end $packageName (it may not do it)")
            OK
        } catch (e: SecurityException) {
            Log.e(TAG, "Not allowed to end $packageName", e)
            DENIED
        }
    }

    /**
     * Ends an app as root ("am force-stop") and waits until it has no process: what is started while the old one is on its
     * way out goes to it, and is lost with it. OK at once when it was not running, FAILED if it is still there at the end.
     */
    private fun stop(packageName: String?): Int {
        val result = asRoot(packageName ?: return FAILED) {
            "if ${hasProcess(it)}; then am force-stop $it; i=0; " +
                "while ${hasProcess(it)} && [ \$i -lt $STOP_CHECKS ]; do sleep 0.05; i=\$((i+1)); done; fi; ! { ${hasProcess(it)}; }"
        }
        Log.i(TAG, "Stop $packageName as root: ${if (result?.first == 0) "gone" else "failed $result"}")
        return if (result?.first == 0) OK else FAILED
    }

    /** OK when this app can run commands as root: it asks the root manager, which may show its question to the user. */
    private fun rootTest(): Int {
        val result = RootShell.run("id", ROOT_ANSWER_TIMEOUT_SECONDS)
        val granted = result != null && result.first == 0 && result.second.contains("uid=0")
        Log.i(TAG, "Root: ${if (granted) "given" else "refused or not there"}")
        return if (granted) OK else FAILED
    }

    /** Whether the app is open (see [openTaskOf]): OK, NOT_FOUND when it is not, FAILED when it cannot be known. */
    private fun alive(packageName: String?): Int = when (openTaskOf(packageName ?: return FAILED)) {
        null -> FAILED
        CLOSED -> NOT_FOUND
        else -> OK
    }

    /**
     * Runs a command about an app as root, in the shell that is kept open (see RootShell), and returns the exit code and the
     * output, or null when there is no root, it was not granted or it did not answer in time. The package name goes into a
     * shell command: only what a package name can have is accepted.
     */
    private fun asRoot(packageName: String, command: (String) -> String): Pair<Int, String>? =
        if (PACKAGE_NAME.matches(packageName)) RootShell.run(command(packageName), ROOT_TIMEOUT_SECONDS) else null

    private fun intentForComponent(args: List<String>): Intent? {
        val flat = args.firstOrNull()
        if (flat == null) {
            Log.e(TAG, "$COMMAND_LAUNCH needs a component (package/Activity)")
            return null
        }

        if ('/' !in flat) {
            return context.packageManager.getLaunchIntentForPackage(flat)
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
            // data of the intent, or an extra).
            intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
            val clip = ClipData.newRawUri("rom", romUris.first())
            romUris.drop(1).forEach { clip.addItem(ClipData.Item(it)) }
            intent.clipData = clip
        }

        return try {
            context.startActivity(intent)
            lastPackage = intent.component?.packageName ?: intent.`package` ?: ""
            // The permission of the intent ends with the window that got it, and some emulators (M64Plus FZ) close
            // that one before they read the game: the app has it too, until the device restarts
            if (lastPackage.isNotEmpty()) {
                val access = Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PREFIX_URI_PERMISSION
                romUris.forEach { context.grantUriPermission(lastPackage, RomDocuments.accessOf(it), access) }
            }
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
        const val COMMAND_FRESH = "android-fresh"
        const val COMMAND_KILL = "android-kill"
        const val COMMAND_STOP = "android-stop"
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
        const val COMMAND_UPDATE = "android-update"
        const val COMMAND_INSTALL = "android-install"
        const val COMMAND_INSTALL_CANCEL = "android-install-cancel"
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
        const val CANCELLED = 5
        const val CONFLICT = 6

        private const val TAG = "RetroStation"
        private const val CLOSED = RunningApps.CLOSED
        private const val NO_PROCESS = "NO_PROCESS"
        private const val STOP_CHECKS = 40 // (some 3 seconds)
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

    /** (not of the shell tool: see IntentLauncher.hasMinVersion) */
    const val MIN_VERSION = "--min-version"

    private const val ROM_URI_PREFIX = "rom-uri:"
    private const val ROM_DOCUMENT_PREFIX = "rom-document:"

    /** The value as it is given: the path of a game with one of the prefixes in front becomes its address (and is noted in [romUris]). */
    private fun value(text: String, romUris: MutableList<Uri>): String {
        val uri = when {
            text.startsWith(ROM_URI_PREFIX) -> RomProvider.uriFor(text.removePrefix(ROM_URI_PREFIX))
            text.startsWith(ROM_DOCUMENT_PREFIX) -> RomDocuments.uriFor(text.removePrefix(ROM_DOCUMENT_PREFIX))
            else -> return text
        }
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
                option == MIN_VERSION -> next()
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
