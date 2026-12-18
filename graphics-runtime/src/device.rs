use crate::frame_pacer::FrameRateTarget;

/// Vulkan vendor identifier assigned to Qualcomm.
pub const QUALCOMM_VENDOR_ID: u32 = 0x5143;

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct VulkanDeviceSnapshot {
    pub name: String,
    pub vendor_id: u32,
    pub device_id: u32,
    pub api_version_major: u32,
    pub api_version_minor: u32,
    pub max_image_dimension_2d: u32,
    pub graphics_queue_family: Option<u32>,
    pub compute_queue_family: Option<u32>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct NativeDisplayExtent {
    pub width: u32,
    pub height: u32,
}

/// A validated Android/Adreno presentation target.
///
/// The extent is retained exactly as supplied. This type deliberately has no
/// scaling field or downscale fallback: callers must use the native extent or
/// report that the requested target is unsupported.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct AdrenoTarget {
    device: VulkanDeviceSnapshot,
    display: NativeDisplayExtent,
    frame_rate: FrameRateTarget,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub enum TargetValidationError {
    NotQualcomm {
        vendor_id: u32,
    },
    ZeroDisplayExtent,
    MissingGraphicsQueue,
    DisplayExceedsImageLimit {
        width: u32,
        height: u32,
        max_dimension: u32,
    },
}

impl AdrenoTarget {
    pub fn new(
        device: VulkanDeviceSnapshot,
        display: NativeDisplayExtent,
        frame_rate: FrameRateTarget,
    ) -> Result<Self, TargetValidationError> {
        if device.vendor_id != QUALCOMM_VENDOR_ID {
            return Err(TargetValidationError::NotQualcomm {
                vendor_id: device.vendor_id,
            });
        }
        if display.width == 0 || display.height == 0 {
            return Err(TargetValidationError::ZeroDisplayExtent);
        }
        if device.graphics_queue_family.is_none() {
            return Err(TargetValidationError::MissingGraphicsQueue);
        }
        if display.width > device.max_image_dimension_2d
            || display.height > device.max_image_dimension_2d
        {
            return Err(TargetValidationError::DisplayExceedsImageLimit {
                width: display.width,
                height: display.height,
                max_dimension: device.max_image_dimension_2d,
            });
        }

        Ok(Self {
            device,
            display,
            frame_rate,
        })
    }

    pub fn device(&self) -> &VulkanDeviceSnapshot {
        &self.device
    }

    pub fn display(&self) -> NativeDisplayExtent {
        self.display
    }

    pub fn frame_rate(&self) -> FrameRateTarget {
        self.frame_rate
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn test_device() -> VulkanDeviceSnapshot {
        VulkanDeviceSnapshot {
            name: "Qualcomm Adreno 810".to_owned(),
            vendor_id: QUALCOMM_VENDOR_ID,
            device_id: 0,
            api_version_major: 1,
            api_version_minor: 3,
            max_image_dimension_2d: 16_384,
            graphics_queue_family: Some(0),
            compute_queue_family: Some(0),
        }
    }

    #[test]
    fn accepts_adreno_and_preserves_native_extent() {
        let extent = NativeDisplayExtent {
            width: 1080,
            height: 2392,
        };
        let target = AdrenoTarget::new(test_device(), extent, FrameRateTarget::Native60).unwrap();
        assert_eq!(target.display(), extent);
        assert_eq!(target.frame_rate(), FrameRateTarget::Native60);
    }

    #[test]
    fn rejects_non_qualcomm_vendor() {
        let mut device = test_device();
        device.vendor_id = 0x10de;
        assert_eq!(
            AdrenoTarget::new(
                device,
                NativeDisplayExtent {
                    width: 1920,
                    height: 1080,
                },
                FrameRateTarget::Native30
            ),
            Err(TargetValidationError::NotQualcomm { vendor_id: 0x10de })
        );
    }

    #[test]
    fn rejects_missing_graphics_queue() {
        let mut device = test_device();
        device.graphics_queue_family = None;
        assert_eq!(
            AdrenoTarget::new(
                device,
                NativeDisplayExtent {
                    width: 1920,
                    height: 1080,
                },
                FrameRateTarget::Native60
            ),
            Err(TargetValidationError::MissingGraphicsQueue)
        );
    }

    #[test]
    fn rejects_extent_instead_of_downscaling_it() {
        let mut device = test_device();
        device.max_image_dimension_2d = 1000;
        assert_eq!(
            AdrenoTarget::new(
                device,
                NativeDisplayExtent {
                    width: 1080,
                    height: 2392,
                },
                FrameRateTarget::Native60
            ),
            Err(TargetValidationError::DisplayExceedsImageLimit {
                width: 1080,
                height: 2392,
                max_dimension: 1000,
            })
        );
    }
}
