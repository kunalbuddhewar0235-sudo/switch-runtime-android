package dev.switchruntime

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class SnKeyParserTest {
    private fun failure(text: String, title: Boolean = false, expected: String) {
        try {
            SnKeyParser.validate(text.toByteArray(Charsets.UTF_8), title)
            throw AssertionError("Expected parser rejection")
        } catch (error: IllegalArgumentException) {
            assertTrue(error.message.orEmpty(), error.message.orEmpty().contains(expected))
        }
    }

    @Test fun acceptsProdKeysWithCommentsAndCrlf() {
        val input = "# comment\r\nmaster_key_00 = ${"a".repeat(32)} ; inline\r\n"
        assertEquals(1, SnKeyParser.validate(input.toByteArray(), false))
    }

    @Test fun acceptsGroupedAnd528ByteProdValue() {
        val input = "rsa_test = ${"a".repeat(528).chunked(64).joinToString(" ")}"
        assertEquals(1, SnKeyParser.validate(input.toByteArray(), false))
    }

    @Test fun rejectsOddNonHexAndOverLimitValuesWithSafeName() {
        failure("sample_key = ${"a".repeat(33)}", expected = "sample_key")
        failure("sample_key = ${"a".repeat(32)}g", expected = "sample_key")
        failure("sample_key = ${"a".repeat(8194)}", expected = "sample_key")
    }

    @Test fun rejectsDuplicateNamesIgnoringCase() {
        failure("master_key_00 = ${"a".repeat(32)}\nMASTER_KEY_00 = ${"b".repeat(32)}", expected = "duplicate")
    }

    @Test fun titleKeysRequireRightsIdAnd16ByteValue() {
        val valid = "${"0".repeat(32)} = ${"a".repeat(32)}"
        assertEquals(1, SnKeyParser.validate(valid.toByteArray(), true))
        failure("${"0".repeat(32)} = ${"a".repeat(34)}", true, "exactly 32")
        failure("not_a_rights_id = ${"a".repeat(32)}", true, "rights ID")
    }

    @Test fun acceptsUtf16LeBom() {
        val payload = "master_key_00 = ${"a".repeat(32)}".toByteArray(Charsets.UTF_16LE)
        assertEquals(1, SnKeyParser.validate(byteArrayOf(0xFF.toByte(), 0xFE.toByte()) + payload, false))
    }

    @Test fun rejectsMalformedUtf8() {
        try {
            SnKeyParser.validate(byteArrayOf(0xC3.toByte(), 0x28), false)
            throw AssertionError("Expected malformed UTF-8 rejection")
        } catch (_: java.nio.charset.CharacterCodingException) { }
    }
}
