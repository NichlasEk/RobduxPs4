package org.robdux.bridge

import android.content.Context
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.provider.OpenableColumns
import java.io.IOException
import java.net.Inet4Address
import java.net.SocketTimeoutException
import java.util.concurrent.Executors
import javax.net.SocketFactory

/** Only sockets bound to the local Wi-Fi or Ethernet interface can contact a PS4. */
@Suppress("DEPRECATION")
private fun Context.localSockets(target: Inet4Address): SocketFactory {
    val cm = getSystemService(ConnectivityManager::class.java)
    for (network in cm.allNetworks) {
        val caps = cm.getNetworkCapabilities(network) ?: continue
        if (!caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) &&
            !caps.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET)) continue
        if (caps.hasTransport(NetworkCapabilities.TRANSPORT_VPN)) continue
        val addresses = cm.getLinkProperties(network)?.linkAddresses ?: continue
        if (addresses.any {
                val local = it.address as? Inet4Address
                local != null && sameLan(local, it.prefixLength, target)
            }
        ) return network.socketFactory
    }
    throw BridgeAbort(Outcome.NETWORK)
}

data class StartReport(
    val console: Console,
    val outcome: Outcome,
    val firmware: Int? = null
)

data class ScreenState(
    val loaded: Boolean = false,
    val consoles: Consoles = Consoles(),
    val bridgeInfo: BridgeInfo = BridgeFile.BUNDLED_INFO,
    val busy: Boolean = false,
    val importing: Boolean = false,
    val importError: Boolean = false,
    val stage: Stage? = null,
    val report: StartReport? = null
)

/** Retained across rotation. All state and observer updates run on the main thread. */
class BridgeSession(private val app: Context) {
    private val worker = Executors.newSingleThreadExecutor()
    private val main = Handler(Looper.getMainLooper())
    private val store = LocalStore(app)
    private var connection: ConnectionScope? = null
    @Volatile private var cachedBridge: BridgeFile? = null
    private var closed = false

    var state = ScreenState()
        private set
    var render: ((ScreenState) -> Unit)? = null

    init {
        worker.execute {
            val list = runCatching { store.load() }.getOrElse { Consoles() }
            val info = runCatching { store.loadActiveBridgeInfo() }.getOrElse { BridgeFile.BUNDLED_INFO }
            main.post {
                if (!closed) update(state.copy(loaded = true, consoles = list, bridgeInfo = info))
            }
        }
    }

    private fun update(next: ScreenState) {
        state = next
        render?.invoke(next)
    }

    fun select(console: Console) {
        if (state.busy || closed) return
        if (state.consoles.selected == console) return
        if (console !in state.consoles.entries) return
        val next = Consoles(state.consoles.entries, console.ip)
        save(next)
    }

    fun save(list: Consoles) {
        if (state.busy || closed) return
        val keepReport = state.report?.takeIf { it.console == list.selected }
        update(state.copy(consoles = list, report = keepReport, importError = false))
        worker.execute {
            runCatching { store.save(list) }
        }
    }

    fun importCustomBridge(uri: Uri) {
        if (state.busy || closed) return
        if (uri.scheme != "content") {
            update(state.copy(importError = true))
            return
        }
        update(state.copy(busy = true, importing = true, importError = false, report = null))
        worker.execute {
            val imported = runCatching {
                val displayName = resolveDisplayName(uri)
                val stream = app.contentResolver.openInputStream(uri) ?: throw IOException()
                val file = stream.use { BridgeFile.readCustom(it, displayName) }
                store.saveCustomBridge(file)
                file
            }.getOrNull()
            main.post {
                if (!closed) {
                    if (imported != null) {
                        cachedBridge = imported
                        update(
                            state.copy(
                                busy = false,
                                importing = false,
                                importError = false,
                                bridgeInfo = imported.info
                            )
                        )
                    } else {
                        update(state.copy(busy = false, importing = false, importError = true))
                    }
                }
            }
        }
    }

    fun resetToBundledBridge() {
        if (state.busy || closed || state.bridgeInfo.isBundled) return
        cachedBridge = null
        update(state.copy(bridgeInfo = BridgeFile.BUNDLED_INFO, importError = false, report = null))
        worker.execute {
            runCatching { store.clearCustomBridge() }
        }
    }

    fun start() {
        if (state.busy || closed) return
        val console = state.consoles.selected ?: return
        val target = privateAddress(console.ip) ?: return

        val scope = ConnectionScope()
        connection = scope
        update(state.copy(busy = true, stage = Stage.CHECKING, report = null, importError = false))

        val timeout = Runnable { scope.abort(Outcome.UNCONFIRMED) }
        main.postDelayed(timeout, 35_000L)

        worker.execute {
            val result = try {
                val bridge = cachedBridge ?: store.readActiveBridge().also { cachedBridge = it }
                val sockets = app.localSockets(target)
                val client = BridgeClient(target, sockets, scope) { current ->
                    main.post {
                        if (!closed && connection === scope) {
                            update(state.copy(stage = current))
                        }
                    }
                }
                client.start(bridge)
            } catch (abort: BridgeAbort) {
                StartResult(abort.outcome)
            } catch (_: WrongBridge) {
                StartResult(Outcome.PAYLOAD_ERROR)
            } catch (_: SocketTimeoutException) {
                StartResult(Outcome.UNREACHABLE)
            } catch (_: IOException) {
                val outcome = try {
                    scope.check()
                    Outcome.UNREACHABLE
                } catch (abort: BridgeAbort) {
                    abort.outcome
                }
                StartResult(outcome)
            } catch (_: Exception) {
                StartResult(Outcome.UNCONFIRMED)
            }

            main.post {
                main.removeCallbacks(timeout)
                connection = null
                if (!closed) {
                    update(
                        state.copy(
                            busy = false,
                            stage = null,
                            report = StartReport(console, result.outcome, result.firmware)
                        )
                    )
                }
            }
        }
    }

    fun cancel() {
        connection?.abort(Outcome.CANCELLED)
    }

    fun close() {
        render = null
        closed = true
        cancel()
        worker.shutdownNow()
        main.removeCallbacksAndMessages(null)
    }

    private fun resolveDisplayName(uri: Uri): String {
        runCatching {
            app.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
                ?.use { cursor ->
                    if (cursor.moveToFirst()) {
                        val name = cursor.getString(0)
                        if (!name.isNullOrBlank()) return name
                    }
                }
        }
        return uri.lastPathSegment?.substringAfterLast('/')?.ifBlank { null } ?: "custom-bridge.bin"
    }
}
