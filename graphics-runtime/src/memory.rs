use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::Arc;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RangeError {
    EmptyRange,
    AddressOverflow,
}

/// Checked half-open guest GPU virtual-address range [start, end).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct GuestGpuRange {
    start: u64,
    end_exclusive: u64,
}

impl GuestGpuRange {
    pub fn new(start: u64, length: u64) -> Result<Self, RangeError> {
        if length == 0 {
            return Err(RangeError::EmptyRange);
        }
        let end_exclusive = start
            .checked_add(length)
            .ok_or(RangeError::AddressOverflow)?;
        Ok(Self {
            start,
            end_exclusive,
        })
    }

    pub const fn start(self) -> u64 {
        self.start
    }

    pub const fn end_exclusive(self) -> u64 {
        self.end_exclusive
    }

    pub const fn length(self) -> u64 {
        self.end_exclusive - self.start
    }

    pub const fn contains(self, address: u64) -> bool {
        address >= self.start && address < self.end_exclusive
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum MemoryBudgetError {
    ZeroSizedAllocation,
    LimitExceeded {
        requested: u64,
        used: u64,
        limit: u64,
    },
    AccountingOverflow,
}

/// Concurrent, application-side GPU allocation accounting.
///
/// This does not reserve physical RAM or Vulkan device-local memory. A
/// successful reservation is an accounting token that callers keep alive for
/// the lifetime of the corresponding backend allocation.
#[derive(Debug)]
pub struct GpuMemoryBudget {
    limit_bytes: u64,
    used_bytes: AtomicU64,
}

impl GpuMemoryBudget {
    pub const fn new(limit_bytes: u64) -> Self {
        Self {
            limit_bytes,
            used_bytes: AtomicU64::new(0),
        }
    }

    pub const fn limit_bytes(&self) -> u64 {
        self.limit_bytes
    }

    pub fn used_bytes(&self) -> u64 {
        self.used_bytes.load(Ordering::Acquire)
    }

    pub fn reserve(self: &Arc<Self>, bytes: u64) -> Result<GpuAllocation, MemoryBudgetError> {
        if bytes == 0 {
            return Err(MemoryBudgetError::ZeroSizedAllocation);
        }

        let mut used = self.used_bytes.load(Ordering::Acquire);
        loop {
            let new_used = used
                .checked_add(bytes)
                .ok_or(MemoryBudgetError::AccountingOverflow)?;
            if new_used > self.limit_bytes {
                return Err(MemoryBudgetError::LimitExceeded {
                    requested: bytes,
                    used,
                    limit: self.limit_bytes,
                });
            }

            match self.used_bytes.compare_exchange_weak(
                used,
                new_used,
                Ordering::AcqRel,
                Ordering::Acquire,
            ) {
                Ok(_) => {
                    return Ok(GpuAllocation {
                        budget: Arc::clone(self),
                        bytes,
                    });
                }
                Err(observed) => used = observed,
            }
        }
    }
}

/// RAII reservation. Dropping it returns the bytes to the shared budget.
#[must_use = "keep the allocation token alive while the backend allocation exists"]
#[derive(Debug)]
pub struct GpuAllocation {
    budget: Arc<GpuMemoryBudget>,
    bytes: u64,
}

impl GpuAllocation {
    pub const fn bytes(&self) -> u64 {
        self.bytes
    }
}

impl Drop for GpuAllocation {
    fn drop(&mut self) {
        let previous = self
            .budget
            .used_bytes
            .fetch_sub(self.bytes, Ordering::AcqRel);
        debug_assert!(previous >= self.bytes, "GPU memory accounting underflow");
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::thread;

    #[test]
    fn validates_guest_gpu_address_ranges() {
        let range = GuestGpuRange::new(0x1000, 0x200).unwrap();
        assert_eq!(range.start(), 0x1000);
        assert_eq!(range.end_exclusive(), 0x1200);
        assert_eq!(range.length(), 0x200);
        assert!(range.contains(0x1000));
        assert!(range.contains(0x11ff));
        assert!(!range.contains(0x1200));
    }

    #[test]
    fn rejects_empty_and_overflowing_ranges() {
        assert_eq!(GuestGpuRange::new(0, 0), Err(RangeError::EmptyRange));
        assert_eq!(
            GuestGpuRange::new(u64::MAX - 3, 8),
            Err(RangeError::AddressOverflow)
        );
    }

    #[test]
    fn allocation_reservation_is_released_on_drop() {
        let budget = Arc::new(GpuMemoryBudget::new(1024));
        let allocation = budget.reserve(512).unwrap();
        assert_eq!(allocation.bytes(), 512);
        assert_eq!(budget.used_bytes(), 512);
        drop(allocation);
        assert_eq!(budget.used_bytes(), 0);
    }

    #[test]
    fn rejects_zero_and_over_budget_reservations() {
        let budget = Arc::new(GpuMemoryBudget::new(1024));
        assert_eq!(
            budget.reserve(0).err(),
            Some(MemoryBudgetError::ZeroSizedAllocation)
        );
        assert_eq!(
            budget.reserve(2048).err(),
            Some(MemoryBudgetError::LimitExceeded {
                requested: 2048,
                used: 0,
                limit: 1024
            })
        );
    }

    #[test]
    fn concurrent_reservations_never_exceed_the_limit() {
        let budget = Arc::new(GpuMemoryBudget::new(1024));
        let workers: Vec<_> = (0..16)
            .map(|_| {
                let budget = Arc::clone(&budget);
                thread::spawn(move || budget.reserve(128).ok())
            })
            .collect();

        let allocations: Vec<_> = workers
            .into_iter()
            .filter_map(|worker| worker.join().expect("worker must not panic"))
            .collect();

        assert_eq!(allocations.len(), 8);
        assert_eq!(budget.used_bytes(), 1024);
        drop(allocations);
        assert_eq!(budget.used_bytes(), 0);
    }
}
