package org.retrobox.retrostation

import android.app.Activity
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.PackageInstaller
import android.os.Build
import android.util.Log
import org.json.JSONArray
import java.io.File
import java.net.HttpURLConnection
import java.net.URL
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit

/** Downloads APKs (the updates of this app, and the emulators) and gives them to Android's package installer. UI stays in ES. */
object AndroidUpdater {
    private const val TAG = "RetroStation"
    private const val RELEASES = "https://api.github.com/repos/RetroboxProject/retrostation/releases?per_page=30"
    private const val ACTION_INSTALL = "org.retrobox.retrostation.INSTALL_RESULT"
    private const val ANSWER_MINUTES = 10L // that the user has to answer Android

    /** How much of the APK is downloaded, 0 to 100; -1 before the download. ES asks for it while [update] or [install] work. */
    @Volatile
    var progress = -1
        private set

    /** How the download goes, or why the last one FAILED, as the system says it. */
    @Volatile
    var detail = ""
        private set

    /** What the notification says when Android asks about the installation with the app behind (ES sets it). */
    @Volatile
    var question = ""

    @Volatile
    private var download: Download? = null
    private val results = LinkedBlockingQueue<Int>()

    /** What Android wants answered, while the app is not seen. */
    @Volatile
    private var waiting: Intent? = null

    /** Called on a worker thread of ES. UP_TO_DATE when no release is newer than what is installed, else as [install]. */
    @Synchronized
    fun update(context: Context, allowPrereleases: Boolean): Int {
        progress = -1
        results.clear() // (from here on what is in it is of this one: see cancel)
        val release = try {
            latestApk(allowPrereleases)
        } catch (e: Exception) {
            Log.e(TAG, "The releases cannot be read", e)
            detail = e.message ?: e.toString()
            return IntentLauncher.FAILED
        }
        val installed = context.packageManager.getPackageInfo(context.packageName, 0).versionName.orEmpty()
        if (release == null || compareVersions(release.version, installed) <= 0) {
            Log.i(TAG, "No update: installed $installed, latest release ${release?.version}")
            return IntentLauncher.UP_TO_DATE
        }
        return fetch(context, context.packageName, release.url)
    }

    private class Release(val version: String, val url: String)

    /** Compares versions number by number (0.1 is 0.1.0, and 0.1.0.20261222204902 is above both). */
    private fun compareVersions(a: String, b: String): Int {
        val left = a.split('.').map { it.toLongOrNull() ?: 0L }
        val right = b.split('.').map { it.toLongOrNull() ?: 0L }
        for (i in 0 until maxOf(left.size, right.size)) {
            val order = left.getOrElse(i) { 0L }.compareTo(right.getOrElse(i) { 0L })
            if (order != 0) return order
        }
        return 0
    }

    /** The highest version with an APK for this device, or null: a release can have none (or not have it yet). */
    private fun latestApk(allowPrereleases: Boolean): Release? {
        val releases = JSONArray(readUrl(RELEASES))
        val arch = Build.SUPPORTED_ABIS.firstOrNull()
            ?: throw IllegalStateException("This device's architecture is unknown")
        val suffix = when {
            arch.contains("arm64") -> "_android_arm64.apk"
            arch.contains("armeabi") || arch == "arm" -> "_android_armhf.apk"
            else -> throw IllegalStateException("No Android release is published for $arch")
        }
        var latest: Release? = null
        for (i in 0 until releases.length()) {
            val release = releases.getJSONObject(i)
            if (release.optBoolean("draft") || (!allowPrereleases && release.optBoolean("prerelease"))) continue
            val assets = release.getJSONArray("assets")
            for (j in 0 until assets.length()) {
                val asset = assets.getJSONObject(j)
                val name = asset.getString("name")
                if (!name.endsWith(suffix)) continue
                // retrostation_<version>_android_<arch>.apk
                val version = name.removePrefix("retrostation_").removeSuffix(suffix)
                if (latest == null || compareVersions(version, latest.version) > 0)
                    latest = Release(version, asset.getString("browser_download_url"))
            }
        }
        return latest
    }

    private fun readUrl(url: String): String {
        val connection = URL(url).openConnection() as HttpURLConnection
        try {
            connection.connectTimeout = 15000
            connection.readTimeout = 30000
            connection.setRequestProperty("Accept", "application/vnd.github+json")
            connection.setRequestProperty("User-Agent", "RetroStation-Android")
            if (connection.responseCode !in 200..299)
                throw IllegalStateException("GitHub returned HTTP ${connection.responseCode}")
            return connection.inputStream.bufferedReader().use { it.readText() }
        } finally {
            connection.disconnect()
        }
    }

    /**
     * Installs the APK of [url], or updates the app [packageName] with it, and waits for how it ends: OK, CANCELLED when the user
     * said no to Android, CONFLICT when the app that is installed is signed by someone else, DENIED when Android does not let this
     * app install anything, or FAILED. Android checks the rest (that it is that app, and that it is not older).
     */
    @Synchronized
    fun install(context: Context, packageName: String, url: String): Int {
        results.clear()
        return fetch(context, packageName, url)
    }

    private fun fetch(context: Context, packageName: String, url: String): Int {
        progress = -1
        if (!context.packageManager.canRequestPackageInstalls()) return IntentLauncher.DENIED

        // (one at a time: what was left of another one is not needed any more)
        val folder = File(context.cacheDir, "apk")
        val file = File(folder, "${url.hashCode().toUInt()}.apk")
        folder.mkdirs()
        folder.listFiles()?.filter { it != file }?.forEach { it.delete() }

        val apk = Download(url, file) { percent, how ->
            detail = how
            progress = percent
        }
        download = apk
        if (results.isNotEmpty()) return IntentLauncher.CANCELLED
        try {
            apk.run()
        } catch (e: Exception) {
            Log.e(TAG, "Could not download $url", e)
            detail = e.message ?: e.toString()
            return if (apk.cancelled) IntentLauncher.CANCELLED else IntentLauncher.FAILED
        }

        progress = 100
        val result = install(context, packageName, file)
        if (result != IntentLauncher.CANCELLED) file.delete() // (who says no may say yes later)
        return result
    }

    private fun install(context: Context, packageName: String, apk: File): Int {
        val installer = context.packageManager.packageInstaller
        val params = PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL)
        params.setAppPackageName(packageName)
        val sessionId = installer.createSession(params)
        return try {
            installer.openSession(sessionId).use { session ->
                session.openWrite("base.apk", 0, apk.length()).use { output ->
                    apk.inputStream().use { it.copyTo(output) }
                    session.fsync(output)
                }
                if (results.isNotEmpty()) { // cancelled while it was downloaded or copied: Android is not asked
                    installer.abandonSession(sessionId)
                    return IntentLauncher.CANCELLED
                }
                val intent = Intent(context, InstallResultReceiver::class.java).setAction(ACTION_INSTALL)
                val pending = PendingIntent.getBroadcast(context, sessionId, intent,
                    PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_MUTABLE)
                session.commit(pending.intentSender)
            }
            val answer = results.poll(ANSWER_MINUTES, TimeUnit.MINUTES) ?: IntentLauncher.CANCELLED
            waiting = null
            Notices.answered(context)
            answer
        } catch (e: Exception) {
            Log.e(TAG, "Could not install $packageName", e)
            runCatching { installer.abandonSession(sessionId) }
            detail = e.message ?: e.toString()
            IntentLauncher.FAILED
        }
    }

    /** Android asks about the installation: at once if it can be seen, else in a notification. */
    fun ask(context: Context, confirmation: Intent) {
        // (Android lets nothing be opened by an app that is not seen)
        if (StationActivity.visible) {
            context.startActivity(confirmation)
            return
        }
        waiting = confirmation
        Notices.ask(context, question, confirmation)
    }

    /** The app is seen again: what was left to the notification is asked now, whatever brought it back. */
    fun askWaiting(activity: Activity) {
        val confirmation = waiting ?: return
        waiting = null
        Notices.answered(activity)
        activity.startActivity(confirmation)
    }

    /** Nobody waits for [install] any more. */
    fun cancel() {
        download?.cancel()
        results.offer(IntentLauncher.CANCELLED)
    }

    /** How the installation that [install] waits for has ended (a PackageInstaller.STATUS_*), and what Android says about it. */
    fun finished(status: Int, message: String) {
        detail = message
        results.offer(when (status) {
            PackageInstaller.STATUS_SUCCESS -> IntentLauncher.OK
            PackageInstaller.STATUS_FAILURE_ABORTED -> IntentLauncher.CANCELLED
            PackageInstaller.STATUS_FAILURE_CONFLICT -> IntentLauncher.CONFLICT
            else -> IntentLauncher.FAILED
        })
    }
}

class InstallResultReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE)
        if (status == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            @Suppress("DEPRECATION")
            val confirmation = if (Build.VERSION.SDK_INT >= 33)
                intent.getParcelableExtra(Intent.EXTRA_INTENT, Intent::class.java)
            else intent.getParcelableExtra(Intent.EXTRA_INTENT)
            confirmation?.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)?.let { AndroidUpdater.ask(context, it) }
            return
        }
        val message = intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE).orEmpty()
        Log.i("RetroStation", "APK installation ended with status $status: $message")
        AndroidUpdater.finished(status, message)
    }
}
