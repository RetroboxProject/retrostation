package org.retrobox.retrostation

import android.content.pm.ApplicationInfo
import android.os.Bundle
import android.os.StrictMode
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
        Storage.askFullAccessOnce(this)
    }
}
