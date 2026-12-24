#!/usr/bin/env python3
"""
ToF Bin Depth Calibration Script for SortSense ESP32-S3.

Queries the ESP32-S3 over Serial using the built-in 't' command to collect
multiple VL53L0X Time-of-Flight depth readings (in mm) for all 4 bins
(Plastic, Paper, Metal, General) and computes calibration statistics.

Usage:
    python3 tools/calibrate_tof.py
    python3 tools/calibrate_tof.py --port /dev/ttyUSB0 --samples 20
    python3 tools/calibrate_tof.py --live
"""

import argparse
import re
import statistics
import sys
import time
from typing import Dict, List, Optional, Tuple

import serial

BIN_NAMES = {
    0: "Plastic",
    1: "Paper",
    2: "Metal",
    3: "General",
}

INVALID_DISTANCE_MM = 8190

TOF_LINE_RE = re.compile(
    r"Bin\s+(\d+)\s+\(([^)]+)\):\s+(\d+)\s+mm\s+->\s+(\d+)%\s+full\s+\(Active:\s+(YES|NO)\)"
)


def open_serial(port: str, baud: int) -> serial.Serial:
    """Open serial port without resetting the ESP32 if already running."""
    ser = serial.Serial()
    ser.port = port
    ser.baudrate = baud
    ser.timeout = 0.5
    ser.dtr = False
    ser.rts = False
    ser.open()
    time.sleep(0.3)
    ser.reset_input_buffer()
    return ser


def request_tof_snapshot(
    ser: serial.Serial, timeout_sec: float = 3.0
) -> Optional[Dict[int, Tuple[int, bool]]]:
    """Send 't' over Serial and parse one full ToF reading block.

    Returns:
        Dict mapping bin_index -> (distance_mm, is_active), or None on timeout.
    """
    ser.reset_input_buffer()
    ser.write(b"t")
    ser.flush()

    readings: Dict[int, Tuple[int, bool]] = {}
    in_block = False
    deadline = time.monotonic() + timeout_sec

    while time.monotonic() < deadline:
        raw = ser.readline()
        if not raw:
            continue
        line = raw.decode("utf-8", errors="ignore").strip()
        if not line:
            continue

        if "--- LIVE TOF SENSOR READING ---" in line:
            in_block = True
            readings.clear()
            continue

        if in_block:
            match = TOF_LINE_RE.search(line)
            if match:
                bin_idx = int(match.group(1))
                dist_mm = int(match.group(3))
                active = match.group(5) == "YES"
                readings[bin_idx] = (dist_mm, active)
            elif line.startswith("----") and readings:
                return readings

    return readings if readings else None


def format_snapshot_row(readings: Dict[int, Tuple[int, bool]]) -> str:
    parts = []
    for idx in range(4):
        name = BIN_NAMES[idx]
        if idx not in readings:
            parts.append(f"{name}: --")
            continue
        dist_mm, active = readings[idx]
        if not active:
            parts.append(f"{name}: OFF")
        elif dist_mm >= INVALID_DISTANCE_MM:
            parts.append(f"{name}: OOR")
        else:
            parts.append(f"{name}: {dist_mm:4d} mm")
    return " | ".join(parts)


def run_live(ser: serial.Serial, interval: float) -> None:
    print("Live ToF depth monitor (press Ctrl+C to stop)...")
    print("-" * 72)
    try:
        while True:
            snap = request_tof_snapshot(ser)
            if snap:
                print(format_snapshot_row(snap))
            else:
                print("[WARN] No ToF response received (check firmware or wait for boot).")
            time.sleep(interval)
    except KeyboardInterrupt:
        print("\nStopped.")


def run_calibration(ser: serial.Serial, samples: int, interval: float) -> int:
    print(f"Collecting {samples} ToF depth samples per bin...")
    print("Keep bins completely empty (or at your target calibration level).")
    print("-" * 72)

    valid_samples: Dict[int, List[int]] = {i: [] for i in range(4)}
    active_seen: Dict[int, bool] = {i: False for i in range(4)}
    timeouts = 0

    for sample_idx in range(1, samples + 1):
        snap = request_tof_snapshot(ser)
        if not snap:
            timeouts += 1
            print(f"[{sample_idx:02d}/{samples:02d}] [WARN] Timeout waiting for ToF reading")
            continue

        for bin_idx, (dist_mm, active) in snap.items():
            if bin_idx not in valid_samples:
                continue
            if active:
                active_seen[bin_idx] = True
                if 0 < dist_mm < INVALID_DISTANCE_MM:
                    valid_samples[bin_idx].append(dist_mm)

        print(f"[{sample_idx:02d}/{samples:02d}] {format_snapshot_row(snap)}")
        if sample_idx < samples:
            time.sleep(interval)

    print("\n" + "=" * 72)
    print("TOF BIN DEPTH CALIBRATION SUMMARY")
    print("=" * 72)
    print(
        f"{'Bin':<12} {'Status':<10} {'Valid':<7} {'Min (mm)':<10} "
        f"{'Max (mm)':<10} {'Mean (mm)':<11} {'Median (mm)':<11}"
    )
    print("-" * 72)

    all_medians: List[float] = []
    for idx in range(4):
        name = f"{idx} ({BIN_NAMES[idx]})"
        vals = valid_samples[idx]
        if not active_seen[idx]:
            print(f"{name:<12} {'INACTIVE':<10} {'0':<7} {'--':<10} {'--':<10} {'--':<11} {'--':<11}")
        elif not vals:
            print(f"{name:<12} {'NO DATA':<10} {'0':<7} {'--':<10} {'--':<10} {'--':<11} {'--':<11}")
        else:
            mn = min(vals)
            mx = max(vals)
            mean = statistics.mean(vals)
            med = statistics.median(vals)
            all_medians.append(med)
            print(
                f"{name:<12} {'ACTIVE':<10} {len(vals):<7} {mn:<10d} "
                f"{mx:<10d} {mean:<11.1f} {med:<11.1f}"
            )

    print("=" * 72)
    if all_medians:
        recommended_empty = int(round(statistics.median(all_medians)))
        print(f"Suggested BIN_EMPTY_MM (if bins were empty): {recommended_empty} mm")
        print(f"  Update in include/config.h -> constexpr uint16_t BIN_EMPTY_MM = {recommended_empty};")
        return 0

    if timeouts == samples:
        print("Error: No responses received from ESP32-S3.")
        print("Check that the Serial monitor is closed and the board is powered and booted.")
    else:
        print("Warning: No active ToF sensors reported valid depth measurements.")
    return 1


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Measure VL53L0X ToF depth (mm) for all 4 SortSense bins."
    )
    parser.add_argument(
        "--port", default="/dev/ttyUSB0", help="Serial port (default: /dev/ttyUSB0)"
    )
    parser.add_argument(
        "--baud", type=int, default=460800, help="Baud rate (default: 460800)"
    )
    parser.add_argument(
        "--samples",
        type=int,
        default=15,
        help="Number of samples to average per bin (default: 15)",
    )
    parser.add_argument(
        "--interval",
        type=float,
        default=0.4,
        help="Delay in seconds between samples (default: 0.4)",
    )
    parser.add_argument(
        "--live",
        action="store_true",
        help="Continuously print live depth measurements in mm",
    )
    args = parser.parse_args()

    try:
        ser = open_serial(args.port, args.baud)
    except Exception as exc:
        print(f"Failed to open {args.port} at {args.baud} baud: {exc}")
        print("Make sure PlatformIO Serial Monitor is closed before running this script.")
        return 1

    try:
        if args.live:
            run_live(ser, args.interval)
            return 0
        return run_calibration(ser, args.samples, args.interval)
    finally:
        ser.close()


if __name__ == "__main__":
    sys.exit(main())
