#!/usr/bin/env python3
"""TV screen ambilight driver for GLEDOPTO GL-C-008P (via Android ADB).

Captures the TV screen with `adb exec-out screencap` (raw RGBA), computes a
smoothed edge-weighted average colour + luminance and pushes it to Home
Assistant as fast rgb_color/brightness updates in the firmware's `music`
mode.  Works with any app running on Android TV / Google TV (YouTube, Kodi,
Netflix, etc.) as long as ADB debugging over network is enabled on the TV.

Enable on Xiaomi MiTV (Android TV):
  Settings -> Device Preferences -> About -> Build number (tap 7 times)
  -> Developer options -> USB debugging / ADB debugging -> enable
  Then connect once (confirm the RSA prompt on the TV):
    adb connect 192.168.89.253:5555

Run:
  HA_TOKEN=... python3 tools/tv_ambilight.py \
      --adb-host 192.168.89.253:5555 \
      --ha-url http://192.168.89.23:8123 \
      --entity light.gledopto_gl_c_008p

Latency: adb screencap takes ~0.2-1 s and Zigbee updates are sent at ~2 fps;
this is a smooth ambient glow, not a frame-accurate HDMI sync.  For per-zone
or low-latency ambilight use an HDMI capture card + software like Hyperion.
"""

from __future__ import annotations

import argparse
import colorsys
import json
import math
import os
import shlex
import struct
import subprocess
import sys
import time
import urllib.request


def post_service(url: str, token: str, service: str, data: dict) -> None:
    req = urllib.request.Request(
        f"{url}/api/services/{service}",
        data=json.dumps(data).encode(),
        headers={
            "Authorization": f"Bearer {token}",
            "Content-Type": "application/json",
        },
    )
    try:
        urllib.request.urlopen(req, timeout=2).read()
    except Exception as exc:  # noqa: BLE001
        print("HA call failed:", exc, file=sys.stderr)


def parse_screencap(data: bytes) -> tuple[int, int, bytes] | None:
    """Parse Android raw screencap data.

    Some Android TV builds (e.g. MiTV) print log lines to stdout before the
    raw header (width, height, format[, colorspace]) and possibly add a 4-byte
    colorspace field.  Locate the header by matching the expected frame size.
    """
    if len(data) < 32:
        return None
    candidates = [0] + list(range(12, min(len(data) - 16, 512)))
    for off in candidates:
        try:
            w, h, fmt = struct.unpack_from("<III", data, off)
        except struct.error:
            break
        if not (w and h and 16 <= w < 10000 and 16 <= h < 10000):
            continue
        if not (1 <= fmt <= 8):
            continue
        need = w * h * 4
        remaining = len(data) - off
        if remaining == 12 + need:
            return w, h, data[off + 12:off + 12 + need]
        if remaining == 16 + need:
            return w, h, data[off + 16:off + 16 + need]
    return None


def average_colour(w: int, h: int, rgba: bytes, saturation: float) -> tuple[list[int], int]:
    """Return (rgb[], brightness 0..254) with edge-weighted sampling."""
    step = max(1, int(math.sqrt((w * h) / 12000.0)))
    margin_x = max(1, w // 8)
    margin_y = max(1, h // 8)
    sr = sg = sb = sw = 0.0
    # sample across rows/cols at `step`, weight pixels near edges higher
    for y in range(0, h, step):
        row = y * w * 4
        wy = 3.0 if (y < margin_y or y >= h - margin_y) else 1.0
        for x in range(0, w, step):
            i = row + x * 4
            r, g, b = rgba[i], rgba[i + 1], rgba[i + 2]
            weight = wy * (3.0 if (x < margin_x or x >= w - margin_x) else 1.0)
            sr += r * weight
            sg += g * weight
            sb += b * weight
            sw += weight

    if sw == 0:
        return [0, 0, 0], 0
    r, g, b = sr / sw / 255.0, sg / sw / 255.0, sb / sw / 255.0

    # slightly boost saturation for a nicer glow
    hh, ss, vv = colorsys.rgb_to_hsv(r, g, b)
    ss = min(1.0, ss * saturation)
    r, g, b = colorsys.hsv_to_rgb(hh, ss, vv)
    rgb = [int(r * 255), int(g * 255), int(b * 255)]

    luma = 0.2126 * r + 0.7152 * g + 0.0722 * b
    brightness = int(30 + (luma ** 0.6) * 224)
    brightness = max(20, min(254, brightness))
    return rgb, brightness


def capture_adb(adb: str, host: str) -> bytes | None:
    try:
        res = subprocess.run(
            [adb, "-s", host, "exec-out", "screencap"],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=3,
        )
    except Exception as exc:  # noqa: BLE001
        print("adb failed:", exc, file=sys.stderr)
        return None
    if res.returncode != 0 or len(res.stdout) < 100:
        print("adb screencap error:", res.stderr.decode(errors="replace")[:200], file=sys.stderr)
        return None
    return res.stdout


def synthetic_frame(t: float, w: int = 160, h: int = 90) -> bytes:
    """Smooth colour test frame."""
    hue = (t * 0.08) % 1.0
    r, g, b = colorsys.hsv_to_rgb(hue, 0.85, 0.8 + 0.2 * math.sin(t * 2.0))
    return struct.pack("<III", w, h, 1) + bytes([int(r * 255), int(g * 255), int(b * 255), 255]) * (w * h)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--ha-url", default=os.environ.get("HA_URL", "http://192.168.89.23:8123"))
    ap.add_argument("--token", default=os.environ.get("HA_TOKEN", ""))
    ap.add_argument("--entity", default="light.gledopto_gl_c_008p")
    ap.add_argument("--effect", default="tv", help="HA effect name for external mode (tv)")
    ap.add_argument("--adb-host", default="192.168.89.253:5555")
    ap.add_argument("--adb", default=os.environ.get("ADB", "adb"))
    ap.add_argument("--fps", type=float, default=2.0)
    ap.add_argument("--saturation", type=float, default=1.5)
    ap.add_argument("--alpha", type=float, default=0.55, help="colour smoothing 0..1")
    ap.add_argument("--fixed-brightness", type=int, default=0, help="0 = auto from frame luma")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--test", action="store_true", help="synthetic frames, no TV needed")
    ap.add_argument("--keep-effect", action="store_true")
    args = ap.parse_args()

    if not args.token and not args.dry_run:
        print("HA_TOKEN / --token is required unless --dry-run", file=sys.stderr)
        return 2

    if not args.test:
        subprocess.run([args.adb, "connect", args.adb_host], check=False,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    if not args.dry_run:
        post_service(args.ha_url, args.token, "light/turn_on",
                     {"entity_id": args.entity, "effect": args.effect})

    period = 1.0 / max(0.5, args.fps)
    smooth_rgb = None
    smooth_bright = None
    t0 = time.time()

    try:
        while True:
            frame = synthetic_frame(time.time() - t0) if args.test else capture_adb(args.adb, args.adb_host)
            if frame:
                parsed = parse_screencap(frame)
                if parsed:
                    w, h, rgba = parsed
                    rgb, bright = average_colour(w, h, rgba, args.saturation)
                    if args.fixed_brightness:
                        bright = max(1, min(254, args.fixed_brightness))
                    if smooth_rgb is None:
                        smooth_rgb = rgb
                        smooth_bright = bright
                    else:
                        a = max(0.05, min(1.0, args.alpha))
                        smooth_rgb = [int(smooth_rgb[i] + (rgb[i] - smooth_rgb[i]) * a) for i in range(3)]
                        smooth_bright = int(smooth_bright + (bright - smooth_bright) * a)

                    if args.dry_run:
                        print(f"rgb={smooth_rgb} bright={smooth_bright}", flush=True)
                    else:
                        post_service(args.ha_url, args.token, "light/turn_on", {
                            "entity_id": args.entity,
                            "rgb_color": smooth_rgb,
                            "brightness": smooth_bright,
                            "transition": 0,
                        })
                else:
                    print("bad screencap frame", file=sys.stderr)
            time.sleep(period)
    except KeyboardInterrupt:
        pass
    finally:
        if not args.dry_run and not args.keep_effect:
            post_service(args.ha_url, args.token, "light/turn_on",
                         {"entity_id": args.entity, "effect": "off"})
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
