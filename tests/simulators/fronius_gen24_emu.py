#!/usr/bin/env python3
"""
Fronius Gen24 Plus (int+SF / SunSpec Model 124) Modbus TCP & WebSocket emulator.

Simulates holding registers, real-time State of Charge (SoC) tracking with
configurable min/max limits, profile inference from (StorCtl_Mod, InWRte, OutWRte),
house net load interaction, configurable Modbus response delays and no-response
faults (random or periodic, updatable live via WebSocket UI), persistent state
on disk, logging, and a live Web UI over WebSocket.
"""

import argparse
import asyncio
import base64
import hashlib
import json
import logging
import os
import random
import signal
import socket
import struct
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any


# Fronius Gen24 Plus SunSpec Model 124 register addresses (matching Arska's map)
REG_SUNSEC_STATUS = 40343
REG_WCHA_MAX = 40345
REG_STOR_CTL_MOD = 40348
REG_CHA_STATE = 40351
REG_OUT_WRTE = 40355
REG_IN_WRTE = 40356
REG_IN_OUT_WRTE_SF = 40368

SUNSEC_STATUS_EXPECTED = 124
INOUTWRTE_FACTOR_MAX = 40960

# Arska profile constants
PROFILE_STEP = 5
PROFILE_BATT_CHARGE_100 = 100
PROFILE_BATT_CHARGE_75 = 105
PROFILE_BATT_CHARGE_50 = 110
PROFILE_BATT_CHARGE_25 = 115
PROFILE_BATT_CHARGE_0 = 120
PROFILE_BATT_DISCHARGE_25 = 125
PROFILE_BATT_DISCHARGE_50 = 130
PROFILE_BATT_DISCHARGE_75 = 135
PROFILE_BATT_DISCHARGE_100 = 140
PROFILE_BATT_NO_CTRL = 141
PROFILE_BATT_CHARGE_EXCESS = 142
PROFILE_BATT_DISCHARGE_EXCESS = 143

PROFILE_NAMES: dict[int, str] = {
    100: "CH_PROFILE_BATT_CHARGE_100",
    105: "CH_PROFILE_BATT_CHARGE_75",
    110: "CH_PROFILE_BATT_CHARGE_50",
    115: "CH_PROFILE_BATT_CHARGE_25",
    120: "CH_PROFILE_BATT_CHARGE_0",
    125: "CH_PROFILE_BATT_DISCHARGE_25",
    130: "CH_PROFILE_BATT_DISCHARGE_50",
    135: "CH_PROFILE_BATT_DISCHARGE_75",
    140: "CH_PROFILE_BATT_DISCHARGE_100",
    141: "CH_PROFILE_BATT_NO_CTRL",
    142: "CH_PROFILE_BATT_CHARGE_EXCESS",
    143: "CH_PROFILE_BATT_DISCHARGE_EXCESS",
}


def to_int16(val: int) -> int:
    val &= 0xFFFF
    return val - 0x10000 if val >= 0x8000 else val


def to_uint16(val: int) -> int:
    return int(round(val)) & 0xFFFF


def clamp_prob(val: float) -> float:
    return max(0.0, min(1.0, float(val)))


def is_periodic_hit(call_num: int, prob: float) -> bool:
    """Deterministic periodic trigger for probability p in [0.0, 1.0]."""
    p = clamp_prob(prob)
    if p <= 0.0 or call_num <= 0:
        return False
    if p >= 1.0:
        return True
    period = max(1, int(round(1.0 / p)))
    return (call_num % period) == 0


@dataclass
class EmulatorConfig:
    modbus_host: str = "0.0.0.0"
    modbus_port: int = 502
    unit_id: int = 1
    web_host: str = "0.0.0.0"
    web_port: int = 8081
    battery_capacity_wh: float = 30000.0
    max_power_w: float = 5000.0
    inverter_kw: float = 5.0
    soc_min: float = 10.0
    soc_max: float = 90.0
    tick_seconds: float = 1.0
    fault_mode: str = "random"  # "random" or "periodic"
    delay_prob: float = 0.0
    delay_seconds: float = 2.0
    no_response_prob: float = 0.0
    no_response_mode: str = "hang"  # "close" or "hang"
    hang_seconds: float = 35.0
    state_file: Path = Path("fronius_emu_state.json")
    log_file: Path = Path("fronius_emu.log")


@dataclass
class EmulatorState:
    cfg: EmulatorConfig
    logger: logging.Logger
    charged_wh: float = 15000.0
    net_load_w: float = 0.0
    stor_ctl_mod: int = 3
    in_wrte_raw: int = 0
    out_wrte_raw: int = 0
    inferred_profile_id: int = PROFILE_BATT_CHARGE_0
    inferred_profile_name: str = PROFILE_NAMES[PROFILE_BATT_CHARGE_0]
    fsm_state: str = "IDLE_BLOCKED"
    battery_power_w: float = 0.0
    last_update_ts: float = field(default_factory=time.time)
    last_soc_save_ts: float = field(default_factory=time.time)
    modbus_call_count: int = 0
    modbus_delayed_count: int = 0
    modbus_no_resp_count: int = 0
    clients: set[Any] = field(default_factory=set)

    def __post_init__(self) -> None:
        self._load_persisted_state()
        self._recompute_control_and_power(now_ts=self.last_update_ts, log_transition=False)
        self._save_persisted_state(force=True)

    def _load_persisted_state(self) -> None:
        if not self.cfg.state_file.exists():
            self.charged_wh = self.cfg.battery_capacity_wh * 0.5
            self.net_load_w = 0.0
            return
        try:
            data = json.loads(self.cfg.state_file.read_text(encoding="utf-8"))
            if "charged_wh" in data:
                self.charged_wh = float(data["charged_wh"])
            elif "soc_pct" in data:
                self.charged_wh = (float(data["soc_pct"]) / 100.0) * self.cfg.battery_capacity_wh
            if "net_load_w" in data:
                self.net_load_w = float(data["net_load_w"])
            self.charged_wh = max(0.0, min(self.cfg.battery_capacity_wh, self.charged_wh))
            self.logger.info(
                "Loaded persisted state from %s: charged_wh=%.1f Wh (%.2f%%), net_load_w=%.1f W",
                self.cfg.state_file,
                self.charged_wh,
                self.soc_pct,
                self.net_load_w,
            )
        except Exception as exc:
            self.logger.warning("Failed to load state file %s: %s", self.cfg.state_file, exc)
            self.charged_wh = self.cfg.battery_capacity_wh * 0.5
            self.net_load_w = 0.0

    def _save_persisted_state(self, force: bool = False, now_ts: float | None = None) -> None:
        now = time.time() if now_ts is None else now_ts
        if not force and (now - self.last_soc_save_ts) < 5.0:
            return
        payload = {
            "charged_wh": round(self.charged_wh, 3),
            "soc_pct": round(self.soc_pct, 4),
            "net_load_w": round(self.net_load_w, 2),
            "updated_at": int(now),
        }
        tmp_path = self.cfg.state_file.with_suffix(".tmp")
        tmp_path.write_text(json.dumps(payload, indent=2), encoding="utf-8")
        os.replace(tmp_path, self.cfg.state_file)
        self.last_soc_save_ts = now

    @property
    def soc_pct(self) -> float:
        if self.cfg.battery_capacity_wh <= 0:
            return 0.0
        return max(0.0, min(100.0, (self.charged_wh / self.cfg.battery_capacity_wh) * 100.0))

    @property
    def cha_state_reg(self) -> int:
        # SunSpec ChaState in 0.01% units (e.g. 50.25% -> 5025)
        return max(0, min(10000, int(round(self.soc_pct * 100.0))))

    @property
    def arska_scale_factor(self) -> int:
        # Matches Arska's: OutOutWRte_SF = relay_id * 100000 / 40960
        return max(1, int(round((self.cfg.inverter_kw * 100000.0) / INOUTWRTE_FACTOR_MAX)))

    def _decode_signed_pct(self, raw_val: int) -> float:
        signed = to_int16(raw_val)
        sf = self.arska_scale_factor
        return signed / float(sf)

    def infer_profile(self, stor_ctl: int, in_pct: float, out_pct: float) -> tuple[int, str]:
        if stor_ctl == 0:
            return PROFILE_BATT_NO_CTRL, PROFILE_NAMES[PROFILE_BATT_NO_CTRL]

        if abs(in_pct - 100.0) < 2.0 and abs(out_pct - 0.0) < 2.0:
            return PROFILE_BATT_CHARGE_EXCESS, PROFILE_NAMES[PROFILE_BATT_CHARGE_EXCESS]
        if abs(in_pct - 0.0) < 2.0 and abs(out_pct - 100.0) < 2.0:
            return PROFILE_BATT_DISCHARGE_EXCESS, PROFILE_NAMES[PROFILE_BATT_DISCHARGE_EXCESS]

        best_id = PROFILE_BATT_CHARGE_0
        best_diff = float("inf")
        for pid in range(PROFILE_BATT_CHARGE_100, PROFILE_BATT_DISCHARGE_100 + 1, PROFILE_STEP):
            exp_in = float((PROFILE_BATT_CHARGE_0 - pid) * PROFILE_STEP)
            exp_out = float((pid - PROFILE_BATT_CHARGE_0) * PROFILE_STEP)
            diff = abs(in_pct - exp_in) + abs(out_pct - exp_out)
            if diff < best_diff:
                best_diff = diff
                best_id = pid

        if best_diff <= 10.0:
            return best_id, PROFILE_NAMES[best_id]

        return -1, f"CUSTOM (stor={stor_ctl}, in={in_pct:.1f}%, out={out_pct:.1f}%)"

    def _recompute_control_and_power(self, now_ts: float, log_transition: bool = True) -> None:
        in_pct = self._decode_signed_pct(self.in_wrte_raw)
        out_pct = self._decode_signed_pct(self.out_wrte_raw)
        pid, pname = self.infer_profile(self.stor_ctl_mod, in_pct, out_pct)

        prev_fsm = self.fsm_state
        prev_pid = self.inferred_profile_id
        prev_pwr = self.battery_power_w

        target_power_w = 0.0
        soc = self.soc_pct

        if self.stor_ctl_mod == 0 or pid == PROFILE_BATT_NO_CTRL:
            new_fsm = "NO_EXTERNAL_CTRL"
            target_power_w = 0.0
        elif pid == PROFILE_BATT_CHARGE_EXCESS:
            surplus_w = max(0.0, -self.net_load_w)
            target_power_w = min(self.cfg.max_power_w, surplus_w)
            new_fsm = "CHARGING_EXCESS" if target_power_w > 1.0 else "WAIT_EXCESS_CHARGE"
        elif pid == PROFILE_BATT_DISCHARGE_EXCESS:
            deficit_w = max(0.0, self.net_load_w)
            target_power_w = -min(self.cfg.max_power_w, deficit_w)
            new_fsm = "DISCHARGING_EXCESS" if abs(target_power_w) > 1.0 else "WAIT_EXCESS_DISCHARGE"
        else:
            c_in = max(-100.0, min(100.0, in_pct))
            c_out = max(-100.0, min(100.0, out_pct))
            if c_in > 0.0 and abs(c_out) < 0.01:
                target_power_w = (c_in / 100.0) * self.cfg.max_power_w
                new_fsm = "CHARGING_FIXED"
            elif c_out > 0.0 and abs(c_in) < 0.01:
                target_power_w = -(c_out / 100.0) * self.cfg.max_power_w
                new_fsm = "DISCHARGING_FIXED"
            elif abs(c_in) < 0.01 and abs(c_out) < 0.01:
                target_power_w = 0.0
                new_fsm = "IDLE_BLOCKED"
            else:
                net_pct = max(-100.0, min(100.0, c_in - c_out))
                target_power_w = (net_pct / 100.0) * self.cfg.max_power_w
                if target_power_w > 1.0:
                    new_fsm = "CHARGING_LIMITED"
                elif target_power_w < -1.0:
                    new_fsm = "DISCHARGING_LIMITED"
                else:
                    new_fsm = "IDLE_LIMITED"

        if target_power_w > 0.0 and soc >= self.cfg.soc_max:
            target_power_w = 0.0
            new_fsm = f"SOC_MAX_CLAMPED ({self.cfg.soc_max:.0f}%)"
        elif target_power_w < 0.0 and soc <= self.cfg.soc_min:
            target_power_w = 0.0
            new_fsm = f"SOC_MIN_CLAMPED ({self.cfg.soc_min:.0f}%)"

        self.inferred_profile_id = pid
        self.inferred_profile_name = pname
        self.battery_power_w = target_power_w
        self.fsm_state = new_fsm

        if log_transition and (
            new_fsm != prev_fsm or pid != prev_pid or abs(target_power_w - prev_pwr) > 5.0
        ):
            self.logger.info(
                "FSM/CTRL UPDATE: state=%s profile=%s (%d) batt_power=%.1f W net_load=%.1f W soc=%.2f%%",
                self.fsm_state,
                self.inferred_profile_name,
                self.inferred_profile_id,
                self.battery_power_w,
                self.net_load_w,
                self.soc_pct,
            )

    def advance_time(self, now_ts: float | None = None) -> None:
        now = time.time() if now_ts is None else now_ts
        dt_s = max(0.0, now - self.last_update_ts)
        self.last_update_ts = now

        if dt_s > 0.0 and abs(self.battery_power_w) > 0.0:
            delta_wh = self.battery_power_w * (dt_s / 3600.0)
            min_wh = (self.cfg.soc_min / 100.0) * self.cfg.battery_capacity_wh
            max_wh = (self.cfg.soc_max / 100.0) * self.cfg.battery_capacity_wh

            next_wh = self.charged_wh + delta_wh
            if delta_wh > 0.0 and next_wh >= max_wh:
                next_wh = max_wh
            elif delta_wh < 0.0 and next_wh <= min_wh:
                next_wh = min_wh

            self.charged_wh = max(0.0, min(self.cfg.battery_capacity_wh, next_wh))

        self._recompute_control_and_power(now_ts=now, log_transition=True)
        self._save_persisted_state(force=False, now_ts=now)

    def plan_modbus_action(self) -> tuple[str, float]:
        """
        Decide behavior for an incoming Modbus request:
        - Returns ("no_response", 0.0) to drop or hang without replying
        - Returns ("delay", delay_sec) to sleep delay_sec before replying
        - Returns ("ok", 0.0) for immediate normal reply
        """
        self.modbus_call_count += 1
        call_num = self.modbus_call_count
        no_resp_p = clamp_prob(self.cfg.no_response_prob)
        delay_p = clamp_prob(self.cfg.delay_prob)
        mode = self.cfg.fault_mode if self.cfg.fault_mode in ("random", "periodic") else "random"

        if mode == "periodic":
            hit_no_resp = is_periodic_hit(call_num, no_resp_p)
            hit_delay = (not hit_no_resp) and is_periodic_hit(call_num, delay_p)
        else:
            r = random.random()
            hit_no_resp = r < no_resp_p
            hit_delay = (not hit_no_resp) and (r < no_resp_p + delay_p)

        if hit_no_resp:
            self.modbus_no_resp_count += 1
            return "no_response", 0.0
        if hit_delay:
            self.modbus_delayed_count += 1
            return "delay", max(0.0, float(self.cfg.delay_seconds))
        return "ok", 0.0

    def update_fault_settings(self, patch: dict[str, Any]) -> None:
        if "fault_mode" in patch and patch["fault_mode"] in ("random", "periodic"):
            self.cfg.fault_mode = patch["fault_mode"]
        if "delay_prob" in patch:
            self.cfg.delay_prob = clamp_prob(float(patch["delay_prob"]))
        if "delay_seconds" in patch:
            self.cfg.delay_seconds = max(0.0, float(patch["delay_seconds"]))
        if "no_response_prob" in patch:
            self.cfg.no_response_prob = clamp_prob(float(patch["no_response_prob"]))
        if "no_response_mode" in patch and patch["no_response_mode"] in ("close", "hang"):
            self.cfg.no_response_mode = patch["no_response_mode"]
        if "hang_seconds" in patch:
            self.cfg.hang_seconds = max(0.5, float(patch["hang_seconds"]))

        self.logger.info(
            "FAULT CONFIG UPDATED: mode=%s delay_prob=%.2f delay_s=%.2f no_resp_prob=%.2f no_resp_mode=%s hang_s=%.1f",
            self.cfg.fault_mode,
            self.cfg.delay_prob,
            self.cfg.delay_seconds,
            self.cfg.no_response_prob,
            self.cfg.no_response_mode,
            self.cfg.hang_seconds,
        )

    def set_soc_pct(self, new_soc_pct: float) -> None:
        self.advance_time()
        clamped_soc = max(0.0, min(100.0, float(new_soc_pct)))
        self.charged_wh = (clamped_soc / 100.0) * self.cfg.battery_capacity_wh
        self._recompute_control_and_power(now_ts=time.time(), log_transition=True)
        self._save_persisted_state(force=True)
        self.logger.info("MANUAL SOC SET: soc=%.2f%% (charged_wh=%.1f Wh)", self.soc_pct, self.charged_wh)

    def set_net_load_w(self, new_net_load_w: float) -> None:
        self.advance_time()
        self.net_load_w = float(new_net_load_w)
        self._recompute_control_and_power(now_ts=time.time(), log_transition=True)
        self._save_persisted_state(force=True)
        self.logger.info("MANUAL NET LOAD SET: net_load_w=%.1f W", self.net_load_w)

    def apply_profile_preset(self, profile_id: int) -> None:
        self.advance_time()
        if profile_id == PROFILE_BATT_NO_CTRL:
            in_pct, out_pct, stor = 100.0, 100.0, 0
        elif profile_id == PROFILE_BATT_CHARGE_EXCESS:
            in_pct, out_pct, stor = 100.0, 0.0, 3
        elif profile_id == PROFILE_BATT_DISCHARGE_EXCESS:
            in_pct, out_pct, stor = 0.0, 100.0, 3
        elif PROFILE_BATT_CHARGE_100 <= profile_id <= PROFILE_BATT_DISCHARGE_100:
            stor = 3
            in_pct = float((PROFILE_BATT_CHARGE_0 - profile_id) * PROFILE_STEP)
            out_pct = float((profile_id - PROFILE_BATT_CHARGE_0) * PROFILE_STEP)
        else:
            raise ValueError(f"Unsupported profile_id: {profile_id}")

        sf = self.arska_scale_factor
        self.stor_ctl_mod = stor
        self.in_wrte_raw = to_uint16(in_pct * sf)
        self.out_wrte_raw = to_uint16(out_pct * sf)
        self._recompute_control_and_power(now_ts=time.time(), log_transition=True)
        self.logger.info(
            "UI PROFILE APPLIED: profile=%s (%d) -> stor=%d, in_raw=%d (%.1f%%), out_raw=%d (%.1f%%)",
            PROFILE_NAMES.get(profile_id, "UNKNOWN"),
            profile_id,
            self.stor_ctl_mod,
            self.in_wrte_raw,
            in_pct,
            self.out_wrte_raw,
            out_pct,
        )

    def read_holding_registers(self, start_addr: int, count: int) -> list[int]:
        self.advance_time()
        values: list[int] = []
        for offset in range(count):
            addr = start_addr + offset
            if addr == REG_SUNSEC_STATUS:
                values.append(to_uint16(SUNSEC_STATUS_EXPECTED))
            elif addr == REG_WCHA_MAX:
                values.append(to_uint16(self.cfg.max_power_w))
            elif addr == REG_STOR_CTL_MOD:
                values.append(to_uint16(self.stor_ctl_mod))
            elif addr == REG_CHA_STATE:
                values.append(to_uint16(self.cha_state_reg))
            elif addr == REG_OUT_WRTE:
                values.append(to_uint16(self.out_wrte_raw))
            elif addr == REG_IN_WRTE:
                values.append(to_uint16(self.in_wrte_raw))
            elif addr == REG_IN_OUT_WRTE_SF:
                values.append(to_uint16(-2))
            else:
                values.append(0)
        return values

    def write_single_register(self, addr: int, raw_val: int) -> None:
        self.advance_time()
        val = to_uint16(raw_val)
        if addr == REG_STOR_CTL_MOD:
            self.stor_ctl_mod = val
        elif addr == REG_OUT_WRTE:
            self.out_wrte_raw = val
        elif addr == REG_IN_WRTE:
            self.in_wrte_raw = val
        elif addr == REG_CHA_STATE:
            self.charged_wh = (max(0, min(10000, val)) / 10000.0) * self.cfg.battery_capacity_wh
            self._save_persisted_state(force=True)
        elif addr == REG_WCHA_MAX:
            self.cfg.max_power_w = float(val)
        else:
            self.logger.debug("MODBUS WRITE ignored/non-writable reg=%d val=%d", addr, val)

        self._recompute_control_and_power(now_ts=time.time(), log_transition=True)
        self.logger.info(
            "MODBUS WRITE FC06: reg=%d raw=%d (int16=%d) -> stor=%d in_raw=%d out_raw=%d profile=%s",
            addr,
            val,
            to_int16(val),
            self.stor_ctl_mod,
            self.in_wrte_raw,
            self.out_wrte_raw,
            self.inferred_profile_name,
        )

    def write_multiple_registers(self, start_addr: int, values: list[int]) -> None:
        self.advance_time()
        for idx, raw_val in enumerate(values):
            addr = start_addr + idx
            val = to_uint16(raw_val)
            if addr == REG_STOR_CTL_MOD:
                self.stor_ctl_mod = val
            elif addr == REG_OUT_WRTE:
                self.out_wrte_raw = val
            elif addr == REG_IN_WRTE:
                self.in_wrte_raw = val
            elif addr == REG_CHA_STATE:
                self.charged_wh = (max(0, min(10000, val)) / 10000.0) * self.cfg.battery_capacity_wh
                self._save_persisted_state(force=True)
            elif addr == REG_WCHA_MAX:
                self.cfg.max_power_w = float(val)

        self._recompute_control_and_power(now_ts=time.time(), log_transition=True)
        self.logger.info(
            "MODBUS WRITE FC16: start=%d count=%d -> stor=%d in_raw=%d out_raw=%d profile=%s",
            start_addr,
            len(values),
            self.stor_ctl_mod,
            self.in_wrte_raw,
            self.out_wrte_raw,
            self.inferred_profile_name,
        )

    def to_ui_payload(self) -> dict[str, Any]:
        in_pct = self._decode_signed_pct(self.in_wrte_raw)
        out_pct = self._decode_signed_pct(self.out_wrte_raw)
        return {
            "ts": int(time.time()),
            "fsm_state": self.fsm_state,
            "profile_id": self.inferred_profile_id,
            "profile_name": self.inferred_profile_name,
            "soc_pct": round(self.soc_pct, 2),
            "charged_wh": round(self.charged_wh, 1),
            "battery_capacity_wh": self.cfg.battery_capacity_wh,
            "max_power_w": self.cfg.max_power_w,
            "inverter_kw": self.cfg.inverter_kw,
            "soc_min": self.cfg.soc_min,
            "soc_max": self.cfg.soc_max,
            "net_load_w": round(self.net_load_w, 1),
            "net_load_kw": round(self.net_load_w / 1000.0, 3),
            "battery_power_w": round(self.battery_power_w, 1),
            "battery_power_kw": round(self.battery_power_w / 1000.0, 3),
            "arska_scale_factor": self.arska_scale_factor,
            "faults": {
                "fault_mode": self.cfg.fault_mode,
                "delay_prob": round(self.cfg.delay_prob, 3),
                "delay_seconds": round(self.cfg.delay_seconds, 2),
                "no_response_prob": round(self.cfg.no_response_prob, 3),
                "no_response_mode": self.cfg.no_response_mode,
                "hang_seconds": round(self.cfg.hang_seconds, 1),
                "call_count": self.modbus_call_count,
                "delayed_count": self.modbus_delayed_count,
                "no_resp_count": self.modbus_no_resp_count,
            },
            "modbus": {
                "unit_id": self.cfg.unit_id,
                str(REG_SUNSEC_STATUS): SUNSEC_STATUS_EXPECTED,
                str(REG_WCHA_MAX): to_uint16(self.cfg.max_power_w),
                str(REG_STOR_CTL_MOD): self.stor_ctl_mod,
                str(REG_CHA_STATE): self.cha_state_reg,
                str(REG_OUT_WRTE): self.out_wrte_raw,
                str(REG_IN_WRTE): self.in_wrte_raw,
                str(REG_IN_OUT_WRTE_SF): to_uint16(-2),
                "in_wrte_int16": to_int16(self.in_wrte_raw),
                "out_wrte_int16": to_int16(self.out_wrte_raw),
                "in_wrte_pct": round(in_pct, 1),
                "out_wrte_pct": round(out_pct, 1),
            },
        }


async def _simulate_no_response(
    reader: asyncio.StreamReader,
    writer: asyncio.StreamWriter,
    state: EmulatorState,
    logger: logging.Logger,
    peer_str: str,
    tx_id: int,
    func_code: int,
) -> None:
    """Drop connection immediately or hang until client disconnects or hang_seconds expires."""
    mode = state.cfg.no_response_mode
    if mode == "close":
        logger.warning(
            "MODBUS NO_RESPONSE [%s] tx=%d fc=0x%02X -> immediate close",
            peer_str,
            tx_id,
            func_code,
        )
        sock = writer.get_extra_info("socket")
        if isinstance(sock, socket.socket):
            try:
                sock.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
        writer.close()
        return

    hang_s = max(0.5, float(state.cfg.hang_seconds))
    start = time.monotonic()
    logger.warning(
        "MODBUS NO_RESPONSE [%s] tx=%d fc=0x%02X -> hanging up to %.1f s (waiting for client timeout)",
        peer_str,
        tx_id,
        func_code,
        hang_s,
    )
    client_closed = False
    try:
        data = await asyncio.wait_for(reader.read(1), timeout=hang_s)
        if data == b"":
            client_closed = True
    except asyncio.TimeoutError:
        client_closed = False
    except Exception:
        client_closed = True
    finally:
        elapsed = time.monotonic() - start
        if client_closed:
            logger.info(
                "MODBUS HANG END [%s] tx=%d -> client closed after %.2f s",
                peer_str,
                tx_id,
                elapsed,
            )
        else:
            logger.info(
                "MODBUS HANG END [%s] tx=%d -> hang hold expired after %.2f s",
                peer_str,
                tx_id,
                elapsed,
            )
        try:
            writer.close()
        except Exception:
            pass


async def handle_modbus_client(
    reader: asyncio.StreamReader,
    writer: asyncio.StreamWriter,
    state: EmulatorState,
    logger: logging.Logger,
) -> None:
    peer = writer.get_extra_info("peername")
    peer_str = f"{peer[0]}:{peer[1]}" if peer else "unknown"
    try:
        while True:
            mbap_hdr = await reader.readexactly(7)
            tx_id, proto_id, length, unit_id = struct.unpack(">HHHB", mbap_hdr)
            if length < 2:
                break
            pdu = await reader.readexactly(length - 1)
            func_code = pdu[0]

            action, delay_s = state.plan_modbus_action()
            if action == "no_response":
                await _simulate_no_response(reader, writer, state, logger, peer_str, tx_id, func_code)
                return

            if action == "delay" and delay_s > 0.0:
                logger.info(
                    "MODBUS DELAY [%s] tx=%d fc=0x%02X -> sleeping %.2f s before reply",
                    peer_str,
                    tx_id,
                    func_code,
                    delay_s,
                )
                await asyncio.sleep(delay_s)

            if unit_id not in (state.cfg.unit_id, 0, 255):
                logger.debug("MODBUS [%s] ignored unit_id=%d (expected %d)", peer_str, unit_id, state.cfg.unit_id)

            if func_code == 0x03 and len(pdu) >= 5:
                start_addr, reg_count = struct.unpack(">HH", pdu[1:5])
                if not (1 <= reg_count <= 125):
                    resp_pdu = struct.pack(">BB", func_code | 0x80, 0x03)
                else:
                    regs = state.read_holding_registers(start_addr, reg_count)
                    logger.info(
                        "MODBUS READ FC03 [%s] unit=%d start=%d count=%d -> %s",
                        peer_str,
                        unit_id,
                        start_addr,
                        reg_count,
                        regs,
                    )
                    resp_pdu = struct.pack(">BB", func_code, reg_count * 2) + struct.pack(
                        f">{reg_count}H", *regs
                    )
            elif func_code == 0x06 and len(pdu) >= 5:
                reg_addr, raw_val = struct.unpack(">HH", pdu[1:5])
                state.write_single_register(reg_addr, raw_val)
                resp_pdu = pdu[:5]
            elif func_code == 0x10 and len(pdu) >= 6:
                start_addr, reg_count, byte_count = struct.unpack(">HHB", pdu[1:6])
                expected_bytes = reg_count * 2
                if byte_count != expected_bytes or len(pdu) < 6 + expected_bytes:
                    resp_pdu = struct.pack(">BB", func_code | 0x80, 0x03)
                else:
                    vals = list(struct.unpack(f">{reg_count}H", pdu[6 : 6 + expected_bytes]))
                    state.write_multiple_registers(start_addr, vals)
                    resp_pdu = struct.pack(">BHH", func_code, start_addr, reg_count)
            else:
                resp_pdu = struct.pack(">BB", func_code | 0x80, 0x01)

            resp_mbap = struct.pack(">HHHB", tx_id, proto_id, len(resp_pdu) + 1, unit_id)
            writer.write(resp_mbap + resp_pdu)
            await writer.drain()
    except asyncio.IncompleteReadError:
        pass
    except Exception as exc:
        logger.debug("MODBUS [%s] connection error: %s", peer_str, exc)
    finally:
        try:
            writer.close()
            await writer.wait_closed()
        except Exception:
            pass


WS_MAGIC_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


class WebSocketConn:
    def __init__(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter):
        self.reader = reader
        self.writer = writer
        self.closed = False

    async def send_text(self, text: str) -> None:
        if self.closed:
            return
        payload = text.encode("utf-8")
        length = len(payload)
        header = bytearray([0x81])
        if length < 126:
            header.append(length)
        elif length < 65536:
            header.append(126)
            header.extend(struct.pack(">H", length))
        else:
            header.append(127)
            header.extend(struct.pack(">Q", length))
        self.writer.write(bytes(header) + payload)
        await self.writer.drain()

    async def recv_text(self) -> str | None:
        try:
            first_two = await self.reader.readexactly(2)
        except asyncio.IncompleteReadError:
            return None

        b1, b2 = first_two[0], first_two[1]
        opcode = b1 & 0x0F
        masked = (b2 & 0x80) != 0
        length = b2 & 0x7F

        if opcode == 0x8:
            self.closed = True
            return None
        if opcode == 0x9:
            pong_len = length
            mask_key = await self.reader.readexactly(4) if masked else b""
            data = await self.reader.readexactly(pong_len) if pong_len else b""
            if masked:
                data = bytes(data[i] ^ mask_key[i % 4] for i in range(len(data)))
            self.writer.write(bytes([0x8A, len(data)]) + data)
            await self.writer.drain()
            return ""
        if opcode == 0xA:
            if masked:
                await self.reader.readexactly(4)
            if length:
                await self.reader.readexactly(length)
            return ""

        if length == 126:
            ext = await self.reader.readexactly(2)
            length = struct.unpack(">H", ext)[0]
        elif length == 127:
            ext = await self.reader.readexactly(8)
            length = struct.unpack(">Q", ext)[0]

        mask_key = await self.reader.readexactly(4) if masked else b""
        raw_payload = await self.reader.readexactly(length) if length else b""

        if masked:
            unmasked = bytes(raw_payload[i] ^ mask_key[i % 4] for i in range(len(raw_payload)))
        else:
            unmasked = raw_payload

        if opcode == 0x1:
            return unmasked.decode("utf-8", errors="replace")
        return ""

    async def close(self) -> None:
        if not self.closed:
            self.closed = True
            try:
                self.writer.write(bytes([0x88, 0x00]))
                await self.writer.drain()
            except Exception:
                pass
            try:
                self.writer.close()
                await self.writer.wait_closed()
            except Exception:
                pass


INDEX_HTML = """<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>Fronius Gen24 Plus Modbus & SoC Emulator</title>
  <style>
    :root {
      --bg: #0f172a;
      --panel: #1e293b;
      --panel-2: #0b1220;
      --text: #f8fafc;
      --muted: #94a3b8;
      --accent: #38bdf8;
      --accent-2: #22c55e;
      --warn: #f59e0b;
      --danger: #ef4444;
      --border: #334155;
    }
    * { box-sizing: border-box; }
    body {
      margin: 0;
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif;
      background: var(--bg);
      color: var(--text);
    }
    header {
      background: linear-gradient(90deg, #0f172a, #172554);
      border-bottom: 1px solid var(--border);
      padding: 18px 28px;
      display: flex;
      justify-content: space-between;
      align-items: center;
      flex-wrap: wrap;
      gap: 12px;
    }
    header h1 {
      margin: 0;
      font-size: 1.35rem;
      font-weight: 700;
    }
    .badge {
      padding: 6px 12px;
      border-radius: 999px;
      font-size: 0.85rem;
      font-weight: 600;
      background: rgba(56, 189, 248, 0.15);
      color: var(--accent);
      border: 1px solid rgba(56, 189, 248, 0.35);
    }
    .container {
      max-width: 1220px;
      margin: 24px auto;
      padding: 0 20px 40px;
      display: grid;
      grid-template-columns: repeat(auto-fit, minmax(350px, 1fr));
      gap: 18px;
    }
    .card {
      background: var(--panel);
      border: 1px solid var(--border);
      border-radius: 14px;
      padding: 18px 20px;
      box-shadow: 0 10px 25px rgba(0, 0, 0, 0.25);
    }
    .card h2 {
      margin: 0 0 14px;
      font-size: 1.05rem;
      color: var(--accent);
      border-bottom: 1px solid var(--border);
      padding-bottom: 8px;
    }
    .kv-grid {
      display: grid;
      grid-template-columns: 1fr auto;
      gap: 8px 14px;
      font-size: 0.94rem;
    }
    .kv-label { color: var(--muted); }
    .kv-val { font-weight: 600; font-variant-numeric: tabular-nums; text-align: right; }
    .soc-bar-wrap {
      margin-top: 12px;
      background: var(--panel-2);
      border-radius: 10px;
      height: 22px;
      overflow: hidden;
      border: 1px solid var(--border);
    }
    .soc-bar {
      height: 100%;
      background: linear-gradient(90deg, #22c55e, #38bdf8);
      width: 50%;
      transition: width 0.25s ease;
    }
    .control-row {
      display: flex;
      gap: 8px;
      margin-top: 10px;
      align-items: center;
      flex-wrap: wrap;
    }
    .control-row label {
      min-width: 145px;
      color: var(--muted);
      font-size: 0.88rem;
    }
    input, select, button {
      background: var(--panel-2);
      color: var(--text);
      border: 1px solid var(--border);
      border-radius: 8px;
      padding: 7px 10px;
      font-size: 0.9rem;
    }
    input { width: 110px; }
    select { flex: 1; min-width: 170px; }
    button {
      background: var(--accent);
      color: #06202a;
      font-weight: 700;
      border: none;
      cursor: pointer;
    }
    button.warn-btn {
      background: var(--warn);
      color: #1f1300;
    }
    button.danger-btn {
      background: var(--danger);
      color: #ffffff;
    }
    button:hover { filter: brightness(1.08); }
    .mono { font-family: ui-monospace, SFMono-Regular, Menlo, Monaco, Consolas, monospace; }
    .footer-links { margin-top: 12px; font-size: 0.9rem; }
    .footer-links a { color: var(--accent); text-decoration: none; }
    .stats-line {
      margin-top: 10px;
      font-size: 0.82rem;
      color: var(--muted);
    }
  </style>
</head>
<body>
  <header>
    <div>
      <h1>Fronius Gen24 Plus Emulator (int+SF)</h1>
      <div style="color: var(--muted); font-size: 0.85rem; margin-top: 2px;">
        Real-time SoC state machine, profile inference, fault injection &amp; Modbus TCP bridge
      </div>
    </div>
    <div id="wsStatus" class="badge">Connecting WS...</div>
  </header>

  <main class="container">
    <section class="card">
      <h2>State Machine &amp; Battery</h2>
      <div class="kv-grid">
        <span class="kv-label">FSM State</span>
        <span id="fsmState" class="kv-val mono">-</span>
        <span class="kv-label">Inferred Profile</span>
        <span id="profileInfo" class="kv-val mono">-</span>
        <span class="kv-label">SoC</span>
        <span id="socText" class="kv-val mono">-</span>
        <span class="kv-label">Battery Power</span>
        <span id="battPower" class="kv-val mono">-</span>
        <span class="kv-label">House Net Load (excl. batt)</span>
        <span id="netLoad" class="kv-val mono">-</span>
      </div>
      <div class="soc-bar-wrap"><div id="socBar" class="soc-bar"></div></div>
      <div class="footer-links"><a href="/log" target="_blank">Open Emulator Log</a></div>
    </section>

    <section class="card">
      <h2>Fixed CLI Parameters</h2>
      <div class="kv-grid">
        <span class="kv-label">Battery Capacity</span>
        <span id="cfgCap" class="kv-val mono">-</span>
        <span class="kv-label">Max Charge/Discharge Power</span>
        <span id="cfgMaxPwr" class="kv-val mono">-</span>
        <span class="kv-label">Arska Inverter Power (relay_id)</span>
        <span id="cfgInvKw" class="kv-val mono">-</span>
        <span class="kv-label">SoC Limits (Min / Max)</span>
        <span id="cfgSocLimits" class="kv-val mono">-</span>
        <span class="kv-label">Arska Scale Factor</span>
        <span id="cfgSf" class="kv-val mono">-</span>
      </div>
    </section>

    <section class="card">
      <h2>Live Controls (Persisted: SoC &amp; Net Load)</h2>
      <div class="control-row">
        <label for="socInput">Set SoC (%)</label>
        <input id="socInput" type="number" step="0.5" min="0" max="100" value="50" />
        <button onclick="sendSoc()">Apply SoC</button>
      </div>
      <div class="control-row">
        <label for="netLoadInput">Net Load (W)</label>
        <input id="netLoadInput" type="number" step="50" value="0" />
        <button onclick="sendNetLoad()">Apply Net Load</button>
      </div>
      <div class="control-row">
        <label for="profileSelect">Force Profile</label>
        <select id="profileSelect">
          <option value="100">(100) BATT_CHARGE_100</option>
          <option value="105">(105) BATT_CHARGE_75</option>
          <option value="110">(110) BATT_CHARGE_50</option>
          <option value="115">(115) BATT_CHARGE_25</option>
          <option value="120" selected>(120) BATT_CHARGE_0 (Block)</option>
          <option value="125">(125) BATT_DISCHARGE_25</option>
          <option value="130">(130) BATT_DISCHARGE_50</option>
          <option value="135">(135) BATT_DISCHARGE_75</option>
          <option value="140">(140) BATT_DISCHARGE_100</option>
          <option value="141">(141) BATT_NO_CTRL</option>
          <option value="142">(142) BATT_CHARGE_EXCESS</option>
          <option value="143">(143) BATT_DISCHARGE_EXCESS</option>
        </select>
        <button onclick="sendProfile()">Set Profile</button>
      </div>
    </section>

    <section class="card">
      <h2>Modbus Fault Injection (Delay &amp; No Response)</h2>
      <div class="control-row">
        <label for="faultModeSelect">Trigger Mode</label>
        <select id="faultModeSelect">
          <option value="random">random (probability per call)</option>
          <option value="periodic">periodic (regular interval)</option>
        </select>
      </div>
      <div class="control-row">
        <label for="delayProbInput">Delay Prob (0..1)</label>
        <input id="delayProbInput" type="number" step="0.05" min="0" max="1" value="0" />
        <label for="delaySecInput" style="min-width:auto;">Delay (s)</label>
        <input id="delaySecInput" type="number" step="0.5" min="0" max="60" value="2" style="width:80px;" />
      </div>
      <div class="control-row">
        <label for="noRespProbInput">No-Resp Prob (0..1)</label>
        <input id="noRespProbInput" type="number" step="0.05" min="0" max="1" value="0" />
        <select id="noRespModeSelect" style="min-width:120px;">
          <option value="hang">hang (timeout)</option>
          <option value="close">close (drop)</option>
        </select>
      </div>
      <div class="control-row">
        <button onclick="sendFaultConfig()">Apply Fault Settings</button>
        <button class="danger-btn" onclick="triggerBadModbus()">Bad Modbus (80% No-Resp)</button>
        <button class="warn-btn" onclick="clearFaults()">Clear Faults</button>
      </div>
      <div id="faultStats" class="stats-line mono">-</div>
    </section>

    <section class="card">
      <h2>Modbus Holding Registers</h2>
      <div class="kv-grid" id="modbusGrid"></div>
    </section>
  </main>

  <script>
    let ws;
    let faultInitialized = false;

    function connectWs() {
      const proto = location.protocol === 'https:' ? 'wss:' : 'ws:';
      ws = new WebSocket(`${proto}//${location.host}/ws`);
      const badge = document.getElementById('wsStatus');
      ws.onopen = () => {
        badge.textContent = 'WebSocket Connected';
        badge.style.color = '#22c55e';
      };
      ws.onclose = () => {
        badge.textContent = 'WebSocket Reconnecting...';
        badge.style.color = '#f59e0b';
        setTimeout(connectWs, 1500);
      };
      ws.onmessage = (ev) => {
        const d = JSON.parse(ev.data);
        renderState(d);
      };
    }

    function renderState(d) {
      document.getElementById('fsmState').textContent = d.fsm_state;
      document.getElementById('profileInfo').textContent = `${d.profile_name} (${d.profile_id})`;
      document.getElementById('socText').textContent = `${d.soc_pct.toFixed(2)}% (${Math.round(d.charged_wh)} / ${Math.round(d.battery_capacity_wh)} Wh)`;
      document.getElementById('socBar').style.width = `${Math.max(0, Math.min(100, d.soc_pct))}%`;
      document.getElementById('battPower').textContent = `${d.battery_power_w.toFixed(0)} W (${d.battery_power_kw.toFixed(2)} kW)`;
      document.getElementById('netLoad').textContent = `${d.net_load_w.toFixed(0)} W (${d.net_load_kw.toFixed(2)} kW)`;

      document.getElementById('cfgCap').textContent = `${d.battery_capacity_wh} Wh (${(d.battery_capacity_wh / 1000).toFixed(1)} kWh)`;
      document.getElementById('cfgMaxPwr').textContent = `${d.max_power_w} W (${(d.max_power_w / 1000).toFixed(2)} kW)`;
      document.getElementById('cfgInvKw').textContent = `${d.inverter_kw} kW`;
      document.getElementById('cfgSocLimits').textContent = `${d.soc_min}% .. ${d.soc_max}%`;
      document.getElementById('cfgSf').textContent = `${d.arska_scale_factor}`;

      if (d.faults && !faultInitialized) {
        document.getElementById('faultModeSelect').value = d.faults.fault_mode;
        document.getElementById('delayProbInput').value = d.faults.delay_prob;
        document.getElementById('delaySecInput').value = d.faults.delay_seconds;
        document.getElementById('noRespProbInput').value = d.faults.no_response_prob;
        document.getElementById('noRespModeSelect').value = d.faults.no_response_mode;
        faultInitialized = true;
      }

      if (d.faults) {
        document.getElementById('faultStats').textContent =
          `Active: ${d.faults.fault_mode} | delay=${(d.faults.delay_prob * 100).toFixed(0)}% (${d.faults.delay_seconds}s) | no_resp=${(d.faults.no_response_prob * 100).toFixed(0)}% (${d.faults.no_response_mode}) | calls=${d.faults.call_count} (delayed=${d.faults.delayed_count}, no_resp=${d.faults.no_resp_count})`;
      }

      const mb = d.modbus;
      const rows = [
        ['40343 SunSpecStatus', mb['40343']],
        ['40345 WChaMax', `${mb['40345']} W`],
        ['40348 StorCtl_Mod', `${mb['40348']}`],
        ['40351 ChaState (0.01%)', `${mb['40351']} (${d.soc_pct.toFixed(2)}%)`],
        ['40355 OutWRte', `${mb['40355']} (int16=${mb.out_wrte_int16}, ${mb.out_wrte_pct}%)`],
        ['40356 InWRte', `${mb['40356']} (int16=${mb.in_wrte_int16}, ${mb.in_wrte_pct}%)`],
        ['40368 InOutWRte_SF', `${mb['40368']} (10^-2)`],
      ];
      document.getElementById('modbusGrid').innerHTML = rows
        .map(([k, v]) => `<span class="kv-label mono">${k}</span><span class="kv-val mono">${v}</span>`)
        .join('');
    }

    function sendSoc() {
      const val = parseFloat(document.getElementById('socInput').value);
      if (!Number.isNaN(val) && ws && ws.readyState === WebSocket.OPEN) {
        ws.send(JSON.stringify({ type: 'set_soc', soc_pct: val }));
      }
    }

    function sendNetLoad() {
      const val = parseFloat(document.getElementById('netLoadInput').value);
      if (!Number.isNaN(val) && ws && ws.readyState === WebSocket.OPEN) {
        ws.send(JSON.stringify({ type: 'set_net_load', net_load_w: val }));
      }
    }

    function sendProfile() {
      const pid = parseInt(document.getElementById('profileSelect').value, 10);
      if (!Number.isNaN(pid) && ws && ws.readyState === WebSocket.OPEN) {
        ws.send(JSON.stringify({ type: 'set_profile', profile_id: pid }));
      }
    }

    function sendFaultConfig() {
      if (!ws || ws.readyState !== WebSocket.OPEN) return;
      const payload = {
        type: 'set_faults',
        fault_mode: document.getElementById('faultModeSelect').value,
        delay_prob: parseFloat(document.getElementById('delayProbInput').value) || 0,
        delay_seconds: parseFloat(document.getElementById('delaySecInput').value) || 0,
        no_response_prob: parseFloat(document.getElementById('noRespProbInput').value) || 0,
        no_response_mode: document.getElementById('noRespModeSelect').value,
      };
      ws.send(JSON.stringify(payload));
    }

    function triggerBadModbus() {
      document.getElementById('faultModeSelect').value = 'random';
      document.getElementById('delayProbInput').value = '0.20';
      document.getElementById('delaySecInput').value = '3.0';
      document.getElementById('noRespProbInput').value = '0.80';
      document.getElementById('noRespModeSelect').value = 'hang';
      sendFaultConfig();
    }

    function clearFaults() {
      document.getElementById('delayProbInput').value = '0';
      document.getElementById('noRespProbInput').value = '0';
      sendFaultConfig();
    }

    window.addEventListener('load', connectWs);
  </script>
</body>
</html>
"""


async def handle_http_or_ws(
    reader: asyncio.StreamReader,
    writer: asyncio.StreamWriter,
    state: EmulatorState,
    logger: logging.Logger,
) -> None:
    try:
        raw_head = await reader.readuntil(b"\r\n\r\n")
    except Exception:
        writer.close()
        return

    lines = raw_head.decode("iso-8859-1", errors="replace").split("\r\n")
    req_line = lines[0] if lines else ""
    parts = req_line.split(" ")
    if len(parts) < 2:
        writer.close()
        return

    method, path = parts[0], parts[1]
    headers: dict[str, str] = {}
    for line in lines[1:]:
        if ":" in line:
            k, v = line.split(":", 1)
            headers[k.strip().lower()] = v.strip()

    if path == "/ws" and headers.get("upgrade", "").lower() == "websocket":
        sec_key = headers.get("sec-websocket-key", "")
        accept_val = base64.b64encode(
            hashlib.sha1((sec_key + WS_MAGIC_GUID).encode("utf-8")).digest()
        ).decode("ascii")
        handshake = (
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            f"Sec-WebSocket-Accept: {accept_val}\r\n\r\n"
        )
        writer.write(handshake.encode("ascii"))
        await writer.drain()

        ws_conn = WebSocketConn(reader, writer)
        state.clients.add(ws_conn)
        try:
            await ws_conn.send_text(json.dumps(state.to_ui_payload()))
            while True:
                msg = await ws_conn.recv_text()
                if msg is None:
                    break
                if msg:
                    try:
                        cmd = json.loads(msg)
                        ctype = cmd.get("type")
                        if ctype == "set_soc" and "soc_pct" in cmd:
                            state.set_soc_pct(float(cmd["soc_pct"]))
                        elif ctype == "set_net_load" and "net_load_w" in cmd:
                            state.set_net_load_w(float(cmd["net_load_w"]))
                        elif ctype == "set_profile" and "profile_id" in cmd:
                            state.apply_profile_preset(int(cmd["profile_id"]))
                        elif ctype == "set_faults":
                            state.update_fault_settings(cmd)
                        await broadcast_state(state)
                    except Exception as exc:
                        logger.warning("WS invalid command '%s': %s", msg, exc)
        finally:
            state.clients.discard(ws_conn)
            await ws_conn.close()
        return

    if method == "GET" and path == "/log":
        if state.cfg.log_file.exists():
            body = state.cfg.log_file.read_text(encoding="utf-8", errors="replace").encode("utf-8")
        else:
            body = b"Log file is empty.\n"
        resp = (
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/plain; charset=utf-8\r\n"
            f"Content-Length: {len(body)}\r\n"
            "Connection: close\r\n\r\n"
        ).encode("ascii") + body
        writer.write(resp)
        await writer.drain()
        writer.close()
        return

    body = INDEX_HTML.encode("utf-8")
    resp = (
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html; charset=utf-8\r\n"
        f"Content-Length: {len(body)}\r\n"
        "Connection: close\r\n\r\n"
    ).encode("ascii") + body
    writer.write(resp)
    await writer.drain()
    writer.close()


async def broadcast_state(state: EmulatorState) -> None:
    if not state.clients:
        return
    payload = json.dumps(state.to_ui_payload())
    dead: list[WebSocketConn] = []
    for client in list(state.clients):
        try:
            await client.send_text(payload)
        except Exception:
            dead.append(client)
    for d in dead:
        state.clients.discard(d)


async def simulation_loop(state: EmulatorState, stop_event: asyncio.Event) -> None:
    while not stop_event.is_set():
        state.advance_time()
        await broadcast_state(state)
        try:
            await asyncio.wait_for(stop_event.wait(), timeout=state.cfg.tick_seconds)
        except asyncio.TimeoutError:
            pass


def setup_logger(log_file: Path) -> logging.Logger:
    logger = logging.getLogger("fronius_gen24_emu")
    logger.setLevel(logging.INFO)
    logger.handlers.clear()

    formatter = logging.Formatter(
        fmt="%(asctime)s.%(msecs)03d [%(levelname)s] %(message)s",
        datefmt="%Y-%m-%d %H:%M:%S",
    )

    sh = logging.StreamHandler(sys.stdout)
    sh.setFormatter(formatter)
    logger.addHandler(sh)

    fh = logging.FileHandler(log_file, encoding="utf-8")
    fh.setFormatter(formatter)
    logger.addHandler(fh)
    return logger


def parse_args() -> EmulatorConfig:
    parser = argparse.ArgumentParser(
        description="Fronius Gen24 Plus Modbus TCP & WebSocket emulator."
    )
    parser.add_argument("--modbus-host", default="0.0.0.0", help="Modbus TCP listen address")
    parser.add_argument("--modbus-port", type=int, default=502, help="Modbus TCP listen port (default: 502)")
    parser.add_argument("--unit-id", type=int, default=1, help="Modbus unit/slave ID (default: 1)")
    parser.add_argument("--web-host", default="0.0.0.0", help="HTTP/WebSocket listen address")
    parser.add_argument("--web-port", type=int, default=8081, help="HTTP/WebSocket listen port (default: 8081)")
    parser.add_argument(
        "--capacity-wh",
        type=float,
        default=30000.0,
        help="Battery capacity in Wh (default: 30000)",
    )
    parser.add_argument(
        "--max-power-w",
        type=float,
        default=5000.0,
        help="Max battery charge/discharge power in W (default: 5000)",
    )
    parser.add_argument(
        "--inverter-kw",
        type=float,
        default=5.0,
        help="Inverter power in kW (should match Arska relay_id, default: 5.0)",
    )
    parser.add_argument("--soc-min", type=float, default=10.0, help="Minimum SoC limit in %% (default: 10)")
    parser.add_argument("--soc-max", type=float, default=90.0, help="Maximum SoC limit in %% (default: 90)")
    parser.add_argument("--tick-seconds", type=float, default=1.0, help="Simulation update tick in seconds")
    parser.add_argument(
        "--fault-mode",
        choices=("random", "periodic"),
        default="random",
        help="Fault trigger mode: random or periodic (default: random)",
    )
    parser.add_argument(
        "--delay-prob",
        type=float,
        default=0.0,
        help="Probability (0.0..1.0) of delaying Modbus reply (default: 0.0)",
    )
    parser.add_argument(
        "--delay-seconds",
        type=float,
        default=2.0,
        help="Modbus reply delay in seconds when triggered (default: 2.0)",
    )
    parser.add_argument(
        "--no-response-prob",
        type=float,
        default=0.0,
        help="Probability (0.0..1.0) of sending no Modbus response (default: 0.0)",
    )
    parser.add_argument(
        "--no-response-mode",
        choices=("close", "hang"),
        default="hang",
        help="No-response behavior: close immediately or hang until timeout (default: hang)",
    )
    parser.add_argument(
        "--hang-seconds",
        type=float,
        default=35.0,
        help="Max seconds to keep hanging socket open before emulator closes (default: 35.0)",
    )
    parser.add_argument(
        "--state-file",
        type=Path,
        default=Path("fronius_emu_state.json"),
        help="Persistent state JSON file path",
    )
    parser.add_argument(
        "--log-file",
        type=Path,
        default=Path("fronius_emu.log"),
        help="Log file path",
    )
    args = parser.parse_args()

    return EmulatorConfig(
        modbus_host=args.modbus_host,
        modbus_port=args.modbus_port,
        unit_id=args.unit_id,
        web_host=args.web_host,
        web_port=args.web_port,
        battery_capacity_wh=args.capacity_wh,
        max_power_w=args.max_power_w,
        inverter_kw=args.inverter_kw,
        soc_min=args.soc_min,
        soc_max=args.soc_max,
        tick_seconds=args.tick_seconds,
        fault_mode=args.fault_mode,
        delay_prob=clamp_prob(args.delay_prob),
        delay_seconds=max(0.0, args.delay_seconds),
        no_response_prob=clamp_prob(args.no_response_prob),
        no_response_mode=args.no_response_mode,
        hang_seconds=max(0.5, args.hang_seconds),
        state_file=args.state_file,
        log_file=args.log_file,
    )


async def run_emulator(cfg: EmulatorConfig) -> None:
    logger = setup_logger(cfg.log_file)
    state = EmulatorState(cfg=cfg, logger=logger)
    stop_event = asyncio.Event()

    loop = asyncio.get_running_loop()
    for sig in (signal.SIGINT, signal.SIGTERM):
        try:
            loop.add_signal_handler(sig, stop_event.set)
        except NotImplementedError:
            pass

    modbus_server = await asyncio.start_server(
        lambda r, w: handle_modbus_client(r, w, state, logger),
        host=cfg.modbus_host,
        port=cfg.modbus_port,
    )
    web_server = await asyncio.start_server(
        lambda r, w: handle_http_or_ws(r, w, state, logger),
        host=cfg.web_host,
        port=cfg.web_port,
    )

    logger.info(
        "Started Fronius Gen24 emulator: Modbus TCP %s:%d (unit=%d), Web/WS http://%s:%d, cap=%.0f Wh, max_pwr=%.0f W, inv=%.1f kW, SoC=[%.0f%%..%.0f%%]",
        cfg.modbus_host,
        cfg.modbus_port,
        cfg.unit_id,
        cfg.web_host,
        cfg.web_port,
        cfg.battery_capacity_wh,
        cfg.max_power_w,
        cfg.inverter_kw,
        cfg.soc_min,
        cfg.soc_max,
    )

    sim_task = asyncio.create_task(simulation_loop(state, stop_event))
    try:
        await stop_event.wait()
    finally:
        stop_event.set()
        state.advance_time()
        state._save_persisted_state(force=True)
        sim_task.cancel()
        modbus_server.close()
        web_server.close()
        await modbus_server.wait_closed()
        await web_server.wait_closed()
        logger.info("Fronius Gen24 emulator stopped.")


def main() -> None:
    cfg = parse_args()
    asyncio.run(run_emulator(cfg))


if __name__ == "__main__":
    main()
