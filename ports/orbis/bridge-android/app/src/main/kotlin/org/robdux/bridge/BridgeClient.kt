package org.robdux.bridge

import java.io.BufferedInputStream
import java.io.EOFException
import java.io.IOException
import java.io.InputStream
import java.net.Inet4Address
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.Socket
import java.nio.ByteBuffer
import java.nio.ByteOrder
import javax.net.SocketFactory

enum class Stage { CHECKING, SENDING, CONFIRMING }

enum class Outcome {
    ACTIVE,
    ALREADY_ACTIVE,
    UNREACHABLE,
    UNCONFIRMED,
    NETWORK,
    CANCELLED,
    PAYLOAD_ERROR
}

data class StartResult(
    val outcome: Outcome,
    val firmware: Int? = null
)

class BridgeAbort(val outcome: Outcome) : IOException()

/** Closing active sockets immediately interrupts any blocked connect, read or write. */
class ConnectionScope {
    private val sockets = mutableSetOf<Socket>()
    @Volatile private var aborted: Outcome? = null

    @Synchronized
    fun abort(outcome: Outcome) {
        if (aborted == null) aborted = outcome
        sockets.forEach { runCatching { it.close() } }
    }

    fun check() {
        aborted?.let { throw BridgeAbort(it) }
    }

    fun sleep(millis: Long) {
        val end = System.nanoTime() + millis * 1_000_000L
        while (true) {
            check()
            val remaining = (end - System.nanoTime()) / 1_000_000L
            if (remaining <= 0L) return
            try {
                Thread.sleep(minOf(remaining, 50L))
            } catch (_: InterruptedException) {
                check()
                return
            }
        }
    }

    fun <T> connect(
        factory: SocketFactory,
        address: InetAddress,
        port: Int,
        connectTimeoutMs: Int,
        readTimeoutMs: Int,
        block: (Socket) -> T
    ): T = factory.createSocket().use { socket ->
        synchronized(this) {
            check()
            sockets.add(socket)
        }
        try {
            socket.soTimeout = readTimeoutMs
            socket.connect(InetSocketAddress(address, port), connectTimeoutMs)
            block(socket)
        } finally {
            synchronized(this) { sockets.remove(socket) }
        }
    }
}

/**
 * Starts and verifies the exact Robdux ABI bridge v6 on a single PS4.
 *
 * 1. Never sends an empty probe to BinLoader (port 9090).
 * 2. Checks debugger port 744 first so a running bridge is never double-loaded.
 * 3. Confirms the exact Robdux v6 kernel hooks read-only via CMD_KERN_BASE + CMD_KERN_READ
 *    (slots 0, 257, 263, 264) — never writes to kernel memory.
 */
class BridgeClient(
    private val address: InetAddress,
    private val factory: SocketFactory,
    private val scope: ConnectionScope,
    private val binLoaderPort: Int = BINLOADER_PORT,
    private val debugPort: Int = DEBUG_PORT,
    private val confirmTimeoutMs: Long = 15_000L,
    private val pollIntervalMs: Long = 350L,
    private val stage: (Stage) -> Unit = {}
) {
    companion object {
        const val BINLOADER_PORT = 9090
        const val DEBUG_PORT = 744

        private const val PACKET_MAGIC = 0xFFAABBCC.toInt()
        private const val STATUS_SUCCESS = 0x80000000.toInt()
        private const val CMD_VERSION = 0xBD000001.toInt()
        private const val CMD_FIRMWARE = 0xBD000500.toInt()
        private const val CMD_BRANDING = 0xBD000501.toInt()
        private const val CMD_PLATFORM = 0xBD000502.toInt()
        private const val CMD_KERN_BASE = 0xBDCC0001.toInt()
        private const val CMD_KERN_READ = 0xBDCC0002.toInt()

        private const val EXPECTED_V6_BRANDING = "ps4debug-NG by Pharaoh2k v1.3.5"
        private const val EXPECTED_CUSTOM_BRANDING = "ps4debug-NG"
        private const val SYSENT_SIZE = 0x30
        private const val KERNEL_BASE_MIN = -0x80000000L // 0xFFFFFFFF80000000 unsigned

        /** Complete sysents table offsets from ps4debug-NG v1.3.5 ksdk.c. */
        val FW_SYSENT_OFFSETS: Map<Int, Long> = mapOf(
            505 to 0x107C610L, 507 to 0x107C610L,
            671 to 0x111E000L, 672 to 0x111E000L,
            700 to 0x1125660L, 701 to 0x1125660L, 702 to 0x1125660L,
            750 to 0x1122340L, 751 to 0x1122340L, 755 to 0x1122340L,
            800 to 0x10FC4D0L, 801 to 0x10FC4D0L, 803 to 0x10FC4D0L,
            850 to 0x10FC5C0L, 852 to 0x10FC5C0L,
            900 to 0x1100310L,
            903 to 0x10FC310L, 904 to 0x10FC310L,
            950 to 0x10F92F0L, 951 to 0x10F92F0L, 960 to 0x10F92F0L,
            1000 to 0x1102D90L, 1001 to 0x1102D90L, 1002 to 0x1102D90L,
            1050 to 0x11029C0L, 1051 to 0x11029C0L, 1070 to 0x11029C0L, 1071 to 0x11029C0L,
            1100 to 0x1101760L, 1102 to 0x1101760L,
            1150 to 0x1102B70L, 1152 to 0x1102B70L,
            1200 to 0x1102B70L, 1202 to 0x1102B70L,
            1250 to 0x1102B70L, 1252 to 0x1102B70L,
            1300 to 0x1102B70L, 1302 to 0x1102B70L, 1304 to 0x1102B70L,
            1350 to 0x1102B70L, 1352 to 0x1102B70L,
            1400 to 0x1102B70L, 1402 to 0x1102B70L, 1404 to 0x1102B70L, 1405 to 0x1102B70L
        )
    }

    private enum class ProbeState { CLOSED, VERIFIED, MISMATCH }
    private data class ProbeResult(val state: ProbeState, val firmware: Int? = null)

    fun start(bridge: BridgeFile): StartResult {
        val requireExactV6 = bridge.info.isBundled
        scope.check()
        stage(Stage.CHECKING)
        when (val existing = probeDebugPort(requireExactV6)) {
            else -> when (existing.state) {
                ProbeState.VERIFIED -> return StartResult(Outcome.ALREADY_ACTIVE, existing.firmware)
                ProbeState.MISMATCH -> return StartResult(Outcome.UNCONFIRMED, existing.firmware)
                ProbeState.CLOSED -> Unit
            }
        }

        scope.check()
        stage(Stage.SENDING)
        val sent = sendToBinLoader(bridge)
        if (!sent) return StartResult(Outcome.UNREACHABLE)

        scope.check()
        stage(Stage.CONFIRMING)
        val deadline = System.nanoTime() + confirmTimeoutMs * 1_000_000L
        while (System.nanoTime() < deadline) {
            scope.check()
            val probe = probeDebugPort(requireExactV6)
            when (probe.state) {
                ProbeState.VERIFIED -> return StartResult(Outcome.ACTIVE, probe.firmware)
                ProbeState.MISMATCH -> return StartResult(Outcome.UNCONFIRMED, probe.firmware)
                ProbeState.CLOSED -> scope.sleep(pollIntervalMs)
            }
        }
        return StartResult(Outcome.UNCONFIRMED)
    }

    private fun sendToBinLoader(bridge: BridgeFile): Boolean {
        var connected = false
        return try {
            scope.connect(factory, address, binLoaderPort, connectTimeoutMs = 5_000, readTimeoutMs = 15_000) { socket ->
                connected = true
                val out = socket.getOutputStream()
                bridge.copyTo(out)
                out.flush()
                runCatching { socket.shutdownOutput() }
            }
            true
        } catch (abort: BridgeAbort) {
            throw abort
        } catch (_: IOException) {
            scope.check()
            if (connected) throw BridgeAbort(Outcome.UNCONFIRMED)
            false
        }
    }

    private fun probeDebugPort(requireExactV6: Boolean): ProbeResult {
        var connected = false
        return try {
            scope.connect(factory, address, debugPort, connectTimeoutMs = 1_500, readTimeoutMs = 4_000) { socket ->
                connected = true
                verifyBridge(socket, requireExactV6)
            }
        } catch (abort: BridgeAbort) {
            throw abort
        } catch (_: IOException) {
            scope.check()
            if (connected) ProbeResult(ProbeState.MISMATCH) else ProbeResult(ProbeState.CLOSED)
        }
    }

    private fun verifyBridge(socket: Socket, requireExactV6: Boolean): ProbeResult {
        val input = BufferedInputStream(socket.getInputStream())
        val output = socket.getOutputStream()

        fun sendPacket(cmd: Int, body: ByteArray = ByteArray(0)) {
            scope.check()
            val header = ByteBuffer.allocate(12 + body.size).order(ByteOrder.LITTLE_ENDIAN)
            header.putInt(PACKET_MAGIC)
            header.putInt(cmd)
            header.putInt(body.size)
            header.put(body)
            output.write(header.array())
            output.flush()
        }

        fun readExact(size: Int): ByteArray {
            val buf = ByteArray(size)
            var offset = 0
            while (offset < size) {
                scope.check()
                val n = input.read(buf, offset, size - offset)
                if (n <= 0) throw EOFException("Debugger disconnected")
                offset += n
            }
            return buf
        }

        fun readU16(): Int = ByteBuffer.wrap(readExact(2)).order(ByteOrder.LITTLE_ENDIAN).short.toInt() and 0xFFFF
        fun readU32(): Int = ByteBuffer.wrap(readExact(4)).order(ByteOrder.LITTLE_ENDIAN).int
        fun readI64(): Long = ByteBuffer.wrap(readExact(8)).order(ByteOrder.LITTLE_ENDIAN).long

        fun expectStatus() {
            if (readU32() != STATUS_SUCCESS) throw IOException("Non-success debugger status")
        }

        fun readText(cmd: Int): String {
            sendPacket(cmd)
            val len = readU32()
            if (len < 0 || len > 4096) throw IOException("Invalid debugger string length")
            return String(readExact(len), Charsets.UTF_8)
        }

        // 1. Version, branding, firmware, platform
        readText(CMD_VERSION)
        val branding = readText(CMD_BRANDING)
        sendPacket(CMD_FIRMWARE)
        val firmware = readU16()
        sendPacket(CMD_PLATFORM)
        readU16()

        val expectedBranding = if (requireExactV6) EXPECTED_V6_BRANDING else EXPECTED_CUSTOM_BRANDING
        if (!branding.contains(expectedBranding)) {
            return ProbeResult(ProbeState.MISMATCH, firmware)
        }
        val sysentOffset = FW_SYSENT_OFFSETS[firmware]
            ?: return ProbeResult(ProbeState.MISMATCH, firmware)

        // 2. Kernel base
        sendPacket(CMD_KERN_BASE)
        expectStatus()
        val kbase = readI64()
        if (kbase.toULong() < KERNEL_BASE_MIN.toULong()) {
            return ProbeResult(ProbeState.MISMATCH, firmware)
        }
        val sysentBase = kbase + sysentOffset

        // 3. Read-only sysent checks for slots 0, 257, 263, 264
        fun readSysent(slot: Int): Sysent {
            val addr = sysentBase + slot.toLong() * SYSENT_SIZE
            val body = ByteBuffer.allocate(12).order(ByteOrder.LITTLE_ENDIAN)
                .putLong(addr)
                .putInt(SYSENT_SIZE)
                .array()
            sendPacket(CMD_KERN_READ, body)
            expectStatus()
            val raw = ByteBuffer.wrap(readExact(SYSENT_SIZE)).order(ByteOrder.LITTLE_ENDIAN)
            return Sysent(
                syNarg = raw.getInt(0x00),
                syCall = raw.getLong(0x08),
                syAuevent = raw.getShort(0x10).toInt() and 0xFFFF,
                syFlags = raw.getInt(0x28),
                syThrcnt = raw.getInt(0x2C)
            )
        }

        val slot0 = readSysent(0)
        val slot257 = readSysent(257)
        val slot263 = readSysent(263)
        val slot264 = readSysent(264)

        val nosys = slot0.syCall
        val validNosys = nosys != 0L && nosys.toULong() >= kbase.toULong()
        val slot257Ok = slot257.syNarg == 8 && slot257.syThrcnt == 1 &&
            slot257.syCall != 0L && slot257.syCall != nosys
        val slot263Ok = slot263.syNarg == 8 && slot263.syThrcnt == 1 &&
            slot263.syCall != 0L && slot263.syCall != nosys &&
            slot263.syAuevent == 0 && slot263.syFlags == 0
        val slot264Ok = slot264.syNarg == 2 && slot264.syThrcnt == 1 &&
            slot264.syCall != 0L && slot264.syCall != nosys &&
            slot264.syAuevent == 0 && slot264.syFlags == 0

        return if (validNosys && slot257Ok && slot263Ok && slot264Ok) {
            ProbeResult(ProbeState.VERIFIED, firmware)
        } else {
            ProbeResult(ProbeState.MISMATCH, firmware)
        }
    }

    private data class Sysent(
        val syNarg: Int,
        val syCall: Long,
        val syAuevent: Int,
        val syFlags: Int,
        val syThrcnt: Int
    )
}
