package org.retrobox.retrostation

import android.content.Intent
import android.content.pm.ApplicationInfo
import android.os.Bundle
import android.os.StrictMode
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

        super.onCreate(savedInstanceState)
        Bridge.attachActivity(this)
        Storage.askFullAccessOnce(this)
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
