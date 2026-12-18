#![deny(unsafe_op_in_unsafe_fn)]

use core::ffi::c_char;

pub const ABI_VERSION: u32 = 1;
pub const DRIVER_NAME: &[u8] = b"Peanut Native GPU\0";

#[repr(C)]
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct DriverInfo {
    pub abi_version: u32,
    pub struct_size: u32,
    pub status: u32,
    pub reserved: u32,
}

#[repr(u32)]
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum DriverStatus {
    Ok = 0,
    InvalidArgument = 1,
    AbiMismatch = 2,
    BackendUnavailable = 3,
}

impl DriverInfo {
    #[must_use]
    pub fn bootstrap() -> Self {
        Self {
            abi_version: ABI_VERSION,
            struct_size: u32::try_from(core::mem::size_of::<Self>()).unwrap_or(u32::MAX),
            status: DriverStatus::BackendUnavailable as u32,
            reserved: 0,
        }
    }
}

#[no_mangle]
pub extern "C" fn peanut_gpu_driver_name() -> *const c_char {
    DRIVER_NAME.as_ptr().cast()
}

#[no_mangle]
pub extern "C" fn peanut_gpu_abi_version() -> u32 {
    ABI_VERSION
}

/// Writes bootstrap diagnostics into a caller-provided C ABI structure.
///
/// # Safety
///
/// When `out` is non-null and `out_size` is at least the size of
/// `DriverInfo`, the caller must ensure that `out` is properly aligned and
/// points to writable storage for one `DriverInfo`.
#[no_mangle]
pub unsafe extern "C" fn peanut_gpu_get_info(out: *mut DriverInfo, out_size: u32) -> u32 {
    if out.is_null() {
        return DriverStatus::InvalidArgument as u32;
    }

    let required_size =
        u32::try_from(core::mem::size_of::<DriverInfo>()).unwrap_or(u32::MAX);
    if out_size < required_size {
        return DriverStatus::AbiMismatch as u32;
    }

    // SAFETY: The function contract requires a valid, aligned, writable
    // DriverInfo buffer whenever the supplied size is sufficient.
    unsafe {
        out.write(DriverInfo::bootstrap());
    }
    DriverStatus::BackendUnavailable as u32
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn abi_reports_backend_unavailable_until_backend_is_real() {
        let info = DriverInfo::bootstrap();
        assert_eq!(info.abi_version, ABI_VERSION);
        assert_eq!(
            usize::try_from(info.struct_size).unwrap_or(usize::MAX),
            core::mem::size_of::<DriverInfo>()
        );
        assert_eq!(info.status, DriverStatus::BackendUnavailable as u32);
    }

    #[test]
    fn name_is_nul_terminated() {
        assert_eq!(DRIVER_NAME.last(), Some(&0));
    }

    #[test]
    fn ffi_rejects_null_output() {
        // SAFETY: A null pointer is explicitly rejected before any dereference.
        let status = unsafe { peanut_gpu_get_info(core::ptr::null_mut(), u32::MAX) };
        assert_eq!(status, DriverStatus::InvalidArgument as u32);
    }

    #[test]
    fn ffi_writes_bootstrap_info_to_a_valid_buffer() {
        let mut output = DriverInfo {
            abi_version: 0,
            struct_size: 0,
            status: 0,
            reserved: 0,
        };
        let output_size =
            u32::try_from(core::mem::size_of::<DriverInfo>()).unwrap_or(u32::MAX);

        // SAFETY: output is aligned, writable storage for exactly one DriverInfo.
        let status = unsafe { peanut_gpu_get_info(&raw mut output, output_size) };

        assert_eq!(status, DriverStatus::BackendUnavailable as u32);
        assert_eq!(output, DriverInfo::bootstrap());
    }

    #[test]
    fn ffi_rejects_a_buffer_smaller_than_the_abi_structure() {
        let mut output = DriverInfo::bootstrap();
        let output_size =
            u32::try_from(core::mem::size_of::<DriverInfo>()).unwrap_or(u32::MAX) - 1;

        // SAFETY: output is a valid aligned buffer; its declared size is too
        // small, so the function must reject it without writing.
        let status = unsafe { peanut_gpu_get_info(&raw mut output, output_size) };

        assert_eq!(status, DriverStatus::AbiMismatch as u32);
    }
}
