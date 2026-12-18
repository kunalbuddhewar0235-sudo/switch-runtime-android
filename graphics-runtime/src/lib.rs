//! Rust foundation for Peanut Native's Switch graphics translation runtime.
//!
//! This crate intentionally does not decode undocumented Maxwell packets or
//! claim to submit translated game workloads yet. It provides tested runtime
//! policy and memory primitives behind a stable C ABI.

pub mod device;
pub mod ffi;
pub mod frame_pacer;
pub mod memory;

pub use device::{
    AdrenoTarget, NativeDisplayExtent, TargetValidationError, VulkanDeviceSnapshot,
};
pub use frame_pacer::{FramePacer, FramePlan, FrameRateTarget, UnsupportedFrameRate};
pub use memory::{GpuAllocation, GpuMemoryBudget, GuestGpuRange, MemoryBudgetError, RangeError};
