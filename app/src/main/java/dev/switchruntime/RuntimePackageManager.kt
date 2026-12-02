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
    private val root = File(context.filesDir, "runtimes").apply {
        require((isDirectory || mkdirs()) && canWrite()) { "SN runtime storage is unavailable" }
    }

    data class InstalledRuntime(
        val id: String,
        val name: String,
        val version: String,
        val abi: String,
        val directory: File
    )

    fun installed(): List<InstalledRuntime> = root.listFiles()?.filter { it.isDirectory && !it.name.startsWith(".staging-") }
        ?.mapNotNull { dir ->
            runCatching {
                val manifestFile = File(dir, "manifest.json")
                require(manifestFile.isFile && manifestFile.length() <= MAX_MANIFEST_BYTES)
                val m = JSONObject(manifestFile.readText())
                require(m.optInt("schemaVersion") == 1)
                val id = m.getString("id")
                val name = m.getString("name")
                val version = m.getString("version")
                val abi = m.getString("abi")
                require(id.matches(ID_PATTERN) && name.isNotBlank() && version.isNotBlank() && abi == SUPPORTED_ABI)
                val files = m.getJSONArray("files")
                require(files.length() in 1..MAX_ENTRIES)
                val declared = HashSet<String>()
                for (i in 0 until files.length()) {
                    val item = files.getJSONObject(i)
                    val relative = item.getString("path")
                    require(isSafeRelativePath(relative) && declared.add(relative))
                    val artifact = File(dir, relative)
                    require(artifact.isFile && artifact.canonicalPath.startsWith(dir.canonicalPath + File.separator))
                    val expected = item.getString("sha256").lowercase()
                    require(expected.matches(Regex("[0-9a-f]{64}")) && sha256(artifact) == expected)
                }
                InstalledRuntime(id, name, version, abi, dir)
            }.getOrNull()
        }?.sortedWith { a, b -> compareVersions(b.version, a.version) } ?: emptyList()

    @Synchronized
    fun importZip(source: File): InstalledRuntime {
        require(source.isFile && source.length() in 1..MAX_ARCHIVE_BYTES) {
            "Runtime archive is missing or exceeds the size limit"
        }
        val staging = File(root, ".staging-${System.nanoTime()}")
        check(staging.mkdirs()) { "Cannot create runtime staging directory" }
        try {
            var total = 0L
            var entryCount = 0
            val seenEntries = HashSet<String>()
            ZipInputStream(BufferedInputStream(FileInputStream(source))).use { zip ->
                while (true) {
                    val entry = zip.nextEntry ?: break
                    entryCount++
                    require(entryCount <= MAX_ENTRIES) { "Runtime archive contains too many entries" }
                    val rawName = entry.name
                    val name = rawName.trimEnd('/')
                    require(isSafeRelativePath(name)) { "Unsafe archive path: $rawName" }
                    require(seenEntries.add(name)) { "Duplicate archive entry: $name" }
                    if (!entry.isDirectory) {
                        val out = File(staging, name)
                        require(out.canonicalPath.startsWith(staging.canonicalPath + File.separator)) {
                            "Archive entry escapes staging directory"
                        }
                        out.parentFile?.mkdirs()
                        require(!out.exists()) { "Archive entry collides with an existing path: $name" }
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
            require(manifestFile.isFile && manifestFile.length() <= MAX_MANIFEST_BYTES) {
                "Runtime manifest missing or too large"
            }
            val manifest = JSONObject(manifestFile.readText())
            require(manifest.optInt("schemaVersion") == 1) { "Unsupported runtime manifest schema" }
            val id = manifest.getString("id")
            val name = manifest.getString("name")
            val version = manifest.getString("version")
            val abi = manifest.getString("abi")
            require(id.matches(ID_PATTERN)) { "Invalid runtime id" }
            require(name.isNotBlank() && name.length <= 128 && version.matches(VERSION_PATTERN)) {
                "Runtime name/version missing or invalid"
            }
            require(abi == SUPPORTED_ABI) { "This device requires an arm64-v8a runtime" }
            val files = manifest.getJSONArray("files")
            require(files.length() in 1..MAX_ENTRIES) { "Runtime manifest file list is empty or too large" }
            val declared = HashSet<String>()
            for (i in 0 until files.length()) {
                val item = files.getJSONObject(i)
                val relative = item.getString("path")
                require(isSafeRelativePath(relative)) { "Unsafe manifest path: $relative" }
                require(declared.add(relative)) { "Duplicate manifest path: $relative" }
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

    private fun isSafeRelativePath(path: String): Boolean {
        if (path.isBlank() || path.startsWith("/") || path.contains('\\') || path.contains(':')) return false
        val parts = path.split('/')
        return parts.all { it.isNotBlank() && it != "." && it != ".." }
    }

    private fun compareVersions(left: String, right: String): Int {
        val a = left.split(Regex("[.+-]"))
        val b = right.split(Regex("[.+-]"))
        for (i in 0 until maxOf(a.size, b.size)) {
            val x = a.getOrNull(i) ?: "0"
            val y = b.getOrNull(i) ?: "0"
            val xn = x.toLongOrNull()
            val yn = y.toLongOrNull()
            val result = if (xn != null && yn != null) xn.compareTo(yn) else x.compareTo(y, ignoreCase = true)
            if (result != 0) return result
        }
        return 0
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
        private const val MAX_MANIFEST_BYTES = 256L * 1024
        private const val MAX_ENTRIES = 4096
        private const val SUPPORTED_ABI = "arm64-v8a"
        private val ID_PATTERN = Regex("[a-z0-9][a-z0-9._-]{1,63}")
        private val VERSION_PATTERN = Regex("[A-Za-z0-9][A-Za-z0-9.+_-]{0,63}")
    }
}
