package dev.switchruntime

import android.content.Context
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.DataInputStream
import java.io.DataOutputStream
import java.io.File
import java.security.KeyStore
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

/**
 * Stores user-supplied key text encrypted with an Android Keystore AES-GCM key.
 * Plaintext is validated in memory only and is never written to disk or logged.
 */
class SnKeyVault(context: Context) {
    enum class Kind(val fileName: String, val label: String) {
        PROD("prod.keys.enc", "Prod.keys"),
        TITLE("title.keys.enc", "Title.keys")
    }

    data class Status(val present: Boolean, val valid: Boolean, val entries: Int)

    private val root = File(context.filesDir, "key-vault").apply { mkdirs() }

    @Synchronized
    fun import(kind: Kind, bytes: ByteArray): Status {
        require(bytes.isNotEmpty() && bytes.size <= MAX_BYTES) { "Key file is empty or exceeds 2 MiB" }
        val parsed = validate(bytes, kind)
        val encrypted = encrypt(bytes)
        val target = File(root, kind.fileName)
        val temporary = File(root, ".${kind.fileName}.${System.nanoTime()}.tmp")
        try {
            temporary.writeBytes(encrypted)
            try {
                java.nio.file.Files.move(
                    temporary.toPath(),
                    target.toPath(),
                    java.nio.file.StandardCopyOption.ATOMIC_MOVE,
                    java.nio.file.StandardCopyOption.REPLACE_EXISTING
                )
            } catch (_: java.nio.file.AtomicMoveNotSupportedException) {
                java.nio.file.Files.move(
                    temporary.toPath(),
                    target.toPath(),
                    java.nio.file.StandardCopyOption.REPLACE_EXISTING
                )
            }
        } finally {
            temporary.delete()
            encrypted.fill(0)
        }
        return Status(true, true, parsed)
    }

    @Synchronized
    fun status(kind: Kind): Status {
        val file = File(root, kind.fileName)
        if (!file.isFile) return Status(false, false, 0)
        return runCatching {
            val bytes = decrypt(file.readBytes())
            try {
                Status(true, true, validate(bytes, kind))
            } finally {
                bytes.fill(0)
            }
        }.getOrElse { Status(true, false, 0) }
    }

    @Synchronized
    fun remove(kind: Kind) {
        val file = File(root, kind.fileName)
        if (file.exists() && !file.delete()) error("Could not remove encrypted key file")
    }

    private fun validate(bytes: ByteArray, kind: Kind): Int {
        val text = bytes.toString(Charsets.UTF_8).removePrefix("\uFEFF")
        require(!text.contains('\u0000')) { "Unsupported key file encoding" }
        val entries = LinkedHashMap<String, String>()
        text.lineSequence().forEachIndexed { index, raw ->
            var line = raw.trim()
            if (line.isEmpty() || line.startsWith("#") || line.startsWith(";") || line.startsWith("//")) return@forEachIndexed
            line = line.substringBefore(" #").substringBefore(" ;").trim()
            val split = line.indexOf('=')
            require(split > 0) { "Invalid key entry on line ${index + 1}" }
            val name = line.substring(0, split).trim()
            val rawValue = line.substring(split + 1).trim()
            val value = if (rawValue.startsWith("0x", true)) rawValue.substring(2) else rawValue
            require(name.matches(Regex("[A-Za-z0-9_./-]{2,128}"))) { "Invalid key name on line ${index + 1}" }
            require(value.length in 32..512 && value.length % 2 == 0 && value.matches(Regex("[0-9a-fA-F]+"))) {
                "Invalid hexadecimal key value on line ${index + 1}"
            }
            require(entries.put(name.lowercase(), value) == null) { "Duplicate key name on line ${index + 1}" }
        }
        require(entries.isNotEmpty()) { "No valid key entries found" }
        // The selected slot is determined by the user's explicit import action, not filename.
        require(kind == Kind.PROD || kind == Kind.TITLE)
        return entries.size
    }

    private fun encrypt(plain: ByteArray): ByteArray {
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.ENCRYPT_MODE, secretKey())
        val iv = cipher.iv
        val ciphertext = cipher.doFinal(plain)
        return ByteArrayOutputStream().use { buffer ->
            DataOutputStream(buffer).use { out ->
                out.writeInt(MAGIC)
                out.writeInt(iv.size)
                out.write(iv)
                out.writeInt(ciphertext.size)
                out.write(ciphertext)
            }
            buffer.toByteArray()
        }
    }

    private fun decrypt(encoded: ByteArray): ByteArray {
        require(encoded.size in 32..(MAX_BYTES + 128)) { "Encrypted key vault entry has invalid size" }
        val input = DataInputStream(ByteArrayInputStream(encoded))
        require(input.readInt() == MAGIC) { "Unknown encrypted key vault format" }
        val ivSize = input.readInt()
        require(ivSize == 12) { "Invalid AES-GCM nonce" }
        val iv = ByteArray(ivSize)
        input.readFully(iv)
        val cipherSize = input.readInt()
        require(cipherSize in 16..(MAX_BYTES + 16) && cipherSize == input.available()) { "Invalid encrypted key payload" }
        val ciphertext = ByteArray(cipherSize)
        input.readFully(ciphertext)
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.DECRYPT_MODE, secretKey(), GCMParameterSpec(128, iv))
        return cipher.doFinal(ciphertext)
    }

    private fun secretKey(): SecretKey {
        val store = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
        (store.getKey(KEY_ALIAS, null) as? SecretKey)?.let { return it }
        val generator = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore")
        generator.init(
            KeyGenParameterSpec.Builder(
                KEY_ALIAS,
                KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT
            ).setKeySize(256)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .setRandomizedEncryptionRequired(true)
                .build()
        )
        return generator.generateKey()
    }

    companion object {
        private const val KEY_ALIAS = "sn_user_key_vault_v1"
        private const val MAGIC = 0x534E4B31
        private const val TRANSFORMATION = "AES/GCM/NoPadding"
        private const val MAX_BYTES = 2 * 1024 * 1024
    }
}
