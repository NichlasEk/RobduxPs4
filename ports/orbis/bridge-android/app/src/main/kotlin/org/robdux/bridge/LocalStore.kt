package org.robdux.bridge

import android.content.Context
import android.util.AtomicFile
import java.io.DataInputStream
import java.io.DataOutputStream
import java.io.File
import java.io.FileNotFoundException
import java.io.FileOutputStream

class LocalStore(private val context: Context) {
    private val profiles = AtomicFile(File(context.noBackupFilesDir, "consoles"))
    private val languageFile = File(context.noBackupFilesDir, "language")
    private val customBridgeFile = File(context.noBackupFilesDir, "custom-bridge.bin")
    private val customBridgeMeta = File(context.noBackupFilesDir, "custom-bridge.meta")

    fun load(): Consoles = try {
        profiles.openRead().use { Consoles.readFrom(it) }
    } catch (_: FileNotFoundException) {
        Consoles()
    }

    fun save(list: Consoles) = profiles.replace { list.writeTo(it) }

    fun loadLanguage(): String? = runCatching {
        if (languageFile.isFile) languageFile.readText().trim().takeIf { it == "sv" || it == "en" }
        else null
    }.getOrNull()

    fun saveLanguage(tag: String) {
        require(tag == "sv" || tag == "en")
        AtomicFile(languageFile).replace { it.write(tag.toByteArray(Charsets.UTF_8)) }
    }

    fun loadActiveBridgeInfo(): BridgeInfo {
        if (!customBridgeFile.isFile || !customBridgeMeta.isFile) return BridgeFile.BUNDLED_INFO
        return runCatching {
            AtomicFile(customBridgeMeta).openRead().use { stream ->
                val data = DataInputStream(stream)
                if (data.readInt() != 1) return BridgeFile.BUNDLED_INFO
                val name = data.readUTF()
                val size = data.readInt()
                val sha = data.readUTF()
                if (customBridgeFile.length().toInt() != size) return BridgeFile.BUNDLED_INFO
                BridgeInfo(name, size, sha, isBundled = false)
            }
        }.getOrElse { BridgeFile.BUNDLED_INFO }
    }

    fun readActiveBridge(): BridgeFile {
        val info = loadActiveBridgeInfo()
        if (!info.isBundled && customBridgeFile.isFile) {
            val loaded = AtomicFile(customBridgeFile).openRead().use {
                BridgeFile.readCustom(it, info.displayName)
            }
            if (loaded.info.sha256 != info.sha256) throw WrongBridge()
            return loaded
        }
        return readBundledBridge()
    }

    fun readBundledBridge(): BridgeFile =
        context.assets.open(BridgeFile.ASSET_NAME).use { BridgeFile.read(it) }

    fun saveCustomBridge(file: BridgeFile) {
        require(!file.info.isBundled)
        AtomicFile(customBridgeFile).replace { file.copyTo(it) }
        AtomicFile(customBridgeMeta).replace { out ->
            val data = DataOutputStream(out)
            data.writeInt(1)
            data.writeUTF(file.info.displayName)
            data.writeInt(file.info.size)
            data.writeUTF(file.info.sha256)
            data.flush()
        }
    }

    fun clearCustomBridge() {
        customBridgeFile.delete()
        customBridgeMeta.delete()
    }

    private inline fun AtomicFile.replace(write: (FileOutputStream) -> Unit) {
        val stream = startWrite()
        try {
            write(stream)
            finishWrite(stream)
        } catch (error: Throwable) {
            failWrite(stream)
            throw error
        }
    }
}
