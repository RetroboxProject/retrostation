package org.retrobox.retrostation

import android.content.Intent
import android.content.pm.ApplicationInfo
import android.os.Bundle
import android.os.Process
import android.os.StrictMode
import android.graphics.Color
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.view.KeyEvent
import android.view.View
import android.view.ViewGroup
import android.view.WindowManager
import org.libsdl.app.SDLActivity
import java.io.File

/**
 * The only activity: it is the home screen and hosts the native EmulationStation fork.
 *
 * SDLActivity loads libSDL2.so and libmain.so and runs SDL_main() on its own thread.
 * Everything else (the app list, the launching) is asked for by the native code through Bridge.
 */
class StationActivity : SDLActivity() {

    companion object {
        private const val TAG = "RetroStation"

        /** The instance that is alive (to tell a second one from a recreation, see onCreate). */
        private var alive: StationActivity? = null

        /** Whether the frontend is what is seen (a dialog of the system over it does not change it). */
        @Volatile
        var visible = false
            private set
    }

    /** The layout of the activity, where the (hidden) views of the widgets and the text field live. */
    fun widgetContainer(): ViewGroup? = mLayout

    /** The keys go to the frontend (after a view that had them). */
    fun focusFrontend() {
        mSurface?.requestFocus()
    }

    /** Short name of this instance for the log. */
    private val id: String
        get() = Integer.toHexString(System.identityHashCode(this))

    /** Where the ":/name" resources of EmulationStation were unpacked (see ResourceInstaller). */
    private lateinit var resourcesDir: File

    /** Arguments of SDL_main(): the same flags as the desktop binary (see es-app/src/main.cpp). */
    override fun getArguments(): Array<String> {
        val args = mutableListOf(
            "--home", Storage.home(this).absolutePath,
            "--root", Storage.root(this).absolutePath,
            "--data", Storage.data(this).absolutePath,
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
        // any other way (am start, or before it was the home app; for the icon see LaunchActivity): a second StationActivity then comes while the first lives, and SDL can
        // host a single frontend per process ("Android only supports one window", then a crash). The way out is a
        // clean start: the system starts the home activity again in a new process (the games are other apps and stay).
        if (previous != null && !previous.isDestroyed) {
            Log.w(TAG, "A second StationActivity while #${previous.id} lives: restarting the process. " +
                "Start the app as the system does (scripts/restart-as-home.sh) to avoid it")
            Process.killProcess(Process.myPid())
            return
        }
        alive = this

        super.onCreate(savedInstanceState)

        // The bars are hidden here, and not by SDL (see createWindow in Renderer.cpp). SDL shows them when it starts, with a
        // message that is before this one
        Handler(Looper.getMainLooper()).post { applyStatusBarNow() }

        // The surface has the size of the screen whatever the one of the window is. The window is smaller while the bars are
        // shown, and Android throws away the frames that do not have the size that it expects then ("rejecting buffer", in the
        // log of BLASTBufferQueue): the screen could stay black.
        val screen = windowManager.maximumWindowMetrics.bounds
        mSurface?.holder?.setFixedSize(maxOf(screen.width(), screen.height()), minOf(screen.width(), screen.height()))
        Bridge.attachActivity(this)
        WidgetHost.attach(this)
        MediaGate.start(this)
    }

    override fun onStart() {
        Log.i(TAG, "onStart #$id")
        super.onStart()
        visible = true
        KeepAliveService.stop(this)
    }

    override fun onResume() {
        Log.i(TAG, "onResume #$id")
        super.onResume()
        AndroidUpdater.askWaiting(this)
    }

    /** What the frontend asked for the bar of notifications (see applyStatusBar). */
    private var barVisible = false
    private var barDarkIcons = false

    /**
     * Shows the bar of notifications over the screen with a transparent background, or hides it (the immersive
     * mode that SDL sets for a fullscreen window). Called from the native thread; the change itself is made in the
     * UI thread. Returns the height of the bar in pixels.
     */
    fun applyStatusBar(visible: Boolean, darkIcons: Boolean): Int {
        barVisible = visible
        barDarkIcons = darkIcons
        runOnUiThread { applyStatusBarNow() }

        val resource = resources.getIdentifier("status_bar_height", "dimen", "android")
        return if (resource > 0) resources.getDimensionPixelSize(resource) else (24 * resources.displayMetrics.density).toInt()
    }

    private fun applyStatusBarNow() {
        val w = window ?: return

        if (barVisible) {
            // SDL hides the bars again some seconds after they show up while it thinks it is in fullscreen mode: it is told not
            mFullscreenModeActive = false
            w.clearFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN)
            w.addFlags(WindowManager.LayoutParams.FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS)
            w.statusBarColor = Color.TRANSPARENT
            var flags = View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
                View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or
                View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
            if (barDarkIcons && Build.VERSION.SDK_INT >= Build.VERSION_CODES.M) {
                flags = flags or View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR
            }
            w.decorView.systemUiVisibility = flags
        } else {
            // what SDL would do for a fullscreen window
            mFullscreenModeActive = true
            w.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN)
            w.clearFlags(WindowManager.LayoutParams.FLAG_FORCE_NOT_FULLSCREEN)
            w.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_FULLSCREEN or
                View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or
                View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or
                View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE or View.INVISIBLE
        }
    }

    /** The system can hide the bar: it comes back. */
    @Suppress("DEPRECATION")
    override fun onSystemUiVisibilityChange(visibility: Int) {
        if (barVisible && (visibility and View.SYSTEM_UI_FLAG_FULLSCREEN) != 0) {
            applyStatusBarNow()
        } else {
            super.onSystemUiVisibilityChange(visibility)
        }
    }

    override fun onPause() {
        Log.i(TAG, "onPause #$id")
        super.onPause()
    }

    override fun onStop() {
        Log.i(TAG, "onStop #$id")
        super.onStop()
        visible = false
        if (!isFinishing) KeepAliveService.start(this)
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
        WidgetHost.stop()
        if (!changing) {
            Notices.clear(this)
            Process.killProcess(Process.myPid())
        }
    }

    @Deprecated("The picker of folders answers here (the target SDK keeps this path)")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        if (!SystemPicker.onActivityResult(this, requestCode, resultCode, data) && !SystemWallpaper.onActivityResult(this, requestCode, resultCode, data) &&
            !WidgetHost.onActivityResult(this, requestCode, resultCode)) {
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
     * The native side answers it as the key AC_HOME: it goes to the Home section and closes what is over it,
     * or from Home to what is open or the library.
     */
    override fun onNewIntent(intent: Intent) {
        Log.i(TAG, "onNewIntent #$id: $intent")
        super.onNewIntent(intent)
        if (intent.hasCategory(Intent.CATEGORY_HOME) && !intent.hasExtra(Notices.AS_IT_WAS)) {
            pressKey(KeyEvent.KEYCODE_HOME)
        }
    }

    /** Sends a key to the native side as if it had been pressed and let go. */
    private fun pressKey(keyCode: Int) {
        SDLActivity.onNativeKeyDown(keyCode)
        SDLActivity.onNativeKeyUp(keyCode)
    }
}
