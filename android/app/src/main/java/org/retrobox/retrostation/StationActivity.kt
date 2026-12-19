package org.retrobox.retrostation

import android.os.Bundle
import android.os.StrictMode
import org.libsdl.app.SDLActivity

/**
 * The only activity: it is the home screen and hosts the native EmulationStation fork.
 *
 * SDLActivity loads libSDL2.so and libmain.so and runs SDL_main() on its own thread.
 * Everything else (the app list, the launching) is asked for by the native code through Bridge.
 */
class StationActivity : SDLActivity() {

    /** Arguments of SDL_main(): the same flags as the desktop binary (see es-app/src/main.cpp). */
    override fun getArguments(): Array<String> =
        arrayOf("--home", Storage.root(this).absolutePath)

    override fun onCreate(savedInstanceState: Bundle?) {
        // Intents carry file:// data to emulators that are not FileProvider-aware. Android would
        // refuse them with FileUriExposedException unless this check is lifted.
        StrictMode.setVmPolicy(StrictMode.VmPolicy.Builder().build())

        super.onCreate(savedInstanceState)
        Storage.askFullAccessOnce(this)
    }
}
