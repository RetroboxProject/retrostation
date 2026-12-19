package org.retrobox.retrostation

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

    /** Called by the Application, before any native code can run. */
    @JvmStatic
    fun attach(applicationContext: Context) {
        context = applicationContext
        launcher = IntentLauncher(applicationContext)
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

    /** Changes whenever the installed apps change: compare it, do not interpret it. */
    @JvmStatic
    fun appsVersion(): Int = AppCatalog.version()
}
