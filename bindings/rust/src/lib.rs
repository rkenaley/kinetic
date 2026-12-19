//! Safe Rust FFI bindings for the Kinetic C99 ABI (`kinetic_c.h`).

use core::ffi::{c_char, c_int, c_void, CStr};
use std::ptr::NonNull;

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct KineticInputs {
    pub trigger_raw: u8,
    pub eye_ball_raw: u8,
    pub tourney_lock: u8,
    pub power_button: u8,
    pub trigger_adc: u16,
    pub eye_adc_on: u16,
    pub eye_adc_off: u16,
    pub battery_mv: u16,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct KineticOutputs {
    pub solenoid_remaining_us: u64,
    pub buzzer_hz: u16,
    pub solenoid_active: u8,
    pub solenoid_pwm_pct: u8,
    pub eye_tx_enable: u8,
    pub led_r: u8,
    pub led_g: u8,
    pub led_b: u8,
    pub led_pattern: u8,
    pub sleep_requested: u8,
    pub reserved: [u8; 6],
}

#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct KineticTelemSnapshot {
    pub session_shots: u32,
    pub lifetime_shots: u32,
    pub session_pulls: u32,
    pub eye_signal_delta: i32,
    pub live_shot_bps_tenths: u16,
    pub peak_shot_bps_tenths: u16,
    pub live_pull_bps_tenths: u16,
    pub peak_pull_bps_tenths: u16,
    pub battery_mv: u16,
    pub game_timer_remaining_sec: u16,
    pub active_profile: u8,
    pub fire_mode: u8,
    pub eye_health: u8,
    pub last_fault: u8,
    pub trigger_pulled: u8,
    pub ramping_active: u8,
    pub ball_ready: u8,
    pub brownout: u8,
}

const _: () = assert!(core::mem::size_of::<KineticInputs>() == 12);
const _: () = assert!(core::mem::size_of::<KineticOutputs>() == 24);
const _: () = assert!(core::mem::size_of::<KineticTelemSnapshot>() == 36);

#[repr(C)]
pub struct OpaqueKineticEngine {
    _private: [u8; 0],
}

extern "C" {
    pub fn kinetic_version() -> *const c_char;
    pub fn kinetic_engine_create(now_us: u64) -> *mut OpaqueKineticEngine;
    pub fn kinetic_engine_destroy(eng: *mut OpaqueKineticEngine);
    pub fn kinetic_engine_reset(eng: *mut OpaqueKineticEngine, now_us: u64);
    pub fn kinetic_engine_tick(
        eng: *mut OpaqueKineticEngine,
        now_us: u64,
        input: *const KineticInputs,
        output: *mut KineticOutputs,
    );
    pub fn kinetic_engine_handle_cmd(
        eng: *mut OpaqueKineticEngine,
        now_us: u64,
        cmd: *const c_char,
        out_buf: *mut c_char,
        out_cap: usize,
    ) -> usize;
    pub fn kinetic_engine_get_telem(
        eng: *const OpaqueKineticEngine,
        now_us: u64,
        out_telem: *mut KineticTelemSnapshot,
    );
    pub fn kinetic_config_blob_size() -> usize;
    pub fn kinetic_engine_export_config(
        eng: *const OpaqueKineticEngine,
        out_blob: *mut c_void,
        blob_cap: usize,
    ) -> c_int;
    pub fn kinetic_engine_import_config(
        eng: *mut OpaqueKineticEngine,
        blob: *const c_void,
        blob_size: usize,
        now_us: u64,
    ) -> c_int;
}

pub fn version() -> &'static str {
    unsafe { CStr::from_ptr(kinetic_version()).to_str().unwrap_or("") }
}

pub struct KineticBoard {
    ptr: NonNull<OpaqueKineticEngine>,
}

unsafe impl Send for KineticBoard {}

impl KineticBoard {
    pub fn new(now_us: u64) -> Option<Self> {
        let raw = unsafe { kinetic_engine_create(now_us) };
        NonNull::new(raw).map(|ptr| Self { ptr })
    }

    pub fn reset(&mut self, now_us: u64) {
        unsafe { kinetic_engine_reset(self.ptr.as_ptr(), now_us) };
    }

    pub fn tick(&mut self, now_us: u64, input: &KineticInputs) -> KineticOutputs {
        let mut out = KineticOutputs::default();
        unsafe { kinetic_engine_tick(self.ptr.as_ptr(), now_us, input, &mut out) };
        out
    }

    pub fn command(&mut self, now_us: u64, cmd: &str) -> String {
        let mut c_cmd = Vec::with_capacity(cmd.len() + 1);
        c_cmd.extend_from_slice(cmd.as_bytes());
        c_cmd.push(0);
        let mut resp = [0u8; 1024];
        let written = unsafe {
            kinetic_engine_handle_cmd(
                self.ptr.as_ptr(),
                now_us,
                c_cmd.as_ptr() as *const c_char,
                resp.as_mut_ptr() as *mut c_char,
                resp.len(),
            )
        };
        String::from_utf8_lossy(&resp[..written]).trim().to_string()
    }

    pub fn telem(&self, now_us: u64) -> KineticTelemSnapshot {
        let mut snap = KineticTelemSnapshot::default();
        unsafe { kinetic_engine_get_telem(self.ptr.as_ptr(), now_us, &mut snap) };
        snap
    }
}

impl Drop for KineticBoard {
    fn drop(&mut self) {
        unsafe { kinetic_engine_destroy(self.ptr.as_ptr()) };
    }
}
