package org.retrobox.retrostation

import android.app.Activity
import android.content.Context
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.provider.Settings
import android.telephony.TelephonyManager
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
        Notices.clear(applicationContext)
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

    /** How much of the app that is being installed is downloaded, 0 to 100; -1 before the download. */
    @JvmStatic
    fun updateProgress(): Int = AndroidUpdater.progress

    @JvmStatic
    fun updateDetail(): String = AndroidUpdater.detail

    @JvmStatic
    fun setInstallQuestion(text: ByteArray) {
        AndroidUpdater.question = String(text)
    }

    @JvmStatic
    fun currentActivity(): Activity? = activity

    // ---- The notifications (the details are in Notices; texts as UTF-8 bytes too) ----

    @JvmStatic
    fun taskProgress(id: Int, title: ByteArray, text: ByteArray, percent: Int) {
        Notices.progress(context ?: return, id, String(title), String(text), percent)
    }

    @JvmStatic
    fun taskEnd(id: Int) {
        Notices.end(context ?: return, id)
    }

    @JvmStatic
    fun notice(message: ByteArray) {
        Notices.done(context ?: return, String(message))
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

    // ---- Picker of folders and pictures (the details are in SystemPicker) ----

    /** Opens the picker of the system: for a picture, or for a folder. */
    @JvmStatic
    fun pickStart(picture: Boolean): Boolean = SystemPicker.start(activity, picture)

    /** 0 idle, 1 waiting for the user, 2 something was chosen, 3 nothing was chosen (or it cannot be used). */
    @JvmStatic
    fun pickState(): Int = SystemPicker.state()

    /** The path (state 2) or the reason (state 3, empty when the user just cancelled). */
    @JvmStatic
    fun pickResult(): String = SystemPicker.result()

    /** The answer was taken. */
    @JvmStatic
    fun pickReset() = SystemPicker.reset()

    // ---- Widgets of Android (the details are in WidgetHost) ----

    /** The widgets that can be added, "component TAB label TAB min width TAB min height TAB setup" (see WidgetHost.providers). */
    @JvmStatic
    fun widgetProviders(): Array<String> {
        val current = context ?: return emptyArray()
        return WidgetHost.providers(current)
    }

    /** [size] x [size] RGBA bytes of the preview of a widget, or null. */
    @JvmStatic
    fun widgetPreview(component: String, size: Int): ByteArray? {
        val current = context ?: return null
        return WidgetHost.preview(current, component, size)
    }

    /** Starts to add a widget (the user may be asked): see widgetAddState. */
    @JvmStatic
    fun widgetAddStart(component: String): Boolean = WidgetHost.addStart(activity, component)

    /** 0 idle, 1 waiting for the user, 2 added, 3 not added. */
    @JvmStatic
    fun widgetAddState(): Int = WidgetHost.addState()

    /** The id of the widget added (state 2). */
    @JvmStatic
    fun widgetAddResult(): Int = WidgetHost.addResult()

    /** The answer was taken. */
    @JvmStatic
    fun widgetAddReset() = WidgetHost.addReset()

    /** Shows the widget with that size in pixels (its view is made if it was not): false if it is not there any more. */
    @JvmStatic
    fun widgetShow(id: Int, width: Int, height: Int): Boolean {
        val station = activity as? StationActivity ?: return false
        return WidgetHost.show(station, station.widgetContainer(), id, width, height)
    }

    /** Changes when the picture of the widget does. */
    @JvmStatic
    fun widgetVersion(id: Int): Int = WidgetHost.version(id)

    /** The picture of the widget: width x height x 4 RGBA bytes (or null before the first one). */
    @JvmStatic
    fun widgetPixels(id: Int): ByteArray? = WidgetHost.pixels(id)

    /** A touch: action 0 down, 1 up, 2 move, 3 cancel; the coordinates are in pixels inside the widget. */
    @JvmStatic
    fun widgetTouch(id: Int, action: Int, x: Float, y: Float) = WidgetHost.touch(id, action, x, y)

    /** The widget is not in a tile any more: it is deleted. */
    @JvmStatic
    fun widgetRelease(id: Int) = WidgetHost.release(id)

    /** The widget is not shown for now (it stays added). */
    @JvmStatic
    fun widgetHide(id: Int) = WidgetHost.hide(id)

    // ---- The text field of Android (the details are in TextField) ----
    // (the texts go as UTF-8 bytes: the strings of JNI have another encoding for some characters)

    @JvmStatic
    fun textFieldShow(text: ByteArray, multiline: Boolean, font: String, color: Int) =
        TextField.show(activity as? StationActivity, String(text), multiline, font, color)

    @JvmStatic
    fun textFieldPlace(x: Float, y: Float, width: Float, height: Float, letters: Float) =
        TextField.place(activity as? StationActivity, x, y, width, height, letters)

    @JvmStatic
    fun textFieldState(): Int = TextField.state()

    @JvmStatic
    fun textFieldText(): ByteArray = TextField.text().toByteArray()

    @JvmStatic
    fun textFieldHide() = TextField.hide(activity as? StationActivity)

    // ---- The system ----

    /**
     * The bar of notifications: shown over the screen with a transparent background, or hidden. Its height in pixels
     * (-1 if there is no activity).
     */
    @JvmStatic
    fun statusBar(visible: Boolean, darkIcons: Boolean): Int {
        val station = activity as? StationActivity ?: return -1
        return station.applyStatusBar(visible, darkIcons)
    }

    /**
     * How strong the signal of the network in use is (Wi-Fi or mobile data), 0 to 100 (all of it when Android does not say);
     * -1 without network and -2 with a cable.
     */
    @JvmStatic
    fun networkStrength(): Int {
        val current = context ?: return -1
        val connectivity = current.getSystemService(ConnectivityManager::class.java)
        val network = connectivity.getNetworkCapabilities(connectivity.activeNetwork) ?: return -1
        if (network.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET)) return -2
        if (network.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR)) {
            val bars = runCatching { current.getSystemService(TelephonyManager::class.java).signalStrength?.level }.getOrNull()
            return (bars ?: 4) * 25
        }

        val dbm = network.signalStrength
        // (-100 dBm is nothing and -40 all of it, as for NetworkManager)
        return if (dbm == NetworkCapabilities.SIGNAL_STRENGTH_UNSPECIFIED) 100 else ((dbm + 100) * 100 / 60).coerceIn(0, 100)
    }

    /** Whether the user has turned the animations off: "remove animations" (accessibility) or the scales of the developer options. */
    @JvmStatic
    fun animationsOff(): Boolean {
        val resolver = context?.contentResolver ?: return false
        return listOf(Settings.Global.TRANSITION_ANIMATION_SCALE, Settings.Global.ANIMATOR_DURATION_SCALE)
            .any { Settings.Global.getFloat(resolver, it, 1f) == 0f }
    }

    /** Whether Android has finished with the storage that has the path (see MediaGate). */
    @JvmStatic
    fun mediaReady(path: String): Boolean {
        val current = context ?: return true
        return MediaGate.ready(current, path)
    }

    // ---- Usage access (the details are in UsageAccess) ----

    /** The user gave this app the usage access of the system. */
    @JvmStatic
    fun usageHasAccess(): Boolean {
        val current = context ?: return false
        return UsageAccess.hasAccess(current)
    }

    /** What happened to the activities of a package since a time: (type, time, activity) threes, see UsageAccess.events. */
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
