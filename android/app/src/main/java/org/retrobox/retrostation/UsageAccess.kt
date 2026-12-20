package org.retrobox.retrostation

import android.Manifest
import android.app.Activity
import android.app.AppOpsManager
import android.app.usage.UsageEvents
import android.app.usage.UsageStatsManager
import android.content.ActivityNotFoundException
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Process
import android.provider.Settings
import android.util.Log

/**
 * What the system knows about when the emulators were in front, which is the only way to know how long a
 * game was played and whether the emulator is still there (another app's processes cannot be listed).
 *
 * It needs the "usage access" of the app, which the user gives in the settings of the system (it cannot
 * be asked for with a dialog).
 */
object UsageAccess {
    private const val TAG = "RetroStation"

    /** The user gave the usage access to this app. */
    fun hasAccess(context: Context): Boolean {
        val ops = context.getSystemService(AppOpsManager::class.java) ?: return false
        val mode = ops.unsafeCheckOpNoThrow(AppOpsManager.OPSTR_GET_USAGE_STATS, Process.myUid(), context.packageName)

        // Some systems answer "default" when it was given in the settings: the permission says it then
        return if (mode == AppOpsManager.MODE_DEFAULT) {
            context.checkCallingOrSelfPermission(Manifest.permission.PACKAGE_USAGE_STATS) == PackageManager.PERMISSION_GRANTED
        } else {
            mode == AppOpsManager.MODE_ALLOWED
        }
    }

    /** Opens the settings where the usage access is given. False when they could not be opened. */
    fun request(activity: Activity?): Boolean {
        if (activity == null) {
            return false
        }
        return try {
            activity.startActivity(Intent(Settings.ACTION_USAGE_ACCESS_SETTINGS, Uri.parse("package:" + activity.packageName)))
            true
        } catch (e: ActivityNotFoundException) {
            // Some systems have no page for one app: the list of all of them
            try {
                activity.startActivity(Intent(Settings.ACTION_USAGE_ACCESS_SETTINGS))
                true
            } catch (e2: ActivityNotFoundException) {
                Log.e(TAG, "There are no settings of the usage access: " + e2.message)
                false
            }
        }
    }

    /**
     * What happened to the activities of [packageName] since [sinceMillis] (wall clock), oldest first, as
     * pairs: the type of the event (the numbers of UsageEvents.Event, those that have no constant included)
     * and its time. Empty without the access.
     */
    fun events(context: Context, packageName: String, sinceMillis: Long): LongArray {
        if (!hasAccess(context)) {
            return LongArray(0)
        }
        val manager = context.getSystemService(UsageStatsManager::class.java) ?: return LongArray(0)

        val found = ArrayList<Long>()
        try {
            val events = manager.queryEvents(sinceMillis, System.currentTimeMillis())
            val event = UsageEvents.Event()
            while (events.hasNextEvent()) {
                events.getNextEvent(event)
                if (event.packageName == packageName) {
                    found += event.eventType.toLong()
                    found += event.timeStamp
                }
            }
        } catch (e: SecurityException) {
            Log.w(TAG, "The usage of the apps cannot be read: " + e.message)
        }
        return found.toLongArray()
    }
}
