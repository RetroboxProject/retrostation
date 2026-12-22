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

    /** Called on GuiLoading's worker thread; return 0 when the installer session was started. */
    fun run(activity: Activity, allowPrereleases: Boolean): Int {
        return try {
            val asset = latestApk(allowPrereleases)
            val apk = File(activity.cacheDir, "retrostation-update.apk")
            download(asset.first, apk)

            val archive = activity.packageManager.getPackageArchiveInfo(apk.absolutePath, 0)
                ?: throw IllegalStateException("The downloaded file is not a valid APK")
            val installed = activity.packageManager.getPackageInfo(activity.packageName, 0)
            if (archive.packageName != activity.packageName)
                throw IllegalStateException("The release APK is for ${archive.packageName}, not ${activity.packageName}")
            if (archive.longVersionCode <= installed.longVersionCode)
                throw IllegalStateException("No newer version is available (installed ${installed.versionName}, release ${archive.versionName})")

            install(activity, apk)
            0
        } catch (e: Exception) {
            Log.e(TAG, "Update failed", e)
            1
        }
    }

    private fun latestApk(allowPrereleases: Boolean): Pair<String, String> {
        val releases = JSONArray(readUrl(RELEASES))
        val arch = Build.SUPPORTED_ABIS.firstOrNull()
            ?: throw IllegalStateException("This device's architecture is unknown")
        val suffix = when {
            arch.contains("arm64") -> "_android_arm64.apk"
            arch.contains("armeabi") || arch == "arm" -> "_android_armhf.apk"
            else -> throw IllegalStateException("No Android release is published for $arch")
        }
        for (i in 0 until releases.length()) {
            val release = releases.getJSONObject(i)
            if (release.optBoolean("draft") || (!allowPrereleases && release.optBoolean("prerelease"))) continue
            val assets = release.getJSONArray("assets")
            for (j in 0 until assets.length()) {
                val asset = assets.getJSONObject(j)
                val name = asset.getString("name")
                if (name.endsWith(suffix)) return asset.getString("browser_download_url") to name
            }
        }
        throw IllegalStateException("No matching Android APK was found in the latest eligible GitHub release")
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
                file.outputStream().buffered().use { output -> input.copyTo(output) }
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
