//! Evidence-aware peer capability model and versioned GATT wire format.
//!
//! These flags describe features known to the local Host/Controller. A flag is
//! never treated as supported merely because the peer advertises it. The GATT
//! exchange is application metadata; it does not implement Link Layer HDT,
//! EKS, TAK, or CIS/IPU procedures.

pub const WIRE_SIZE: usize = 12;
const MAGIC: [u8; 4] = *b"PHC1";
const VERSION: u8 = 1;
const VALID_FLAGS: u16 = 0x001f;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct FeatureFlags(u16);

impl FeatureFlags {
    pub const NONE: Self = Self(0);
    pub const HDT_PHY: Self = Self(1 << 0);
    pub const HDT_PACKET_FORMAT_0: Self = Self(1 << 1);
    pub const EKS: Self = Self(1 << 2);
    pub const TAK: Self = Self(1 << 3);
    pub const CIS_PARAMETER_UPDATE: Self = Self(1 << 4);
    pub const ALL: Self = Self(VALID_FLAGS);

    pub const fn bits(self) -> u16 {
        self.0
    }

    pub const fn contains(self, flag: Self) -> bool {
        self.0 & flag.0 == flag.0
    }

    pub const fn intersection(self, other: Self) -> Self {
        Self(self.0 & other.0)
    }

    pub const fn union(self, other: Self) -> Self {
        Self(self.0 | other.0)
    }

    pub const fn without(self, flag: Self) -> Self {
        Self(self.0 & !flag.0)
    }

    fn from_wire(bits: u16) -> Result<Self, DecodeError> {
        if bits & !VALID_FLAGS != 0 {
            return Err(DecodeError::UnknownFlags);
        }
        Ok(Self(bits))
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum HdtSupport {
    Supported,
    NotSupported,
    Unknown,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct CapabilityRecord {
    /// Bits for which this endpoint has an authoritative local answer.
    known: FeatureFlags,
    /// Bits positively confirmed as supported; must be a subset of `known`.
    supported: FeatureFlags,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct NegotiatedCapabilities {
    /// A feature is known-negotiable only when both endpoints know its state.
    known: FeatureFlags,
    /// Positive intersection of local and peer support, restricted to known.
    supported: FeatureFlags,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DecodeError {
    WrongLength,
    BadMagic,
    UnsupportedVersion,
    UnknownFlags,
    SupportedButUnknown,
    MissingDependency,
    ReservedNonZero,
}

impl CapabilityRecord {
    pub fn new(known: FeatureFlags, supported: FeatureFlags) -> Result<Self, DecodeError> {
        if supported.bits() & !known.bits() != 0 {
            return Err(DecodeError::SupportedButUnknown);
        }
        if supported.contains(FeatureFlags::HDT_PACKET_FORMAT_0)
            && !supported.contains(FeatureFlags::HDT_PHY)
        {
            return Err(DecodeError::MissingDependency);
        }
        Ok(Self { known, supported })
    }

    /// Android API 37 reports HDT PHY support only. Other 7.0 features remain
    /// unknown until the platform exposes authoritative controller/host data.
    pub fn from_hdt_support(hdt: HdtSupport) -> Self {
        let (known, supported) = match hdt {
            HdtSupport::Supported => (FeatureFlags::HDT_PHY, FeatureFlags::HDT_PHY),
            HdtSupport::NotSupported => (FeatureFlags::HDT_PHY, FeatureFlags::NONE),
            HdtSupport::Unknown => (FeatureFlags::NONE, FeatureFlags::NONE),
        };
        Self { known, supported }
    }

    pub fn state(&self, flag: FeatureFlags) -> Option<bool> {
        if !self.known.contains(flag) {
            None
        } else {
            Some(self.supported.contains(flag))
        }
    }

    pub const fn known_features(&self) -> FeatureFlags {
        self.known
    }

    pub const fn supported_features(&self) -> FeatureFlags {
        self.supported
    }

    pub fn encode(&self) -> [u8; WIRE_SIZE] {
        let mut out = [0u8; WIRE_SIZE];
        out[0..4].copy_from_slice(&MAGIC);
        out[4] = VERSION;
        out[5] = WIRE_SIZE as u8;
        out[6..8].copy_from_slice(&self.known.bits().to_le_bytes());
        out[8..10].copy_from_slice(&self.supported.bits().to_le_bytes());
        // Bytes 10..12 are reserved and remain zero.
        out
    }

    pub fn decode(bytes: &[u8]) -> Result<Self, DecodeError> {
        if bytes.len() != WIRE_SIZE {
            return Err(DecodeError::WrongLength);
        }
        if bytes[0..4] != MAGIC {
            return Err(DecodeError::BadMagic);
        }
        if bytes[4] != VERSION {
            return Err(DecodeError::UnsupportedVersion);
        }
        if bytes[5] as usize != WIRE_SIZE {
            return Err(DecodeError::WrongLength);
        }
        if bytes[10] != 0 || bytes[11] != 0 {
            return Err(DecodeError::ReservedNonZero);
        }

        let known = FeatureFlags::from_wire(u16::from_le_bytes([bytes[6], bytes[7]]))?;
        let supported = FeatureFlags::from_wire(u16::from_le_bytes([bytes[8], bytes[9]]))?;
        Self::new(known, supported)
    }

    pub fn negotiate(&self, peer: &Self) -> NegotiatedCapabilities {
        let known = self.known.intersection(peer.known);
        let supported = self
            .supported
            .intersection(peer.supported)
            .intersection(known);

        // Both records enforce PF0 -> HDT PHY, so an intersection that
        // includes PF0 necessarily includes a mutual HDT PHY as well.
        NegotiatedCapabilities { known, supported }
    }
}

impl NegotiatedCapabilities {
    pub fn state(&self, flag: FeatureFlags) -> Option<bool> {
        if !self.known.contains(flag) {
            None
        } else {
            Some(self.supported.contains(flag))
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn wire_record_round_trips_all_feature_flags() {
        let record = CapabilityRecord::new(FeatureFlags::ALL, FeatureFlags::ALL).unwrap();
        assert_eq!(CapabilityRecord::decode(&record.encode()), Ok(record));
    }

    #[test]
    fn only_mutually_known_and_supported_features_are_negotiated() {
        let local = CapabilityRecord::new(
            FeatureFlags::ALL,
            FeatureFlags::HDT_PHY
                .union(FeatureFlags::HDT_PACKET_FORMAT_0)
                .union(FeatureFlags::EKS)
                .union(FeatureFlags::TAK),
        )
        .unwrap();
        let peer = CapabilityRecord::new(
            FeatureFlags::ALL,
            FeatureFlags::HDT_PHY
                .union(FeatureFlags::HDT_PACKET_FORMAT_0)
                .union(FeatureFlags::EKS)
                .union(FeatureFlags::CIS_PARAMETER_UPDATE),
        )
        .unwrap();

        let negotiated = local.negotiate(&peer);
        assert!(negotiated.supported.contains(FeatureFlags::HDT_PHY));
        assert!(negotiated.supported.contains(FeatureFlags::HDT_PACKET_FORMAT_0));
        assert!(negotiated.supported.contains(FeatureFlags::EKS));
        assert!(!negotiated.supported.contains(FeatureFlags::TAK));
        assert!(!negotiated.supported.contains(FeatureFlags::CIS_PARAMETER_UPDATE));
    }

    #[test]
    fn unknown_local_feature_is_not_assumed_supported_from_peer_claim() {
        let local = CapabilityRecord::from_hdt_support(HdtSupport::Supported);
        let peer = CapabilityRecord::new(FeatureFlags::ALL, FeatureFlags::ALL).unwrap();
        let negotiated = local.negotiate(&peer);

        assert_eq!(negotiated.state(FeatureFlags::HDT_PHY), Some(true));
        assert_eq!(negotiated.state(FeatureFlags::EKS), None);
        assert_eq!(negotiated.state(FeatureFlags::TAK), None);
        assert_eq!(negotiated.state(FeatureFlags::CIS_PARAMETER_UPDATE), None);
    }

    #[test]
    fn known_unsupported_on_either_endpoint_is_not_negotiated() {
        let local = CapabilityRecord::new(FeatureFlags::ALL, FeatureFlags::ALL).unwrap();
        let peer = CapabilityRecord::new(FeatureFlags::ALL, FeatureFlags::HDT_PHY).unwrap();
        let negotiated = local.negotiate(&peer);

        assert_eq!(negotiated.state(FeatureFlags::EKS), Some(false));
        assert_eq!(negotiated.state(FeatureFlags::TAK), Some(false));
    }

    #[test]
    fn packet_format_zero_requires_hdt_support_in_each_record() {
        assert_eq!(
            CapabilityRecord::new(
                FeatureFlags::HDT_PHY.union(FeatureFlags::HDT_PACKET_FORMAT_0),
                FeatureFlags::HDT_PACKET_FORMAT_0,
            ),
            Err(DecodeError::MissingDependency)
        );

        let local = CapabilityRecord::new(
            FeatureFlags::ALL,
            FeatureFlags::HDT_PHY.union(FeatureFlags::HDT_PACKET_FORMAT_0),
        )
        .unwrap();
        let peer = CapabilityRecord::new(FeatureFlags::ALL, FeatureFlags::HDT_PHY).unwrap();
        let negotiated = local.negotiate(&peer);

        assert_eq!(negotiated.state(FeatureFlags::HDT_PHY), Some(true));
        assert_eq!(negotiated.state(FeatureFlags::HDT_PACKET_FORMAT_0), Some(false));
    }

    #[test]
    fn rejects_inconsistent_or_malformed_records() {
        assert_eq!(
            CapabilityRecord::new(FeatureFlags::HDT_PHY, FeatureFlags::EKS),
            Err(DecodeError::SupportedButUnknown)
        );
        assert_eq!(
            CapabilityRecord::new(
                FeatureFlags::HDT_PHY.union(FeatureFlags::HDT_PACKET_FORMAT_0),
                FeatureFlags::HDT_PACKET_FORMAT_0
            ),
            Err(DecodeError::MissingDependency)
        );

        let valid = CapabilityRecord::new(FeatureFlags::ALL, FeatureFlags::ALL).unwrap();
        let mut bytes = valid.encode();
        bytes[0] = b'X';
        assert_eq!(CapabilityRecord::decode(&bytes), Err(DecodeError::BadMagic));

        let mut bytes = valid.encode();
        bytes[4] = 99;
        assert_eq!(CapabilityRecord::decode(&bytes), Err(DecodeError::UnsupportedVersion));

        let mut bytes = valid.encode();
        bytes[11] = 1;
        assert_eq!(CapabilityRecord::decode(&bytes), Err(DecodeError::ReservedNonZero));

        let mut bytes = valid.encode();
        bytes[6..8].copy_from_slice(&0x8000u16.to_le_bytes());
        assert_eq!(CapabilityRecord::decode(&bytes), Err(DecodeError::UnknownFlags));
    }
}
