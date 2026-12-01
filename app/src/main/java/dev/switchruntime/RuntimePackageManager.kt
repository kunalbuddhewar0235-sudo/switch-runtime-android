package dev.switchruntime

import android.content.Context
import org.json.JSONObject
import java.io.BufferedInputStream
import java.io.File
import java.io.FileInputStream
import java.security.MessageDigest
import java.util.zip.ZipInputStream

/**
 * Imports a versioned SN runtime bundle into app-private storage.
 * A bundle is data until a future, audited native loader explicitly activates it.
 */
class RuntimePackageManager(context: Context) {
    private val root = File(context.filesDir, "runtimes").apply { mkdirs() }

    data class InstalledRuntime(
        val id: String,
        val name: String,
        val version: String,
        val abi: String,
        val directory: File
    )

    fun installed(): List<InstalledRuntime> = root.listFiles()?.filter { it.isDirectory }
        ?.mapNotNull { dir ->
            runCatching {
                val m = JSONObject(File(dir, "manifest.json").readText())
                InstalledRuntime(m.getString("id"), m.getString("name"),
                    m.getString("version"), m.getString("abi"), dir)
            }.getOrNull()
        }?.sortedByDescending { it.version } ?: emptyList()

    @Synchronized
    fun importZip(source: File): InstalledRuntime {
        require(source.isFile && source.length() in 1..MAX_ARCHIVE_BYTES) {
            "Runtime archive is missing or exceeds the size limit"
        }
        val staging = File(root, ".staging-${System.nanoTime()}")
        check(staging.mkdirs()) { "Cannot create runtime staging directory" }
        try {
            var total = 0L
            ZipInputStream(BufferedInputStream(FileInputStream(source))).use { zip ->
                while (true) {
                    val entry = zip.nextEntry ?: break
                    val name = entry.name
                    require(name.isNotBlank() && !name.startsWith("/") &&
                        !name.contains('\\\\') &&
                        name.split('/').none { it == ".." || it == "." }) {
                        "Unsafe archive path"
                    }
                    if (!entry.isDirectory) {
                        val out = File(staging, name)
                        require(out.canonicalPath.startsWith(staging.canonicalPath + File.separator)) {
                            "Archive entry escapes staging directory"
                        }
                        out.parentFile?.mkdirs()
                        out.outputStream().buffered().use { output ->
                            val buffer = ByteArray(32 * 1024)
                            while (true) {
                                val count = zip.read(buffer)
                                if (count < 0) break
                                total += count
                                require(total <= MAX_UNPACKED_BYTES) { "Runtime archive expands beyond limit" }
                                output.write(buffer, 0, count)
                            }
                        }
                    }
                    zip.closeEntry()
                }
            }

            val manifestFile = File(staging, "manifest.json")
            require(manifestFile.isFile && manifestFile.length() <= 256 * 1024) {
                "Runtime manifest missing or too large"
            }
            val manifest = JSONObject(manifestFile.readText())
            require(manifest.optInt("schemaVersion") == 1) { "Unsupported runtime manifest schema" }
            val id = manifest.getString("id")
            val name = manifest.getString("name")
            val version = manifest.getString("version")
            val abi = manifest.getString("abi")
            require(id.matches(Regex("[a-z0-9][a-z0-9._-]{1,63}"))) { "Invalid runtime id" }
            require(name.isNotBlank() && version.isNotBlank()) { "Runtime name/version missing" }
            require(abi == "arm64-v8a") { "This device requires an arm64-v8a runtime" }
            val files = manifest.getJSONArray("files")
            require(files.length() > 0) { "Runtime manifest contains no files" }
            for (i in 0 until files.length()) {
                val item = files.getJSONObject(i)
                val relative = item.getString("path")
                require(!relative.startsWith("/") && relative.split('/').none { it == ".." || it == "." }) {
                    "Unsafe manifest path"
                }
                val artifact = File(staging, relative)
                require(artifact.isFile && artifact.canonicalPath.startsWith(staging.canonicalPath + File.separator)) {
                    "Missing runtime artifact: $relative"
                }
                val expected = item.getString("sha256").lowercase()
                require(expected.matches(Regex("[0-9a-f]{64}"))) { "Invalid SHA-256 for $relative" }
                require(sha256(artifact) == expected) { "Checksum mismatch: $relative" }
            }

            val destination = File(root, "$id-$version")
            require(!destination.exists()) { "This runtime version is already installed" }
            check(staging.renameTo(destination)) { "Could not finalize runtime installation" }
            return InstalledRuntime(id, name, version, abi, destination)
        } catch (t: Throwable) {
            staging.deleteRecursively()
            throw t
        }
    }

    private fun sha256(file: File): String {
        val digest = MessageDigest.getInstance("SHA-256")
        file.inputStream().buffered().use { input ->
            val buffer = ByteArray(32 * 1024)
            while (true) {
                val count = input.read(buffer)
                if (count < 0) break
                digest.update(buffer, 0, count)
            }
        }
        return digest.digest().joinToString("") { "%02x".format(it) }
    }

    companion object {
        private const val MAX_ARCHIVE_BYTES = 512L * 1024 * 1024
        private const val MAX_UNPACKED_BYTES = 1024L * 1024 * 1024
    }
}
