#!/usr/bin/env python3
"""MQTT agent for the TV ambilight driver (runs inside Incus container).

Subscribes to tv/ambilight/set (ON/OFF), starts/stops tv_ambilight.py, keeps
tv/ambilight/state (retained) and publishes Home Assistant MQTT discovery for
switch.tv_ambilight.  Uses the local mosquitto at 192.168.89.31:1883.
"""
from __future__ import annotations

import json
import os
import pathlib
import signal
import subprocess
import sys
import threading
import time
import urllib.request

import paho.mqtt.client as mqtt

BASE = pathlib.Path("/opt/tv-ambilight")
ENV_FILE = BASE / "ha.env"
DRIVER = BASE / "tv_ambilight.py"
PIDFILE = pathlib.Path("/run/tv_ambilight.pid")
LOG = pathlib.Path("/var/log/tv_ambilight.log")

MQTT_HOST = os.environ.get("TV_MQTT_HOST", "192.168.89.31")
MQTT_PORT = int(os.environ.get("TV_MQTT_PORT", "1883"))
TOPIC_SET = "tv/ambilight/set"
TOPIC_STATE = "tv/ambilight/state"
TOPIC_AVAIL = "tv/ambilight/availability"
DISCOVERY_TOPIC = "homeassistant/switch/tv_ambilight/config"

_lock = threading.Lock()
_proc: subprocess.Popen | None = None
_client: mqtt.Client | None = None


def load_env() -> dict[str, str]:
    env = os.environ.copy()
    if ENV_FILE.exists():
        for line in ENV_FILE.read_text().splitlines():
            line = line.strip()
            if line and not line.startswith("#") and "=" in line:
                k, v = line.split("=", 1)
                env[k.strip()] = v.strip()
    return env


def ha_effect_off(env: dict[str, str]) -> None:
    token = env.get("HA_TOKEN", "")
    url = env.get("HA_URL", "http://192.168.89.23:8123")
    entity = env.get("TV_ENTITY", "light.gledopto_gl_c_008p")
    if not token:
        return
    body = json.dumps({"entity_id": entity, "effect": "off"}).encode()
    req = urllib.request.Request(
        f"{url}/api/services/light/turn_on",
        data=body,
        headers={"Authorization": f"Bearer {token}", "Content-Type": "application/json"},
    )
    try:
        urllib.request.urlopen(req, timeout=3).read()
    except Exception as exc:  # noqa: BLE001
        print("effect off failed:", exc, flush=True)


def proc_alive() -> bool:
    global _proc
    if _proc is not None and _proc.poll() is not None:
        _proc = None
    if _proc is not None:
        return True
    try:
        pid = int(PIDFILE.read_text().strip())
        os.kill(pid, 0)
        return True
    except Exception:
        return False


def publish_state(on: bool) -> None:
    if _client is not None:
        try:
            _client.publish(TOPIC_STATE, "ON" if on else "OFF", qos=1, retain=True)
        except Exception as exc:  # noqa: BLE001
            print("publish state failed:", exc, flush=True)


def start_driver() -> None:
    global _proc
    if proc_alive():
        publish_state(True)
        return
    env = load_env()
    LOG.parent.mkdir(parents=True, exist_ok=True)
    logf = open(LOG, "ab")
    args = [
        sys.executable,
        str(DRIVER),
        "--adb-host", env.get("TV_ADB_HOST", "192.168.89.253:5555"),
        "--ha-url", env.get("HA_URL", "http://192.168.89.23:8123"),
        "--token", env.get("HA_TOKEN", ""),
        "--entity", env.get("TV_ENTITY", "light.gledopto_gl_c_008p"),
        "--fps", env.get("TV_FPS", "2.5"),
        "--region", env.get("TV_REGION", "bottom"),
        "--bottom-frac", env.get("TV_BOTTOM_FRAC", "0.2"),
        "--saturation", env.get("TV_SATURATION", "1.25"),
        "--alpha", env.get("TV_ALPHA", "0.35"),
    ]
    _proc = subprocess.Popen(args, stdout=logf, stderr=subprocess.STDOUT, start_new_session=True)
    PIDFILE.write_text(str(_proc.pid))
    print("driver started pid", _proc.pid, flush=True)
    publish_state(True)


def stop_driver() -> None:
    global _proc
    pids = set()
    if _proc is not None and _proc.poll() is None:
        pids.add(_proc.pid)
    try:
        pids.add(int(PIDFILE.read_text().strip()))
    except Exception:
        pass
    for pid in pids:
        try:
            os.kill(pid, signal.SIGINT)
        except Exception:
            pass
    # reap the child promptly (zombie would otherwise keep os.kill(pid, 0) true)
    if _proc is not None and _proc.poll() is None:
        try:
            _proc.wait(timeout=2.0)
        except Exception:
            pass
    deadline = time.time() + 1.0
    while time.time() < deadline and pids:
        alive = set()
        for pid in pids:
            try:
                os.kill(pid, 0)
                if pid != (_proc.pid if _proc is not None else None):
                    alive.add(pid)
            except Exception:
                pass
        pids = alive
        if pids:
            time.sleep(0.1)
    for pid in pids:
        try:
            os.kill(pid, signal.SIGKILL)
        except Exception:
            pass
    _proc = None
    try:
        PIDFILE.unlink()
    except Exception:
        pass
    ha_effect_off(load_env())
    print("driver stopped", flush=True)
    publish_state(False)


def discovery_payload() -> str:
    return json.dumps({
        "name": "ТВ амбилайт",
        "unique_id": "tv_ambilight_agent",
        "object_id": "tv_ambilight",
        "command_topic": TOPIC_SET,
        "state_topic": TOPIC_STATE,
        "payload_on": "ON",
        "payload_off": "OFF",
        "state_on": "ON",
        "state_off": "OFF",
        "icon": "mdi:television-ambient-light",
        "availability_topic": TOPIC_AVAIL,
        "payload_available": "online",
        "payload_not_available": "offline",
        "device": {
            "identifiers": ["tv_ambilight_agent"],
            "name": "TV Ambilight",
            "manufacturer": "local",
            "model": "tv_ambilight.py MQTT agent",
        },
    }, ensure_ascii=False)


def on_connect(client, userdata, flags, rc):
    print("mqtt connected rc", rc, flush=True)
    client.publish(TOPIC_AVAIL, "online", retain=True)
    client.publish(DISCOVERY_TOPIC, discovery_payload(), qos=1, retain=True)
    client.subscribe(TOPIC_SET, qos=1)
    with _lock:
        publish_state(proc_alive())


def on_message(client, userdata, msg):
    payload = msg.payload.decode(errors="replace").strip().upper()
    print("mqtt set ->", payload, flush=True)
    with _lock:
        if payload == "ON":
            start_driver()
        elif payload == "OFF":
            stop_driver()


def main() -> int:
    global _client
    client = mqtt.Client(client_id="tv-ambilight-agent", clean_session=True)
    client.will_set(TOPIC_AVAIL, "offline", qos=1, retain=True)
    client.on_connect = on_connect
    client.on_message = on_message
    _client = client

    def shutdown(_sig, _frame):
        with _lock:
            stop_driver()
        try:
            client.publish(TOPIC_AVAIL, "offline", retain=True)
            client.disconnect()
        except Exception:
            pass
        raise SystemExit(0)

    signal.signal(signal.SIGTERM, shutdown)
    signal.signal(signal.SIGINT, shutdown)
    while True:
        try:
            client.connect(MQTT_HOST, MQTT_PORT, keepalive=30)
            client.loop_forever()
        except Exception as exc:  # noqa: BLE001
            print("mqtt reconnect:", exc, flush=True)
            time.sleep(3)


if __name__ == "__main__":
    raise SystemExit(main())
