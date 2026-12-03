# Muzzle Motion

Procedural expressions and a browser-based controller for WS2812B faces and an experimental HUB75 profile on a classic ESP32.

An offline, phone-controlled animated face for one or two chained WS2812B 16×16 matrices. A separate **experimental, untested-on-panel** profile drives standard 64×32 HUB75, with optional two-panel 128×32 mode. The ESP32 hosts a password-protected recovery hotspot by default or joins your trusted home Wi‑Fi; no cloud connection is needed. The 32×16 visor design is redrawn procedurally from the user's local reference images; the reference exports are not shipped with the firmware. This is not a port of another project's engine.

## Build and connect

1. Install VS Code and PlatformIO. Copy `.env.example` to `.env` and set a private WPA2 password (8–63 letters, digits, `_` or `-`). `.env` is ignored by Git. Without it, firmware generates a random AP password and prints it to serial.
2. Choose a profile: `esp32dev` for WS2812B or `esp32dev-hub75` for **experimental HUB75 only**. Build its firmware and website filesystem with `pio run -e <profile>` and `pio run -e <profile> -t buildfs`. Both use `no_ota.csv` (2 MB app, no OTA). **Back up custom artwork before changing profiles or upgrading:** changing partitions or uploading LittleFS replaces `/custom.bin`. Images from one profile must not be flashed to the other display setup.
3. The current profile assumes a **classic ESP32-WROOM DevKit**, GPIO16 (the board pin labeled RX2), GRB, serpentine rows starting top-left, and horizontal mirroring. Check `include/Display.h` against your board and matrix. If you change `.env`, rebuild and reflash firmware.
4. With matrix power disconnected, upload firmware: `pio run -e esp32dev -t upload`. Upload website files separately: `pio run -e esp32dev -t uploadfs`. **Back up custom artwork first:** filesystem upload replaces `/custom.bin`.
5. Open serial monitor at 115200 (`pio device monitor -b 115200`) to see the recovery SSID, configured password and URL. Connect your phone to the `Protogen-XXXX` hotspot, stay connected if it warns "no internet", then open `http://192.168.4.1/`. In the **Network** tab you can save a local Wi‑Fi SSID/password. After joining, the hotspot is turned off and the controller moves to the station IP shown on serial and the Network tab. If the network is unavailable, the hotspot remains/returns and connection retries continue. The password is stored in NVS, never returned by the API.
6. Power down before wiring LEDs. Begin at low brightness and verify orientation using the corner/chase tests.

### Local USB installer

On Windows, double-click `build-installer.bat` in this folder. It builds **separate** firmware and LittleFS images in `.pio/build/esp32dev/` and `.pio/build/esp32dev-hub75/`. Choose the corresponding profile in `http://localhost:3000/Protogen/install.php`. Each manifest has its own artifact URLs; both use LittleFS at `0x210000`. No generated binaries are committed. Back up custom artwork first: installation replaces the filesystem image. The canonical PHP installer is now in `installer/install.php`; the parent `../install.php` is a tiny local wrapper for the original URL.

This is a local prototype: any device with the AP password—or any device on the same LAN when station mode is connected—can change settings or artwork. The HTTP API has no separate login or TLS. Use a trusted private LAN, do not port-forward it or reuse the hotspot password elsewhere. Bluetooth pairing is for audio only; it cannot change settings.

**Safety:** Power the LEDs from a regulated, fused external 5 V supply, not the ESP32 USB/3.3 V output. Join grounds. Use a 5 V AHCT logic buffer, a 330–470 Ω data resistor and a ~1000 µF capacitor across the panel supply. A 256-pixel full-white array may demand up to 15.36 A (512 pixels up to 30.72 A) in a conservative calculation; FastLED's 2 A estimate limit is not a fuse. Check supply, wiring, physical cutoff and ventilation before wearing; never test on an undersized supply. Avoid backfeeding USB when external power is present.

## Controls

- Eight procedural moods (happy, neutral, angry, sad, sleepy, surprised, wink, heart), plus custom artwork. `include/FaceSimulation.h` generates solid, swept visor-eye shapes with **no pupils or white catchlights**, a stepped/jagged LED jaw, and small cheek accents. Gaze moves and shears the whole eye silhouette, rather than shifting a pupil. Eyes choose randomized points of interest, settle with a damped spring, and blink by narrowing the full visor shape. The reference image informed the angular proportions and outer-cyan/inner-accent color placement; no reference art or recordings are shipped. There is no looping face-frame sequence.
- Each mood's editable pose is isolated in `include/FaceSimulation/Moods/<Mood>.h`; the parameter order is documented in `MoodTypes.h`, and `MoodPresets.h` registers the presets. Shared facial geometry remains in `FaceSimulation.h`. To add a new mood, add its pose header and register its enum, preset and firmware expression name.
- Change **Eye / primary color** and **Mouth / accent color**, choose palettes, or disable two-color shading. Choose AA Off, Soft (3×3 samples), or Hard threshold; threshold discards dim edge pixels. Select Rainbow, Glitch or Pulse pixel effects; effects color face and text, but do not recolor custom artwork or diagnostics.
- **Panel count** defaults to one 16×16. In single-panel mode choose compressed full visor, cropped left half, or cropped right half. Two-panel mode displays the native 32×16 design on a WS2812B chain (first panel DOUT to second DIN, not a P3/HUB75 panel). Each panel snakes horizontally from its top-left input. `include/Display.h` contains the mapping; verify real orientation with diagnostics. Changing panel count resizes the preview, custom-art canvas and bad-pixel editor. A saved custom image has the dimensions it was uploaded with; re-upload it after changing panel count.
- **Audio spectrum bars** are off by default. Each column group now represents an independent frequency band computed by FFT, not an animated wave based on overall volume. Demo mode shows a static profile. Analog mode samples a biased, **3.3 V-safe analog mic output** on ESP32 ADC1 GPIO34 (e.g. an appropriately powered MAX9814/MAX4466 module). Tie grounds, check actual module output voltage, and never connect a raw microphone or 5 V signal directly. No I2S microphone support is implied; absent/noisy microphones may show noise. Bars overlay the bottom of the face. **Replay startup reveal** replays the center-out reveal shown at boot.
- **Bluetooth music bars:** choose Bluetooth music in Effects, pair the classic ESP32 to your phone as `MuzzleMotion-Audio`, and play audio. Decoded A2DP PCM drives the bars; no audio is output from the ESP32. The phone may route sound exclusively to Bluetooth and silence its speaker. Dual playback is only possible if the phone/OS supports a simultaneous audio output feature; this firmware cannot force it. Bluetooth music uses the classic ESP32-WROOM BT stack, not BLE or a browser microphone. Because Bluetooth and Wi‑Fi share the radio, test preview frame rate and network reliability on hardware.
- **Phone microphone bars (Android):** use the source and `build-apk.bat` in `android-mic/` to build a local APK; see its [setup instructions](android-mic/README.md). Select Phone mic in Effects, connect the phone and ESP32 to the same Wi‑Fi, then start the app. The app captures the *acoustic* sound through the phone microphone while music may continue on its speaker; it does not capture internal phone media audio. The ESP32 receives 16 band levels over local HTTP and clears them shortly after the app stops. Browser mic access from the ESP32's plain-HTTP dashboard is not available on normal mobile browsers, which is why the Android companion app is separate.
- The dashboard keeps the live preview visible and organizes controls into Face, Effects, Text, Artwork, Network and Tools tabs.
- **Mirror horizontally** flips the image in the physical output mapping to compensate for a panel whose DIN starts on the opposite side. It defaults on; toggle it in the dashboard if face/text reads backward. Saved in NVS.
- **Mood transition** controls how quickly eye shape, jagged jaw posture and color approach the new mood (0 = instant; up to 2000 ms). Text/custom transitions crossfade. Rapidly switching moods retargets the current pose.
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

## HUB75 64×32 (experimental, not hardware-certified)

`esp32dev-hub75` uses the [ESP32-HUB75-MatrixPanel-DMA library](https://github.com/mrcodetastic/ESP32-HUB75-MatrixPanel-DMA) pinned at 3.0.11, with 4-bit color depth, standard 1/16-scan 64×32, one or two horizontally chained panels, and the library's classic ESP32 default pin map: R1=25, G1=26, B1=27, R2=14, G2=12, B2=13, A=23, B=19, C=5, D=17, LAT=4, OE=15, CLK=16 (E unused). **Do not assume your P3 panel uses this scan type or pinout.** HUB75 needs a ribbon connector, many signal wires, and a separate appropriately rated, fused 5 V supply—not the one-wire WS2812B hookup. GPIO12/5/15 are strapping pins; confirm board boot and safe level shifting before wiring. This firmware does not verify the panel's driver chips, DMA allocation, scan order, refresh, brightness or Wi‑Fi/Bluetooth coexistence. A failed DMA initialization leaves display output disabled and reports an error on serial. Identify and test actual hardware before wearable use. See `SPEC.md` §13 for remaining hardware planning.

The same dashboard/API and tools run in this profile; dimensions are 64×32 or 128×32. Custom artwork and bad-pixel masks are separate sizes: changing panel count requires re-uploading artwork. On a classic ESP32, large artwork transfers and 128×32 with Wi‑Fi/Bluetooth can exhaust RAM or lower frame rate; this is **not proven** on hardware. A board with PSRAM and a revised pin map may be needed.

### Browser simulators (no panel required)

- `http://localhost:3000/Protogen/` — local home page and navigation to both simulators and the installer.
- `http://localhost:3000/Protogen/ws2812/` — one 16×16 or two 16×16 WS2812B matrices.
- `http://localhost:3000/Protogen/hub75/` — one 64×32 or two 64×32 panels (128×32).

Both reuse the actual tabbed dashboard and simulate its API locally: expressions, gaze, text, artwork import/export, mask, diagnostics, audio modes and save/reload in browser storage. The PHP pages share a navigation component in `site/nav.php`; the ESP32's own HTML dashboard does not require PHP. The browser renderer approximates the firmware's visual behavior, **not** real timing or HUB75 scan mapping. Analog/Bluetooth audio use generated test bands. The optional computer mic button requires a secure context (localhost qualifies) and explicit permission; it does not send recordings to the ESP32. The Network tab is disabled to avoid requesting actual Wi‑Fi credentials. Nothing from a simulator is flashed. For a new checkout at `webroot/Protogen/protogen`, copy the four tiny PHP entrypoints in `web-root/` to `webroot/Protogen/`, preserving their `hub75/` and `ws2812/` subdirectories. This preserves the home, installer and simulator URLs.

## Verification

Host tests:
- `node test/dashboard.cjs`: dashboard initialization, text submission/validation, controls, resizing, device-frame preview, and mask save failure recovery.
- `node test/simulator.cjs`: both simulator profiles, dimensions, simulated API, preview, artwork, masks and error handling.
- Compile `test/simulation.cpp` with a host C++11 compiler (MSVC: `cl /EHsc /std:c++14 test/simulation.cpp /Fe:simulation-test.exe`; GCC: `c++ -std=c++11 test/simulation.cpp -o simulation-test`), then run it. Exercises pupil-free visor fills, angular jaw steps, morph continuity, gaze changes, blinking, AA, deterministic seeding, bounded colors under timing stalls and text clipping. Optional first argument writes a full 32×16 PPM sheet of all moods.

Build firmware **and** filesystem after changes for the selected profile: `pio run -e esp32dev` or `pio run -e esp32dev-hub75`, followed by `-t buildfs` for the same environment. Upload using USB; this repository does not publish prebuilt firmware.

Physical checks still required: AP/LAN handoff and fallback, Android microphone permission and speaker routing, frequency-bar responsiveness, Bluetooth pairing, measured FPS while preview is open (especially with analog capture), mood/color transitions, manual/automatic gaze, text completion/repeat/stop, blackout and bad-pixel priority, boop return, diagnostics timeout, custom artwork persistence, LED chain orientation/power and analog mic calibration. No hardware verification has been performed in this environment.
