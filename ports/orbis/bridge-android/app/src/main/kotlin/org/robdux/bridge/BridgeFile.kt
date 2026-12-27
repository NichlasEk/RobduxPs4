package org.robdux.bridge

import java.io.ByteArrayOutputStream
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.security.MessageDigest

class WrongBridge : IOException()

data class BridgeInfo(
    val displayName: String,
    val size: Int,
    val sha256: String,
    val isBundled: Boolean
)

/** Keep the verified bytes private so that the file cannot change between validation and use. */
class BridgeFile private constructor(
    private val data: ByteArray,
    val info: BridgeInfo
) {
    fun copyTo(out: OutputStream) {
        out.write(data)
    }

    companion object {
        const val ASSET_NAME = "ps4debug-ng-1.3.5-robdux-bridge-v6.bin"
        const val SIZE = 3_186_672
        const val SHA256 = "476729ed2ed38b43b8b0bac45eb2b04a88d44234453aa566f6eda2774ae961c0"
        const val MIN_CUSTOM_SIZE = 4 * 1024
        const val MAX_CUSTOM_SIZE = 16 * 1024 * 1024

        val BUNDLED_INFO = BridgeInfo(
            displayName = ASSET_NAME,
            size = SIZE,
            sha256 = SHA256,
            isBundled = true
        )

        fun read(input: InputStream): BridgeFile {
            val bytes = ByteArray(SIZE)
            var offset = 0
            while (offset < SIZE) {
                val n = input.read(bytes, offset, SIZE - offset)
                if (n <= 0) throw WrongBridge()
                offset += n
            }
            if (input.read() != -1) throw WrongBridge()
            val sha = sha256Hex(bytes)
            if (sha != SHA256) throw WrongBridge()
            return BridgeFile(bytes, BUNDLED_INFO)
        }

        fun readCustom(input: InputStream, displayName: String): BridgeFile {
            val buffer = ByteArrayOutputStream()
            val chunk = ByteArray(65_536)
            var total = 0
            while (true) {
                val n = input.read(chunk)
                if (n <= 0) break
                total += n
                if (total > MAX_CUSTOM_SIZE) throw WrongBridge()
                buffer.write(chunk, 0, n)
            }
            if (total < MIN_CUSTOM_SIZE) throw WrongBridge()
            val bytes = buffer.toByteArray()
            val cleanName = displayName.trim().ifEmpty { "custom-bridge.bin" }.take(80)
            return BridgeFile(
                bytes,
                BridgeInfo(
                    displayName = cleanName,
                    size = bytes.size,
                    sha256 = sha256Hex(bytes),
                    isBundled = false
                )
            )
        }

        private fun sha256Hex(bytes: ByteArray): String =
            MessageDigest.getInstance("SHA-256")
                .digest(bytes)
                .joinToString("") { "%02x".format(it) }
    }
}
