package org.retrobox.retrostation

import android.util.Log
import java.io.ByteArrayOutputStream
import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.net.CookieHandler
import java.net.CookieManager
import java.net.CookiePolicy
import java.net.HttpURLConnection
import java.net.URL
import java.security.SecureRandom
import java.security.cert.X509Certificate
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicInteger
import javax.net.ssl.HostnameVerifier
import javax.net.ssl.HttpsURLConnection
import javax.net.ssl.SSLContext
import javax.net.ssl.TrustManager
import javax.net.ssl.X509TrustManager

/**
 * The network of the native code: what HttpReq does with libcurl on the other platforms.
 *
 * A request is started and then asked about, never waited for: the native side polls it every frame (see
 * es-core/src/HttpReqAndroid.cpp), as it does with the multi handle of libcurl. The data is written to a file
 * (a download) or kept in memory (an answer to read).
 *
 * The rules of HttpReq are kept: at most two redirects, and only to http and https; a certificate is not
 * checked unless the request asks for it; a failed answer carries its body, as the page of an error is the
 * message that is shown.
 */
object HttpClient {
    private const val TAG = "RetroStation"
    private const val MAX_REDIRECTS = 2
    private const val READ_TIMEOUT_MS = 60_000

    const val RUNNING = 0
    const val DONE = 1
    const val FAILED = 2

    private class Request(
        val url: String,
        val postData: ByteArray?,
        val headers: List<String>,
        val userAgent: String,
        val connectTimeoutMs: Int,
        val verifySsl: Boolean,
        val outputPath: String,
    ) {
        @Volatile var state = RUNNING
        @Volatile var status = 0
        @Volatile var position = 0L
        @Volatile var total = -1L
        @Volatile var error = ""
        @Volatile var cancelled = false
        @Volatile var connection: HttpURLConnection? = null
        @Volatile var responseHeaders: List<String> = emptyList()
        @Volatile var body: ByteArray? = null
    }

    private val requests = ConcurrentHashMap<Int, Request>()
    private val nextId = AtomicInteger(1)
    private val pool = Executors.newFixedThreadPool(4) { task -> Thread(task, "http").apply { isDaemon = true } }

    // One for the whole process, in memory: what a server sets in one answer comes back in the next
    private val cookies = CookieManager(null, CookiePolicy.ACCEPT_ORIGINAL_SERVER)

    init {
        CookieHandler.setDefault(cookies)
    }

    private val trustAll: Array<TrustManager> = arrayOf(object : X509TrustManager {
        override fun checkClientTrusted(chain: Array<X509Certificate>, authType: String) {}
        override fun checkServerTrusted(chain: Array<X509Certificate>, authType: String) {}
        override fun getAcceptedIssuers(): Array<X509Certificate> = emptyArray()
    })

    private val unverifiedSocketFactory by lazy {
        SSLContext.getInstance("TLS").apply { init(null, trustAll, SecureRandom()) }.socketFactory
    }

    private val anyHost = HostnameVerifier { _, _ -> true }

    @JvmStatic
    fun start(
        url: String,
        postData: ByteArray?,
        headers: Array<String>,
        userAgent: String,
        connectTimeoutMs: Int,
        verifySsl: Boolean,
        outputPath: String,
    ): Int {
        val id = nextId.getAndIncrement()
        val request = Request(url, postData, headers.toList(), userAgent, connectTimeoutMs, verifySsl, outputPath)
        requests[id] = request
        pool.execute { perform(request) }
        return id
    }

    /** [state, HTTP status, bytes so far, bytes in all (-1 when not known)] */
    @JvmStatic
    fun poll(id: Int): LongArray {
        val request = requests[id] ?: return longArrayOf(FAILED.toLong(), 0, 0, -1)
        return longArrayOf(request.state.toLong(), request.status.toLong(), request.position, request.total)
    }

    @JvmStatic
    fun error(id: Int): String = requests[id]?.error ?: "unknown request"

    /** "Name<TAB>value" lines */
    @JvmStatic
    fun headers(id: Int): Array<String> = requests[id]?.responseHeaders?.toTypedArray() ?: emptyArray()

    /** The body when it is kept in memory (the answer of the server, an error page included) */
    @JvmStatic
    fun body(id: Int): ByteArray? = requests[id]?.body

    /** Lets go of the request; it is stopped when it is still running */
    @JvmStatic
    fun release(id: Int) {
        val request = requests.remove(id) ?: return
        request.cancelled = true
        request.connection?.disconnect() // (a thread that waits for the server is free for the next one)
    }

    @JvmStatic
    fun resetCookies() {
        cookies.cookieStore.removeAll()
    }

    private fun perform(request: Request) {
        try {
            run(request)
        } catch (e: IOException) {
            request.error = e.message ?: e.javaClass.simpleName
            request.state = FAILED
        } catch (e: RuntimeException) {
            // (a url that is not one, a header that has no name...)
            Log.e(TAG, "HttpClient: ${request.url}", e)
            request.error = e.message ?: e.javaClass.simpleName
            request.state = FAILED
        }
    }

    private fun run(request: Request) {
        var url = URL(request.url)
        var post = request.postData
        var redirects = 0

        while (true) {
            val connection = url.openConnection() as HttpURLConnection
            request.connection = connection
            try {
                if (request.cancelled) return // (while it waited for a thread, or between two redirects)
                prepare(connection, request, post)

                val code = connection.responseCode
                val location = connection.getHeaderField("Location")

                if (code in intArrayOf(301, 302, 303, 307, 308) && location != null) {
                    if (redirects++ >= MAX_REDIRECTS) {
                        throw IOException("Too many redirects")
                    }

                    val next = URL(url, location)
                    if (next.protocol != "http" && next.protocol != "https") {
                        throw IOException("Redirect to ${next.protocol} is not allowed")
                    }

                    // as libcurl does: a POST goes on as a GET after 301, 302 and 303
                    if (code != 307 && code != 308) {
                        post = null
                    }
                    url = next
                    continue
                }

                read(connection, code, request)
                return
            } finally {
                request.connection = null
                connection.disconnect()
            }
        }
    }

    private fun prepare(connection: HttpURLConnection, request: Request, post: ByteArray?) {
        connection.instanceFollowRedirects = false
        connection.connectTimeout = request.connectTimeoutMs
        connection.readTimeout = READ_TIMEOUT_MS

        if (request.userAgent.isNotEmpty()) {
            connection.setRequestProperty("User-Agent", request.userAgent)
        }

        var hasContentType = false
        for (line in request.headers) {
            val colon = line.indexOf(':')
            if (colon <= 0) {
                continue
            }
            val name = line.substring(0, colon).trim()
            connection.setRequestProperty(name, line.substring(colon + 1).trim())
            if (name.equals("Content-Type", ignoreCase = true)) {
                hasContentType = true
            }
        }

        if (connection is HttpsURLConnection && !request.verifySsl) {
            connection.sslSocketFactory = unverifiedSocketFactory
            connection.hostnameVerifier = anyHost
        }

        if (post != null) {
            connection.requestMethod = "POST"
            connection.doOutput = true
            connection.setFixedLengthStreamingMode(post.size)
            if (!hasContentType) {
                connection.setRequestProperty("Content-Type", "application/x-www-form-urlencoded")
            }
            connection.outputStream.use { it.write(post) }
        }
    }

    private fun read(connection: HttpURLConnection, code: Int, request: Request) {
        request.status = code
        request.total = connection.contentLengthLong

        request.responseHeaders = connection.headerFields
            .filterKeys { it != null }
            .flatMap { (name, values) -> values.map { "$name\t$it" } }

        val ok = code in 200..299
        val stream = (if (ok) connection.inputStream else connection.errorStream)

        // a download goes to its file; anything else (and the page of an error) stays in memory
        val file = if (ok && request.outputPath.isNotEmpty()) File(request.outputPath) else null
        val memory = if (file == null) ByteArrayOutputStream() else null

        if (stream != null) {
            val out = if (file != null) FileOutputStream(file) else memory!!
            try {
                val buffer = ByteArray(64 * 1024)
                while (!request.cancelled) {
                    val count = stream.read(buffer)
                    if (count < 0) {
                        break
                    }
                    out.write(buffer, 0, count)
                    request.position += count
                }
            } finally {
                out.close()
                stream.close()
            }
        }

        if (request.cancelled) {
            return
        }

        request.body = memory?.toByteArray()
        request.state = DONE
    }
}
