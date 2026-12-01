package dev.switchruntime

import java.nio.ByteBuffer
import java.nio.charset.CodingErrorAction
import java.nio.charset.StandardCharsets

/** Strict bounded parser for user-supplied Switch keyset text. */
internal object SnKeyParser {
    private const val MAX_PROD_VALUE_HEX_CHARS = 8192
    private val KEY_NAME = Regex("[A-Za-z0-9_./-]{2,128}")
    private val HEX = Regex("[0-9a-fA-F]+")

    fun validate(bytes: ByteArray, titleKeys: Boolean): Int {
        require(bytes.isNotEmpty()) { "Selected file is empty" }
        val text = decodeText(bytes)
        require(!text.contains('\u0000')) { "Unsupported key file encoding" }
        val names = HashSet<String>()
        text.lineSequence().forEachIndexed { index, raw ->
            var line = raw.trim().removePrefix("\uFEFF").trim()
            if (line.isEmpty() || line.startsWith("#") || line.startsWith(";") || line.startsWith("//")) return@forEachIndexed
            line = line.substringBefore("#").substringBefore(";").substringBefore("//").trim()
            val split = line.indexOf('=')
            require(split > 0) { "Line ${index + 1}: expected name=hex format" }
            val name = line.substring(0, split).trim()
            val rawValue = line.substring(split + 1).trim()
            val noPrefix = if (rawValue.startsWith("0x", true)) rawValue.substring(2) else rawValue
            val value = noPrefix.filterNot { it.isWhitespace() }
            require(KEY_NAME.matches(name)) { "Line ${index + 1}: invalid key name" }
            val safeName = name.take(128)
            if (titleKeys) {
                require(name.matches(Regex("[0-9a-fA-F]{32}"))) {
                    "Line ${index + 1} ($safeName): title.keys rights ID must be 32 hexadecimal characters"
                }
                require(value.length == 32 && HEX.matches(value)) {
                    "Line ${index + 1} ($safeName): title key must be exactly 32 hexadecimal characters"
                }
            } else {
                require(value.length in 32..MAX_PROD_VALUE_HEX_CHARS && value.length % 2 == 0 && HEX.matches(value)) {
                    "Line ${index + 1} ($safeName): invalid hex value; normalized length is ${value.length} characters (expected even 32–$MAX_PROD_VALUE_HEX_CHARS)"
                }
            }
            require(names.add(name.lowercase())) { "Line ${index + 1} ($safeName): duplicate key name" }
        }
        require(names.isNotEmpty()) {
            if (titleKeys) "No valid rights-id=title-key entries found. Confirm this is a text title.keys file."
            else "No valid name=hex entries found. Confirm this is a text prod.keys file, not a ZIP or firmware file."
        }
        return names.size
    }

    private fun decodeText(bytes: ByteArray): String {
        val offset: Int
        val charset: java.nio.charset.Charset
        when {
            bytes.size >= 2 && bytes[0] == 0xFF.toByte() && bytes[1] == 0xFE.toByte() -> {
                offset = 2; charset = StandardCharsets.UTF_16LE
            }
            bytes.size >= 2 && bytes[0] == 0xFE.toByte() && bytes[1] == 0xFF.toByte() -> {
                offset = 2; charset = StandardCharsets.UTF_16BE
            }
            bytes.size >= 3 && bytes[0] == 0xEF.toByte() && bytes[1] == 0xBB.toByte() && bytes[2] == 0xBF.toByte() -> {
                offset = 3; charset = StandardCharsets.UTF_8
            }
            else -> { offset = 0; charset = StandardCharsets.UTF_8 }
        }
        return charset.newDecoder()
            .onMalformedInput(CodingErrorAction.REPORT)
            .onUnmappableCharacter(CodingErrorAction.REPORT)
            .decode(ByteBuffer.wrap(bytes, offset, bytes.size - offset))
            .toString()
    }
}
