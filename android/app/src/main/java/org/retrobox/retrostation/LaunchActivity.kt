package org.retrobox.retrostation

import android.app.Activity
import android.content.Intent
import android.os.Bundle

/**
 * What the icon of the app opens: it only starts StationActivity, and goes.
 *
 * Android keeps the home app in a task of its own kind. If the icon started StationActivity itself while it is the home app, the
 * home button would not find it there and would start a second one, which SDL cannot host (see StationActivity.onCreate). So the
 * home app is started as the home button does it.
 */
class LaunchActivity : Activity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        // (with the package and not the class: Android does not take it for the home app otherwise)
        val station = if (HomeApp.isDefault(this)) {
            Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_HOME).setPackage(packageName)
        } else {
            Intent(this, StationActivity::class.java)
        }
        startActivity(station.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK).putExtras(intent)) // (see Notices.AS_IT_WAS)
        finish()
    }
}
