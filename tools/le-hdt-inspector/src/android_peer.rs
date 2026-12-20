//! Thin JNI bridge to Android's public BLE GATT APIs.
//! Rust owns capability encoding and negotiation; Java only supplies the
//! framework callback subclasses required by Android's asynchronous APIs.

use crate::capability::{CapabilityRecord, DecodeError, HdtSupport};
use jni::{
    objects::{JByteArray, JClass, JObject, JString, JValue},
    JavaVM,
};
use std::mem::ManuallyDrop;
use winit::platform::android::activity::AndroidApp;

fn with_bridge<T>(
    app: &AndroidApp,
    call: impl FnOnce(&mut jni::JNIEnv<'_>, &JClass<'_>, &JObject<'_>) -> Result<T, String>,
) -> Result<T, String> {
    let vm = unsafe { JavaVM::from_raw(app.vm_as_ptr().cast()) }
        .map_err(|e| format!("Could not access Android Java VM: {e}"))?;
    let mut env = vm
        .attach_current_thread()
        .map_err(|e| format!("Could not attach JNI thread: {e}"))?;

    let activity_ptr = app.activity_as_ptr() as jni::sys::jobject;
    if activity_ptr.is_null() {
        return Err("Android Activity reference is unavailable".to_owned());
    }
    // AndroidApp owns the Activity global reference. This local wrapper must not
    // delete it when the helper returns.
    let activity = ManuallyDrop::new(unsafe { JObject::from_raw(activity_ptr) });

    let loader = env
        .call_method(&*activity, "getClassLoader", "()Ljava/lang/ClassLoader;", &[])
        .and_then(|v| v.l())
        .map_err(|e| format!("Could not obtain application class loader: {e}"))?;
    let class_name = env
        .new_string("com.peanut.blehdt.HdtBridge")
        .map_err(|e| format!("Could not allocate bridge class name: {e}"))?;
    let load_args = [JValue::Object(&class_name)];
    let class_object = env
        .call_method(
            &loader,
            "loadClass",
            "(Ljava/lang/String;)Ljava/lang/Class;",
            &load_args,
        )
        .and_then(|v| v.l())
        .map_err(|e| {
            if env.exception_check().unwrap_or(false) {
                let _ = env.exception_clear();
            }
            format!("Could not load Android BLE bridge: {e}")
        })?;
    let bridge_class = JClass::from(class_object);

    call(&mut env, &bridge_class, &*activity)
}

pub fn start(app: &AndroidApp, peripheral: bool, local: &CapabilityRecord) -> Result<String, String> {
    let bytes = local.encode();
    with_bridge(app, |env, class, activity| {
        let caps = env
            .byte_array_from_slice(&bytes)
            .map_err(|e| format!("Could not encode local peer capabilities: {e}"))?;
        let args = [JValue::Object(activity), JValue::Object(&caps)];
        let method = if peripheral { "startPeripheral" } else { "startCentral" };
        let value = env
            .call_static_method(
                class,
                method,
                "(Landroid/app/Activity;[B)Ljava/lang/String;",
                &args,
            )
            .and_then(|v| v.l())
            .map_err(|e| format!("Could not start BLE peer exchange: {e}"))?;
        let text: String = env
            .get_string(&JString::from(value))
            .map_err(|e| format!("Could not read BLE peer status: {e}"))?
            .into();
        Ok(text)
    })
}

pub fn status(app: &AndroidApp) -> Result<String, String> {
    with_bridge(app, |env, class, _activity| {
        let value = env
            .call_static_method(class, "getStatus", "()Ljava/lang/String;", &[])
            .and_then(|v| v.l())
            .map_err(|e| format!("Could not read BLE peer status: {e}"))?;
        let text: String = env
            .get_string(&JString::from(value))
            .map_err(|e| format!("Could not decode BLE peer status: {e}"))?
            .into();
        Ok(text)
    })
}

pub fn phy_status(app: &AndroidApp) -> Result<String, String> {
    with_bridge(app, |env, class, _activity| {
        let value = env
            .call_static_method(class, "getPhyStatus", "()Ljava/lang/String;", &[])
            .and_then(|v| v.l())
            .map_err(|e| format!("Could not read active PHY: {e}"))?;
        let text: String = env
            .get_string(&JString::from(value))
            .map_err(|e| format!("Could not decode active PHY: {e}"))?
            .into();
        Ok(text)
    })
}

pub fn remote_capabilities(app: &AndroidApp) -> Result<Option<CapabilityRecord>, String> {
    with_bridge(app, |env, class, _activity| {
        let value = env
            .call_static_method(class, "getRemoteCapabilities", "()[B", &[])
            .and_then(|v| v.l())
            .map_err(|e| format!("Could not read peer capabilities: {e}"))?;
        if value.is_null() {
            return Ok(None);
        }
        let array = JByteArray::from(value);
        let bytes = env
            .convert_byte_array(array)
            .map_err(|e| format!("Could not decode peer capability bytes: {e}"))?;
        CapabilityRecord::decode(&bytes)
            .map(Some)
            .map_err(|e: DecodeError| format!("Peer sent an invalid capability record: {e:?}"))
    })
}

pub fn stop(app: &AndroidApp) -> Result<(), String> {
    with_bridge(app, |env, class, _activity| {
        env.call_static_method(class, "stop", "()V", &[])
            .map_err(|e| format!("Could not stop BLE peer exchange: {e}"))?;
        Ok(())
    })
}


pub fn has_connect_permission(app: &AndroidApp) -> Result<bool, String> {
    with_bridge(app, |env, class, activity| {
        env.call_static_method(
            class,
            "hasConnectPermission",
            "(Landroid/app/Activity;)Z",
            &[JValue::Object(activity)],
        )
        .and_then(|value| value.z())
        .map_err(|error| format!("Could not check Bluetooth Connect permission: {error}"))
    })
}

pub fn request_connect_permission(app: &AndroidApp) -> Result<(), String> {
    with_bridge(app, |env, class, activity| {
        env.call_static_method(
            class,
            "requestConnectPermission",
            "(Landroid/app/Activity;)V",
            &[JValue::Object(activity)],
        )
        .map_err(|error| format!("Could not request Bluetooth Connect permission: {error}"))?;
        Ok(())
    })
}

pub fn hdt_support_from_status(status: super::HdtCapability) -> HdtSupport {
    match status {
        super::HdtCapability::Supported => HdtSupport::Supported,
        super::HdtCapability::NotSupported => HdtSupport::NotSupported,
        _ => HdtSupport::Unknown,
    }
}
