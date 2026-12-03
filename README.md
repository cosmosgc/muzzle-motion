# Muzzle Motion

Procedural expressions and a browser-based controller for a WS2812B protogen face, running entirely on an ESP32.

An offline, phone-controlled animated face for one or two chained WS2812B 16×16 matrices. The ESP32 hosts a password-protected recovery hotspot by default or joins your trusted home Wi‑Fi; no cloud connection is needed. The 32×16 visor design is redrawn procedurally from the user's local reference images; the reference exports are not shipped with the firmware. This is not a port of another project's engine. See `SPEC.md` for future HUB75 plans.

## Build and connect

1. Install VS Code and PlatformIO. Copy `.env.example` to `.env` and set a private WPA2 password (8–63 letters, digits, `_` or `-`). `.env` is ignored by Git. Without it, firmware generates a random AP password and prints it to serial.
2. Build firmware and website filesystem: `pio run -e esp32dev`, then `pio run -e esp32dev -t buildfs`. **Back up custom artwork before upgrading from older firmware:** Bluetooth support uses the `no_ota.csv` 4 MB partition layout (2 MB app); changing partition layout may invalidate the old LittleFS data. This build does not support OTA updates.
3. The current profile assumes a **classic ESP32-WROOM DevKit**, GPIO16 (the board pin labeled RX2), GRB, serpentine rows starting top-left, and horizontal mirroring. Check `include/Display.h` against your board and matrix. If you change `.env`, rebuild and reflash firmware.
4. With matrix power disconnected, upload firmware: `pio run -e esp32dev -t upload`. Upload website files separately: `pio run -e esp32dev -t uploadfs`. **Back up custom artwork first:** filesystem upload replaces `/custom.bin`.
5. Open serial monitor at 115200 (`pio device monitor -b 115200`) to see the recovery SSID, configured password and URL. Connect your phone to the `Protogen-XXXX` hotspot, stay connected if it warns "no internet", then open `http://192.168.4.1/`. In the **Network** tab you can save a local Wi‑Fi SSID/password. After joining, the hotspot is turned off and the controller moves to the station IP shown on serial and the Network tab. If the network is unavailable, the hotspot remains/returns and connection retries continue. The password is stored in NVS, never returned by the API.
6. Power down before wiring LEDs. Begin at low brightness and verify orientation using the corner/chase tests.

### Local USB installer

On Windows, double-click `build-installer.bat` in this folder. It builds both firmware and LittleFS images into `.pio/build/esp32dev/` for the local `../install.php` page at `http://localhost:3000/Protogen/install.php`. The installer flashes the current `no_ota.csv` partition layout, including LittleFS at `0x210000`; no merged binary or committed build artifact is needed. Back up custom artwork first: the installer replaces the filesystem image. The PHP installer lives outside this repository and must be served locally by PHP.

This is a local prototype: any device with the AP password—or any device on the same LAN when station mode is connected—can change settings or artwork. The HTTP API has no separate login or TLS. Use a trusted private LAN, do not port-forward it or reuse the hotspot password elsewhere. Bluetooth pairing is for audio only; it cannot change settings.

**Safety:** Power the LEDs from a regulated, fused external 5 V supply, not the ESP32 USB/3.3 V output. Join grounds. Use a 5 V AHCT logic buffer, a 330–470 Ω data resistor and a ~1000 µF capacitor across the panel supply. A 256-pixel full-white array may demand up to 15.36 A (512 pixels up to 30.72 A) in a conservative calculation; FastLED's 2 A estimate limit is not a fuse. Check supply, wiring, physical cutoff and ventilation before wearing; never test on an undersized supply. Avoid backfeeding USB when external power is present.

## Controls

- Eight procedural moods (happy, neutral, angry, sad, sleepy, surprised, wink, heart), plus custom artwork. `include/FaceSimulation.h` generates paired visor eyes, a central bridge, pupils, mouth and cheeks from geometry. Eyes choose randomized points of interest, settle with a damped spring, and blink with continuous eyelid closure. There is no looping face-frame sequence.
- Each mood's editable pose is isolated in `include/FaceSimulation/Moods/<Mood>.h`; the parameter order is documented in `MoodTypes.h`, and `MoodPresets.h` registers the presets. Shared facial geometry remains in `FaceSimulation.h`. To add a new mood, add its pose header and register its enum, preset and firmware expression name.
- Change **Eye / primary color** and **Mouth / accent color**, choose palettes, or disable two-color shading. Choose AA Off, Soft (3×3 samples), or Hard threshold; threshold discards dim edge pixels. Select Rainbow, Glitch or Pulse pixel effects; effects color face and text, but do not recolor custom artwork or diagnostics.
- **Panel count** defaults to one 16×16. In single-panel mode choose compressed full visor, cropped left half, or cropped right half. Two-panel mode displays the native 32×16 design on a WS2812B chain (first panel DOUT to second DIN, not a P3/HUB75 panel). Each panel snakes horizontally from its top-left input. `include/Display.h` contains the mapping; verify real orientation with diagnostics. Changing panel count resizes the preview, custom-art canvas and bad-pixel editor. A saved custom image has the dimensions it was uploaded with; re-upload it after changing panel count.
- **Audio spectrum bars** are off by default. Each column group now represents an independent frequency band computed by FFT, not an animated wave based on overall volume. Demo mode shows a static profile. Analog mode samples a biased, **3.3 V-safe analog mic output** on ESP32 ADC1 GPIO34 (e.g. an appropriately powered MAX9814/MAX4466 module). Tie grounds, check actual module output voltage, and never connect a raw microphone or 5 V signal directly. No I2S microphone support is implied; absent/noisy microphones may show noise. Bars overlay the bottom of the face. **Replay startup reveal** replays the center-out reveal shown at boot.
- **Bluetooth music bars:** choose Bluetooth music in Effects, pair the classic ESP32 to your phone as `MuzzleMotion-Audio`, and play audio. Decoded A2DP PCM drives the bars; no audio is output from the ESP32. The phone may route sound exclusively to Bluetooth and silence its speaker. Dual playback is only possible if the phone/OS supports a simultaneous audio output feature; this firmware cannot force it. Bluetooth music uses the classic ESP32-WROOM BT stack, not BLE or a browser microphone. Because Bluetooth and Wi‑Fi share the radio, test preview frame rate and network reliability on hardware.
- **Phone microphone bars (Android):** use the source and `build-apk.bat` in `android-mic/` to build a local APK; see its [setup instructions](android-mic/README.md). Select Phone mic in Effects, connect the phone and ESP32 to the same Wi‑Fi, then start the app. The app captures the *acoustic* sound through the phone microphone while music may continue on its speaker; it does not capture internal phone media audio. The ESP32 receives 16 band levels over local HTTP and clears them shortly after the app stops. Browser mic access from the ESP32's plain-HTTP dashboard is not available on normal mobile browsers, which is why the Android companion app is separate.
- The dashboard keeps the live preview visible and organizes controls into Face, Effects, Text, Artwork, Network and Tools tabs.
- **Mirror horizontally** flips the image in the physical output mapping to compensate for a panel whose DIN starts on the opposite side. It defaults on; toggle it in the dashboard if face/text reads backward. Saved in NVS.
- **Mood transition** controls how quickly eye shape, mouth curvature and color approach the new mood (0 = instant; up to 2000 ms). Text/custom transitions crossfade. Rapidly switching moods retargets the current pose.
- **Autonomous eye movement** gives irregular gaze and subtle head drift. Direction buttons switch to manual gaze; **Blink now** works with automatic blinking disabled too. **Motion speed** scales simulation time; text has a separate scroll speed.
- **Scrolling text** accepts up to 96 printable ASCII characters. The original 5×7 font displays lowercase as uppercase; unsupported punctuation becomes `?`. Scroll once and return to the selected face, or explicitly enable Repeat. Starting text respects blackout; hidden text pauses during blackout, diagnostics and boop reactions. Selecting a face cancels text.
- Configure brightness, automatic blinking, sensor reactions and blackout. **Save startup settings** commits the face, palette, simulation controls and manual gaze to NVS. Text playback and blackout are runtime-only.
- Preview reads actual RGB888 framebuffer snapshots from the ESP32 at up to 5 FPS, with timeout/reconnect feedback. It includes text, transitions and the bad-pixel mask. It is before physical brightness/current limiting and serpentine mapping. The physical renderer targets ~30 FPS independently; measured FPS and render time appear in Tools. Browser polling pauses when the tab is hidden.
- Tools: test boop, corner mapping, pixel chase and RGB channels. Diagnostic modes time out after 10 seconds; blackout always overrides them. Device status shows heap, uptime, AP clients and sensor status.
- Bad-pixel mask: enable selection beneath the live preview and tap a coordinate. Selection mode shows a grid and yellow X overlays. Masked logical pixels are sent black after composition in every mode, with the mask persisted in NVS.
- Pixel editor supports drawing, erasing, image import and JSON export at the active 16×16 or 32×16 dimensions. **Send custom face** saves `/custom.bin` in LittleFS. This is not a multi-frame or 3D asset editor.

API: GET/POST `/api/state`, POST `/api/save`, GET/POST `/api/custom` (array of width×height six-character RGB hex strings), GET/POST `/api/disabled` (masked logical pixel indices), GET `/api/capabilities`, GET `/api/status`, GET/POST `/api/network`, POST `/api/audio`, POST `/api/diagnostics` (`{"mode":"none|corners|chase|rgb"}`), POST `/api/boop`, POST `/api/startup`. Network POST accepts `{"ssid":"...","password":"..."}` or `{"forget":true}`; GET returns status/SSID/IP, **never the password**. `/api/audio` accepts an array of exactly 16 integer levels (0–100) while phone-mic mode is selected; values expire after 500 ms. State includes `activeFace`, `diagnostic`, `panels` (1–2), `layout` (0 compressed, 1 left, 2 right), `aaMode` (0 off, 1 soft, 2 hard), `aaThreshold` (0–90), `shader` (0 off, 1 rainbow, 2 glitch, 3 pulse), `audioMode` (0 off, 1 demo, 2 analog, 3 Bluetooth A2DP, 4 Android phone mic) and `demoLevel` (0–100).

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

`WS2812Display` in `include/Display.h` supports one or two chained 16×16 WS2812B matrices, not P3 panels. A P3 panel is usually HUB75, not WS2812: do **not** connect it to the existing one-wire data pin. Before implementing a separate HUB75 DMA driver and native 64×32 renderer/assets, identify the specific panel's connector, scan ratio, driver chips, refresh, power requirements and compatible ESP32/S3 board. See `SPEC.md` §13.

## Verification

Host tests:
- `node test/dashboard.cjs`: dashboard initialization, text submission/validation, controls, resizing, device-frame preview, and mask save failure recovery.
- Compile `test/simulation.cpp` with a host C++11 compiler (MSVC: `cl /EHsc /std:c++14 test/simulation.cpp /Fe:simulation-test.exe`; GCC: `c++ -std=c++11 test/simulation.cpp -o simulation-test`), then run it. Exercises morph continuity, gaze changes, blinking, AA, deterministic seeding, bounded colors under timing stalls and text clipping. Optional first argument writes a PPM sheet of all moods.

Build firmware **and** filesystem after changes: `pio run -e esp32dev`, then `pio run -e esp32dev -t buildfs`. Upload using USB; this repository does not publish prebuilt firmware.

Physical checks still required: AP/LAN handoff and fallback, Android microphone permission and speaker routing, frequency-bar responsiveness, Bluetooth pairing, measured FPS while preview is open (especially with analog capture), mood/color transitions, manual/automatic gaze, text completion/repeat/stop, blackout and bad-pixel priority, boop return, diagnostics timeout, custom artwork persistence, LED chain orientation/power and analog mic calibration. No hardware verification has been performed in this environment.
