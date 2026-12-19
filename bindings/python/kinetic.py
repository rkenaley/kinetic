"""Zero-dependency Python ctypes bindings for the Kinetic C99 ABI."""

from __future__ import annotations

import ctypes
import json
import os
import sys
from pathlib import Path
from typing import Any, Dict, Optional


class KineticInputs(ctypes.Structure):
    _fields_ = [
        ("trigger_raw", ctypes.c_uint8),
        ("eye_ball_raw", ctypes.c_uint8),
        ("tourney_lock", ctypes.c_uint8),
        ("power_button", ctypes.c_uint8),
        ("trigger_adc", ctypes.c_uint16),
        ("eye_adc_on", ctypes.c_uint16),
        ("eye_adc_off", ctypes.c_uint16),
        ("battery_mv", ctypes.c_uint16),
    ]


class KineticOutputs(ctypes.Structure):
    _fields_ = [
        ("solenoid_remaining_us", ctypes.c_uint64),
        ("buzzer_hz", ctypes.c_uint16),
        ("solenoid_active", ctypes.c_uint8),
        ("solenoid_pwm_pct", ctypes.c_uint8),
        ("eye_tx_enable", ctypes.c_uint8),
        ("led_r", ctypes.c_uint8),
        ("led_g", ctypes.c_uint8),
        ("led_b", ctypes.c_uint8),
        ("led_pattern", ctypes.c_uint8),
        ("sleep_requested", ctypes.c_uint8),
        ("reserved", ctypes.c_uint8 * 6),
    ]


class KineticTelemSnapshot(ctypes.Structure):
    _fields_ = [
        ("session_shots", ctypes.c_uint32),
        ("lifetime_shots", ctypes.c_uint32),
        ("session_pulls", ctypes.c_uint32),
        ("eye_signal_delta", ctypes.c_int32),
        ("live_shot_bps_tenths", ctypes.c_uint16),
        ("peak_shot_bps_tenths", ctypes.c_uint16),
        ("live_pull_bps_tenths", ctypes.c_uint16),
        ("peak_pull_bps_tenths", ctypes.c_uint16),
        ("battery_mv", ctypes.c_uint16),
        ("game_timer_remaining_sec", ctypes.c_uint16),
        ("active_profile", ctypes.c_uint8),
        ("fire_mode", ctypes.c_uint8),
        ("eye_health", ctypes.c_uint8),
        ("last_fault", ctypes.c_uint8),
        ("trigger_pulled", ctypes.c_uint8),
        ("ramping_active", ctypes.c_uint8),
        ("ball_ready", ctypes.c_uint8),
        ("brownout", ctypes.c_uint8),
    ]


assert ctypes.sizeof(KineticInputs) == 12
assert ctypes.sizeof(KineticOutputs) == 24
assert ctypes.sizeof(KineticTelemSnapshot) == 36


def _default_lib_names() -> list[str]:
    if sys.platform.startswith("win"):
        return ["kinetic.dll", "libkinetic.dll"]
    if sys.platform == "darwin":
        return ["libkinetic.dylib"]
    return ["libkinetic.so"]


def _load_library(lib_path: Optional[str] = None) -> ctypes.CDLL:
    candidates: list[Path] = []
    if lib_path:
        candidates.append(Path(lib_path))
    env_path = os.environ.get("KINETIC_LIB_PATH")
    if env_path:
        candidates.append(Path(env_path))

    repo_root = Path(__file__).resolve().parents[2]
    for build_dir in [repo_root / "build", repo_root / "build" / "Release", repo_root / "build" / "Debug"]:
        for name in _default_lib_names():
            candidates.append(build_dir / name)

    for cand in candidates:
        if cand.is_file():
            lib = ctypes.CDLL(str(cand))
            _configure_signatures(lib)
            return lib

    searched = ", ".join(str(c) for c in candidates)
    raise FileNotFoundError(f"Could not locate Kinetic shared library. Searched: {searched}")


def _configure_signatures(lib: ctypes.CDLL) -> None:
    lib.kinetic_version.argtypes = []
    lib.kinetic_version.restype = ctypes.c_char_p

    lib.kinetic_engine_create.argtypes = [ctypes.c_uint64]
    lib.kinetic_engine_create.restype = ctypes.c_void_p

    lib.kinetic_engine_destroy.argtypes = [ctypes.c_void_p]
    lib.kinetic_engine_destroy.restype = None

    lib.kinetic_engine_reset.argtypes = [ctypes.c_void_p, ctypes.c_uint64]
    lib.kinetic_engine_reset.restype = None

    lib.kinetic_engine_tick.argtypes = [
        ctypes.c_void_p,
        ctypes.c_uint64,
        ctypes.POINTER(KineticInputs),
        ctypes.POINTER(KineticOutputs),
    ]
    lib.kinetic_engine_tick.restype = None

    lib.kinetic_engine_handle_cmd.argtypes = [
        ctypes.c_void_p,
        ctypes.c_uint64,
        ctypes.c_char_p,
        ctypes.c_char_p,
        ctypes.c_size_t,
    ]
    lib.kinetic_engine_handle_cmd.restype = ctypes.c_size_t

    lib.kinetic_engine_get_telem.argtypes = [
        ctypes.c_void_p,
        ctypes.c_uint64,
        ctypes.POINTER(KineticTelemSnapshot),
    ]
    lib.kinetic_engine_get_telem.restype = None

    lib.kinetic_config_blob_size.argtypes = []
    lib.kinetic_config_blob_size.restype = ctypes.c_size_t

    lib.kinetic_engine_export_config.argtypes = [
        ctypes.c_void_p,
        ctypes.c_void_p,
        ctypes.c_size_t,
    ]
    lib.kinetic_engine_export_config.restype = ctypes.c_int

    lib.kinetic_engine_import_config.argtypes = [
        ctypes.c_void_p,
        ctypes.c_void_p,
        ctypes.c_size_t,
        ctypes.c_uint64,
    ]
    lib.kinetic_engine_import_config.restype = ctypes.c_int


_LIB_CACHE: Optional[ctypes.CDLL] = None


def _get_lib(lib_path: Optional[str] = None) -> ctypes.CDLL:
    global _LIB_CACHE
    if lib_path is not None:
        return _load_library(lib_path)
    if _LIB_CACHE is None:
        _LIB_CACHE = _load_library()
    return _LIB_CACHE


def version(lib_path: Optional[str] = None) -> str:
    return _get_lib(lib_path).kinetic_version().decode("ascii")


class KineticBoard:
    """Safe Python wrapper around an opaque `kinetic_engine_t*` instance."""

    def __init__(self, now_us: int = 0, lib_path: Optional[str] = None) -> None:
        self._lib = _get_lib(lib_path)
        self._handle = self._lib.kinetic_engine_create(now_us)
        if not self._handle:
            raise MemoryError("kinetic_engine_create returned NULL")

    def close(self) -> None:
        if getattr(self, "_handle", None):
            self._lib.kinetic_engine_destroy(self._handle)
            self._handle = None

    def __enter__(self) -> "KineticBoard":
        return self

    def __exit__(self, *_exc: Any) -> None:
        self.close()

    def __del__(self) -> None:
        self.close()

    def reset(self, now_us: int = 0) -> None:
        self._lib.kinetic_engine_reset(self._handle, now_us)

    def tick(self, now_us: int, inputs: KineticInputs) -> KineticOutputs:
        out = KineticOutputs()
        self._lib.kinetic_engine_tick(
            self._handle, now_us, ctypes.byref(inputs), ctypes.byref(out)
        )
        return out

    def command(self, now_us: int, cmd: str) -> str:
        buf = ctypes.create_string_buffer(1024)
        written = self._lib.kinetic_engine_handle_cmd(
            self._handle, now_us, cmd.encode("utf-8"), buf, len(buf)
        )
        return buf.raw[:written].decode("utf-8", errors="replace").strip()

    def get_info(self, now_us: int = 0) -> Dict[str, Any]:
        return json.loads(self.command(now_us, "GET INFO"))

    def get_config(self, now_us: int = 0) -> Dict[str, Any]:
        return json.loads(self.command(now_us, "GET CONFIG"))

    def get_telem(self, now_us: int) -> KineticTelemSnapshot:
        snap = KineticTelemSnapshot()
        self._lib.kinetic_engine_get_telem(self._handle, now_us, ctypes.byref(snap))
        return snap

    def set_param(self, key: str, value: int, now_us: int = 0) -> str:
        return self.command(now_us, f"SET {key} {value}")

    def export_config(self) -> bytes:
        sz = self._lib.kinetic_config_blob_size()
        buf = (ctypes.c_uint8 * sz)()
        ok = self._lib.kinetic_engine_export_config(self._handle, buf, sz)
        if ok != 1:
            raise RuntimeError("kinetic_engine_export_config failed")
        return bytes(buf)

    def import_config(self, blob: bytes, now_us: int = 0) -> bool:
        buf = (ctypes.c_uint8 * len(blob)).from_buffer_copy(blob)
        return self._lib.kinetic_engine_import_config(self._handle, buf, len(blob), now_us) == 1
