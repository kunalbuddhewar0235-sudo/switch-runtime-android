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
    class ImportFailure(val stage: String, message: String, cause: Throwable? = null) :
        Exception("[" + stage + "] " + message, cause)

    enum class Kind(val fileName: String, val label: String) {
        PROD("prod.keys.enc", "Prod.keys"),
        TITLE("title.keys.enc", "Title.keys")
    }

    data class Status(val present: Boolean, val valid: Boolean, val entries: Int)

    private val root = File(context.filesDir, "key-vault")

    private fun ensureVaultDirectory() {
        if (!root.isDirectory && !root.mkdirs()) throw ImportFailure("STORAGE", "SN cannot create its private key-vault directory.")
        if (!root.canWrite()) throw ImportFailure("STORAGE", "SN private key-vault directory is not writable.")
    }

    @Synchronized
    fun import(kind: Kind, bytes: ByteArray): Status {
        if (bytes.isEmpty() || bytes.size > MAX_BYTES) throw ImportFailure("FILE", "Selected file is empty or exceeds 2 MiB.")
        ensureVaultDirectory()
        val parsed = try { validate(bytes, kind) } catch (error: Exception) {
            throw ImportFailure("FORMAT", error.message ?: "Key text format is invalid.", error)
        }
        val encrypted = try { encrypt(bytes) } catch (error: Exception) {
            throw ImportFailure("KEYSTORE", "Android Keystore encryption failed (" + error.javaClass.simpleName + ").", error)
        }
        val target = File(root, kind.fileName)
        val temporary = File(root, ".${kind.fileName}.${System.nanoTime()}.tmp")
        val backup = File(root, ".${kind.fileName}.bak")
        recoverBackup(target, backup)
        try {
            java.io.FileOutputStream(temporary).use { stream ->
                stream.write(encrypted)
                stream.fd.sync()
            }
            // File.renameTo is available on older Android releases where java.nio.file.Files.move is not.
            if (target.exists()) {
                if (backup.exists()) backup.delete()
                require(target.renameTo(backup)) { "Could not stage previous encrypted key file" }
            }
            if (!temporary.renameTo(target)) {
                if (backup.exists()) backup.renameTo(target)
                error("Could not save encrypted key file. Check app storage space.")
            }
            backup.delete()
        } catch (error: ImportFailure) {
            throw error
        } catch (error: Exception) {
            throw ImportFailure("STORAGE", "Could not save the encrypted key file (" + error.javaClass.simpleName + ").", error)
        } finally {
            temporary.delete()
            encrypted.fill(0)
        }
        return Status(true, true, parsed)
    }

    @Synchronized
    fun status(kind: Kind): Status {
        val file = File(root, kind.fileName)
        recoverBackup(file, File(root, ".${kind.fileName}.bak"))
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
        val backup = File(root, ".${kind.fileName}.bak")
        if (file.exists() && !file.delete()) error("Could not remove encrypted key file")
        if (backup.exists() && !backup.delete()) error("Could not remove encrypted key backup")
    }

    private fun recoverBackup(target: File, backup: File) {
        if (!target.exists() && backup.exists()) {
            require(backup.renameTo(target)) { "Could not recover previous encrypted key file" }
        } else if (target.exists() && backup.exists()) {
            backup.delete()
        }
    }

    private fun validate(bytes: ByteArray, kind: Kind): Int = SnKeyParser.validate(bytes, kind == Kind.TITLE)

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
