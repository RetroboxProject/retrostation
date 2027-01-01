package org.retrobox.retrostation

import android.app.Activity
import android.app.NotificationManager
import android.content.ActivityNotFoundException
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Environment
import android.provider.Settings
import android.util.Log

/**
 * What the app needs from the user, by its name: whether it is given, and the screen of the system where it is.
 *
 *   files     access to all the files: the native side opens the ones of the folders that the user chooses by their path
 *   home      to be the home app
 *   power     the accessibility service of the power menu
 *   usage     the usage access (how long the emulators are in front)
 *   running   to see the apps that are open (see RunningApps). It has no screen: it is given with adb
 *   updates   to install the updates of the app
 *   notifications  to show the downloads and the other tasks (see Notices)
 *   info      (only to open) the info of the app, where Android has what it restricts
 */
object Permissions {
    private const val TAG = "RetroStation"

    fun given(context: Context, name: String): Boolean = when (name) {
        "files" -> Environment.isExternalStorageManager()
        "home" -> HomeApp.isDefault(context)
        "power" -> isPowerMenuOn(context)
        "usage" -> UsageAccess.hasAccess(context)
        "running" -> RunningApps.canSee(context)
        "updates" -> context.packageManager.canRequestPackageInstalls()
        "notifications" -> context.getSystemService(NotificationManager::class.java).areNotificationsEnabled()
        else -> false
    }

    /** False when nothing could be opened. */
    fun ask(activity: Activity, name: String): Boolean = when (name) {
        "files" -> open(activity, Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, true) ||
            open(activity, Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION, false)
        "home" -> HomeApp.request(activity)
        "power" -> open(activity, Settings.ACTION_ACCESSIBILITY_SETTINGS, false)
        "usage" -> open(activity, Settings.ACTION_USAGE_ACCESS_SETTINGS, true) || open(activity, Settings.ACTION_USAGE_ACCESS_SETTINGS, false)
        "updates" -> open(activity, Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, true)
        "info" -> open(activity, Settings.ACTION_APPLICATION_DETAILS_SETTINGS, true)
        "notifications" -> open(activity, Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS).putExtra(Settings.EXTRA_APP_PACKAGE, activity.packageName))
        else -> false
    }

    /** (what the user chose, as the service itself takes a while to be there after a start) */
    private fun isPowerMenuOn(context: Context): Boolean {
        val service = ComponentName(context, PowerMenuService::class.java)
        val services = Settings.Secure.getString(context.contentResolver, Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES) ?: return false
        return services.split(':').any { ComponentName.unflattenFromString(it) == service }
    }

    /** Some systems have a page for each app, some only the list of all of them. */
    private fun open(activity: Activity, action: String, ofThisApp: Boolean): Boolean =
        open(activity, if (ofThisApp) Intent(action, Uri.parse("package:" + activity.packageName)) else Intent(action))

    private fun open(activity: Activity, intent: Intent): Boolean =
        try {
            activity.startActivity(intent)
            true
        } catch (e: ActivityNotFoundException) {
            Log.w(TAG, "Nothing opens ${intent.action}: " + e.message)
            false
        }
}
