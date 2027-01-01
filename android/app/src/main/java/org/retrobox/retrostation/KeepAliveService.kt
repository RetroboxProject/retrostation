package org.retrobox.retrostation

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.Context
import android.content.Intent
import android.os.IBinder
import android.util.Log

/**
 * Keeps the frontend while something else is in front of it. It does nothing: that it is there is what tells Android not to
 * end the process, which is among the first to go when a game asks for memory (the way back would then be a whole start).
 *
 * Android wants a notification for it, so it is only there while the frontend is not seen. With the accessibility service on
 * (the one of the power menu, see PowerMenuService) it is not needed at all: the system keeps that one bound, and the process
 * with it, with no notification.
 */
class KeepAliveService : Service() {

    companion object {
        private const val TAG = "RetroStation"
        private const val CHANNEL = "keep-alive"
        private const val NOTIFICATION = 1
        private const val STOP = "stop"

        private var started = false

        /** When the frontend leaves the screen (Android does not let it start later). */
        fun start(context: Context) {
            if (PowerMenuService.isEnabled()) return
            try {
                context.startForegroundService(Intent(context, KeepAliveService::class.java))
                started = true
            } catch (e: IllegalStateException) {
                Log.w(TAG, "The process may be ended behind other apps: " + e.message)
            }
        }

        /** When it is seen again. A command and not stopService(), which ends the app if the service is not up yet. */
        fun stop(context: Context) {
            if (!started) return
            try {
                context.startService(Intent(context, KeepAliveService::class.java).setAction(STOP))
                started = false
            } catch (e: IllegalStateException) {
                Log.w(TAG, "The notification stays: " + e.message)
            }
        }
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == STOP) {
            stopSelf()
            return START_NOT_STICKY
        }
        val channel = NotificationChannel(CHANNEL, getString(R.string.keep_alive_channel), NotificationManager.IMPORTANCE_MIN)
        getSystemService(NotificationManager::class.java).createNotificationChannel(channel)
        startForeground(
            NOTIFICATION,
            Notification.Builder(this, CHANNEL)
                .setSmallIcon(R.drawable.ic_notification)
                .setContentTitle(getString(R.string.keep_alive_notification))
                .build(),
        )
        return START_NOT_STICKY // (without the frontend there is nothing to keep)
    }

    override fun onBind(intent: Intent?): IBinder? = null
}
