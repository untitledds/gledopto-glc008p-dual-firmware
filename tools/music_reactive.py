#!/usr/bin/env python3
"""External music-reactive driver for the GL-C-008P dual-channel firmware.

The controller has no microphone.  This script runs on any machine that can
capture audio (Linux PulseAudio monitor, Windows stereo-mix/virtual cable via
ffmpeg, an HTTP stream, etc.), computes a simple loudness/spectrum estimate
and pushes fast colour/brightness updates to Home Assistant over the REST API.
The controller is put into the firmware's "music" effect mode, so normal
colour/brightness commands drive the RGB strip directly.

Example:
  HA_TOKEN=... python3 tools/music_reactive.py \\
      --ha-url http://192.168.89.23:8123 \\
      --entity light.gledopto_gl_c_008p \\
      --source-cmd "parec --format=s16le --rate=8000 --channels=1 --device=@DEFAULT_MONITOR@"

Any command that writes raw signed 16-bit little-endian mono PCM at 8 kHz to
stdout works.  With ffmpeg:
  --source-cmd "ffmpeg -loglevel error -i http://stream.example/radio -f s16le -ac 1 -ar 8000 -"
"""

from __future__ import annotations

import argparse
import colorsys
import json
import math
import os
import shlex
import subprocess
import sys
import time
import urllib.request
from array import array

RATE = 8000
FRAME = RATE // 10  # 100 ms frames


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


def analyse(samples: array, gain: float, env_avg: float) -> tuple[float, float, bool, float]:
    n = len(samples)
    if n == 0:
        return 0.0, 0.0, False, env_avg

    energy = 0
    diff_energy = 0
    prev = samples[0]
    for x in samples[1:]:
        energy += x * x
        d = x - prev
        diff_energy += d * d
        prev = x

    rms = math.sqrt(energy / n) / 32768.0
    diff_ratio = (diff_energy / n) / (energy / n + 1.0)  # 0..~4, higher = brighter sound
    beat = rms > max(0.06, env_avg * 1.45)
    env_avg = env_avg * 0.90 + rms * 0.10
    return rms, diff_ratio, beat, env_avg


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--ha-url", default=os.environ.get("HA_URL", "http://192.168.89.23:8123"))
    ap.add_argument("--token", default=os.environ.get("HA_TOKEN", ""))
    ap.add_argument("--entity", default="light.gledopto_gl_c_008p")
    ap.add_argument("--source-cmd", default="", help="command producing s16le mono 8 kHz PCM on stdout")
    ap.add_argument("--fps", type=float, default=8.0)
    ap.add_argument("--gain", type=float, default=2.2)
    ap.add_argument("--min-brightness", type=int, default=8)
    ap.add_argument("--max-brightness", type=int, default=254)
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--keep-effect", action="store_true", help="leave the light in effect=music on exit")
    ap.add_argument("--test", action="store_true", help="generate synthetic tones instead of running source-cmd")
    args = ap.parse_args()

    if not args.token and not args.dry_run:
        print("HA_TOKEN / --token is required unless --dry-run is used", file=sys.stderr)
        return 2
    if not args.source_cmd and not args.test:
        print("--source-cmd or --test is required", file=sys.stderr)
        return 2

    entity = args.entity
    if not args.dry_run:
        post_service(
            args.ha_url,
            args.token,
            "light/turn_on",
            {"entity_id": entity, "effect": "music"},
        )

    env_avg = 0.0
    hue_base = 0.0
    period = 1.0 / max(1.0, args.fps)
    next_t = time.time()

    if args.test:
        def frames():
            # synthetic beat: 120 BPM, alternating bass and treble
            t0 = time.time()
            while True:
                t = time.time() - t0
                beat = (t % 0.5) < 0.12
                freq = 220.0 if int(t / 0.5) % 2 == 0 else 1320.0
                buf = array(
                    "h",
                    (
                        int(12000 * math.sin(2 * math.pi * freq * i / RATE) * (1.0 if beat else 0.06))
                        for i in range(FRAME)
                    ),
                )
                time.sleep(FRAME / RATE)
                yield buf
        src = frames()
    else:
        proc = subprocess.Popen(shlex.split(args.source_cmd), stdout=subprocess.PIPE)
        if proc.stdout is None:
            return 2

        def frames():
            buf = b""
            need = FRAME * 2
            while True:
                chunk = proc.stdout.read(need - len(buf))
                if not chunk:
                    break
                buf += chunk
                if len(buf) >= need:
                    a = array("h")
                    a.frombytes(buf[:need])
                    if sys.byteorder != "little":
                        a.byteswap()
                    buf = buf[need:]
                    yield a

        src = frames()

    try:
        for samples in src:
            rms, diff_ratio, beat, env_avg = analyse(samples, args.gain, env_avg)

            # brightness from loudness
            level = int((rms * args.gain) ** 0.6 * 255)
            if beat:
                level = int(level * 1.35 + 20)
            level = max(args.min_brightness, min(args.max_brightness, level))

            # colour: map spectral brightness (diff energy) to hue, beat shifts it
            hue = (diff_ratio * 95.0 + hue_base) % 360.0
            if beat:
                hue = (hue + 45.0) % 360.0
                hue_base = (hue_base + 17.0) % 360.0
            r, g, b = colorsys.hsv_to_rgb(hue / 360.0, 1.0, 1.0)
            rgb = [int(r * 255), int(g * 255), int(b * 255)]

            if args.dry_run:
                print(
                    f"rms={rms:.3f} diff={diff_ratio:.2f} beat={int(beat)} "
                    f"hue={hue:.0f} bright={level} rgb={rgb}",
                    flush=True,
                )
            else:
                post_service(
                    args.ha_url,
                    args.token,
                    "light/turn_on",
                    {
                        "entity_id": entity,
                        "rgb_color": rgb,
                        "brightness": level,
                        "transition": 0,
                    },
                )

            next_t += period
            delay = next_t - time.time()
            if delay > 0:
                time.sleep(delay)
            else:
                next_t = time.time()
    except KeyboardInterrupt:
        pass
    finally:
        if not args.test:
            try:
                proc.terminate()
            except Exception:
                pass
        if not args.dry_run and not args.keep_effect:
            post_service(
                args.ha_url,
                args.token,
                "light/turn_on",
                {"entity_id": entity, "effect": "off"},
            )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
