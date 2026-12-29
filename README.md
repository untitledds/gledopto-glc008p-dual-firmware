# GLEDOPTO GL-C-008P dual-channel replacement firmware

Replacement Zigbee firmware for the **GLEDOPTO GL-C-008P** (5-in-1 Pro LED controller,
Telink TLSR8258F512ET32) that splits the controller into two independent light endpoints:

| Endpoint | HA entity | Clusters | Drives |
|---|---|---|---|
| `0x0B` (11) | colour light | On/Off, Level, Color (XY + HS + color loop) | R / G / B strip |
| `0x0C` (12) | white light | On/Off, Level | C + W channels together |

This makes it possible to turn the white strip and the colour strip on/off independently,
dim them separately, and run colour animations / `colorloop` on the colour strip while the
white strip stays on.

## Background

Stock GL-C-008P firmware is a 1-ID RGB+CCT light: selecting colour turns off the C/W
channels, and selecting colour temperature turns off RGB. The hardware has five
independent PWM channels (`R/G/B/C/W`) driven by a Telink TLSR8258, and an open-source
replacement firmware base already exists:
[`devbis/glc002-firmware`](https://github.com/devbis/glc002-firmware) (fork of
`MartB/glc002-firmware`), which targets the same 5-in-1 platform (GL-C-002P is a
white-label of GL-C-008P).

This project is a fork of that base with the following changes:

- endpoint 11 moved to the stock endpoint ID `0x0B` and restricted to RGB colour;
  C/W channels are no longer zeroed when RGB is updated;
- new endpoint `0x0C` with On/Off + Level controlling the C/W channels at equal duty
  (works whether the white strip is wired to `C`, `W`, or both);
- colour-temperature attributes removed from EP11 so Home Assistant exposes only
  colour modes instead of a dead colour-temp slider;
- ZCL `color_loop_set` implemented for the HA `colorloop` effect;
- stale reporting-table entries restored from NV are dropped on boot (fixes a ZCL
  exception/reboot after upgrading from stock firmware with the old colour-temperature
  reporting entries);
- `MoveToLevelWithOnOff` turns the RGB light on correctly when ZHA turns it on via its
  minimum-brightness step (`level=2`) and fades from minimum when turned on from off;
- removed the double sRGB gamma from the XY-to-RGB path so colour-strip brightness
  follows the same square-law dimming curve as the white strip (smooth fades);
- smooth transitions for both strips (turn-on from off, turn-off fade, XY colour fade);
- built-in RGB effects engine (`rainbow`, `breathe`, `fire`, `candle`, `police`, `strobe`,
  `party`, `lightning`, external `music` mode) controlled by manufacturer attributes
  `0xE000` (mode), `0xE001` (speed), `0xE002` (param) on the Color cluster;
- bundled ZHA custom quirk (`ha/custom_quirks/gledopto_dual.py`) that exposes all
  effects in the light's `effect_list` plus an "Effect speed" number entity;
- `tools/music_reactive.py` external audio-reactive driver (see below);
- effects tuned to WLED / FastLED algorithms: Fire2012 heat-cell simulation
  (24 virtual cells; palette biased to deep red/orange like the old HA fire
  script, yellow only on hot peaks, white-hot rare), WLED-style candle
  brightness target/fade state machine, WLED-style multi-flash lightning with
  cool white/blue tint, slower default speed (64), speed and intensity
  (`0xE002`) attributes exposed as HA number entities;
- firmware version bumped to `0x51013001`, OTA manufacturer `0x124F`, image type `0x1419`.

## Firmware fixes

- `0x51013001`: XY colour updates now fade over 240 ms (12 steps on the 20 ms
  timer) while currentX/currentY report the target immediately — TV ambilight
  frames glide smoothly instead of flashing; driver can send targets promptly
  (alpha 0.8/adaptive 1.0) and the firmware does the smoothing.

- `0x51013001`: fixed XY colour brightness scaling. `hwLight_colorUpdate_XY2RGB`
  normalised the chromaticity RGB to max=1 *and* lost the level scaling, so for
  saturated colours (most warm/red/orange presets) the strip jumped to full PWM
  around 20-30% brightness and did not change above that. Now chromaticity is
  normalised separately and multiplied by the level before the square-law
  dimming curve, so brightness is smooth across 1..255 in XY mode (same as HSV).

## Build

Effects are defined in `effects/effects.json`; `tools/gen_effects.py` is run by
CMake (and by CI before the build) and generates `src/generated_effects.c/.h`
(firmware effect ids, defaults and metadata) as well as
`ha/custom_quirks/gledopto_dual.py` from the quirk template. No JSON parsing
happens on the MCU. New presets/ids are added by editing the JSON and
rebuilding the firmware in CI.

Requirements:

- [`devbis/tc32`](https://github.com/devbis/tc32) (`linux` branch)
- [`devbis/tl_zigbee_sdk`](https://github.com/devbis/tl_zigbee_sdk) (`3.6.8.6` branch)
- CMake ≥ 3.8

```bash
git clone https://github.com/devbis/tc32.git -b linux --depth 1 tc32
git clone https://github.com/devbis/tl_zigbee_sdk.git -b 3.6.8.6 --depth 1 tl_zigbee_sdk

cmake -B build -DCMAKE_BUILD_TYPE=Release \
  -DSDK_PREFIX="$PWD/tl_zigbee_sdk" \
  -DTOOLCHAIN_PREFIX="$PWD/tc32"
cmake --build build --target=glc002.zigbee -j4
```

The OTA image is written to `build/src/124f-1419-41013001-glc002.zigbee`.

## Flashing via Home Assistant ZHA (local OTA provider)

1. Put the `.zigbee` file into `/config/ota` on the HA host.
2. Add a local zigpy OTA provider to `/config/configuration.yaml`:

   ```yaml
   zha:
     zigpy_config:
       ota:
         extra_providers:
           - type: advanced
             path: /config/ota
             warning: "I understand I can *destroy* my devices by enabling OTA updates from files. Some OTA updates can be mistakenly applied to the wrong device, breaking it. I am consciously using this at my own risk."
   ```

3. Restart Home Assistant Core.
4. Open the device's firmware update entity, wait until `latest_version` is
   `0x51013001`, and install the update. Wait for the device to reboot.
5. Re-interview the device in ZHA (Device → Re-interview) so endpoint `0x0C`
   and its white light entity appear.

The first flash must come from the stock firmware (version `0x30013001` or older).
Subsequent updates can use the same local OTA flow with a higher `APP_RELEASE` in
`src/version_cfg.h`.

> ⚠️ Flashing custom firmware can brick the device. Check that your unit really is
> the Telink-based GL-C-008P 5-in-1 (stock firmware `0x...3001` family); the firmware
> has PWM pinout for the Gledopto 5-in-1 mini board (`board_glc002p.h`).

## Wiring note

The controller has common-anode outputs (`V+`, `R`, `G`, `B`, `C`, `W`). The white strip
can be connected to `C` or `W` (or both for a CCT strip); the white endpoint drives both
channels with the same duty.


## Built-in effects

Flash the `0x51013001` image, install the custom quirk and restart Home Assistant:

```bash
mkdir -p /config/custom_quirks
cp ha/custom_quirks/gledopto_dual.py /config/custom_quirks/
```

```yaml
zha:
  custom_quirks_path: /config/custom_quirks
```

After ZHA restart the RGB light `effect_list` contains:
`off`, `colorloop`, `rainbow`, `breathe`, `fire`, `candle`, `police`, `strobe`,
`party`, `lightning`, `music`, `tv`.
`music` and `tv` are external-control modes (both map to controller mode 10: no internal animation, fast colour/brightness commands pass through).

Effects run on the controller itself (20 ms tick), independent of Home Assistant.
The `music` effect is an external-control mode: the controller stops its internal
animation and expects fast colour/brightness commands (standard `light.turn_on` calls).
Two number entities are exposed: `Effect speed` (`0xE001`, `1..255`, default 64 — slower
than earlier releases) and `Effect intensity` (`0xE002`, `0..255`, default 128 — flicker
depth for fire/candle and lightning frequency).

The white endpoint is independent and is not affected by RGB effects.

## Music-reactive control

The controller has no microphone. `tools/music_reactive.py` runs on any machine that
can capture audio (PulseAudio monitor, Windows stereo mix / virtual cable via ffmpeg,
an HTTP audio stream, or a microphone), computes loudness/spectral estimates and pushes
fast colour/brightness updates to Home Assistant over REST.

```bash
HA_TOKEN=... python3 tools/music_reactive.py \
  --ha-url http://192.168.89.23:8123 \
  --entity light.gledopto_gl_c_008p \
  --source-cmd "parec --format=s16le --rate=8000 --channels=1 --device=@DEFAULT_MONITOR@"
```

Any command producing raw signed 16-bit little-endian mono PCM at 8 kHz on stdout works
(see `--source-cmd` examples in the script header). Use `--test --dry-run` to see the
reactive mapping without talking to HA.

Because Zigbee is not a high-bandwidth link, updates are sent at ~8 Hz; this gives good
beat/colour pulsing but not microsecond-perfect beat sync. For true audio capture of a
speaker you need a monitor/loopback source (Linux PulseAudio monitor, Windows Stereo Mix
or a USB sound card/microphone). If the speaker only exposes playback metadata, use its
`media_player` state in HA to trigger effects instead.


## TV / video ambilight

For video from apps on an Android TV / Google TV (YouTube, Kodi, etc.) use
`tools/tv_ambilight.py`.  It grabs frames with Android `adb exec-out screencap`,
computes a smoothed edge-weighted average colour/brightness and pushes it to the
light in `tv` mode (external-control mode 10; 2 fps by default; ambient glow, not frame-accurate sync).

1. On the TV enable developer options and network ADB debugging (Xiaomi MiTV:
   Settings -> Device Preferences -> About -> tap Build number 7 times ->
   Developer options -> USB/ADB debugging).  Approve the RSA prompt on first
   connect, or run `adb connect <tv-ip>:5555` once manually.
2. Run:

   ```bash
   HA_TOKEN=... python3 tools/tv_ambilight.py \
     --adb-host 192.168.89.253:5555 \
     --ha-url http://192.168.89.23:8123 \
     --entity light.gledopto_gl_c_008p
   ```

`--test --dry-run` works without a TV and prints the computed colours.
Limitations: whole RGB strip shows one colour (it is not addressable); Zigbee
updates at ~2 fps; `adb screencap` adds ~0.2-1 s latency.  For true low-latency
or per-zone ambilight use an HDMI capture card / Hyperion with an addressable
strip (e.g. WLED), or add a second Zigbee controller/dimmable white channel if
you only need white bias lighting.

## Credits / provenance

- Base firmware: [`devbis/glc002-firmware`](https://github.com/devbis/glc002-firmware),
  original by MartB, based on the Telink Zigbee SDK example.
- Telink Zigbee SDK 3.6.8.6 and the TC32 toolchain (Apache-2.0 / Telink SDK terms).
- Protocol observations from the Zigbee2MQTT / ZHA community.
- Effect algorithms inspired by WLED `FX.cpp` (Fire 2012, Candle, Lightning,
  Breathe, Rainbow, Strobe) and FastLED `Fire2012` by Mark Kriegsman
  (https://github.com/wled/WLED, https://github.com/FastLED/FastLED).

## License

The firmware source headers are licensed under the Apache License, Version 2.0.
This project follows the upstream firmware licensing; use at your own risk.

## TV ambilight (Incus container + MQTT)

The TV ambilight driver can run inside an Incus container on the rock-3a host
(`tv-ambilight`, Debian 12, LAN macvlan 192.168.89.35).  The container runs
`/opt/tv-ambilight/agent.py` as `tv-ambilight.service`: it listens on MQTT
`tv/ambilight/set` (ON/OFF), manages `tv_ambilight.py`, publishes
`tv/ambilight/state` and MQTT discovery for `switch.tv_ambilight`.
Broker: `192.168.89.31:1883`.  HA scripts `script.tv_ambilight_on` /
`script.tv_ambilight_off` publish to the same topic, and the surface switch is
`switch.tv_ambilight` (MQTT discovery, icon `mdi:television-ambient-light`).
ADB keys from the admin host are copied to `/root/.android/adbkey` in the
container so the MiTV authorisation is reused.

