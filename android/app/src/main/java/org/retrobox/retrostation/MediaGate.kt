package org.retrobox.retrostation

import android.content.Context
import android.os.Environment
import android.os.Handler
import android.os.Looper
import android.os.Process
import android.os.SystemClock
import android.os.storage.StorageManager
import android.provider.MediaStore
import android.util.Log
import java.io.File

/**
 * Whether Android has finished with a card at the start. The card is read by the media scanner after each boot, and what
 * the frontend reads before that is a part of the games: the library waits for it.
 *
 * Android does not tell apps that a scan has ended, so it is known by its signs: the volume is mounted, the media store has
 * it, and its generation (a number that goes up with every change the scan makes) has been quiet for a moment.
 */
object MediaGate {
    private const val TAG = "RetroStation"

    /** The generation must not change for this long. */
    private const val QUIET_MS = 2000L

    /** After this long since the process began, the quiet is not asked for any more: the scan of the boot is over. */
    private const val BOOT_MS = 60000L
    private const val SAMPLE_MS = 500L

    private val handler = Handler(Looper.getMainLooper())
    private var started = false
    private var changedAt = SystemClock.elapsedRealtime()
    private var generations: Map<String, Long> = emptyMap()

    /** Begins to look at the generations (once). */
    fun start(context: Context) {
        if (started) {
            return
        }
        started = true
        val app = context.applicationContext
        handler.post(object : Runnable {
            override fun run() {
                sample(app)
                if (age() < BOOT_MS) {
                    handler.postDelayed(this, SAMPLE_MS)
                }
            }
        })
    }

    private fun age(): Long = SystemClock.elapsedRealtime() - Process.getStartElapsedRealtime()

    @Synchronized
    private fun sample(context: Context) {
        val now = HashMap<String, Long>()
        try {
            for (name in MediaStore.getExternalVolumeNames(context)) {
                now[name] = MediaStore.getGeneration(context, name)
            }
        } catch (e: Exception) {
            Log.w(TAG, "The media store cannot be looked at: $e")
            return
        }
        if (now != generations) {
            generations = now
            changedAt = SystemClock.elapsedRealtime()
        }
    }

    /** True when the storage that has [path] is ready (or when it cannot be known: it never waits for good). */
    fun ready(context: Context, path: String): Boolean {
        val file = File(path)
        try {
            val manager = context.getSystemService(StorageManager::class.java)
            val volume = manager?.getStorageVolume(file)
            if (volume == null) {
                // (a path that no volume has: ready if it is there to be read)
                return file.exists() && file.canRead()
            }

            if (volume.state != Environment.MEDIA_MOUNTED && volume.state != Environment.MEDIA_MOUNTED_READ_ONLY) {
                return false
            }

            // the media store has it
            val wanted = volume.mediaStoreVolumeName
            if (wanted != null && MediaStore.getExternalVolumeNames(context).none { it.equals(wanted, ignoreCase = true) }) {
                return false
            }
        } catch (e: Exception) {
            Log.w(TAG, "It cannot be known if the storage is ready: $e")
            return true
        }

        if (age() < BOOT_MS) {
            sample(context)
            return synchronized(this) { SystemClock.elapsedRealtime() - changedAt >= QUIET_MS }
        }
        return true
    }
}
