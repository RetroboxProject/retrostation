package org.retrobox.retrostation

import android.app.Activity
import android.content.Intent
import android.os.Bundle

/**
 * What the icon of the app starts. It shows nothing: it starts [StationActivity] the way the system starts a home
 * app (action MAIN, the category HOME alone) and ends.
 *
 * Android puts an activity started like that in the home task, and one started any other way in a task of the
 * usual kind, and does not reuse one for the other even with `singleTask`. SDL can host a single window per
 * process, so a second [StationActivity] (the home button comes with the HOME category) ends in a crash. Starting
 * it always as the home activity leaves a single one.
 */
class EntryActivity : Activity() {

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        startActivity(
            Intent(Intent.ACTION_MAIN)
                .addCategory(Intent.CATEGORY_HOME)
                .setClass(this, StationActivity::class.java)
                // The flags the system uses to start the home app
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED)
        )
        finish()
    }
}
