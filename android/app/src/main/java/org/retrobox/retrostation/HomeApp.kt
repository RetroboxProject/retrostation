package org.retrobox.retrostation

import android.app.Activity
import android.app.role.RoleManager
import android.content.ActivityNotFoundException
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.provider.Settings
import android.util.Log

/**
 * Whether this app is the home app of the system, and asking the user to make it so.
 *
 * The home button of Android goes to the home app: when it is this one, it comes back from any emulator.
 */
object HomeApp {
    private const val TAG = "RetroStation"
    private const val REQUEST = 0x5248

    /** The home app that the system would start now is this one. */
    fun isDefault(context: Context): Boolean {
        val intent = Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME)
        val chosen = context.packageManager.resolveActivity(intent, PackageManager.MATCH_DEFAULT_ONLY)
        return chosen?.activityInfo?.packageName == context.packageName
    }

    /**
     * Asks to be the home app: the dialog of the system when there is one, else the settings of the home app.
     * False when nothing could be opened.
     */
    fun request(activity: Activity?): Boolean {
        if (activity == null) {
            return false
        }
        try {
            val roles = activity.getSystemService(RoleManager::class.java)
            if (roles != null && roles.isRoleAvailable(RoleManager.ROLE_HOME) && !roles.isRoleHeld(RoleManager.ROLE_HOME)) {
                activity.startActivityForResult(roles.createRequestRoleIntent(RoleManager.ROLE_HOME), REQUEST)
                return true
            }
        } catch (e: ActivityNotFoundException) {
            Log.w(TAG, "The dialog of the home role is not there: " + e.message)
        } catch (e: SecurityException) {
            Log.w(TAG, "The home role was refused: " + e.message)
        }
        return try {
            activity.startActivity(Intent(Settings.ACTION_HOME_SETTINGS))
            true
        } catch (e: ActivityNotFoundException) {
            Log.e(TAG, "There are no settings of the home app: " + e.message)
            false
        }
    }
}
