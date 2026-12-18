const NANOS_PER_SECOND: u64 = 1_000_000_000;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum FrameRateTarget {
    Native30,
    Native60,
}

impl FrameRateTarget {
    pub const fn fps(self) -> u32 {
        match self {
            Self::Native30 => 30,
            Self::Native60 => 60,
        }
    }

    /// Integer nanosecond frame period. No 90/120 FPS mode is exposed.
    pub const fn period_ns(self) -> u64 {
        match self {
            Self::Native30 => NANOS_PER_SECOND / 30,
            Self::Native60 => NANOS_PER_SECOND / 60,
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct UnsupportedFrameRate {
    pub requested_fps: u32,
}

impl TryFrom<u32> for FrameRateTarget {
    type Error = UnsupportedFrameRate;

    fn try_from(value: u32) -> Result<Self, Self::Error> {
        match value {
            30 => Ok(Self::Native30),
            60 => Ok(Self::Native60),
            requested_fps => Err(UnsupportedFrameRate { requested_fps }),
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct FramePlan {
    /// Absolute deadline in the caller's monotonic nanosecond clock domain.
    pub deadline_ns: u64,
    /// Number of frame slots skipped to catch up after a late frame.
    pub missed_periods: u64,
}

/// Drift-resistant frame scheduler. The caller supplies monotonic timestamps
/// and performs the actual wait/presentation; this type does not sleep.
#[derive(Clone, Debug)]
pub struct FramePacer {
    target: FrameRateTarget,
    next_deadline_ns: Option<u64>,
    last_observed_ns: Option<u64>,
}

impl FramePacer {
    pub const fn new(target: FrameRateTarget) -> Self {
        Self {
            target,
            next_deadline_ns: None,
            last_observed_ns: None,
        }
    }

    pub const fn target(&self) -> FrameRateTarget {
        self.target
    }

    pub fn reset(&mut self) {
        self.next_deadline_ns = None;
        self.last_observed_ns = None;
    }

    /// Returns the next deadline at or after the supplied monotonic time.
    ///
    /// Late calls skip expired slots instead of building a backlog. Regressing
    /// timestamps are clamped to the last observed time.
    pub fn plan_next(&mut self, now_ns: u64) -> FramePlan {
        let now = self
            .last_observed_ns
            .map_or(now_ns, |last| now_ns.max(last));
        self.last_observed_ns = Some(now);

        let period = self.target.period_ns();
        let proposed = self.next_deadline_ns.unwrap_or(now);
        let (deadline_ns, missed_periods) = if proposed < now {
            let delta = now - proposed;
            let missed = delta.div_ceil(period);
            let advance = period.saturating_mul(missed);
            (proposed.saturating_add(advance), missed)
        } else {
            (proposed, 0)
        };

        self.next_deadline_ns = Some(deadline_ns.saturating_add(period));
        FramePlan {
            deadline_ns,
            missed_periods,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_native_30_and_60_fps_are_accepted() {
        assert_eq!(FrameRateTarget::try_from(30), Ok(FrameRateTarget::Native30));
        assert_eq!(FrameRateTarget::try_from(60), Ok(FrameRateTarget::Native60));
        assert_eq!(
            FrameRateTarget::try_from(90),
            Err(UnsupportedFrameRate { requested_fps: 90 })
        );
        assert_eq!(
            FrameRateTarget::try_from(120),
            Err(UnsupportedFrameRate { requested_fps: 120 })
        );
    }

    #[test]
    fn schedules_60_fps_without_accumulating_drift() {
        let period = FrameRateTarget::Native60.period_ns();
        let mut pacer = FramePacer::new(FrameRateTarget::Native60);
        assert_eq!(
            pacer.plan_next(1_000),
            FramePlan {
                deadline_ns: 1_000,
                missed_periods: 0
            }
        );
        assert_eq!(
            pacer.plan_next(1_000 + period),
            FramePlan {
                deadline_ns: 1_000 + period,
                missed_periods: 0
            }
        );
        assert_eq!(
            pacer.plan_next(1_000 + 2 * period),
            FramePlan {
                deadline_ns: 1_000 + 2 * period,
                missed_periods: 0
            }
        );
    }

    #[test]
    fn skips_expired_frame_slots_after_a_stall() {
        let mut pacer = FramePacer::new(FrameRateTarget::Native30);
        let first = pacer.plan_next(10_000);
        let late = pacer.plan_next(100_000_000);
        assert_eq!(first.deadline_ns, 10_000);
        assert!(late.deadline_ns >= 100_000_000);
        assert!(late.missed_periods > 0);
    }

    #[test]
    fn clamps_clock_regression() {
        let mut pacer = FramePacer::new(FrameRateTarget::Native60);
        let first = pacer.plan_next(5_000);
        let after_regression = pacer.plan_next(1_000);
        assert_eq!(first.deadline_ns, 5_000);
        assert_eq!(
            after_regression.deadline_ns,
            5_000 + FrameRateTarget::Native60.period_ns()
        );
    }
}
