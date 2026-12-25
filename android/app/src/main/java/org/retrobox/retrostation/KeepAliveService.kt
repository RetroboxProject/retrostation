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
 * Keeps the frontend while an app is in front of it. It does nothing: that it is there is what tells Android not to end the
 * process, which is among the first to go when a game asks for memory (the way back would then be a whole start).
 *
 * Android wants a notification for it. It is the most silent one, and from Android 13 on it is not even seen, as the app does not
 * ask for the permission of the notifications.
 */
class KeepAliveService : Service() {

    companion object {
        private const val TAG = "RetroStation"
        private const val CHANNEL = "keep-alive"
        private const val NOTIFICATION = 1

        /** Only while the app is in front: Android does not let it start later. */
        fun start(context: Context) {
            try {
                context.startForegroundService(Intent(context, KeepAliveService::class.java))
            } catch (e: IllegalStateException) {
                Log.w(TAG, "The process may be ended behind other apps: " + e.message)
            }
        }
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val channel = NotificationChannel(CHANNEL, getString(R.string.keep_alive_channel), NotificationManager.IMPORTANCE_MIN)
        getSystemService(NotificationManager::class.java).createNotificationChannel(channel)
        startForeground(
            NOTIFICATION,
            Notification.Builder(this, CHANNEL)
                .setSmallIcon(R.mipmap.ic_launcher)
                .setContentTitle(getString(R.string.keep_alive_notification))
                .build(),
        )
        return START_NOT_STICKY // (without the frontend there is nothing to keep)
    }

    override fun onBind(intent: Intent?): IBinder? = null
}
