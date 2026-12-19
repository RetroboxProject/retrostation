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
    private var launcher: IntentLauncher? = null

    /** Called by the activity before the native code starts. */
    @JvmStatic
    fun attach(context: Context) {
        launcher = IntentLauncher(context.applicationContext)
    }

    /**
     * Runs an "android-*" command from the systems' command templates.
     * Returns 0 when the activity was started, anything else when it was not.
     * It does not wait: Android has no child process to wait for.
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
}
