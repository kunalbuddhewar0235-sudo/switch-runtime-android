package dev.switchruntime

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class SnThermalPolicyTest {
    @Test fun normalStatusesDoNotDeferBackgroundWork() {
        assertFalse(SnThermalPolicy.guidance(0).deferBackgroundWork)
        assertFalse(SnThermalPolicy.guidance(1).deferBackgroundWork)
    }

    @Test fun moderateAndSevereStatusesDeferNonessentialWork() {
        assertTrue(SnThermalPolicy.guidance(2).deferBackgroundWork)
        assertTrue(SnThermalPolicy.guidance(3).deferBackgroundWork)
    }

    @Test fun criticalStatusesRecommendStoppingIntensiveWork() {
        assertEquals("CRITICAL", SnThermalPolicy.guidance(4).label)
        assertTrue(SnThermalPolicy.guidance(4).deferBackgroundWork)
        assertEquals("EMERGENCY", SnThermalPolicy.guidance(5).label)
        assertEquals("SHUTDOWN", SnThermalPolicy.guidance(6).label)
    }

    @Test fun unknownStatusIsSafeAndExplicit() {
        val guidance = SnThermalPolicy.guidance(-1)
        assertEquals("UNAVAILABLE", guidance.label)
        assertFalse(guidance.deferBackgroundWork)
    }
}
