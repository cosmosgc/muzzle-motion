# Muzzle Motion

Procedural expressions and a browser-based controller for a WS2812B protogen face, running entirely on an ESP32.

An offline, phone-controlled animated face for one WS2812B 16×16 matrix. The ESP32 hosts a private Wi-Fi access point and local dashboard; no cloud connection is needed. This is original 2D procedural firmware inspired by the interaction patterns of ToasterBlaster and ProtoTracer, **not** a port of either project's display or 3D engine. See `SPEC.md` for architecture notes and future HUB75 plans.

## Build and connect

1. Install VS Code and PlatformIO. Copy `.env.example` to `.env` and set a private WPA2 password (8–63 letters, digits, `_` or `-`). `.env` is ignored by Git. Without it, firmware generates a random AP password and prints it to serial.
2. Build firmware and website filesystem: `pio run -e esp32dev`, then `pio run -e esp32dev -t buildfs`.
3. The current profile assumes a **classic ESP32-WROOM DevKit**, GPIO16 (the board pin labeled RX2), GRB, serpentine rows starting top-left, and horizontal mirroring. Check `include/Display.h` against your board and matrix. If you change `.env`, rebuild and reflash firmware.
4. With matrix power disconnected, upload firmware: `pio run -e esp32dev -t upload`. Upload website files separately: `pio run -e esp32dev -t uploadfs`. **Back up custom artwork first:** filesystem upload replaces `/custom.bin`.
5. Open serial monitor at 115200 (`pio device monitor -b 115200`) to see the SSID, configured password and URL. Connect your phone to the `Protogen-XXXX` access point, stay connected if it warns "no internet", then open `http://192.168.4.1/`.
6. Power down before wiring LEDs. Begin at low brightness and verify orientation using the corner/chase tests.

This is a local prototype: any device with the AP password can change settings or artwork. The HTTP API has no separate login or TLS. Do not bridge this AP to a public network or reuse this password elsewhere.

**Safety:** Power the LEDs from a regulated, fused external 5 V supply, not the ESP32 USB/3.3 V output. Join grounds. Use a 5 V AHCT logic buffer, a 330–470 Ω data resistor and a ~1000 µF capacitor across the panel supply. A 256-pixel full-white array may demand up to 15.36 A in a conservative calculation; FastLED's 2 A estimate limit is not a fuse. Check supply, wiring, physical cutoff and ventilation before wearing; never test on an undersized supply. Avoid backfeeding USB when external power is present.

## Controls

- Eight procedural moods (happy, neutral, angry, sad, sleepy, surprised, wink, heart), plus custom artwork. `include/FaceSimulation.h` generates eyes, pupils, eyelids, mouth and cheeks from geometry. Eyes choose randomized points of interest, settle with a damped spring, and blink with continuous eyelid closure. There is no looping face-frame sequence.
- Each mood's editable pose is isolated in `include/FaceSimulation/Moods/<Mood>.h`; the parameter order is documented in `MoodTypes.h`, and `MoodPresets.h` registers the presets. Shared facial geometry remains in `FaceSimulation.h`. To add a new mood, add its pose header and register its enum, preset and firmware expression name.
- Change **Eye / primary color** and **Mouth / accent color**, choose Candy/Ember/Forest/Twilight palettes, or disable two-color shading. Enable **Smooth pixel edges** for 3×3 subpixel sampling: edge brightness changes smoothly even on the 16×16 panel.
- **Mirror horizontally** flips the image in the physical output mapping to compensate for a panel whose DIN starts on the opposite side. It defaults on; toggle it in the dashboard if face/text reads backward. Saved in NVS.
- **Mood transition** controls how quickly eye shape, mouth curvature and color approach the new mood (0 = instant; up to 2000 ms). Text/custom transitions crossfade. Rapidly switching moods retargets the current pose.
- **Autonomous eye movement** gives irregular gaze and subtle head drift. Direction buttons switch to manual gaze; **Blink now** works with automatic blinking disabled too. **Motion speed** scales simulation time; text has a separate scroll speed.
- **Scrolling text** accepts up to 96 printable ASCII characters. The original 5×7 font displays lowercase as uppercase; unsupported punctuation becomes `?`. Scroll once and return to the selected face, or explicitly enable Repeat. Starting text respects blackout; hidden text pauses during blackout, diagnostics and boop reactions. Selecting a face cancels text.
- Configure brightness, automatic blinking, sensor reactions and blackout. **Save startup settings** commits the face, palette, simulation controls and manual gaze to NVS. Text playback and blackout are runtime-only.
- Preview reads actual RGB888 framebuffer snapshots from the ESP32 at up to 5 FPS, with timeout/reconnect feedback. It includes text, transitions and the bad-pixel mask. It is before physical brightness/current limiting and serpentine mapping. The physical renderer targets ~30 FPS independently; measured FPS and render time appear in Tools. Browser polling pauses when the tab is hidden.
- Tools: test boop, corner mapping, pixel chase and RGB channels. Diagnostic modes time out after 10 seconds; blackout always overrides them. Device status shows heap, uptime, AP clients and sensor status.
- Bad-pixel mask: enable selection beneath the live preview and tap a coordinate. Selection mode shows a grid and yellow X overlays. Masked logical pixels are sent black after composition in every mode, with the mask persisted in NVS.
- Pixel editor supports drawing, erasing, image import and JSON export of one 16×16 RGB image. **Send custom face** saves `/custom.bin` in LittleFS. Existing 16×16 uploads are the only supported artwork format; this is not a multi-frame or 3D asset editor.

API: GET/POST `/api/state`, POST `/api/save`, GET/POST `/api/custom` (array of 256 six-character RGB hex strings), GET/POST `/api/disabled` (array of masked logical pixel indices 0–255), GET `/api/capabilities`, GET `/api/status`, POST `/api/diagnostics` (`{"mode":"none|corners|chase|rgb"}`), POST `/api/boop`. `/api/boop` simulates a manual proximity event for testing. State includes `activeFace` and `diagnostic`; capabilities advertises the current driver, logical dimensions, expressions and sensor pin.

New endpoints:

```text
POST /api/state  {"face":"sad","accent":"f472b6","multicolor":true,"antialias":true,"transitionMs":800}
POST /api/state  {"autoLook":false,"lookX":-1,"lookY":0}
POST /api/blink  {}
POST /api/text   {"message":"HELLO!","speed":12,"repeat":false,"active":true}
POST /api/text   {"active":false}
GET  /api/frame  -> width × height × 3 raw RGB bytes, row-major, no header
```

`lookX/lookY`: -1..1 (positive right/down). `speed` on `/api/state`: 25..300 percent; `speed` on `/api/text`: 2..40 pixels/second. Text/palette/motion validation is applied before mutations. Preview reads do not advance simulation. `/api/status` reports measured `fps` and `renderMs`.

A software mask can only send black data; WS2812B pixels share the panel's 5 V rail and have no individually switchable power input. If a damaged pixel remains bright red when commanded black, firmware cannot cut its power. With all power disconnected, replace the pixel or have the panel trace repaired/bypassed by someone familiar with its PCB. Do not cut traces or solder while energized.

### Optional proximity sensor

Disabled by default. If your sensor provides a **3.3 V-safe, active-low digital output**, wire it to an available board-appropriate GPIO and build with `build_flags = -D BOOP_PIN=25` (GPIO25 is an example for a classic ESP32; confirm your wiring and avoid pin conflicts). Wire a shared ground; do **not** feed a 5 V output directly into an ESP32 pin. A pull-up, 40 ms activation debounce, 2 s cooldown and 4 s manual-selection priority are applied. A boop briefly shows a heart, then returns to the selected face. If you have a VL53L0X or analog microphone instead, do not enable this digital input: those need separate drivers, calibration and pin planning. Sensor absence never blocks the controller.

## Future P3 64×32 panel

`Display` in `include/Display.h` exposes driver type and logical dimensions; the web client reads capabilities instead of hardcoding face buttons. Rendering and custom storage are still **16×16 only**, and `WS2812Display` is the only driver. A P3 panel is usually HUB75, not WS2812: do **not** connect it to the existing one-wire data pin. Before implementing a separate HUB75 DMA driver and native 64×32 renderer/assets, identify the specific panel's connector, scan ratio, driver chips, refresh, power requirements and compatible ESP32/S3 board. See `SPEC.md` §13.

## Verification

Host tests:
- `node test/dashboard.cjs`: dashboard initialization, text submission/validation, gaze, colors, anti-aliasing, device-frame preview, and mask save failure recovery.
- Compile `test/simulation.cpp` with a host C++11 compiler (MSVC: `cl /EHsc /std:c++14 test/simulation.cpp /Fe:simulation-test.exe`; GCC: `c++ -std=c++11 test/simulation.cpp -o simulation-test`), then run it. Exercises morph continuity, gaze changes, blinking, AA, deterministic seeding, bounded colors under timing stalls and text clipping. Optional first argument writes a PPM sheet of all moods.

Build firmware **and** filesystem after changes: `pio run -e esp32dev`, then `pio run -e esp32dev -t buildfs`. Upload using USB; this repository does not publish prebuilt firmware.

Physical checks still required: AP pairing/reconnect, measured FPS while preview is open, mood/color transitions, manual/automatic gaze, text completion/repeat/stop, blackout and bad-pixel priority, boop return, diagnostics timeout, custom artwork persistence and LED mapping. No hardware verification has been performed in this environment.
