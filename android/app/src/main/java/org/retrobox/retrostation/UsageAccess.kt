package org.retrobox.retrostation

import android.Manifest
import android.app.AppOpsManager
import android.app.usage.UsageEvents
import android.app.usage.UsageStatsManager
import android.content.Context
import android.content.pm.PackageManager
import android.os.Process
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

    /**
     * What happened to the activities of [packageName] since [sinceMillis] (wall clock), oldest first, in
     * threes: the type of the event (the numbers of UsageEvents.Event, those that have no constant included),
     * its time and which activity it was (a number for each one). The device being turned off is there too. Empty without the access.
     */
    fun events(context: Context, packageName: String, sinceMillis: Long): LongArray {
        if (!hasAccess(context)) {
            return LongArray(0)
        }
        val manager = context.getSystemService(UsageStatsManager::class.java) ?: return LongArray(0)

        val found = ArrayList<Long>()
        val activities = ArrayList<String>()
        try {
            val events = manager.queryEvents(sinceMillis, System.currentTimeMillis())
            val event = UsageEvents.Event()
            while (events.hasNextEvent()) {
                events.getNextEvent(event)
                if (event.packageName == packageName || event.eventType == UsageEvents.Event.DEVICE_SHUTDOWN) {
                    val activity = event.className ?: ""
                    if (activity !in activities) {
                        activities += activity
                    }
                    found += event.eventType.toLong()
                    found += event.timeStamp
                    found += activities.indexOf(activity).toLong()
                }
            }
        } catch (e: SecurityException) {
            Log.w(TAG, "The usage of the apps cannot be read: " + e.message)
        }
        return found.toLongArray()
    }
}
