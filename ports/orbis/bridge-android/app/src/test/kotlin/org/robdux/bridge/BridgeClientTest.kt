package org.robdux.bridge

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.DataInputStream
import java.io.File
import java.net.InetAddress
import java.net.ServerSocket
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicInteger
import javax.net.SocketFactory

class BridgeClientTest {
    private val loopback: InetAddress = InetAddress.getByName("127.0.0.1")

    private fun loadBundledBridge(): BridgeFile {
        val candidates = listOf(
            File("src/main/assets/${BridgeFile.ASSET_NAME}"),
            File("app/src/main/assets/${BridgeFile.ASSET_NAME}")
        )
        val file = candidates.firstOrNull { it.isFile }
            ?: error("Bundled bridge asset not found for test")
        return file.inputStream().use { BridgeFile.read(it) }
    }

    private fun unusedPort(): Int = ServerSocket(0, 1, loopback).use { it.localPort }

    @Test
    fun cleanStartSendsPayloadOnceAndConfirmsV6Hooks() {
        val bridge = loadBundledBridge()
        val binLoader = ServerSocket(0, 1, loopback)
        val debugPort = unusedPort()
        val bytesReceived = AtomicInteger(0)
        val debugReady = CountDownLatch(1)
        var mockDebug: ServerSocket? = null

        val binThread = Thread {
            binLoader.accept().use { client ->
                val buf = ByteArray(65536)
                val input = client.getInputStream()
                var total = 0
                while (true) {
                    val n = input.read(buf)
                    if (n <= 0) break
                    total += n
                }
                bytesReceived.set(total)
            }
            mockDebug = startMockDebugger(
                port = debugPort,
                firmware = 960,
                branding = "ps4debug-NG by Pharaoh2k v1.3.5",
                robduxHooksInstalled = true
            )
            debugReady.countDown()
        }
        binThread.start()

        try {
            val stages = mutableListOf<Stage>()
            val client = BridgeClient(
                address = loopback,
                factory = SocketFactory.getDefault(),
                scope = ConnectionScope(),
                binLoaderPort = binLoader.localPort,
                debugPort = debugPort,
                confirmTimeoutMs = 5_000L,
                pollIntervalMs = 50L,
                stage = { stages += it }
            )
            val result = client.start(bridge)
            assertTrue(debugReady.await(3, TimeUnit.SECONDS))
            assertEquals(Outcome.ACTIVE, result.outcome)
            assertEquals(960, result.firmware)
            assertEquals(BridgeFile.SIZE, bytesReceived.get())
            assertEquals(listOf(Stage.CHECKING, Stage.SENDING, Stage.CONFIRMING), stages)
        } finally {
            runCatching { binLoader.close() }
            runCatching { mockDebug?.close() }
            binThread.join(2_000)
        }
    }

    @Test
    fun alreadyActiveSkipsBinLoaderAndConfirms() {
        val bridge = loadBundledBridge()
        val binLoaderTouched = AtomicBoolean(false)
        val binLoader = ServerSocket(0, 1, loopback)
        val binThread = Thread {
            runCatching {
                binLoader.accept().use { binLoaderTouched.set(true) }
            }
        }
        binThread.start()

        val debugPort = unusedPort()
        val mockDebug = startMockDebugger(
            port = debugPort,
            firmware = 1352,
            branding = "ps4debug-NG by Pharaoh2k v1.3.5",
            robduxHooksInstalled = true
        )

        try {
            val client = BridgeClient(
                address = loopback,
                factory = SocketFactory.getDefault(),
                scope = ConnectionScope(),
                binLoaderPort = binLoader.localPort,
                debugPort = debugPort
            )
            val result = client.start(bridge)
            assertEquals(Outcome.ALREADY_ACTIVE, result.outcome)
            assertEquals(1352, result.firmware)
            assertFalse("BinLoader must never be contacted when bridge is already active", binLoaderTouched.get())
        } finally {
            runCatching { binLoader.close() }
            runCatching { mockDebug.close() }
            binThread.join(1_000)
        }
    }

    @Test
    fun stockPs4debugWithoutRobduxHooksReturnsUnconfirmedAndDoesNotDoubleLoad() {
        val bridge = loadBundledBridge()
        val binLoaderTouched = AtomicBoolean(false)
        val binLoader = ServerSocket(0, 1, loopback)
        val binThread = Thread {
            runCatching {
                binLoader.accept().use { binLoaderTouched.set(true) }
            }
        }
        binThread.start()

        val debugPort = unusedPort()
        val mockDebug = startMockDebugger(
            port = debugPort,
            firmware = 960,
            branding = "ps4debug-NG by Pharaoh2k v1.3.5",
            robduxHooksInstalled = false
        )

        try {
            val client = BridgeClient(
                address = loopback,
                factory = SocketFactory.getDefault(),
                scope = ConnectionScope(),
                binLoaderPort = binLoader.localPort,
                debugPort = debugPort
            )
            val result = client.start(bridge)
            assertEquals(Outcome.UNCONFIRMED, result.outcome)
            assertFalse("Must refuse double-load when port 744 is already occupied", binLoaderTouched.get())
        } finally {
            runCatching { binLoader.close() }
            runCatching { mockDebug.close() }
            binThread.join(1_000)
        }
    }

    @Test
    fun closedBinLoaderReturnsUnreachable() {
        val bridge = loadBundledBridge()
        val client = BridgeClient(
            address = loopback,
            factory = SocketFactory.getDefault(),
            scope = ConnectionScope(),
            binLoaderPort = unusedPort(),
            debugPort = unusedPort()
        )
        val result = client.start(bridge)
        assertEquals(Outcome.UNREACHABLE, result.outcome)
    }

    @Test
    fun sentPayloadWithoutDebugPortOpeningReturnsUnconfirmed() {
        val bridge = loadBundledBridge()
        val binLoader = ServerSocket(0, 1, loopback)
        val binThread = Thread {
            runCatching {
                binLoader.accept().use { client ->
                    client.getInputStream().readBytes()
                }
            }
        }
        binThread.start()

        try {
            val client = BridgeClient(
                address = loopback,
                factory = SocketFactory.getDefault(),
                scope = ConnectionScope(),
                binLoaderPort = binLoader.localPort,
                debugPort = unusedPort(),
                confirmTimeoutMs = 350L,
                pollIntervalMs = 50L
            )
            val result = client.start(bridge)
            assertEquals(Outcome.UNCONFIRMED, result.outcome)
        } finally {
            runCatching { binLoader.close() }
            binThread.join(2_000)
        }
    }

    @Test
    fun customBridgeSupportsFutureBrandingWhileRequiringRobduxKernelHooks() {
        val customPayload = ByteArray(16 * 1024) { 0x42 }
        val customBridge = BridgeFile.readCustom(customPayload.inputStream(), "robdux-bridge-v7.bin")
        assertFalse(customBridge.info.isBundled)
        assertEquals("robdux-bridge-v7.bin", customBridge.info.displayName)
        assertEquals(16 * 1024, customBridge.info.size)

        val debugPort = unusedPort()
        val mockDebug = startMockDebugger(
            port = debugPort,
            firmware = 1352,
            branding = "ps4debug-NG by Pharaoh2k v1.4.0",
            robduxHooksInstalled = true
        )
        try {
            val client = BridgeClient(
                address = loopback,
                factory = SocketFactory.getDefault(),
                scope = ConnectionScope(),
                binLoaderPort = unusedPort(),
                debugPort = debugPort
            )
            val result = client.start(customBridge)
            assertEquals(Outcome.ALREADY_ACTIVE, result.outcome)
            assertEquals(1352, result.firmware)
        } finally {
            runCatching { mockDebug.close() }
        }
    }

    @Test(expected = WrongBridge::class)
    fun customBridgeRejectsTooSmallFile() {
        BridgeFile.readCustom(ByteArray(128).inputStream(), "tiny.bin")
    }

    private fun startMockDebugger(
        port: Int,
        firmware: Int,
        branding: String,
        robduxHooksInstalled: Boolean
    ): ServerSocket {
        val server = ServerSocket(port, 4, loopback)
        val kbase = -0x7F000000L // 0xFFFFFFFF81000000
        val sysentOffset = BridgeClient.FW_SYSENT_OFFSETS[firmware]!!
        val sysentBase = kbase + sysentOffset
        val nosysAddr = kbase + 0x28BB50L

        Thread {
            while (!server.isClosed) {
                val socket = runCatching { server.accept() }.getOrNull() ?: break
                Thread {
                    runCatching {
                        socket.use { s ->
                            val input = DataInputStream(s.getInputStream())
                            val output = s.getOutputStream()
                            while (true) {
                                val header = ByteArray(12)
                                input.readFully(header)
                                val hb = ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN)
                                val magic = hb.int
                                val cmd = hb.int
                                val len = hb.int
                                if (magic != 0xFFAABBCC.toInt()) break
                                val body = ByteArray(len)
                                if (len > 0) input.readFully(body)

                                when (cmd) {
                                    0xBD000001.toInt() -> writeText(output, "1.3.5")
                                    0xBD000501.toInt() -> writeText(output, branding)
                                    0xBD000500.toInt() -> writeU16(output, firmware)
                                    0xBD000502.toInt() -> writeU16(output, 1)
                                    0xBDCC0001.toInt() -> {
                                        val resp = ByteBuffer.allocate(12).order(ByteOrder.LITTLE_ENDIAN)
                                            .putInt(0x80000000.toInt())
                                            .putLong(kbase)
                                            .array()
                                        output.write(resp)
                                        output.flush()
                                    }
                                    0xBDCC0002.toInt() -> {
                                        val req = ByteBuffer.wrap(body).order(ByteOrder.LITTLE_ENDIAN)
                                        val addr = req.long
                                        val slot = ((addr - sysentBase) / 0x30L).toInt()
                                        val sysent = buildSysent(slot, kbase, nosysAddr, robduxHooksInstalled)
                                        val resp = ByteBuffer.allocate(4 + sysent.size).order(ByteOrder.LITTLE_ENDIAN)
                                            .putInt(0x80000000.toInt())
                                            .put(sysent)
                                            .array()
                                        output.write(resp)
                                        output.flush()
                                    }
                                    else -> break
                                }
                            }
                        }
                    }
                }.start()
            }
        }.start()
        return server
    }

    private fun writeText(output: java.io.OutputStream, text: String) {
        val bytes = text.toByteArray(Charsets.UTF_8)
        val buf = ByteBuffer.allocate(4 + bytes.size).order(ByteOrder.LITTLE_ENDIAN)
            .putInt(bytes.size)
            .put(bytes)
            .array()
        output.write(buf)
        output.flush()
    }

    private fun writeU16(output: java.io.OutputStream, value: Int) {
        val buf = ByteBuffer.allocate(2).order(ByteOrder.LITTLE_ENDIAN)
            .putShort(value.toShort())
            .array()
        output.write(buf)
        output.flush()
    }

    private fun buildSysent(
        slot: Int,
        kbase: Long,
        nosysAddr: Long,
        robduxHooksInstalled: Boolean
    ): ByteArray {
        val buf = ByteBuffer.allocate(0x30).order(ByteOrder.LITTLE_ENDIAN)
        when (slot) {
            0 -> {
                buf.putInt(0x00, 0)
                buf.putLong(0x08, nosysAddr)
                buf.putInt(0x2C, 4)
            }
            257 -> {
                buf.putInt(0x00, 8)
                buf.putLong(0x08, kbase + 0x500000L)
                buf.putInt(0x2C, 1)
            }
            263 -> if (robduxHooksInstalled) {
                buf.putInt(0x00, 8)
                buf.putLong(0x08, kbase + 0x500100L)
                buf.putInt(0x2C, 1)
            } else {
                buf.putInt(0x00, 0)
                buf.putLong(0x08, nosysAddr)
                buf.putInt(0x2C, 4)
            }
            264 -> if (robduxHooksInstalled) {
                buf.putInt(0x00, 2)
                buf.putLong(0x08, kbase + 0x500200L)
                buf.putInt(0x2C, 1)
            } else {
                buf.putInt(0x00, 0)
                buf.putLong(0x08, nosysAddr)
                buf.putInt(0x2C, 4)
            }
        }
        return buf.array()
    }
}
