//! Host-side resource lifetime and memory-budget accounting.
//!
//! This ledger does not allocate GPU memory, create Vulkan objects, issue
//! KGSL ioctls, or destroy backend objects. The Mesa/Freedreno backend remains
//! the owner of real Vulkan resources. The ledger provides checked metadata
//! that an integration layer can use to audit resource ownership and defer
//! bookkeeping release until its unified completion epoch has passed.
//!
//! Callers must serialize mutations (for example, with a mutex in the adapter).
//! Do not call backend callbacks while holding that lock. Retire/collect first,
//! then perform backend work outside the critical section.

use core::sync::atomic::{AtomicU64, Ordering};

static NEXT_LEDGER_ID: AtomicU64 = AtomicU64::new(1);

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum ResourceKind {
    Buffer,
    Image,
    Sampler,
    Pipeline,
    DescriptorPool,
    CommandPool,
    Synchronization,
    Other,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
enum SlotState {
    Free,
    Live,
    Retiring,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum ResourceState {
    Live,
    Retiring,
}

/// Opaque, generation-tagged logical resource identity.
///
/// A handle is valid only in the ledger that created it and only while its
/// slot generation matches. It is not a Vulkan handle or a pointer.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct ResourceHandle {
    ledger_id: u64,
    slot: usize,
    generation: u64,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum ResourceError {
    `Capacity`,
    `BudgetExceeded` { requested: u64, available: u64 },
    `ForeignHandle`,
    `StaleHandle`,
    `AlreadyRetiring`,
    `EpochRegression` { completed: u64, supplied: u64 },
    `EpochAlreadyCompleted` { completed: u64, supplied: u64 },
    `RetireBeforeLastUse` { last_use: u64, retire_after: u64 },
    `OwnerIdExhausted`,
    `AccountingOverflow`,
    `AccountingUnderflow`,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
struct ResourceSlot {
    generation: u64,
    kind: ResourceKind,
    bytes: u64,
    last_use_epoch: u64,
    retire_after_epoch: u64,
    state: SlotState,
}

impl ResourceSlot {
    const EMPTY: Self = Self {
        generation: 0,
        kind: ResourceKind::Other,
        bytes: 0,
        last_use_epoch: 0,
        retire_after_epoch: 0,
        state: SlotState::Free,
    };
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct ResourceRecord {
    pub kind: ResourceKind,
    pub bytes: u64,
    pub state: ResourceState,
    pub last_use_epoch: u64,
    pub retire_after_epoch: Option<u64>,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct ResourceLedgerSnapshot {
    /// Soft admission budget supplied by the integration layer.
    pub budget_bytes: u64,
    /// Bytes still owned or potentially in use by tracked resources.
    pub tracked_bytes: u64,
    /// Subset of tracked bytes waiting for safe retirement.
    pub pending_release_bytes: u64,
    /// Budget remaining for new tracked resources; zero when over budget.
    pub available_bytes: u64,
    pub live_resources: usize,
    pub retiring_resources: usize,
    pub completed_epoch: u64,
}

/// Bounded metadata ledger for backend-owned resource lifetimes.
///
/// The adapter supplies a soft budget based on its current Vulkan/Android
/// memory-budget view. This is accounting only: it does not reserve or protect
/// physical memory, and it must not be treated as a dedicated-VRAM allocator.
pub struct ResourceLedger<const N: usize> {
    ledger_id: u64,
    budget_bytes: u64,
    tracked_bytes: u64,
    pending_release_bytes: u64,
    completed_epoch: u64,
    slots: [ResourceSlot; N],
}

impl<const N: usize> ResourceLedger<N> {
    /// Creates an empty ledger with a caller-supplied soft accounting budget.
    #[must_use]
    pub const fn new(budget_bytes: u64) -> Self {
        Self {
            ledger_id: 0,
            budget_bytes,
            tracked_bytes: 0,
            pending_release_bytes: 0,
            completed_epoch: 0,
            slots: [ResourceSlot::EMPTY; N],
        }
    }

    /// Updates the soft admission budget without changing existing resources.
    ///
    /// Lowering the budget below current usage does not invalidate live
    /// resources; it prevents further allocations until usage falls.
    pub fn set_budget_bytes(&mut self, budget_bytes: u64) {
        self.budget_bytes = budget_bytes;
    }

    /// Tracks a backend resource and returns a ledger-local opaque handle.
    ///
    /// # Errors
    ///
    /// Returns `BudgetExceeded` when the request exceeds the remaining soft
    /// budget, `Capacity` when no reusable slot is available, `OwnerIdExhausted`
    /// when a unique ledger ID cannot be issued, and `AccountingOverflow` if
    /// byte accounting cannot be represented.
    pub fn allocate(
        &mut self,
        kind: ResourceKind,
        bytes: u64,
    ) -> Result<ResourceHandle, ResourceError> {
        let available = self.available_bytes();
        if bytes > available {
            return Err(ResourceError::`BudgetExceeded` {
                requested: bytes,
                available,
            });
        }

        let slot_index = self
            .slots
            .iter()
            .position(|slot| slot.state == SlotState::Free && slot.generation < u64::MAX)
            .ok_or(ResourceError::`Capacity`)?;
        let tracked_bytes = self
            .tracked_bytes
            .checked_add(bytes)
            .ok_or(ResourceError::`AccountingOverflow`)?;
        let generation = self.slots[slot_index]
            .generation
            .checked_add(1)
            .ok_or(ResourceError::`Capacity`)?;
        let ledger_id = if self.ledger_id == 0 {
            NEXT_LEDGER_ID
                .fetch_update(Ordering::Relaxed, Ordering::Relaxed, |next| {
                    next.checked_add(1)
                })
                .map_err(|_| ResourceError::`OwnerIdExhausted`)?
        } else {
            self.ledger_id
        };

        self.ledger_id = ledger_id;
        self.tracked_bytes = tracked_bytes;
        self.slots[slot_index] = ResourceSlot {
            generation,
            kind,
            bytes,
            last_use_epoch: 0,
            retire_after_epoch: 0,
            state: SlotState::Live,
        };

        Ok(ResourceHandle {
            ledger_id,
            slot: slot_index,
            generation,
        })
    }

    /// Records the latest unified submission epoch that may access a resource.
    ///
    /// The integration layer must only advance epochs after queue dependencies
    /// have been accounted for. Multiple resources may share one epoch.
    ///
    /// # Errors
    ///
    /// Returns `ForeignHandle` or `StaleHandle` for an invalid handle,
    /// `AlreadyRetiring` after retirement begins, `EpochAlreadyCompleted` when
    /// the supplied epoch has completed, or `EpochRegression` when it moves
    /// behind the resource's recorded last use.
    pub fn mark_used(
        &mut self,
        handle: ResourceHandle,
        use_epoch: u64,
    ) -> Result<(), ResourceError> {
        let index = self.slot_index(handle)?;
        let slot = &mut self.slots[index];
        if slot.state == SlotState::Retiring {
            return Err(ResourceError::`AlreadyRetiring`);
        }
        if use_epoch <= self.completed_epoch {
            return Err(ResourceError::`EpochAlreadyCompleted` {
                completed: self.completed_epoch,
                supplied: use_epoch,
            });
        }
        if use_epoch < slot.last_use_epoch {
            return Err(ResourceError::`EpochRegression` {
                completed: slot.last_use_epoch,
                supplied: use_epoch,
            });
        }
        slot.last_use_epoch = use_epoch;
        Ok(())
    }

    /// Moves a live resource into deferred retirement.
    ///
    /// retire_after_epoch must cover the resource's last recorded use. Its
    /// bytes remain in tracked_bytes until collect observes completion.
    ///
    /// # Errors
    ///
    /// Returns `ForeignHandle` or `StaleHandle` for an invalid handle,
    /// `AlreadyRetiring` for repeated retirement, `RetireBeforeLastUse` when the
    /// safe epoch is too early, or `AccountingOverflow` if pending-release
    /// accounting cannot be represented.
    pub fn retire(
        &mut self,
        handle: ResourceHandle,
        retire_after_epoch: u64,
    ) -> Result<(), ResourceError> {
        let index = self.slot_index(handle)?;
        let slot = self.slots[index];
        if slot.state == SlotState::Retiring {
            return Err(ResourceError::`AlreadyRetiring`);
        }
        if retire_after_epoch < slot.last_use_epoch {
            return Err(ResourceError::`RetireBeforeLastUse` {
                last_use: slot.last_use_epoch,
                retire_after: retire_after_epoch,
            });
        }
        let pending_release_bytes = self
            .pending_release_bytes
            .checked_add(slot.bytes)
            .ok_or(ResourceError::`AccountingOverflow`)?;

        self.pending_release_bytes = pending_release_bytes;
        self.slots[index].retire_after_epoch = retire_after_epoch;
        self.slots[index].state = SlotState::Retiring;
        Ok(())
    }

    /// Releases ledger entries whose safe-retirement epoch has completed.
    ///
    /// The returned count is the number of slots made reusable. This method
    /// updates metadata only; the adapter must destroy backend objects at the
    /// appropriate point and outside any ledger lock.
    ///
    /// # Errors
    ///
    /// Returns `EpochRegression` if the completion epoch moves backwards, or
    /// `AccountingUnderflow` if internal byte-accounting invariants are broken.
    pub fn collect(&mut self, completed_epoch: u64) -> Result<usize, ResourceError> {
        if completed_epoch < self.completed_epoch {
            return Err(ResourceError::`EpochRegression` {
                completed: self.completed_epoch,
                supplied: completed_epoch,
            });
        }
        self.completed_epoch = completed_epoch;

        let mut collected = 0;
        for slot in &mut self.slots {
            if slot.state == SlotState::Retiring && slot.retire_after_epoch <= self.completed_epoch
            {
                self.tracked_bytes = self
                    .tracked_bytes
                    .checked_sub(slot.bytes)
                    .ok_or(ResourceError::`AccountingUnderflow`)?;
                self.pending_release_bytes = self
                    .pending_release_bytes
                    .checked_sub(slot.bytes)
                    .ok_or(ResourceError::`AccountingUnderflow`)?;
                slot.kind = ResourceKind::Other;
                slot.bytes = 0;
                slot.last_use_epoch = 0;
                slot.retire_after_epoch = 0;
                slot.state = SlotState::Free;
                collected += 1;
            }
        }
        Ok(collected)
    }

    /// Returns metadata for a live or retiring handle.
    ///
    /// # Errors
    ///
    /// Returns `ForeignHandle` or `StaleHandle` when the handle does not identify
    /// a current resource in this ledger.
    pub fn describe(&self, handle: ResourceHandle) -> Result<ResourceRecord, ResourceError> {
        let index = self.slot_index(handle)?;
        let slot = self.slots[index];
        Ok(ResourceRecord {
            kind: slot.kind,
            bytes: slot.bytes,
            state: match slot.state {
                SlotState::Live => ResourceState::Live,
                SlotState::Retiring => ResourceState::Retiring,
                SlotState::Free => return Err(ResourceError::`StaleHandle`),
            },
            last_use_epoch: slot.last_use_epoch,
            retire_after_epoch: (slot.state == SlotState::Retiring)
                .then_some(slot.retire_after_epoch),
        })
    }

    /// Returns a consistent snapshot of this ledger's accounting state.
    #[must_use]
    pub fn snapshot(&self) -> ResourceLedgerSnapshot {
        let mut live_resources = 0;
        let mut retiring_resources = 0;
        for slot in &self.slots {
            match slot.state {
                SlotState::Free => {}
                SlotState::Live => live_resources += 1,
                SlotState::Retiring => retiring_resources += 1,
            }
        }
        ResourceLedgerSnapshot {
            budget_bytes: self.budget_bytes,
            tracked_bytes: self.tracked_bytes,
            pending_release_bytes: self.pending_release_bytes,
            available_bytes: self.available_bytes(),
            live_resources,
            retiring_resources,
            completed_epoch: self.completed_epoch,
        }
    }

    fn available_bytes(&self) -> u64 {
        self.budget_bytes.saturating_sub(self.tracked_bytes)
    }

    fn slot_index(&self, handle: ResourceHandle) -> Result<usize, ResourceError> {
        if self.ledger_id == 0 || handle.ledger_id != self.ledger_id {
            return Err(ResourceError::`ForeignHandle`);
        }
        let slot = self
            .slots
            .get(handle.slot)
            .ok_or(ResourceError::`StaleHandle`)?;
        if slot.generation != handle.generation || slot.state == SlotState::Free {
            return Err(ResourceError::`StaleHandle`);
        }
        Ok(handle.slot)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn budget_accounts_for_live_and_retiring_resources() {
        let mut ledger = ResourceLedger::<4>::new(100);
        let buffer = ledger.allocate(ResourceKind::Buffer, 64).unwrap();
        let snapshot = ledger.snapshot();
        assert_eq!(snapshot.tracked_bytes, 64);
        assert_eq!(snapshot.available_bytes, 36);

        assert_eq!(
            ledger.allocate(ResourceKind::Image, 37),
            Err(ResourceError::`BudgetExceeded` {
                requested: 37,
                available: 36,
            })
        );
        ledger.retire(buffer, 0).unwrap();
        let snapshot = ledger.snapshot();
        assert_eq!(snapshot.tracked_bytes, 64);
        assert_eq!(snapshot.pending_release_bytes, 64);
        assert_eq!(snapshot.available_bytes, 36);
    }

    #[test]
    fn resource_reuse_increments_generation_and_rejects_stale_handles() {
        let mut ledger = ResourceLedger::<1>::new(256);
        let old_handle = ledger.allocate(ResourceKind::Buffer, 128).unwrap();
        ledger.retire(old_handle, 0).unwrap();
        assert_eq!(ledger.collect(0), Ok(1));

        let new_handle = ledger.allocate(ResourceKind::Image, 128).unwrap();
        assert_ne!(old_handle, new_handle);
        assert_eq!(ledger.describe(old_handle), Err(ResourceError::`StaleHandle`));
        assert_eq!(
            ledger.describe(new_handle).unwrap().kind,
            ResourceKind::Image
        );
    }

    #[test]
    fn retirement_waits_for_the_last_use_epoch() {
        let mut ledger = ResourceLedger::<2>::new(1024);
        let image = ledger.allocate(ResourceKind::Image, 512).unwrap();
        ledger.mark_used(image, 7).unwrap();

        assert_eq!(
            ledger.retire(image, 6),
            Err(ResourceError::`RetireBeforeLastUse` {
                last_use: 7,
                retire_after: 6,
            })
        );
        ledger.retire(image, 7).unwrap();

        assert_eq!(ledger.snapshot().tracked_bytes, 512);
        assert_eq!(ledger.collect(6), Ok(0));
        assert_eq!(ledger.snapshot().pending_release_bytes, 512);
        assert_eq!(ledger.collect(7), Ok(1));
        assert_eq!(ledger.snapshot().tracked_bytes, 0);
        assert_eq!(ledger.snapshot().pending_release_bytes, 0);
    }

    #[test]
    fn handles_cannot_cross_ledger_boundaries() {
        let mut first = ResourceLedger::<2>::new(1024);
        let second = ResourceLedger::<2>::new(1024);
        let handle = first.allocate(ResourceKind::Buffer, 64).unwrap();

        assert_eq!(second.describe(handle), Err(ResourceError::`ForeignHandle`));
    }

    #[test]
    fn completed_epoch_cannot_move_backwards() {
        let mut ledger = ResourceLedger::<2>::new(1024);
        let handle = ledger.allocate(ResourceKind::Buffer, 64).unwrap();
        ledger.mark_used(handle, 5).unwrap();
        ledger.retire(handle, 5).unwrap();
        assert_eq!(ledger.collect(5), Ok(1));

        assert_eq!(
            ledger.collect(4),
            Err(ResourceError::`EpochRegression` {
                completed: 5,
                supplied: 4,
            })
        );
        assert_eq!(ledger.mark_used(handle, 5), Err(ResourceError::`StaleHandle`));
    }

    #[test]
    fn lowering_budget_does_not_invalidate_existing_resources() {
        let mut ledger = ResourceLedger::<2>::new(512);
        let handle = ledger.allocate(ResourceKind::Image, 384).unwrap();
        ledger.set_budget_bytes(128);

        let snapshot = ledger.snapshot();
        assert_eq!(snapshot.tracked_bytes, 384);
        assert_eq!(snapshot.available_bytes, 0);
        assert_eq!(ledger.describe(handle).unwrap().bytes, 384);
        assert_eq!(
            ledger.allocate(ResourceKind::Buffer, 1),
            Err(ResourceError::`BudgetExceeded` {
                requested: 1,
                available: 0,
            })
        );
    }
}
