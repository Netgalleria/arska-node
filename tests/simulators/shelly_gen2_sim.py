#!/usr/bin/env python3
"""
Shelly Gen2 HTTP/RPC Switch.Set simulator for ESP32 testing.

Simulates WiFi outages (immediate connection drop or hanging connection that
forces the ESP32 to hit its own timeout) as well as erroneous responses.
The response mode is rolled periodically (default: 90 s).

python3 shelly_gen2_sim.py --port 8080 --interval 90 --silent-prob 0.30 --error-prob 0.10 --hang-prob 0.80 --hang-seconds 35
"""

import argparse
import json
import logging
import random
import signal
import socket
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse


class SimulatorState:
    """Thread-safe state for the simulator and relay channels."""

    def __init__(
        self,
        silent_prob: float,
        error_prob: float,
        hang_prob: float,
        hang_seconds: float,
        interval: float,
        logger: logging.Logger,
    ):
        self.silent_prob = silent_prob
        self.error_prob = error_prob
        self.hang_prob = hang_prob
        self.hang_seconds = hang_seconds
        self.interval = interval
        self.logger = logger

        self._lock = threading.Lock()
        self.mode: str = "OK"
        self.cycle_number: int = 0
        self.next_roll_at: float = time.monotonic() + interval
        self.switches: dict[int, bool] = {}

    def roll_mode(self, force: bool = False) -> str:
        """Roll a new response mode and log the state transition."""
        with self._lock:
            now = time.monotonic()
            if not force and now < self.next_roll_at:
                return self.mode

            self.cycle_number += 1
            self.next_roll_at = now + self.interval

            r = random.random()
            old_mode = self.mode

            if r < self.silent_prob:
                new_mode = "SILENT"
            elif r < self.silent_prob + self.error_prob:
                new_mode = "ERROR"
            else:
                new_mode = "OK"

            self.mode = new_mode
            self.logger.info(
                "STATE CHANGE #%d: %s -> %s (next roll in %.0f s)",
                self.cycle_number,
                old_mode,
                new_mode,
                self.interval,
            )
            return self.mode

    def get_mode(self) -> str:
        with self._lock:
            return self.mode

    def set_switch(self, switch_id: int, on: bool) -> tuple[bool, bool]:
        """Update relay state and return (was_on, current_on)."""
        with self._lock:
            was_on = self.switches.get(switch_id, False)
            self.switches[switch_id] = on
            return was_on, on


def parse_bool(value: str | bool | None) -> bool | None:
    """Convert Shelly/query boolean value (true/false/1/0) to bool."""
    if isinstance(value, bool):
        return value
    if value is None:
        return None
    val = str(value).strip().lower()
    if val in ("true", "1", "on", "yes"):
        return True
    if val in ("false", "0", "off", "no"):
        return False
    return None


def make_handler(sim: SimulatorState, logger: logging.Logger):
    class ShellyGen2Handler(BaseHTTPRequestHandler):
        def log_message(self, format: str, *args) -> None:
            return

        def _simulate_silent(self, client_ip: str, call_desc: str) -> None:
            """
            Simulate a non-responsive device:
            - Either drop the connection immediately
            - Or keep the connection open for hang_seconds so the ESP32 hits its own timeout
            """
            hang = random.random() < sim.hang_prob
            if not hang:
                logger.warning(
                    "CALL IN [%s] %s | MODE=SILENT (immediate drop) -> NO RESPONSE",
                    client_ip,
                    call_desc,
                )
                try:
                    self.connection.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass
                try:
                    self.close_connection = True
                    self.connection.close()
                except OSError:
                    pass
                return

            start = time.monotonic()
            logger.warning(
                "CALL IN [%s] %s | MODE=SILENT (hang up to %.1f s -> waiting for ESP32 timeout)",
                client_ip,
                call_desc,
                sim.hang_seconds,
            )

            # Wait in short slices and detect whether the ESP32 closes/aborts the connection
            deadline = start + sim.hang_seconds
            aborted_by_client = False
            try:
                self.connection.settimeout(0.5)
                while time.monotonic() < deadline:
                    try:
                        data = self.connection.recv(1)
                        if data == b"":
                            aborted_by_client = True
                            break
                    except socket.timeout:
                        continue
                    except OSError:
                        aborted_by_client = True
                        break
            finally:
                elapsed = time.monotonic() - start
                if aborted_by_client:
                    logger.info(
                        "HANG END [%s] %s -> ESP32 closed connection after %.2f s (client timeout/abort)",
                        client_ip,
                        call_desc,
                        elapsed,
                    )
                else:
                    logger.info(
                        "HANG END [%s] %s -> Simulator hold expired after %.2f s, closing connection",
                        client_ip,
                        call_desc,
                        elapsed,
                    )
                try:
                    self.connection.close()
                except OSError:
                    pass
                self.close_connection = True

        def _send_json(self, status_code: int, payload: str | dict) -> None:
            body = payload if isinstance(payload, str) else json.dumps(payload)
            encoded = body.encode("utf-8")
            self.send_response(status_code)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(encoded)))
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(encoded)
            self.close_connection = True

        def _handle_switch_set(self, switch_id: int, on: bool, source_info: str) -> None:
            mode = sim.get_mode()
            client_ip = self.client_address[0]
            call_desc = f"{source_info} -> Switch.Set(id={switch_id}, on={str(on).lower()})"

            if mode == "SILENT":
                self._simulate_silent(client_ip, call_desc)
                return

            if mode == "ERROR":
                err_variant = random.choice(["http_500", "http_503", "rpc_error", "bad_json"])
                logger.warning("CALL IN [%s] %s | MODE=ERROR (%s)", client_ip, call_desc, err_variant)
                if err_variant == "http_500":
                    self._send_json(
                        500,
                        {"code": -1, "message": "Simulated internal error (WiFi/RPC fault)"},
                    )
                elif err_variant == "http_503":
                    self._send_json(
                        503,
                        {"error": "Service Unavailable", "message": "Device busy / network error"},
                    )
                elif err_variant == "rpc_error":
                    self._send_json(
                        200,
                        {
                            "id": 1,
                            "src": "shellyplus1-sim",
                            "error": {"code": -104, "message": "Simulated switch execution error"},
                        },
                    )
                else:
                    self._send_json(200, '{"id": 1, "result": {"was_on":')
                return

            was_on, current_on = sim.set_switch(switch_id, on)
            logger.info(
                "CALL IN [%s] %s | MODE=OK -> was_on=%s, output=%s",
                client_ip,
                call_desc,
                str(was_on).lower(),
                str(current_on).lower(),
            )
            self._send_json(
                200,
                {
                    "id": 1,
                    "src": "shellyplus1-sim",
                    "result": {
                        "was_on": was_on,
                        "output": current_on,
                    },
                },
            )

        def do_GET(self) -> None:
            parsed = urlparse(self.path)
            client_ip = self.client_address[0]

            if parsed.path != "/rpc/Switch.Set":
                if sim.get_mode() == "SILENT":
                    self._simulate_silent(client_ip, f"GET {self.path}")
                    return
                logger.info("CALL IN [%s] GET %s | Unknown path -> 404", client_ip, self.path)
                self._send_json(404, {"error": "Not found", "expected": "/rpc/Switch.Set?id=0&on=true"})
                return

            qs = parse_qs(parsed.query, keep_blank_values=False)
            raw_id = qs.get("id", ["0"])[0]
            raw_on = qs.get("on", [None])[0]

            try:
                switch_id = int(raw_id)
            except ValueError:
                logger.warning("CALL IN [%s] GET %s | Invalid id='%s' -> 400", client_ip, self.path, raw_id)
                self._send_json(400, {"error": "Invalid 'id' parameter"})
                return

            on_bool = parse_bool(raw_on)
            if on_bool is None:
                logger.warning("CALL IN [%s] GET %s | Invalid on='%s' -> 400", client_ip, self.path, raw_on)
                self._send_json(400, {"error": "Invalid 'on' parameter (use true/false or 1/0)"})
                return

            self._handle_switch_set(switch_id=switch_id, on=on_bool, source_info=f"GET {self.path}")

        def do_POST(self) -> None:
            client_ip = self.client_address[0]
            content_len = int(self.headers.get("Content-Length", "0"))
            raw_body = self.rfile.read(content_len) if content_len > 0 else b""

            if sim.get_mode() == "SILENT":
                self._simulate_silent(client_ip, f"POST {self.path}")
                return

            try:
                data = json.loads(raw_body.decode("utf-8"))
            except Exception:
                logger.warning("CALL IN [%s] POST %s | Invalid JSON body -> 400", client_ip, self.path)
                self._send_json(400, {"error": "Invalid JSON"})
                return

            method = data.get("method")
            params = data.get("params") or {}
            if method != "Switch.Set":
                self._send_json(404, {"error": f"Unsupported method '{method}'"})
                return

            switch_id = int(params.get("id", 0))
            on_bool = parse_bool(params.get("on"))
            if on_bool is None:
                self._send_json(400, {"error": "Invalid 'params.on'"})
                return

            self._handle_switch_set(switch_id=switch_id, on=on_bool, source_info=f"POST {self.path}")

    return ShellyGen2Handler


def setup_logger(log_file: str | None) -> logging.Logger:
    logger = logging.getLogger("shelly_gen2_sim")
    logger.setLevel(logging.INFO)
    logger.handlers.clear()

    formatter = logging.Formatter(
        fmt="%(asctime)s.%(msecs)03d [%(levelname)s] %(message)s",
        datefmt="%Y-%m-%d %H:%M:%S",
    )

    console_handler = logging.StreamHandler(sys.stdout)
    console_handler.setFormatter(formatter)
    logger.addHandler(console_handler)

    if log_file:
        file_handler = logging.FileHandler(log_file, encoding="utf-8")
        file_handler.setFormatter(formatter)
        logger.addHandler(file_handler)