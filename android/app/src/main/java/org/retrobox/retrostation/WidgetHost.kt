package org.retrobox.retrostation

import android.app.Activity
import android.appwidget.AppWidgetHost
import android.appwidget.AppWidgetHostView
import android.appwidget.AppWidgetManager
import android.appwidget.AppWidgetProviderInfo
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.HardwareRenderer
import android.graphics.PixelFormat
import android.graphics.RenderNode
import android.hardware.HardwareBuffer
import android.media.ImageReader
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Log
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.widget.FrameLayout
import java.nio.ByteBuffer

/**
 * The widgets of Android in the tiles of Home.
 *
 * The frontend draws with OpenGL, so a widget is not put over the screen: its view is kept (hidden) in the layout of the
 * activity, where it lives as in any launcher (its own updates, the clock that ticks), and it is drawn into a bitmap that the
 * native code takes as a texture. The touches go the other way: the native code gives them here, and they are sent to the view.
 *
 * Adding one is asked and answered like the picker of folders and pictures (see [SystemPicker]): [addStart], then [addState] until it is not
 * [WAITING], then [addResult].
 */
object WidgetHost {
    private const val TAG = "RetroStation"
    private const val HOST_ID = 0x5247
    private const val REQUEST_BIND = 0x5248
    private const val REQUEST_CONFIGURE = 0x5249

    /** How often the hidden views are drawn to see whether they changed, and how often while one is moving (an animation, a touch). */
    private const val CAPTURE_MS = 500L
    private const val FAST_MS = 100L

    /** A widget that changed, or was touched, is looked at fast for this long after. */
    private const val HOT_MS = 1500L

    /** Home asks for the pictures all the time while it is seen: after this long without it, nobody sees them and none is drawn. */
    private const val UNSEEN_MS = 1000L

    const val IDLE = 0
    const val WAITING = 1
    const val DONE = 2
    const val FAILED = 3

    private val main = Handler(Looper.getMainLooper())

    private class Entry(val view: AppWidgetHostView) {
        var width = 0
        var height = 0
        var bitmap: Bitmap? = null
        var pixels: ByteArray? = null
        var version = 0
        var hash = 0
        var wasDown = false
        var downTime = 0L

        /** Until when it is looked at fast, and when it is looked at next (uptime). */
        var hotUntil = 0L
        var nextAt = 0L

        /** The software canvas could not draw it (hardware bitmaps, ...): it is drawn with the renderer of the GPU. */
        var hardware = false
        var renderer: HardwareRenderer? = null
        var reader: ImageReader? = null
    }

    private val entries = java.util.concurrent.ConcurrentHashMap<Int, Entry>()

    private var host: AppWidgetHost? = null
    private var manager: AppWidgetManager? = null

    @Volatile
    private var state = IDLE

    @Volatile
    private var result = -1

    private var pendingId = -1
    private var pendingProvider: ComponentName? = null

    private var capturing = false

    /** When Home asked for a picture for the last time (uptime). */
    @Volatile
    private var askedAt = 0L

    private val capture = object : Runnable {
        override fun run() {
            val now = SystemClock.uptimeMillis()
            // (another section, or a game, is in front: what is drawn takes from the thread of the touches, and from the game)
            val seen = now - askedAt < UNSEEN_MS
            for (entry in entries.values) {
                if (seen && now >= entry.nextAt) {
                    captureNow(entry)
                }
            }
            if (entries.isNotEmpty()) {
                main.postDelayed(this, if (seen) FAST_MS else CAPTURE_MS)
            } else {
                capturing = false
            }
        }
    }

    // ---- Start and end (the activity) ----

    /** From the activity, once it exists: the host starts to receive the updates of the widgets. */
    fun attach(context: Context) {
        if (host != null) {
            return
        }
        host = AppWidgetHost(context.applicationContext, HOST_ID).also {
            try {
                it.startListening()
            } catch (e: Exception) {
                Log.w(TAG, "The widget host cannot listen", e)
            }
        }
        manager = AppWidgetManager.getInstance(context.applicationContext)
    }

    fun stop() {
        main.removeCallbacksAndMessages(null)
        capturing = false
        try {
            host?.stopListening()
        } catch (e: Exception) {
            Log.w(TAG, "The widget host cannot stop", e)
        }
    }

    // ---- The widgets that can be added ----

    /** One line each: "component TAB label TAB minimum width TAB minimum height (dp) TAB 1 if it needs to be set up". */
    fun providers(context: Context): Array<String> {
        val current = manager ?: AppWidgetManager.getInstance(context).also { manager = it }
        return current.installedProviders
            .filter { it.widgetCategory and AppWidgetProviderInfo.WIDGET_CATEGORY_HOME_SCREEN != 0 }
            .map {
                val label = try {
                    it.loadLabel(context.packageManager)
                } catch (e: Exception) {
                    it.provider.packageName
                }
                it.provider.flattenToShortString() + "\t" + label + "\t" + dp(context, it.minWidth) + "\t" +
                    dp(context, it.minHeight) + "\t" + (if (it.configure != null) "1" else "0")
            }
            .sorted()
            .toTypedArray()
    }

    private fun dp(context: Context, pixels: Int): Int = (pixels / context.resources.displayMetrics.density).toInt()

    /** The preview of a provider as [size] x [size] RGBA bytes (it is fitted, not stretched), or null. */
    fun preview(context: Context, component: String, size: Int): ByteArray? {
        val name = ComponentName.unflattenFromString(component) ?: return null
        val info = manager?.installedProviders?.firstOrNull { it.provider == name } ?: return null
        val drawable = try {
            info.loadPreviewImage(context, 0) ?: info.loadIcon(context, 0)
        } catch (e: Exception) {
            null
        } ?: return null

        val bitmap = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
        val canvas = Canvas(bitmap)
        val ratio = if (drawable.intrinsicWidth > 0 && drawable.intrinsicHeight > 0) {
            drawable.intrinsicWidth.toFloat() / drawable.intrinsicHeight
        } else {
            1f
        }
        val w = if (ratio >= 1f) size else (size * ratio).toInt()
        val h = if (ratio >= 1f) (size / ratio).toInt() else size
        drawable.setBounds((size - w) / 2, (size - h) / 2, (size + w) / 2, (size + h) / 2)
        drawable.draw(canvas)
        return toBytes(bitmap)
    }

    // ---- Adding one ----

    fun addState(): Int = state

    /** The id of the widget when [addState] is [DONE]. */
    fun addResult(): Int = result

    fun addReset() {
        state = IDLE
        result = -1
        pendingId = -1
        pendingProvider = null
    }

    /** Asks the system to bind the widget (the user is asked once), and then to set it up if it needs it. */
    fun addStart(activity: Activity?, component: String): Boolean {
        if (activity != null && (host == null || manager == null)) {
            attach(activity)
        }
        val currentHost = host
        val currentManager = manager
        val name = ComponentName.unflattenFromString(component)
        if (activity == null || currentHost == null || currentManager == null || name == null) {
            fail("The widget cannot be added (activity=${activity != null}, host=${currentHost != null}, manager=${currentManager != null}, component=$component, parsed=${name != null})")
            return false
        }
        if (state == WAITING) {
            return true
        }

        state = WAITING
        result = -1
        pendingProvider = name

        activity.runOnUiThread {
            try {
                val id = currentHost.allocateAppWidgetId()
                pendingId = id
                if (currentManager.bindAppWidgetIdIfAllowed(id, name)) {
                    configureOrFinish(activity, id, name)
                } else {
                    val intent = Intent(AppWidgetManager.ACTION_APPWIDGET_BIND)
                        .putExtra(AppWidgetManager.EXTRA_APPWIDGET_ID, id)
                        .putExtra(AppWidgetManager.EXTRA_APPWIDGET_PROVIDER, name)
                    @Suppress("DEPRECATION")
                    activity.startActivityForResult(intent, REQUEST_BIND)
                }
            } catch (e: Exception) {
                Log.w(TAG, "The widget cannot be added", e)
                release(pendingId)
                fail("The widget cannot be added")
            }
        }
        return true
    }

    private fun configureOrFinish(activity: Activity, id: Int, name: ComponentName) {
        val info = manager?.getAppWidgetInfo(id)
        if (info?.configure != null) {
            try {
                @Suppress("DEPRECATION")
                host?.startAppWidgetConfigureActivityForResult(activity, id, 0, REQUEST_CONFIGURE, null)
                return
            } catch (e: Exception) {
                // a widget whose setup cannot be opened is used as it is
                Log.w(TAG, "The setup of $name cannot be opened", e)
            }
        }
        finish(id)
    }

    private fun finish(id: Int) {
        result = id
        state = DONE
    }

    private fun fail(reason: String) {
        Log.w(TAG, "Widget: $reason")
        state = FAILED
        result = -1
    }

    /** From the activity: true when the result was for a widget. */
    fun onActivityResult(activity: Activity, requestCode: Int, resultCode: Int): Boolean {
        if (requestCode != REQUEST_BIND && requestCode != REQUEST_CONFIGURE) {
            return false
        }

        val id = pendingId
        if (resultCode != Activity.RESULT_OK || id < 0) {
            release(id)
            state = FAILED
            result = -1
            return true
        }

        val name = pendingProvider
        if (requestCode == REQUEST_BIND && name != null) {
            configureOrFinish(activity, id, name)
        } else {
            finish(id)
        }
        return true
    }

    // ---- The widgets that are in the tiles ----

    /**
     * Makes (or finds) the view of a widget and gives it a size in pixels. False when the widget is not there any more
     * (its app was removed): the tile is then of no use.
     */
    fun show(context: Context, container: ViewGroup?, id: Int, width: Int, height: Int): Boolean {
        val currentHost = host ?: return false
        val currentManager = manager ?: return false
        if (container == null || width <= 0 || height <= 0) {
            return false
        }

        val info = currentManager.getAppWidgetInfo(id) ?: return false

        main.post {
            var entry = entries[id]
            if (entry == null) {
                val view = currentHost.createView(context, id, info)
                // The view is part of the layout and is visible for the system (the clocks only tick while they are: an INVISIBLE
                // view stops them), but it is kept out of the screen, so nothing of it is seen and no real touch reaches it
                container.addView(view, FrameLayout.LayoutParams(width, height))
                view.translationX = -(width + 64).toFloat()
                entry = Entry(view)
                entries[id] = entry
            }

            if (entry.width != width || entry.height != height) {
                entry.width = width
                entry.height = height
                entry.bitmap = null

                val density = context.resources.displayMetrics.density
                val options = Bundle().apply {
                    putInt(AppWidgetManager.OPTION_APPWIDGET_MIN_WIDTH, (width / density).toInt())
                    putInt(AppWidgetManager.OPTION_APPWIDGET_MAX_WIDTH, (width / density).toInt())
                    putInt(AppWidgetManager.OPTION_APPWIDGET_MIN_HEIGHT, (height / density).toInt())
                    putInt(AppWidgetManager.OPTION_APPWIDGET_MAX_HEIGHT, (height / density).toInt())
                }
                entry.view.updateAppWidgetOptions(options)
                (entry.view.layoutParams as? FrameLayout.LayoutParams)?.let {
                    it.width = width
                    it.height = height
                    entry.view.layoutParams = it
                }
                entry.view.translationX = -(width + 64).toFloat()
            }

            captureNow(entry)

            if (!capturing) {
                capturing = true
                main.postDelayed(capture, FAST_MS)
            }
        }
        return true
    }

    /** Changes when what the widget shows has changed (0 until it was drawn the first time). */
    fun version(id: Int): Int {
        askedAt = SystemClock.uptimeMillis()
        return synchronized(entries) { entries[id]?.version ?: 0 }
    }

    /** width x height x 4 RGBA bytes of the last drawing, or null. */
    fun pixels(id: Int): ByteArray? = synchronized(entries) { entries[id]?.pixels }

    private fun captureNow(entry: Entry) {
        val w = entry.width
        val h = entry.height
        if (w <= 0 || h <= 0) {
            return
        }

        val view = entry.view
        view.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY))
        view.layout(0, 0, w, h)

        var bitmap = entry.bitmap
        if (bitmap == null || bitmap.width != w || bitmap.height != h) {
            bitmap = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
            entry.bitmap = bitmap
        }

        var drawn = false
        if (!entry.hardware) {
            bitmap.eraseColor(0)
            try {
                // (it is drawn by hand: the view is outside the screen, so the system never shows it)
                view.draw(Canvas(bitmap))
                drawn = true
            } catch (e: Exception) {
                // the pictures that are made for the GPU (hardware bitmaps) cannot be drawn on a software canvas
                Log.w(TAG, "A widget cannot be drawn by the CPU, the GPU will: $e")
                entry.hardware = true
            }
        }
        if (!drawn) {
            if (!drawHardware(entry, bitmap)) {
                return
            }
        }

        // (before the provider sent anything, the host view has nothing in it: that is not a picture to show)
        if (entry.pixels == null && view.childCount == 0) {
            entry.nextAt = SystemClock.uptimeMillis() + FAST_MS
            return
        }

        val bytes = toBytes(bitmap)
        val hash = bytes.contentHashCode()
        val now = SystemClock.uptimeMillis()
        synchronized(entries) {
            if (hash != entry.hash || entry.pixels == null) {
                entry.hash = hash
                entry.pixels = bytes
                entry.version++
                // (it moves: an animation, a list that scrolls... it is looked at fast while it does)
                entry.hotUntil = now + HOT_MS
            }
        }
        entry.nextAt = now + if (now < entry.hotUntil) FAST_MS else CAPTURE_MS
    }

    /** Draws the view with the renderer of the GPU into [target]; false if that is not possible (Android 10 or less, an error). */
    private fun drawHardware(entry: Entry, target: Bitmap): Boolean {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) {
            return false
        }

        val w = entry.width
        val h = entry.height
        try {
            if (entry.renderer == null || entry.reader == null || entry.reader!!.width != w || entry.reader!!.height != h) {
                entry.renderer?.destroy()
                entry.reader?.close()
                entry.reader = ImageReader.newInstance(
                    w, h, PixelFormat.RGBA_8888, 2,
                    HardwareBuffer.USAGE_GPU_SAMPLED_IMAGE or HardwareBuffer.USAGE_GPU_COLOR_OUTPUT,
                )
                entry.renderer = HardwareRenderer().also {
                    it.setSurface(entry.reader!!.surface)
                    it.setOpaque(false)
                }
            }

            val node = RenderNode("widget")
            node.setPosition(0, 0, w, h)
            val canvas = node.beginRecording(w, h)
            try {
                entry.view.draw(canvas)
            } finally {
                node.endRecording()
            }

            val renderer = entry.renderer!!
            renderer.setContentRoot(node)
            renderer.createRenderRequest().setWaitForPresent(true).syncAndDraw()

            val image = entry.reader!!.acquireLatestImage() ?: return false
            try {
                val buffer = image.hardwareBuffer ?: return false
                val wrapped = Bitmap.wrapHardwareBuffer(buffer, null) ?: return false
                val copy = wrapped.copy(Bitmap.Config.ARGB_8888, false)
                Canvas(target).apply {
                    target.eraseColor(0)
                    drawBitmap(copy, 0f, 0f, null)
                }
                copy.recycle()
                wrapped.recycle()
                buffer.close()
            } finally {
                image.close()
            }
            return true
        } catch (e: Exception) {
            Log.w(TAG, "A widget cannot be drawn by the GPU", e)
            return false
        }
    }

    private fun toBytes(bitmap: Bitmap): ByteArray {
        val buffer = ByteBuffer.allocate(bitmap.byteCount)
        bitmap.copyPixelsToBuffer(buffer)
        return buffer.array()
    }

    /** A touch of the native side, with the coordinates inside the widget in pixels: action 0 down, 1 up, 2 move, 3 cancel. */
    fun touch(id: Int, action: Int, x: Float, y: Float) {
        main.post {
            val entry = entries[id] ?: return@post
            val now = SystemClock.uptimeMillis()
            val type = when (action) {
                0 -> MotionEvent.ACTION_DOWN
                1 -> MotionEvent.ACTION_UP
                2 -> MotionEvent.ACTION_MOVE
                else -> MotionEvent.ACTION_CANCEL
            }
            if (type == MotionEvent.ACTION_DOWN) {
                entry.wasDown = true
            } else if (!entry.wasDown) {
                return@post
            }
            if (type == MotionEvent.ACTION_UP || type == MotionEvent.ACTION_CANCEL) {
                entry.wasDown = false
            }

            if (type == MotionEvent.ACTION_DOWN) {
                entry.downTime = now
            }
            // (a gesture is one: the move and the up carry the time of the down, as the real ones do)
            val event = MotionEvent.obtain(entry.downTime, now, type, x, y, 0)
            try {
                entry.view.dispatchTouchEvent(event)
            } catch (e: Exception) {
                Log.w(TAG, "A widget cannot take the touch", e)
            } finally {
                event.recycle()
            }
            // what the touch changes (a list that scrolls, a button that is pressed) is seen fast
            entry.hotUntil = now + HOT_MS
            entry.nextAt = 0L
            if (type != MotionEvent.ACTION_MOVE) {
                main.postDelayed({ captureNow(entry) }, 60)
            }
        }
    }

    /** The widget leaves its tile for good. */
    fun release(id: Int) {
        if (id < 0) {
            return
        }
        main.post {
            entries.remove(id)?.let { dispose(it) }
        }
        try {
            host?.deleteAppWidgetId(id)
        } catch (e: Exception) {
            Log.w(TAG, "The widget $id cannot be deleted", e)
        }
    }

    /** The tile stops showing the widget but keeps it (the page is changed): its view is let go. */
    fun hide(id: Int) {
        main.post {
            entries.remove(id)?.let { dispose(it) }
        }
    }

    private fun dispose(entry: Entry) {
        (entry.view.parent as? ViewGroup)?.removeView(entry.view)
        entry.renderer?.destroy()
        entry.reader?.close()
        entry.renderer = null
        entry.reader = null
    }
}
