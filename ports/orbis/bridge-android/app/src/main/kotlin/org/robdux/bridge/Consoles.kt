package org.robdux.bridge

import java.io.DataInputStream
import java.io.DataOutputStream
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.net.Inet4Address
import java.net.InetAddress

/** Parse decimal octets locally. A name, port or URL must never trigger DNS. */
fun privateAddress(input: String): Inet4Address? {
    val parts = input.split('.')
    if (parts.size != 4) return null
    val bytes = ByteArray(4)
    for ((index, part) in parts.withIndex()) {
        if (part.length !in 1..3 || part.any { it !in '0'..'9' }) return null
        if (part.length > 1 && part.startsWith('0')) return null
        val number = part.toInt()
        if (number > 255) return null
        bytes[index] = number.toByte()
    }
    return (InetAddress.getByAddress(bytes) as Inet4Address).takeIf { it.isSiteLocalAddress }
}

fun sameLan(local: Inet4Address, prefix: Int, target: Inet4Address): Boolean {
    if (prefix !in 1..31 || local == target || !target.isSiteLocalAddress) return false
    fun bits(ip: Inet4Address) = ip.address.fold(0) { n, b -> (n shl 8) or (b.toInt() and 255) }
    val mask = -1 shl (32 - prefix)
    if ((bits(local) and mask) != (bits(target) and mask)) return false
    val host = bits(target) and mask.inv()
    return prefix == 31 || (host != 0 && host != mask.inv())
}

data class Console(val name: String, val ip: String) {
    init {
        require(validName(name) && privateAddress(ip) != null)
    }

    companion object {
        const val NAME_LIMIT = 40
        fun validName(name: String) = name.isNotBlank() && name.length <= NAME_LIMIT &&
            name == name.trim() && name.none {
                it.isISOControl() || it in '\u202a'..'\u202e' || it in '\u2066'..'\u2069'
            }
    }
}

data class Consoles(val entries: List<Console> = emptyList(), val selectedIp: String? = null) {
    val selected: Console? get() = entries.firstOrNull { it.ip == selectedIp }

    init {
        require(entries.isEmpty() && selectedIp == null || selected != null)
        require(entries.distinctBy { it.ip }.size == entries.size)
    }

    fun save(item: Console, replacing: Console? = null): Consoles {
        require(replacing == null || replacing in entries)
        require(entries.none { it.ip == item.ip && it != replacing })
        if (replacing == null) return Consoles(entries + item, item.ip)
        val updated = entries.map { if (it == replacing) item else it }
        return Consoles(updated, if (replacing.ip == selectedIp) item.ip else selectedIp)
    }

    fun remove(item: Console): Consoles {
        val remaining = entries - item
        return Consoles(remaining, if (item.ip == selectedIp) remaining.firstOrNull()?.ip else selectedIp)
    }

    fun writeTo(stream: OutputStream) {
        val data = DataOutputStream(stream)
        data.writeInt(1)
        data.writeUTF(selectedIp.orEmpty())
        data.writeInt(entries.size)
        for (item in entries) {
            data.writeUTF(item.name)
            data.writeUTF(item.ip)
        }
        data.flush()
    }

    companion object {
        fun readFrom(stream: InputStream): Consoles {
            val data = DataInputStream(stream)
            if (data.readInt() != 1) throw IOException("Unknown profile format")
            val selected = data.readUTF().ifEmpty { null }
            val count = data.readInt()
            require(count >= 0)
            val entries = mutableListOf<Console>()
            repeat(count) { entries += Console(data.readUTF(), data.readUTF()) }
            return Consoles(entries, selected)
        }
    }
}
