package org.retrobox.retrostation

import android.app.ActivityManager
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.os.Environment
import android.util.Log

/**
 * The notification of the game that is open (an emulator is behind this app). It stays while the game does:
 * tapping it brings the frontend back, on the Now playing screen, and its button closes the game.
 *
 * It does not know whether the emulator is alive (Android does not tell an app about the processes of others):
 * the native code, which tracks the session, shows and hides it with the commands "android-notify" and
 * "android-unnotify" (see IntentLauncher), and takes what the user did with it through [takeRequest].
 */
object NowPlaying {
    private const val TAG = "RetroStation"
    private const val CHANNEL = "now_playing"
    private const val NOTIFICATION_ID = 1
    private const val ACTION_OPEN = "org.retrobox.retrostation.NOW_PLAYING_OPEN"
    private const val ACTION_CLOSE = "org.retrobox.retrostation.NOW_PLAYING_CLOSE"
    private const val EXTRA_PACKAGE = "package"
    private const val PERMISSION = "android.permission.POST_NOTIFICATIONS"
    private const val PREFS = "retrostation"
    private const val KEY_ASKED = "asked_notifications"
    private const val REQUEST_CODE = 4711

    const val REQUEST_NONE = 0
    const val REQUEST_OPEN = 1
    const val REQUEST_CLOSE = 2

    @Volatile
    private var request = REQUEST_NONE

    /** The task of the frontend, to bring it to the front without starting another activity. */
    @Volatile
    var taskId = -1

    /** What the user asked for with the notification since the last time (one of the REQUEST_ values). */
    fun takeRequest(): Int {
        val taken = request
        request = REQUEST_NONE
        return taken
    }

    /**
     * From Android 13 an app that targets it posts nothing until the user allows it (a runtime permission). Asked once
     * per installation, after the storage question (two dialogs at the same time get in each other's way): the next
     * start asks if the storage was not settled yet.
     */
    fun askPermissionOnce(activity: Activity) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU || !Environment.isExternalStorageManager()) {
            return
        }
        if (activity.checkSelfPermission(PERMISSION) == PackageManager.PERMISSION_GRANTED) {
            return
        }
        val prefs = activity.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        if (prefs.getBoolean(KEY_ASKED, false)) {
            return
        }
        prefs.edit().putBoolean(KEY_ASKED, true).apply()
        Log.i(TAG, "Asking for the permission to show notifications")
        activity.requestPermissions(arrayOf(PERMISSION), REQUEST_CODE)
    }

    fun show(context: Context, packageName: String, title: String) {
        val manager = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        if (!manager.areNotificationsEnabled()) {
            Log.w(TAG, "Notifications are not allowed for this app: no notification for the open game")
            return
        }
        // Quiet: it is a status, not an alert
        manager.createNotificationChannel(
            NotificationChannel(CHANNEL, "Game in progress", NotificationManager.IMPORTANCE_LOW)
        )

        val notification = Notification.Builder(context, CHANNEL)
            .setSmallIcon(android.R.drawable.ic_media_play)
            .setContentTitle(title)
            .setContentText("Tap to go to Now playing")
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setShowWhen(false)
            .setCategory(Notification.CATEGORY_STATUS)
            .setContentIntent(broadcast(context, ACTION_OPEN, packageName))
            .addAction(
                Notification.Action.Builder(null, "Close game", broadcast(context, ACTION_CLOSE, packageName)).build()
            )
            .build()
        manager.notify(NOTIFICATION_ID, notification)
        Log.i(TAG, "Notification shown for $packageName")
    }

    fun hide(context: Context) {
        val manager = context.getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        manager.cancel(NOTIFICATION_ID)
    }

    private fun broadcast(context: Context, action: String, packageName: String): PendingIntent {
        // To the receiver itself: a broadcast by action alone would be matched against intent filters, and it has none
        val intent = Intent(context, NowPlayingReceiver::class.java).setAction(action).putExtra(EXTRA_PACKAGE, packageName)
        return PendingIntent.getBroadcast(context, action.hashCode(), intent, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
    }

    /** The frontend to the front, as a task that already exists (a second activity would be a second SDL window). */
    private fun bringFrontendBack(context: Context) {
        if (taskId < 0) {
            Log.w(TAG, "Now playing: the frontend is not running, nothing to bring back")
            return
        }
        try {
            val manager = context.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager
            manager.moveTaskToFront(taskId, 0)
            Log.i(TAG, "Now playing: the frontend (task $taskId) was brought to the front")
        } catch (e: SecurityException) {
            Log.e(TAG, "Now playing: not allowed to bring task $taskId to the front", e)
        }
    }

    internal fun onAction(context: Context, intent: Intent) {
        when (intent.action) {
            ACTION_OPEN -> {
                request = REQUEST_OPEN
                bringFrontendBack(context)
            }
            ACTION_CLOSE -> {
                // The native side is paused while the frontend is behind: the emulator is ended here and the session
                // is closed there when it runs again (see REQUEST_CLOSE)
                request = REQUEST_CLOSE
                intent.getStringExtra(EXTRA_PACKAGE)?.takeIf { it.isNotEmpty() }?.let {
                    val manager = context.getSystemService(Context.ACTIVITY_SERVICE) as ActivityManager
                    manager.killBackgroundProcesses(it)
                    Log.i(TAG, "Now playing: asked the system to end $it")
                }
                hide(context)
            }
        }
    }
}

/** The taps on the notification of the game that is open (see [NowPlaying]). */
class NowPlayingReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        NowPlaying.onAction(context, intent)
    }
}
