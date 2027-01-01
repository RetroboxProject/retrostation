package org.retrobox.retrostation

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.os.Handler
import android.os.Looper

/**
 * The notifications of Android: how the tasks of the frontend go (downloads, the scraper, the indexing), and what came of them
 * when another app is in front. Any thread can call it.
 */
object Notices {
    /** The extra of the intent of a tap: the frontend comes to the front as it was (see StationActivity.onNewIntent). */
    const val AS_IT_WAS = "org.retrobox.retrostation.AS_IT_WAS"

    /** The extra with the task of a notification that was swiped away (see NoticeSwipedReceiver). */
    const val TASK_ID = "org.retrobox.retrostation.TASK_ID"

    private const val TASK = "tasks" // (the tags of the notifications, and the ids of the channels)
    private const val DONE = "done"
    private const val QUESTION = "question"
    private const val EVERY = 500L // ms between two posts of a task: Android drops the ones that come faster
    private val glyphs = Regex("[\\uE000-\\uF8FF]") // (of the icon font of the frontend)

    private class Progress(val title: String, val text: String, val percent: Int)

    private val tasks = HashMap<Int, Progress>() // how each task that is going on goes
    private val due = HashSet<Int>()             // the ones with a post on its way
    private val heard = HashSet<Int>()           // the ones that have sounded
    private val handler = Handler(Looper.getMainLooper())

    /** How the task [id] goes; [percent] is -1 when it is not known. */
    @Synchronized
    fun progress(context: Context, id: Int, title: String, text: String, percent: Int) {
        tasks[id] = Progress(title, text, percent)
        post(context, id)
    }

    /** Posts the task [id] in a while, if it is still going on. */
    @Synchronized
    fun post(context: Context, id: Int) {
        if (id in tasks && due.add(id)) handler.postDelayed({ postNow(context, id) }, EVERY)
    }

    @Synchronized
    private fun postNow(context: Context, id: Int) {
        due.remove(id)
        val state = tasks[id] ?: return
        // (ongoing is not enough: since Android 14 it can be swiped away, so it says when it is)
        val swiped = Intent(context, NoticeSwipedReceiver::class.java).putExtra(TASK_ID, id)
        val notice = builder(context, TASK, plain(state.title), plain(state.text))
            .setProgress(100, state.percent, state.percent < 0)
            .setOnlyAlertOnce(true)
            .setOngoing(true)
            .setDeleteIntent(PendingIntent.getBroadcast(context, id, swiped, PendingIntent.FLAG_IMMUTABLE))
        // (it sounds when it appears, not when it comes back)
        if (!heard.add(id)) notice.setGroup(TASK).setGroupAlertBehavior(Notification.GROUP_ALERT_SUMMARY)
        show(context, TASK, id, NotificationManager.IMPORTANCE_DEFAULT, R.string.tasks_channel, notice)
    }

    @Synchronized
    fun end(context: Context, id: Int) {
        tasks.remove(id)
        heard.remove(id)
        manager(context).cancel(TASK, id)
    }

    /** Takes away what is no longer going on when the process ends (or what an ended one left). */
    fun clear(context: Context) {
        val manager = manager(context)
        manager.deleteNotificationChannel("task") // (the silent one of before: Android does not let it be raised)
        manager.activeNotifications.filter { it.tag == TASK || it.tag == QUESTION }.forEach { manager.cancel(it.tag, it.id) }
    }

    /** What came of a task: told only when the frontend is not what is seen. */
    fun done(context: Context, message: String) {
        if (StationActivity.visible) return
        val text = plain(message)
        show(context, DONE, System.currentTimeMillis().toInt(), NotificationManager.IMPORTANCE_HIGH, R.string.done_channel,
            builder(context, DONE, context.getString(R.string.app_name), text)
                .setStyle(Notification.BigTextStyle().bigText(text))
                .setAutoCancel(true))
    }

    /** The question of Android about an installation, which is opened with a tap. */
    fun ask(context: Context, message: String, question: Intent) {
        show(context, QUESTION, 0, NotificationManager.IMPORTANCE_HIGH, R.string.done_channel,
            builder(context, DONE, context.getString(R.string.app_name), message)
                .setContentIntent(PendingIntent.getActivity(context, 0, question,
                    PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE))
                .setAutoCancel(true))
    }

    fun answered(context: Context) = manager(context).cancel(QUESTION, 0)

    private fun manager(context: Context) = context.getSystemService(NotificationManager::class.java)

    private fun plain(text: String) = text.replace(glyphs, "").trim()

    /** A notification that opens the frontend. */
    private fun builder(context: Context, channel: String, title: String, text: String): Notification.Builder {
        val open = Intent(context, LaunchActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK).putExtra(AS_IT_WAS, true)
        return Notification.Builder(context, channel)
            .setSmallIcon(R.drawable.ic_notification)
            .setContentTitle(title)
            .setContentText(text)
            .setContentIntent(PendingIntent.getActivity(context, 0, open, PendingIntent.FLAG_IMMUTABLE))
    }

    private fun show(context: Context, tag: String, id: Int, importance: Int, name: Int, notification: Notification.Builder) {
        val manager = manager(context)
        val built = notification.build()
        manager.createNotificationChannel(NotificationChannel(built.channelId, context.getString(name), importance))
        manager.notify(tag, id, built)
    }
}

/** The notification of a task was swiped away: the task goes on, so it comes back. */
class NoticeSwipedReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) =
        Notices.post(context.applicationContext, intent.getIntExtra(Notices.TASK_ID, 0))
}
