package org.retrobox.retrostation

import android.app.Application
import android.content.BroadcastReceiver
import android.content.ComponentCallbacks2
import android.content.Context
import android.content.Intent
import android.content.IntentFilter

/**
 * Lives as long as the process, which a home screen's activity does not: the activity can be
 * destroyed and created again while the app list keeps being tracked here.
 */
class StationApp : Application() {

    override fun onCreate() {
        super.onCreate()
        Bridge.attach(this)
        // A process that starts has no open game: a notification of a process that ended is not true anymore
        NowPlaying.hide(this)

        val filter = IntentFilter().apply {
            addAction(Intent.ACTION_PACKAGE_ADDED)
            addAction(Intent.ACTION_PACKAGE_REMOVED)
            addAction(Intent.ACTION_PACKAGE_CHANGED)
            addDataScheme("package")
        }
        registerReceiver(object : BroadcastReceiver() {
            override fun onReceive(context: Context, intent: Intent) {
                AppCatalog.markChanged()
            }
        }, filter)
    }

    override fun onTrimMemory(level: Int) {
        super.onTrimMemory(level)
        if (level >= ComponentCallbacks2.TRIM_MEMORY_UI_HIDDEN) {
            AppCatalog.trim()
        }
    }
}
