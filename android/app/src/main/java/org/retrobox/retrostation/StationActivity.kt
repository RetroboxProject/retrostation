package org.retrobox.retrostation

import android.os.Bundle
import android.os.StrictMode
import android.util.Log
import org.libsdl.app.SDLActivity

/**
 * The only activity: it is the home screen and hosts the native EmulationStation fork.
 *
 * SDLActivity loads libSDL2.so and libmain.so and runs SDL_main() on its own thread, so
 * everything the C++ side needs must be ready before super.onCreate().
 */
class StationActivity : SDLActivity() {

    /** Arguments of SDL_main(): the same flags as the desktop binary (see es-app/src/main.cpp). */
    override fun getArguments(): Array<String> =
        arrayOf("--home", Storage.root(this).absolutePath)

    override fun onCreate(savedInstanceState: Bundle?) {
        // Intents carry file:// data to emulators that are not FileProvider-aware. Android would
        // refuse them with FileUriExposedException unless this check is lifted.
        StrictMode.setVmPolicy(StrictMode.VmPolicy.Builder().build())

        Bridge.attach(applicationContext)

        val root = Storage.root(this)
        val count = AppCatalog.sync(this, Storage.appsDir(root))
        Log.i(TAG, "Synced $count launcher apps into ${Storage.appsDir(root)}")

        super.onCreate(savedInstanceState)
        Storage.askFullAccessOnce(this)
    }

    private companion object {
        const val TAG = "RetroStation"
    }
}
