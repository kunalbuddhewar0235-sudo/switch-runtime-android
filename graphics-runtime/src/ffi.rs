use crate::frame_pacer::FrameRateTarget;

/// Version 1.0 of the Peanut Native GPU C ABI.
pub const ABI_VERSION: u32 = 0x0001_0000;

/// Returns the C ABI version encoded as 0xMMMMmmmm.
#[no_mangle]
pub extern "C" fn peanut_native_gpu_abi_version() -> u32 {
    ABI_VERSION
}

/// Returns the frame period for supported game-native targets.
///
/// Returns zero for unsupported rates. The C++ caller is responsible for
/// passing the title's requested frame rate, not the display's maximum rate.
#[no_mangle]
pub extern "C" fn peanut_native_gpu_frame_period_ns(native_fps: u32) -> u64 {
    FrameRateTarget::try_from(native_fps).map_or(0, FrameRateTarget::period_ns)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn exposes_stable_abi_and_rejects_unsupported_rates() {
        assert_eq!(peanut_native_gpu_abi_version(), 0x0001_0000);
        assert_eq!(peanut_native_gpu_frame_period_ns(30), 33_333_333);
        assert_eq!(peanut_native_gpu_frame_period_ns(60), 16_666_666);
        assert_eq!(peanut_native_gpu_frame_period_ns(90), 0);
        assert_eq!(peanut_native_gpu_frame_period_ns(120), 0);
    }
}
