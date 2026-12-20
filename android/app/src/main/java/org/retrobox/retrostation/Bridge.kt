package org.retrobox.retrostation

import android.app.Activity
import android.content.Context
import android.util.Log

/**
 * Entry points called from C++ (es-core/src/platform/android/AndroidBridge.cpp).
 *
 * The JNI lookups there use the exact names and signatures below: change both sides together.
 */
object Bridge {
    private const val TAG = "RetroStation"

    @Volatile
    private var context: Context? = null

    @Volatile
    private var launcher: IntentLauncher? = null

    @Volatile
    private var activity: Activity? = null

    /** Called by the Application, before any native code can run. */
    @JvmStatic
    fun attach(applicationContext: Context) {
        context = applicationContext
        launcher = IntentLauncher(applicationContext)
    }

    /** The activity (for what needs a screen of the system, like the folder picker). */
    @JvmStatic
    fun attachActivity(current: Activity) {
        activity = current
    }

    /**
     * Runs an "android-*" command from the systems' command templates.
     * Returns 0 when the activity was started, anything else when it was not.
     * It does not wait: the app is launched and forgotten.
     */
    @JvmStatic
    fun run(command: String): Int {
        val current = launcher
        if (current == null) {
            Log.e(TAG, "run() before attach(): $command")
            return 1
        }
        return current.run(command)
    }

    /** The launcher apps, one "component<TAB>stamp<TAB>label" line each, sorted by label. */
    @JvmStatic
    fun listApps(): Array<String> {
        val current = context ?: return emptyArray()
        return AppCatalog.list(current).map { it.component + "\t" + it.stamp + "\t" + it.label }.toTypedArray()
    }

    /** [size] x [size] RGBA bytes of the icon of an app, or null. */
    @JvmStatic
    fun appIcon(component: String, size: Int): ByteArray? {
        val current = context ?: return null
        return AppCatalog.iconPixels(current, component, size)
    }

    // ---- Folder picker (the details are in FolderPicker) ----

    /** Opens the picker of folders of the system. */
    @JvmStatic
    fun pickFolderStart(): Boolean = FolderPicker.start(activity)

    /** 0 idle, 1 waiting for the user, 2 a folder was chosen, 3 nothing was chosen (or it cannot be used). */
    @JvmStatic
    fun pickFolderState(): Int = FolderPicker.state()

    /** The path (state 2) or the reason (state 3, empty when the user just cancelled). */
    @JvmStatic
    fun pickFolderResult(): String = FolderPicker.result()

    /** The answer was taken. */
    @JvmStatic
    fun pickFolderReset() = FolderPicker.reset()

    // ---- Home app (the details are in HomeApp) ----

    /** This app is the home app of the system. */
    /**
     * The bar of notifications: shown over the screen with a transparent background, or hidden. Its height in pixels
     * (-1 if there is no activity).
     */
    @JvmStatic
    fun statusBar(visible: Boolean, darkIcons: Boolean): Int {
        val station = activity as? StationActivity ?: return -1
        return station.applyStatusBar(visible, darkIcons)
    }

    @JvmStatic
    fun homeIsDefault(): Boolean {
        val current = context ?: return false
        return HomeApp.isDefault(current)
    }

    /** Asks the user to make this app the home app. */
    @JvmStatic
    fun homeRequest(): Boolean = HomeApp.request(activity)

    // ---- Usage access (the details are in UsageAccess) ----

    /** The user gave this app the usage access of the system. */
    @JvmStatic
    fun usageHasAccess(): Boolean {
        val current = context ?: return false
        return UsageAccess.hasAccess(current)
    }

    /** Opens the settings where it is given. */
    @JvmStatic
    fun usageRequest(): Boolean = UsageAccess.request(activity)

    /** What happened to the activities of a package since a time: (type, time) pairs, see UsageAccess.events. */
    @JvmStatic
    fun usageEvents(packageName: String, sinceMillis: Long): LongArray {
        val current = context ?: return LongArray(0)
        return UsageAccess.events(current, packageName, sinceMillis)
    }

    /** The package of the app that the last command that worked started, or "". */
    @JvmStatic
    fun lastLaunchedPackage(): String = launcher?.lastPackage ?: ""

    /** The wallpaper of the system as a file in [directory] (see SystemWallpaper), or "". */
    @JvmStatic
    fun systemWallpaper(directory: String): String {
        val current = context ?: return ""
        return SystemWallpaper.export(current, directory)
    }

    /** Changes whenever the installed apps change: compare it, do not interpret it. */
    @JvmStatic
    fun appsVersion(): Int = AppCatalog.version()

    // ---- Network (the details are in HttpClient) ----

    @JvmStatic
    fun httpStart(
        url: String,
        postData: ByteArray?,
        headers: Array<String>,
        userAgent: String,
        connectTimeoutMs: Int,
        verifySsl: Boolean,
        outputPath: String,
    ): Int = HttpClient.start(url, postData, headers, userAgent, connectTimeoutMs, verifySsl, outputPath)

    @JvmStatic
    fun httpPoll(id: Int): LongArray = HttpClient.poll(id)

    @JvmStatic
    fun httpError(id: Int): String = HttpClient.error(id)

    @JvmStatic
    fun httpHeaders(id: Int): Array<String> = HttpClient.headers(id)

    @JvmStatic
    fun httpBody(id: Int): ByteArray? = HttpClient.body(id)

    @JvmStatic
    fun httpRelease(id: Int) = HttpClient.release(id)

    @JvmStatic
    fun httpResetCookies() = HttpClient.resetCookies()
}
