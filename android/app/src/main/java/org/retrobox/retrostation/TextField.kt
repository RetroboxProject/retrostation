package org.retrobox.retrostation

import android.content.Context
import android.graphics.Canvas
import android.graphics.Rect
import android.graphics.Typeface
import android.text.Editable
import android.text.InputType
import android.text.TextWatcher
import android.util.TypedValue
import android.view.ContextThemeWrapper
import android.view.Gravity
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.WindowInsets
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputMethodManager
import android.widget.EditText
import android.widget.RelativeLayout
import org.libsdl.app.SDLActivity
import org.libsdl.app.SDLControllerManager
import kotlin.math.roundToInt

/**
 * A text field of Android, over the one that the frontend draws while it is written in. All that Android does with a text is
 * then its own: the selection with its handles, the menu to cut, copy and paste, the undo, and what the keyboard deletes.
 *
 * The native thread asks for it, says where it goes and takes the text; the view is only touched in the UI thread.
 */
object TextField {
    /** There is none, or the user is done with it (the keyboard was closed). */
    private const val CLOSED = 0

    /** Asked for, but not on the screen yet. */
    private const val COMING = 1
    private const val SHOWN = 2

    @Volatile
    private var state = CLOSED

    @Volatile
    private var written = ""

    private var field: Field? = null

    fun state(): Int = state

    fun text(): String = written

    fun show(station: StationActivity?, text: String, multiline: Boolean, font: String, color: Int) {
        written = text
        val layout = station?.widgetContainer() ?: return
        state = COMING
        station.runOnUiThread {
            remove(station)
            field = Field(station, multiline, font, color).also {
                layout.addView(it, RelativeLayout.LayoutParams(1, 1)) // (where it goes comes later: see place)
                it.open()
            }
        }
    }

    /** Where it goes and how large the letters are, as parts of the width and the height of the screen (0 to 1). */
    fun place(station: StationActivity?, x: Float, y: Float, width: Float, height: Float, letters: Float) {
        station?.runOnUiThread {
            val layout = station.widgetContainer() ?: return@runOnUiThread
            field?.setTextSize(TypedValue.COMPLEX_UNIT_PX, letters * layout.height)
            field?.layoutParams = RelativeLayout.LayoutParams((width * layout.width).roundToInt(), (height * layout.height).roundToInt()).apply {
                leftMargin = (x * layout.width).roundToInt()
                topMargin = (y * layout.height).roundToInt()
            }
        }
    }

    fun hide(station: StationActivity?) {
        state = CLOSED
        station?.runOnUiThread { remove(station) }
    }

    private fun remove(station: StationActivity) {
        val old = field ?: return
        field = null
        old.keyboards.hideSoftInputFromWindow(old.windowToken, 0)
        station.widgetContainer()?.removeView(old)
        station.focusFrontend()
    }

    // (the theme is for the handles and the menu: the one of the activity is older than them)
    private class Field(context: Context, multiline: Boolean, font: String, color: Int) :
        EditText(ContextThemeWrapper(context, android.R.style.Theme_DeviceDefault)) {

        val keyboards: InputMethodManager = context.getSystemService(InputMethodManager::class.java)

        /** The keyboard came: that it goes is then the end (with a keyboard of keys it may never come). */
        private var keyboardSeen = false

        init {
            background = null
            minimumHeight = 0
            includeFontPadding = false
            setPadding(0, 0, 0, 0)
            gravity = if (multiline) Gravity.TOP else Gravity.CENTER_VERTICAL
            importantForAutofill = IMPORTANT_FOR_AUTOFILL_NO

            // (what is written are names, keys and addresses: nothing to correct)
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS or
                (if (multiline) InputType.TYPE_TEXT_FLAG_MULTI_LINE else 0)
            imeOptions = EditorInfo.IME_ACTION_DONE or EditorInfo.IME_FLAG_NO_EXTRACT_UI or EditorInfo.IME_FLAG_NO_FULLSCREEN

            typeface = runCatching { Typeface.createFromFile(font) }.getOrDefault(Typeface.DEFAULT)
            setTextColor(color)
            textCursorDrawable?.setTint(color)
            setText(written)
            setSelection(length())

            addTextChangedListener(object : TextWatcher {
                override fun beforeTextChanged(text: CharSequence, start: Int, count: Int, after: Int) = Unit
                override fun onTextChanged(text: CharSequence, start: Int, before: Int, count: Int) = Unit
                override fun afterTextChanged(text: Editable) {
                    if (field === this@Field) written = text.toString()
                }
            })

            setOnEditorActionListener { _, _, _ ->
                if (!multiline) done()
                !multiline
            }
        }

        fun open() {
            post {
                requestFocus()
                keyboards.showSoftInput(this, 0)
                watchKeyboard()
            }
        }

        /** Some keyboards are closed with a key of their own, and nothing tells it. */
        private fun watchKeyboard() {
            if (field !== this) return

            val visible = rootWindowInsets?.isVisible(WindowInsets.Type.ime()) == true
            if (keyboardSeen && !visible) done()
            keyboardSeen = visible
            postDelayed(::watchKeyboard, 200)
        }

        private fun done() {
            if (field === this) state = CLOSED // (the frontend takes the text, and hides it)
        }

        override fun onDraw(canvas: Canvas) {
            super.onDraw(canvas)
            if (field === this && state == COMING && width > 1) state = SHOWN
        }

        override fun onFocusChanged(focused: Boolean, direction: Int, previous: Rect?) {
            super.onFocusChanged(focused, direction, previous)
            if (!focused) done()
        }

        /** The back button closes the keyboard (or only the menu of the selection: Android answers it then). */
        override fun onKeyPreIme(keyCode: Int, event: KeyEvent): Boolean {
            if (super.onKeyPreIme(keyCode, event)) return true
            if (event.action == KeyEvent.ACTION_UP && (keyCode == KeyEvent.KEYCODE_BACK || keyCode == KeyEvent.KEYCODE_ESCAPE)) done()
            return false
        }

        // The pads go on being for the frontend: what has the focus would take them

        override fun dispatchKeyEvent(event: KeyEvent): Boolean =
            if (SDLControllerManager.isDeviceSDLJoystick(event.deviceId)) SDLActivity.handleKeyEvent(this, event.keyCode, event, null)
            else super.dispatchKeyEvent(event)

        override fun dispatchGenericMotionEvent(event: MotionEvent): Boolean =
            if (event.isFromSource(InputDevice.SOURCE_JOYSTICK)) SDLControllerManager.handleJoystickMotionEvent(event)
            else super.dispatchGenericMotionEvent(event)
    }
}
