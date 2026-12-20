#![deny(unsafe_op_in_unsafe_fn)]

#[cfg(target_os = "android")]
use eframe::egui;
mod capability;
#[cfg(target_os = "android")]
mod android_peer;

#[cfg(target_os = "android")]
use capability::{CapabilityRecord, FeatureFlags, HdtSupport};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum HdtCapability {
    Supported,
    NotSupported,
    BluetoothDisabled,
    PermissionRequired,
    ApiTooOld,
    AdapterUnavailable,
    UnknownStatus(i32),
}

#[cfg(target_os = "android")]
#[derive(Clone, Debug)]
struct ProbeReport {
    model: String,
    hardware: String,
    android_release: String,
    api_level: i32,
    capability: HdtCapability,
    le_2m: Option<bool>,
    le_coded: Option<bool>,
    extended_advertising: Option<bool>,
}

#[derive(Clone, Copy)]
struct StatusCodes {
    supported: i32,
    not_supported: i32,
    error_unknown: i32,
    bluetooth_disabled: i32,
}

fn map_hdt_status(status: i32, codes: StatusCodes) -> HdtCapability {
    if status == codes.supported {
        HdtCapability::Supported
    } else if status == codes.not_supported {
        HdtCapability::NotSupported
    } else if status == codes.bluetooth_disabled {
        HdtCapability::BluetoothDisabled
    } else if status == codes.error_unknown {
        HdtCapability::UnknownStatus(status)
    } else {
        HdtCapability::UnknownStatus(status)
    }
}

#[cfg(target_os = "android")]
fn query_android_hdt(
    app: &winit::platform::android::activity::AndroidApp,
) -> Result<ProbeReport, String> {
    use jni::{objects::{JObject, JString, JValue}, JavaVM};

    // AndroidApp owns the VM and Activity global reference. Do not delete the
    // borrowed Activity reference when this JNI wrapper leaves scope.
    let vm = unsafe { JavaVM::from_raw(app.vm_as_ptr().cast()) }
        .map_err(|e| format!("Could not access Android Java VM: {e}"))?;
    let mut env = vm
        .attach_current_thread()
        .map_err(|e| format!("Could not attach JNI thread: {e}"))?;

    let activity_ptr = app.activity_as_ptr() as jni::sys::jobject;
    if activity_ptr.is_null() {
        return Err("Android Activity reference is unavailable".to_owned());
    }
    let activity = std::mem::ManuallyDrop::new(unsafe { JObject::from_raw(activity_ptr) });

    let version_class = env
        .find_class("android/os/Build$VERSION")
        .map_err(|e| format!("Android version lookup failed: {e}"))?;
    let api_level = env
        .get_static_field(&version_class, "SDK_INT", "I")
        .and_then(|v| v.i())
        .map_err(|e| format!("Could not read Android API level: {e}"))?;

    let build_class = env
        .find_class("android/os/Build")
        .map_err(|e| format!("Android build information lookup failed: {e}"))?;
    let model_obj = env
        .get_static_field(&build_class, "MODEL", "Ljava/lang/String;")
        .and_then(|v| v.l())
        .map_err(|e| format!("Could not read device model: {e}"))?;
    let hardware_obj = env
        .get_static_field(&build_class, "HARDWARE", "Ljava/lang/String;")
        .and_then(|v| v.l())
        .map_err(|e| format!("Could not read hardware identifier: {e}"))?;
    let release_obj = env
        .get_static_field(&version_class, "RELEASE", "Ljava/lang/String;")
        .and_then(|v| v.l())
        .map_err(|e| format!("Could not read Android release: {e}"))?;

    let model: String = env
        .get_string(&JString::from(model_obj))
        .map_err(|e| format!("Could not decode device model: {e}"))?
        .into();
    let hardware: String = env
        .get_string(&JString::from(hardware_obj))
        .map_err(|e| format!("Could not decode hardware identifier: {e}"))?
        .into();
    let android_release: String = env
        .get_string(&JString::from(release_obj))
        .map_err(|e| format!("Could not decode Android release: {e}"))?
        .into();

    if api_level < 37 {
        return Ok(ProbeReport {
            model,
            hardware,
            android_release,
            api_level,
            capability: HdtCapability::ApiTooOld,
            le_2m: None,
            le_coded: None,
            extended_advertising: None,
        });
    }

    if !android_peer::has_connect_permission(app)? {
        android_peer::request_connect_permission(app)?;
        return Ok(ProbeReport {
            model,
            hardware,
            android_release,
            api_level,
            capability: HdtCapability::PermissionRequired,
            le_2m: None,
            le_coded: None,
            extended_advertising: None,
        });
    }

    let context_class = env
        .find_class("android/content/Context")
        .map_err(|e| format!("Android Context lookup failed: {e}"))?;
    let service_name = env
        .get_static_field(&context_class, "BLUETOOTH_SERVICE", "Ljava/lang/String;")
        .and_then(|v| v.l())
        .map_err(|e| format!("Bluetooth service name lookup failed: {e}"))?;
    let service_args = [JValue::Object(&service_name)];
    let manager = env
        .call_method(
            &*activity,
            "getSystemService",
            "(Ljava/lang/String;)Ljava/lang/Object;",
            &service_args,
        )
        .and_then(|v| v.l())
        .map_err(|e| {
            if env.exception_check().unwrap_or(false) {
                let _ = env.exception_clear();
            }
            format!("Could not obtain Android Bluetooth service: {e}")
        })?;

    if manager.is_null() {
        return Ok(ProbeReport {
            model,
            hardware,
            android_release,
            api_level,
            capability: HdtCapability::AdapterUnavailable,
            le_2m: None,
            le_coded: None,
            extended_advertising: None,
        });
    }

    let adapter = env
        .call_method(&manager, "getAdapter", "()Landroid/bluetooth/BluetoothAdapter;", &[])
        .and_then(|v| v.l())
        .map_err(|e| {
            if env.exception_check().unwrap_or(false) {
                let _ = env.exception_clear();
            }
            format!("Could not obtain Bluetooth adapter: {e}")
        })?;

    if adapter.is_null() {
        return Ok(ProbeReport {
            model,
            hardware,
            android_release,
            api_level,
            capability: HdtCapability::AdapterUnavailable,
            le_2m: None,
            le_coded: None,
            extended_advertising: None,
        });
    }

    // Read-only capability query. This build does not scan, pair, connect or
    // request a PHY change.
    let status = env
        .call_method(&adapter, "isLeHighDataThroughputPhySupported", "()I", &[])
        .and_then(|v| v.i())
        .map_err(|e| {
            if env.exception_check().unwrap_or(false) {
                let _ = env.exception_clear();
            }
            format!("Android HDT capability query failed: {e}")
        })?;

    let status_class = env
        .find_class("android/bluetooth/BluetoothStatusCodes")
        .map_err(|e| format!("Bluetooth status-code lookup failed: {e}"))?;
    let supported = env
        .get_static_field(&status_class, "FEATURE_SUPPORTED", "I")
        .and_then(|v| v.i())
        .map_err(|e| format!("Could not read FEATURE_SUPPORTED: {e}"))?;
    let not_supported = env
        .get_static_field(&status_class, "FEATURE_NOT_SUPPORTED", "I")
        .and_then(|v| v.i())
        .map_err(|e| format!("Could not read FEATURE_NOT_SUPPORTED: {e}"))?;
    let error_unknown = env
        .get_static_field(&status_class, "ERROR_UNKNOWN", "I")
        .and_then(|v| v.i())
        .map_err(|e| format!("Could not read ERROR_UNKNOWN: {e}"))?;
    let bluetooth_disabled = env
        .get_static_field(&status_class, "ERROR_BLUETOOTH_NOT_ENABLED", "I")
        .and_then(|v| v.i())
        .map_err(|e| format!("Could not read ERROR_BLUETOOTH_NOT_ENABLED: {e}"))?;

    let capability = map_hdt_status(status, StatusCodes {
        supported,
        not_supported,
        error_unknown,
        bluetooth_disabled,
    });

    let le_2m = query_bool(&mut env, &adapter, "isLe2MPhySupported");
    let le_coded = query_bool(&mut env, &adapter, "isLeCodedPhySupported");
    let extended_advertising = query_bool(&mut env, &adapter, "isLeExtendedAdvertisingSupported");

    Ok(ProbeReport {
        model,
        hardware,
        android_release,
        api_level,
        capability,
        le_2m,
        le_coded,
        extended_advertising,
    })
}

#[cfg(target_os = "android")]
fn query_bool(
    env: &mut jni::JNIEnv<'_>,
    adapter: &jni::objects::JObject<'_>,
    method: &str,
) -> Option<bool> {
    match env.call_method(adapter, method, "()Z", &[]).and_then(|v| v.z()) {
        Ok(value) => Some(value),
        Err(_) => {
            if env.exception_check().unwrap_or(false) {
                let _ = env.exception_clear();
            }
            None
        }
    }
}

#[cfg(target_os = "android")]
struct HdtInspectorApp {
    #[cfg(target_os = "android")]
    android_app: winit::platform::android::activity::AndroidApp,
    report: Result<ProbeReport, String>,
    #[cfg(target_os = "android")]
    peer_status: String,
    #[cfg(target_os = "android")]
    peer_phy_status: String,
    #[cfg(target_os = "android")]
    negotiated: Option<capability::NegotiatedCapabilities>,
    #[cfg(target_os = "android")]
    peer_started: bool,
    #[cfg(target_os = "android")]
    last_peer_poll: std::time::Instant,
}

#[cfg(target_os = "android")]
impl HdtInspectorApp {
    #[cfg(target_os = "android")]
    fn new(app: winit::platform::android::activity::AndroidApp) -> Self {
        let report = query_android_hdt(&app);
        Self {
            android_app: app,
            report,
            peer_status: "Not started".to_owned(),
            peer_phy_status: "Not requested".to_owned(),
            negotiated: None,
            peer_started: false,
            last_peer_poll: std::time::Instant::now(),
        }
    }

    fn refresh(&mut self) {
        #[cfg(target_os = "android")]
        {
            self.report = query_android_hdt(&self.android_app);
        }
    }

    #[cfg(target_os = "android")]
    fn local_capability_record(&self) -> CapabilityRecord {
        let support = match &self.report {
            Ok(report) => android_peer::hdt_support_from_status(report.capability),
            Err(_) => HdtSupport::Unknown,
        };
        CapabilityRecord::from_hdt_support(support)
    }

    #[cfg(target_os = "android")]
    fn start_peer_mode(&mut self, peripheral: bool) {
        let local = self.local_capability_record();
        match android_peer::start(&self.android_app, peripheral, &local) {
            Ok(status) => {
                self.peer_started = status.starts_with("Peripheral starting:")
                    || status.starts_with("Peripheral advertising")
                    || status.starts_with("Central scanning for");
                self.peer_status = status;
                self.negotiated = None;
                self.peer_phy_status = "Not requested".to_owned();
            }
            Err(error) => {
                self.peer_status = format!("Could not start peer mode: {error}");
                self.peer_started = false;
            }
        }
    }

    #[cfg(target_os = "android")]
    fn stop_peer_mode(&mut self) {
        match android_peer::stop(&self.android_app) {
            Ok(()) => self.peer_status = "Stopped".to_owned(),
            Err(error) => self.peer_status = format!("Stop failed: {error}"),
        }
        self.peer_started = false;
        self.negotiated = None;
        self.peer_phy_status = "Not requested".to_owned();
    }

    #[cfg(target_os = "android")]
    fn poll_peer_state(&mut self) {
        if !self.peer_started
            || self.last_peer_poll.elapsed() < std::time::Duration::from_millis(500)
        {
            return;
        }
        self.last_peer_poll = std::time::Instant::now();
        self.peer_status = android_peer::status(&self.android_app)
            .unwrap_or_else(|error| format!("Status unavailable: {error}"));
        self.peer_phy_status = android_peer::phy_status(&self.android_app)
            .unwrap_or_else(|error| format!("PHY status unavailable: {error}"));
        match android_peer::remote_capabilities(&self.android_app) {
            Ok(remote) => {
                self.negotiated = remote.map(|peer| self.local_capability_record().negotiate(&peer));
            }
            Err(error) => {
                self.peer_status = format!("{} · peer record error: {error}", self.peer_status);
                self.negotiated = None;
            }
        }
    }

    #[cfg(target_os = "android")]
    fn peer_ui(&mut self, ui: &mut egui::Ui) {
        ui.add_space(14.0);
        ui.separator();
        ui.heading("Peer-to-peer capability exchange");
        ui.label("Run LE HDT Manager on both devices. Start one as Peripheral and the other as Central. Discovery, connection and capability exchange use standard Bluetooth LE. This milestone does not activate any controller-level Bluetooth 7.0 feature.");
        ui.horizontal_wrapped(|ui| {
            if ui.button("Start as Peripheral").clicked() {
                self.start_peer_mode(true);
            }
            if ui.button("Start as Central").clicked() {
                self.start_peer_mode(false);
            }
            if ui.button("Stop").clicked() {
                self.stop_peer_mode();
            }
        });
        ui.label(format!("Peer state: {}", self.peer_status));
        ui.label(format!("Active PHY callback: {}", self.peer_phy_status));

        if let Some(negotiated) = self.negotiated {
            ui.add_space(6.0);
            ui.label(egui::RichText::new("MUTUAL CAPABILITIES").small().weak());
            feature_row(ui, "HDT PHY", negotiated.state(FeatureFlags::HDT_PHY));
            feature_row(ui, "HDT Packet Format 0", negotiated.state(FeatureFlags::HDT_PACKET_FORMAT_0));
            feature_row(ui, "Encryption Key Schedule (EKS)", negotiated.state(FeatureFlags::EKS));
            feature_row(ui, "Transient Application Key (TAK)", negotiated.state(FeatureFlags::TAK));
            feature_row(ui, "CIS parameter update (IPU)", negotiated.state(FeatureFlags::CIS_PARAMETER_UPDATE));
        } else {
            ui.label("Peer capabilities: not received yet.");
        }

        ui.add_space(6.0);
        ui.label(egui::RichText::new("The flags are an application-level capability exchange, not controller activation. Android currently supplies only the local HDT PHY result here; PF0, EKS, TAK and CIS/IPU remain Unknown unless a platform API provides authoritative values.").small().weak());
        ui.label(egui::RichText::new("No PHY preference or controller activation is issued in this milestone. TX/RX PHY callbacks are displayed only as passive observations.").small().weak());

        if self.peer_started {
            ui.ctx().request_repaint_after(std::time::Duration::from_millis(500));
        }
    }

}


#[cfg(target_os = "android")]
impl Drop for HdtInspectorApp {
    fn drop(&mut self) {
        let _ = android_peer::stop(&self.android_app);
        self.peer_started = false;
    }
}

#[cfg(target_os = "android")]
impl eframe::App for HdtInspectorApp {
    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        ui.ctx().set_visuals(egui::Visuals::dark());
        #[cfg(target_os = "android")]
        self.poll_peer_state();
        ui.add_space(5.0);
            ui.horizontal(|ui| {
                ui.heading(egui::RichText::new("LE HDT Manager").strong());
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    ui.label(egui::RichText::new("RUST · ANDROID").small().weak());
                });
            });
            ui.label(egui::RichText::new("Bluetooth LE High Data Throughput · Local radio check").weak());
            ui.add_space(12.0);

            if ui.button("↻  Refresh controller capability").clicked() {
                self.refresh();
            }
            ui.add_space(10.0);

            match &self.report {
                Ok(report) => {
                    egui::Frame::group(ui.style()).show(ui, |ui| {
                        ui.label(egui::RichText::new("LOCAL CONTROLLER RESULT").small().weak());
                        ui.add_space(5.0);
                        match report.capability {
                            HdtCapability::Supported => {
                                ui.colored_label(egui::Color32::LIGHT_GREEN, egui::RichText::new("HDT SUPPORTED").size(25.0).strong());
                                ui.label("Android reports that this phone's Bluetooth controller supports the LE HDT PHY.");
                            }
                            HdtCapability::NotSupported => {
                                ui.colored_label(egui::Color32::LIGHT_RED, egui::RichText::new("HDT NOT SUPPORTED").size(25.0).strong());
                                ui.label("The local Bluetooth controller reports that it does not support the HDT PHY.");
                            }
                            HdtCapability::BluetoothDisabled => {
                                ui.colored_label(egui::Color32::YELLOW, egui::RichText::new("BLUETOOTH OFF").size(25.0).strong());
                                ui.label("Turn Bluetooth on in Android Settings, then refresh the check.");
                            }
                            HdtCapability::PermissionRequired => {
                                ui.colored_label(egui::Color32::YELLOW, egui::RichText::new("BLUETOOTH CONNECT PERMISSION REQUIRED").size(20.0).strong());
                                ui.label("Grant Nearby devices / Bluetooth Connect permission in the Android prompt, then refresh the controller check.");
                            }
                            HdtCapability::ApiTooOld => {
                                ui.colored_label(egui::Color32::YELLOW, egui::RichText::new("ANDROID API TOO OLD").size(22.0).strong());
                                ui.label("The public HDT capability query requires Android API 37 or later.");
                            }
                            HdtCapability::AdapterUnavailable => {
                                ui.colored_label(egui::Color32::LIGHT_RED, egui::RichText::new("BLUETOOTH ADAPTER UNAVAILABLE").size(20.0).strong());
                                ui.label("Android did not return a Bluetooth adapter for this device.");
                            }
                            HdtCapability::UnknownStatus(code) => {
                                ui.colored_label(egui::Color32::YELLOW, egui::RichText::new("HDT STATUS UNKNOWN").size(22.0).strong());
                                ui.label(format!("Android returned status code {code}. This is not evidence of support or non-support."));
                            }
                        }
                    });

                    ui.add_space(12.0);
                    egui::Grid::new("device_details").num_columns(2).spacing([12.0, 7.0]).show(ui, |ui| {
                        detail_row(ui, "Device", &report.model);
                        detail_row(ui, "Hardware", &report.hardware);
                        detail_row(ui, "Android", &report.android_release);
                        detail_row(ui, "API level", &report.api_level.to_string());
                    });

                    ui.add_space(14.0);
                    ui.heading("Radio capability context");
                    capability_row(ui, "LE 2M PHY", report.le_2m);
                    capability_row(ui, "LE Coded PHY", report.le_coded);
                    capability_row(ui, "LE Extended Advertising", report.extended_advertising);

                    ui.add_space(14.0);
                    ui.heading("What this result means");
                    match report.capability {
                        HdtCapability::Supported => {
                            ui.label("The local controller reports HDT capability. This milestone exchanges that result with a peer over standard LE; controller-level HDT activation is intentionally deferred.");
                        }
                        HdtCapability::NotSupported => {
                            ui.label("This app cannot add HDT modulation to unsupported radio hardware. Standard LE remains available, and the capability record will advertise HDT as known-unsupported. Controller-level activation is not attempted.");
                        }
                        _ => {
                            ui.label("Resolve the status shown above and refresh. Peer discovery and GATT exchange are available separately and require explicit Bluetooth permissions.");
                        }
                    }
                }
                Err(error) => {
                    egui::Frame::group(ui.style()).show(ui, |ui| {
                        ui.colored_label(egui::Color32::LIGHT_RED, egui::RichText::new("CAPABILITY CHECK FAILED").strong());
                        ui.label(error);
                    });
                    ui.label("Refresh after checking Android Bluetooth. Starting peer exchange requests Bluetooth Scan, Connect and Advertise permissions; location permission is not requested.");
                }
            }

            #[cfg(target_os = "android")]
            self.peer_ui(ui);

            ui.add_space(12.0);
            ui.separator();
            ui.label(egui::RichText::new("v0.3.0 · Rust capability model · Android BLE GATT peer exchange").small().weak());
            ui.label(egui::RichText::new("HDT is a radio PHY. The app reports Android's controller capability; it cannot manufacture unsupported radio features.").small().weak());
    }
}

#[cfg(target_os = "android")]
fn detail_row(ui: &mut egui::Ui, label: &str, value: &str) {
    ui.label(egui::RichText::new(label).weak());
    ui.label(value);
    ui.end_row();
}

#[cfg(target_os = "android")]
fn capability_row(ui: &mut egui::Ui, label: &str, value: Option<bool>) {
    ui.horizontal(|ui| {
        ui.label(label);
        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
            let (text, color) = match value {
                Some(true) => ("SUPPORTED", egui::Color32::LIGHT_GREEN),
                Some(false) => ("NOT SUPPORTED", egui::Color32::LIGHT_RED),
                None => ("UNAVAILABLE", egui::Color32::GRAY),
            };
            ui.colored_label(color, egui::RichText::new(text).strong());
        });
    });
}

#[cfg(target_os = "android")]
#[unsafe(no_mangle)]
fn android_main(app: winit::platform::android::activity::AndroidApp) {
    android_logger::init_once(
        android_logger::Config::default().with_max_level(log::LevelFilter::Info),
    );

    let app_for_ui = app.clone();
    let options = eframe::NativeOptions {
        android_app: Some(app),
        renderer: eframe::Renderer::Glow,
        ..Default::default()
    };

    if let Err(error) = eframe::run_native(
        "LE HDT Manager",
        options,
        Box::new(move |_cc| Ok(Box::new(HdtInspectorApp::new(app_for_ui)))),
    ) {
        log::error!("LE HDT Manager exited with error: {error}");
    }
}

#[cfg(test)]
mod tests {
    use super::{map_hdt_status, HdtCapability, StatusCodes};

    const CODES: StatusCodes = StatusCodes {
        supported: 10,
        not_supported: 11,
        error_unknown: 30,
        bluetooth_disabled: 1,
    };

    #[test]
    fn maps_all_documented_hdt_statuses() {
        assert_eq!(map_hdt_status(10, CODES), HdtCapability::Supported);
        assert_eq!(map_hdt_status(11, CODES), HdtCapability::NotSupported);
        assert_eq!(map_hdt_status(30, CODES), HdtCapability::UnknownStatus(30));
        assert_eq!(map_hdt_status(1, CODES), HdtCapability::BluetoothDisabled);
    }

    #[test]
    fn preserves_unrecognised_status_as_unknown() {
        assert_eq!(map_hdt_status(1234, CODES), HdtCapability::UnknownStatus(1234));
    }

    #[test]
    fn android_error_unknown_is_not_misreported_as_not_supported() {
        assert_eq!(map_hdt_status(CODES.error_unknown, CODES), HdtCapability::UnknownStatus(CODES.error_unknown));
    }

    #[test]
    fn supported_and_not_supported_are_never_conflated() {
        assert_ne!(map_hdt_status(10, CODES), map_hdt_status(11, CODES));
    }
}

#[cfg(target_os = "android")]
fn feature_row(ui: &mut egui::Ui, label: &str, state: Option<bool>) {
    ui.horizontal(|ui| {
        ui.label(label);
        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
            match state {
                Some(true) => ui.colored_label(egui::Color32::LIGHT_GREEN, "MUTUALLY SUPPORTED"),
                Some(false) => ui.colored_label(egui::Color32::LIGHT_RED, "NOT MUTUALLY SUPPORTED"),
                None => ui.colored_label(egui::Color32::GRAY, "UNKNOWN"),
            };
        });
    });
}
