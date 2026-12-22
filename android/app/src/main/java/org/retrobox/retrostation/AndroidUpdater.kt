package org.retrobox.retrostation

import android.app.Activity
import android.app.AlertDialog
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.PackageInstaller
import android.graphics.Color
import android.net.Uri
import android.provider.Settings
import android.os.Build
import android.util.Log
import android.view.Gravity
import android.view.WindowManager
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.TextView
import org.json.JSONArray
import java.io.File
import java.net.HttpURLConnection
import java.net.URL
import java.util.concurrent.Executors

/** Downloads the matching signed release APK and hands it to Android's package installer. */
object AndroidUpdater {
    private const val TAG = "RetroStation"
    private const val RELEASES = "https://api.github.com/repos/RetroboxProject/retrostation/releases?per_page=30"
    private const val ACTION_INSTALL = "org.retrobox.retrostation.INSTALL_RESULT"
    private val worker = Executors.newSingleThreadExecutor()
    @Volatile private var running = false

    fun start(activity: Activity, allowPrereleases: Boolean) {
        if (running) return
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O && !activity.packageManager.canRequestPackageInstalls()) {
            AlertDialog.Builder(activity)
                .setTitle("Allow APK installation")
                .setMessage("Android needs permission to install updates from RetroStation. Enable this source, return here, and choose Update again.")
                .setPositiveButton("OPEN SETTINGS") { _, _ ->
                    activity.startActivity(Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                        Uri.parse("package:${activity.packageName}")))
                }
                .setNegativeButton(android.R.string.cancel, null)
                .show()
            return
        }
        running = true
        val label = TextView(activity).apply {
            text = "Checking for updates…"
            setTextColor(Color.WHITE)
            textSize = 18f
            gravity = Gravity.CENTER
        }
        val progress = ProgressBar(activity, null, android.R.attr.progressBarStyleHorizontal).apply {
            isIndeterminate = true
            max = 100
        }
        val content = LinearLayout(activity).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(48, 32, 48, 32)
            setBackgroundColor(Color.BLACK)
            addView(label, LinearLayout.LayoutParams(-1, 72))
            addView(progress, LinearLayout.LayoutParams(-1, 36))
        }
        val dialog = AlertDialog.Builder(activity).setView(content).setCancelable(false).create()
        dialog.window?.setBackgroundDrawableResource(android.R.color.black)
        dialog.show()
        dialog.window?.apply {
            setBackgroundDrawableResource(android.R.color.black)
            setLayout(WindowManager.LayoutParams.MATCH_PARENT, WindowManager.LayoutParams.MATCH_PARENT)
            addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        }
        worker.execute {
            try {
                val asset = latestApk(allowPrereleases)
                val target = File(activity.cacheDir, "retrostation-update.apk")
                download(asset.first, target) { done, total ->
                    activity.runOnUiThread {
                        label.text = "Downloading ${asset.second}…"
                        if (total > 0) {
                            progress.isIndeterminate = false
                            progress.progress = (done * 100 / total).toInt().coerceIn(0, 100)
                        } else progress.isIndeterminate = true
                    }
                }
                val archive = activity.packageManager.getPackageArchiveInfo(target.absolutePath, 0)
                    ?: throw IllegalStateException("The downloaded file is not a valid APK")
                val installed = activity.packageManager.getPackageInfo(activity.packageName, 0)
                if (archive.packageName != activity.packageName)
                    throw IllegalStateException("The release APK is for ${archive.packageName}, not ${activity.packageName}")
                if (archive.longVersionCode <= installed.longVersionCode)
                    throw IllegalStateException("No newer version is available (installed ${installed.versionName}, release ${archive.versionName})")
                activity.runOnUiThread {
                    label.text = "Starting installer…"
                    progress.isIndeterminate = true
                }
                install(activity, target)
            } catch (e: Exception) {
                Log.e(TAG, "Update failed", e)
                activity.runOnUiThread {
                    dialog.dismiss()
                    running = false
                    AlertDialog.Builder(activity)
                        .setTitle("Update failed")
                        .setMessage(e.message ?: "Could not download or install the update.")
                        .setPositiveButton(android.R.string.ok, null)
                        .show()
                }
                return@execute
            }
            activity.runOnUiThread { dialog.dismiss() }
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
            if (connection.responseCode !in 200..299) throw IllegalStateException("GitHub returned HTTP ${connection.responseCode}")
            return connection.inputStream.bufferedReader().use { it.readText() }
        } finally { connection.disconnect() }
    }

    private fun download(url: String, file: File, progress: (Long, Long) -> Unit) {
        val connection = URL(url).openConnection() as HttpURLConnection
        try {
            connection.connectTimeout = 15000
            connection.readTimeout = 60000
            connection.setRequestProperty("User-Agent", "RetroStation-Android")
            if (connection.responseCode !in 200..299) throw IllegalStateException("APK download returned HTTP ${connection.responseCode}")
            val total = connection.contentLengthLong
            connection.inputStream.use { input ->
                file.outputStream().buffered().use { output ->
                    val buffer = ByteArray(64 * 1024)
                    var count: Int
                    var done = 0L
                    while (input.read(buffer).also { count = it } >= 0) {
                        if (count == 0) continue
                        output.write(buffer, 0, count)
                        done += count
                        progress(done, total)
                    }
                }
            }
            if (file.length() == 0L) throw IllegalStateException("The downloaded APK is empty")
        } finally { connection.disconnect() }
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

    internal fun completed() { running = false }
}

class InstallResultReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE)
        if (status == PackageInstaller.STATUS_PENDING_USER_ACTION) {
            @Suppress("DEPRECATION")
            val confirmation = if (Build.VERSION.SDK_INT >= 33) intent.getParcelableExtra(Intent.EXTRA_INTENT, Intent::class.java)
                else intent.getParcelableExtra(Intent.EXTRA_INTENT)
            confirmation?.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)?.let(context::startActivity)
        } else {
            if (status != PackageInstaller.STATUS_SUCCESS) {
                val message = intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE) ?: "Installation failed"
                Log.e("RetroStation", "APK installation failed: $message")
                Bridge.currentActivity()?.runOnUiThread {
                    AlertDialog.Builder(Bridge.currentActivity()!!)
                        .setTitle("Could not install update")
                        .setMessage("$message\n\nAndroid only updates an existing app when the APK is signed with the same key. Uninstalling first would erase this app's private data.")
                        .setPositiveButton(android.R.string.ok, null)
                        .show()
                }
            }
            AndroidUpdater.completed()
        }
    }
}
