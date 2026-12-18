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
    pub const fn bootstrap() -> Self {
        Self {
            abi_version: ABI_VERSION,
            struct_size: core::mem::size_of::<Self>() as u32,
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

#[no_mangle]
pub extern "C" fn peanut_gpu_get_info(out: *mut DriverInfo, out_size: u32) -> u32 {
    if out.is_null() {
        return DriverStatus::InvalidArgument as u32;
    }
    if out_size < core::mem::size_of::<DriverInfo>() as u32 {
        return DriverStatus::AbiMismatch as u32;
    }
    // SAFETY: caller must provide a writable, aligned DriverInfo buffer.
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
            info.struct_size as usize,
            core::mem::size_of::<DriverInfo>()
        );
        assert_eq!(info.status, DriverStatus::BackendUnavailable as u32);
    }

    #[test]
    fn name_is_nul_terminated() {
        assert_eq!(DRIVER_NAME.last(), Some(&0));
    }
}
