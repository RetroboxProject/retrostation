#!/bin/sh
# Starts Retrostation the way the system starts a home app.
#
# Android keeps the home activity and an activity started any other way (am start, Run in Android Studio, an
# icon) in different kinds of task, and the home button of the system then starts a second copy of the frontend
# in the same process, which SDL cannot host. Ending the app and pressing home makes the system start it as
# the home app, a single one that the home button comes back to.
adb shell am force-stop org.retrobox.retrostation
adb shell input keyevent KEYCODE_HOME
