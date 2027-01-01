package org.retrobox.retrostation

import android.accessibilityservice.AccessibilityService
import android.view.accessibility.AccessibilityEvent

/**
 * The power menu of Android (power off, restart...), the one that the power key shows when it is held. The system
 * draws it and there is no activity to start for it: the accessibility service is the way an app can ask for it.
 * The service gets no events and reads nothing; it only waits to be asked.
 * While it is on, Android also keeps the process behind a game (see KeepAliveService).
 */
class PowerMenuService : AccessibilityService() {
    override fun onServiceConnected() {
        super.onServiceConnected()
        instance = this
    }

    override fun onUnbind(intent: android.content.Intent?): Boolean {
        if (instance === this) {
            instance = null
        }
        return super.onUnbind(intent)
    }

    override fun onAccessibilityEvent(event: AccessibilityEvent?) {
        // nothing is listened to
    }

    override fun onInterrupt() {
        // nothing to interrupt
    }

    companion object {
        @Volatile
        private var instance: PowerMenuService? = null

        /** The service is on (and the system has started it). */
        fun isEnabled(): Boolean = instance != null

        /** Shows the menu. False when the service is off or the system did not take the request. */
        fun show(): Boolean = instance?.performGlobalAction(GLOBAL_ACTION_POWER_DIALOG) ?: false
    }
}
