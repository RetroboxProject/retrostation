package org.retrobox.retrostation

import android.content.Intent
import android.content.pm.ApplicationInfo
import android.os.Bundle
import android.os.Process
import android.os.StrictMode
import android.util.Log
import android.view.KeyEvent
import org.libsdl.app.SDLActivity
import java.io.File

/**
 * The only activity: it is the home screen and hosts the native EmulationStation fork.
 *
 * SDLActivity loads libSDL2.so and libmain.so and runs SDL_main() on its own thread.
 * Everything else (the app list, the launching) is asked for by the native code through Bridge.
 */
class StationActivity : SDLActivity() {

    private companion object {
        const val TAG = "RetroStation"

        /** The instance that is alive (to tell a second one from a recreation, see onCreate). */
        var alive: StationActivity? = null
    }

    /** Short name of this instance for the log. */
    private val id: String
        get() = Integer.toHexString(System.identityHashCode(this))

    /** Where the ":/name" resources of EmulationStation were unpacked (see ResourceInstaller). */
    private lateinit var resourcesDir: File

    /** Arguments of SDL_main(): the same flags as the desktop binary (see es-app/src/main.cpp). */
    override fun getArguments(): Array<String> {
        val args = mutableListOf(
            "--home", Storage.root(this).absolutePath,
            "--resources", resourcesDir.absolutePath,
        )
        // A debug build logs in detail; the native side sends it to logcat under the tag "ES"
        if ((applicationInfo.flags and ApplicationInfo.FLAG_DEBUGGABLE) != 0) {
            args.add("--debug")
        }
        return args.toTypedArray()
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        // Intents carry file:// data to emulators that are not FileProvider-aware. Android would
        // refuse them with FileUriExposedException unless this check is lifted.
        StrictMode.setVmPolicy(StrictMode.VmPolicy.Builder().build())

        // Before super: SDL starts the native code once the surface exists, and that needs them
        resourcesDir = ResourceInstaller.install(this)

        // Traces for the return from a game: a second onCreate while the first instance lives is what makes
        // SDL start the frontend twice ("Android only supports one window")
        val previous = alive
        Log.i(TAG, "onCreate #$id: intent=$intent, referrer=$referrer, previous=" +
            (if (previous == null) "none" else "#${previous.id} (finishing=${previous.isFinishing}, destroyed=${previous.isDestroyed})"))

        // Android starts the home activity of a task of its own kind, and does not reuse for it one that was started
        // any other way (am start, an icon): a second StationActivity then comes while the first lives, and SDL can
        // host a single frontend per process ("Android only supports one window", then a crash). The way out is a
        // clean start: the system starts the home activity again in a new process (the games are other apps and stay).
        if (previous != null && !previous.isDestroyed) {
            Log.w(TAG, "A second StationActivity while #${previous.id} lives: restarting the process. " +
                "Start the app as the system does (scripts/restart-as-home.sh) to avoid it")
            NowPlaying.hide(this)
            Process.killProcess(Process.myPid())
            return
        }
        alive = this
        NowPlaying.taskId = taskId

        super.onCreate(savedInstanceState)
        Bridge.attachActivity(this)
        Storage.askFullAccessOnce(this)
        NowPlaying.askPermissionOnce(this)
    }

    override fun onStart() {
        Log.i(TAG, "onStart #$id")
        super.onStart()
    }

    override fun onResume() {
        Log.i(TAG, "onResume #$id")
        super.onResume()
    }

    override fun onPause() {
        Log.i(TAG, "onPause #$id")
        super.onPause()
    }

    override fun onStop() {
        Log.i(TAG, "onStop #$id")
        super.onStop()
    }

    override fun onRestart() {
        Log.i(TAG, "onRestart #$id")
        super.onRestart()
    }

    override fun onTrimMemory(level: Int) {
        Log.i(TAG, "onTrimMemory($level)")
        super.onTrimMemory(level)
    }

    /**
     * The activity was destroyed while the process lives (the system does it to an activity behind another app, or
     * the activity finished): the native code ended with it, and starting it again inside the same process is
     * what goes wrong (SDL keeps its window, the globals of the frontend are not new). The process is ended so the
     * next start is a clean one. A change of configuration is the exception: it recreates the activity in the
     * same process, and is asked for in the manifest not to happen.
     */
    override fun onDestroy() {
        val changing = isChangingConfigurations
        Log.i(TAG, "onDestroy #$id: finishing=$isFinishing, changing configuration=$changing, was the live one=${alive === this}")
        super.onDestroy()
        if (alive === this) {
            alive = null
        }
        if (!changing) {
            // The game that was open is not known anymore by the next process
            NowPlaying.hide(this)
            NowPlaying.taskId = -1
            Process.killProcess(Process.myPid())
        }
    }

    @Deprecated("The picker of folders answers here (the target SDK keeps this path)")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        if (!FolderPicker.onActivityResult(requestCode, resultCode, data)) {
            super.onActivityResult(requestCode, resultCode, data)
        }
    }

    /**
     * The back button is the B button of the frontend: it goes to SDL as the key it is (AC_BACK) and
     * the native side maps it (see InputManager). Calling super would finish the only activity,
     * and a home screen is not closed.
     */
    @Deprecated("Replaced by OnBackInvokedCallback from API 33; the target SDK is lower, so this is still the path")
    override fun onBackPressed() {
        pressKey(KeyEvent.KEYCODE_BACK)
    }

    /**
     * The home button (when this app is the home app) starts this activity again with the HOME
     * category. It is the one place to know that it was pressed, as it never reaches the views as a key.
     * The native side answers it as the key AC_HOME: it goes to the Home section and closes what is over it.
     */
    override fun onNewIntent(intent: Intent) {
        Log.i(TAG, "onNewIntent #$id: $intent")
        super.onNewIntent(intent)
        if (intent.hasCategory(Intent.CATEGORY_HOME)) {
            pressKey(KeyEvent.KEYCODE_HOME)
        }
    }

    /** Sends a key to the native side as if it had been pressed and let go. */
    private fun pressKey(keyCode: Int) {
        SDLActivity.onNativeKeyDown(keyCode)
        SDLActivity.onNativeKeyUp(keyCode)
    }
}
