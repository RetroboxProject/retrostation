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

/** Downloads the matching APK and gives it to Android's package installer. UI stays in ES. */
object AndroidUpdater {
    private const val TAG = "RetroStation"
    private const val RELEASES = "https://api.github.com/repos/RetroboxProject/retrostation/releases?per_page=30"
    private const val ACTION_INSTALL = "org.retrobox.retrostation.INSTALL_RESULT"

    /** How much of the APK is downloaded, 0 to 100; -1 before the download. ES asks for it while [run] works. */
    @Volatile
    var progress = -1
        private set

    /**
     * Called on a worker thread of ES. Returns OK when the installer session was started, UP_TO_DATE when no release
     * is newer than what is installed, DENIED when there is one but Android does not let this app install it, or FAILED.
     */
    fun run(activity: Activity, allowPrereleases: Boolean): Int {
        progress = -1
        return try {
            val installed = activity.packageManager.getPackageInfo(activity.packageName, 0)
            val release = latestApk(allowPrereleases)
            if (release == null || compareVersions(release.version, installed.versionName.orEmpty()) <= 0) {
                Log.i(TAG, "No update: installed ${installed.versionName}, latest release ${release?.version}")
                return IntentLauncher.UP_TO_DATE
            }
            if (!activity.packageManager.canRequestPackageInstalls()) return IntentLauncher.DENIED

            val apk = File(activity.cacheDir, "retrostation-update.apk")
            download(release.url, apk)

            val archive = activity.packageManager.getPackageArchiveInfo(apk.absolutePath, 0)
                ?: throw IllegalStateException("The downloaded file is not a valid APK")
            if (archive.packageName != activity.packageName)
                throw IllegalStateException("The release APK is for ${archive.packageName}, not ${activity.packageName}")
            if (archive.longVersionCode <= installed.longVersionCode)
                throw IllegalStateException("Android would not install ${archive.versionName} over ${installed.versionName}: its version code is not above")

            install(activity, apk)
            IntentLauncher.OK
        } catch (e: Exception) {
            Log.e(TAG, "Update failed", e)
            IntentLauncher.FAILED
        }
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

    private fun download(url: String, file: File) {
        val connection = URL(url).openConnection() as HttpURLConnection
        try {
            connection.connectTimeout = 15000
            connection.readTimeout = 60000
            connection.setRequestProperty("User-Agent", "RetroStation-Android")
            if (connection.responseCode !in 200..299)
                throw IllegalStateException("APK download returned HTTP ${connection.responseCode}")
            connection.inputStream.use { input ->
                file.outputStream().use { output ->
                    val total = connection.contentLengthLong
                    val buffer = ByteArray(64 * 1024)
                    var done = 0L
                    while (true) {
                        val count = input.read(buffer)
                        if (count < 0) break
                        output.write(buffer, 0, count)
                        done += count
                        if (total > 0) progress = (done * 100 / total).toInt()
                    }
                }
            }
            if (file.length() == 0L) throw IllegalStateException("The downloaded APK is empty")
        } finally {
            connection.disconnect()
        }
    }

    private fun install(context: Context, apk: File) {
        val installer = context.packageManager.packageInstaller
        val params = PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL)
        val sessionId = installer.createSession(params)
        installer.openSession(sessionId).use { session ->
            session.openWrite("base.apk", 0, apk.length()).use { output ->
                apk.inputStream().use { it.copyTo(output) }
                session.fsync(output)
            }
            val intent = Intent(context, InstallResultReceiver::class.java).setAction(ACTION_INSTALL)
            val pending = PendingIntent.getBroadcast(context, sessionId, intent,
                PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_MUTABLE)
            session.commit(pending.intentSender)
        }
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
            confirmation?.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)?.let(context::startActivity)
        } else if (status != PackageInstaller.STATUS_SUCCESS) {
            Log.e("RetroStation", "APK installation failed: " +
                (intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE) ?: "unknown error"))
        }
    }
}
