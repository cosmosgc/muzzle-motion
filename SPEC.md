# Muzzle Motion — Architecture and Development Roadmap

Originally drafted 2026-12-02. This is a design/roadmap document, not a precise inventory of shipped features. See `README.md` for current implementation and setup. Firmware and host tests are built in CI; physical hardware behavior remains unverified.

## 1. Objective
Build an offline, mobile-first controller from scratch for a wearable Protogen head. Start with one WS2812B 16×16 (256 RGB pixels), then support two or more displays and P3 HUB75 panels without replacing the application. The ESP32 runs its own password-protected Wi-Fi access point, hosts all web assets, stores settings and renders animations autonomously. No cloud or phone app installation required.

Current profile: classic ESP32-WROOM DevKit, WS2812B 16×16, data on GPIO16/RX2. Board pinout and matrix wiring can vary. P3 denotes 3 mm pitch, not a protocol or resolution; a future panel must be confirmed HUB75-compatible. A 64×32 panel is an example target.

## 2. Reference project
[Protogenboris/Protogen--opensource](https://github.com/Protogenboris/Protogen--opensource) describes dual 64×32 HUB75 matrices, mirrored faces, seven expressions, button switching, OLED status and a dedicated rendering task. Its README lists web control, ESP-NOW, microphone and boop sensing as development features. Use it for ideas, not as a dependency. Verify license before copying any code or artwork. Its pin assignments are not universally applicable: some require ESP32-S3 and the documented GPIO21 button/I2C overlap needs resolving. Only the repository overview/README was reviewed, not every source file.

## 3. Hardware and electrical safety
| Part | Initial build | Purpose |
|---|---|---|
| ESP32 | existing board | Wi-Fi and controller |
| WS2812B | 16×16, 5 V | face display |
| Power supply | regulated 5 V, sized for enforced current limit | LED power |
| 74AHCT125 or 74HCT245 | powered at 5 V | 3.3 V to 5 V data level conversion |
| Resistor | 330–470 ohm | series data protection |
| Capacitor | 1000 µF, ≥6.3 V (10 V preferred) | across LED supply near panel |
| Fuse, switch, wiring | rated for actual load and connectors | fault protection |
| Optional button | momentary | manual face selection / blackout |

Conservative maximum: 256 × 60 mA = 15.36 A, 76.8 W at full white. Actual LEDs may draw less; measure. Two panels double the theoretical budget. Do not run the matrix through ESP32 USB, VIN or 3.3 V pins. Start on a current-limited bench supply, e.g. 5 V 3–5 A with a substantially lower software cap, 10% brightness and sparse patterns. A software limit is not a fuse or a guaranteed electrical ceiling. Size conductors, connectors and fuses for branch current; power injection may be needed at multiple manufacturer-approved points. Avoid connecting USB power and external board 5 V simultaneously unless board circuitry supports it. Use a protected battery and correctly rated regulator for wearable use; never charge while wearing; include accessible physical cutoff, insulation, ventilation and temperature checks. Do not obstruct wearer vision or ventilation.

### Example wiring (classic ESP32 DevKit only)
```text
External regulated 5 V -- fuse/switch --+--> matrix +5V
                                      +--> level shifter VCC
External GND -------------------------+--> matrix GND
                                      +--> ESP32 GND
                                      +--> level shifter GND
GPIO16/RX2 --> AHCT125 input --> output --> 330–470Ω --> matrix DIN
AHCT125 active-low OE --> GND (or controlled safe enable)
1000µF capacitor across matrix +5V/GND, correct polarity
GPIO25 --> optional button --> GND (INPUT_PULLUP)
```
Decouple shifter VCC with 100 nF. Confirm DIN vs DOUT and polarity. Connect ground first; avoid live rewiring. Use board-specific pinout; avoid flash, input-only and boot-strapping pins as applicable. ESP32-C3/S3 require different pin choices. Test low brightness red/green/blue and one-pixel chase first.

## 4. Stack
- PlatformIO + Arduino C++ framework (VS Code); pin tested dependency versions after board bring-up.
- FastLED for WS2812B; future ESP32-HUB75-MatrixPanel-DMA for HUB75 (separate build environment).
- Built-in WiFi, WebServer (simple MVP), Preferences/NVS, LittleFS; ArduinoJson for validated API data.
- Optional ESP32Async/ESPAsyncWebServer + AsyncTCP for WebSocket and nonblocking HTTP after compatibility testing. Use matched versions; do not use obsolete archived forks.
- Frontend: TypeScript + Vite + vanilla DOM/CSS or Preact; Canvas 2D for preview and pixel editor. Bundle locally, no CDN, no backend Node runtime. Prefer small assets (<250 KB compressed target). No service worker requirement: ordinary HTTP on private AP addresses is not a secure context; installability is not guaranteed.
- Optional native unit testing with Unity (PlatformIO), browser tests via Playwright, Python/Pillow for asset conversion.

### Starter platformio.ini (example; adjust board)
```ini
[env:ws2812]
platform = espressif32
board = esp32dev
framework = arduino
monitor_speed = 115200
board_build.filesystem = littlefs
build_flags = -D DISPLAY_WS2812=1
lib_deps =
  fastled/FastLED
  bblanchon/ArduinoJson
```
Future `hub75` environment enables only HUB75 driver and its compatible library. Check actual partition table has enough LittleFS space; do not erase settings/assets inadvertently on firmware updates. Lock versions after testing.

## 5. Repository layout
```text
platformio.ini
include/                 # hardware profiles and interfaces
src/
  main.cpp               # initialization and scheduler
  core/                  # state, events, configuration
  display/               # IDisplay, Ws2812Display, Hub75Display
  graphics/              # Canvas, color, transformations
  animation/             # expressions, layers, timeline, blink
  input/                 # buttons, ToF, audio, remote
  network/               # AP, API, authentication, live events
  storage/               # assets, settings, recovery
web/                     # Vite frontend source
  src/                   # dashboard, editor, preview, settings
  package.json
assets/                  # original face sources and manifests
data/                    # generated LittleFS files (web + defaults)
tools/                   # asset converter, validator, simulator
test/                   # unit/integration tests (actual path test/)
docs/                    # wiring, API, upgrade guide
```

## 6. Architecture and runtime
Input → event queue → state reducer → expression engine → RGB framebuffer → power/brightness transform → display driver. Browser talks only to API, never directly to GPIO. Use one owner of display buffers and mutable runtime state; HTTP callbacks enqueue bounded commands and return quickly. Coalesce slider updates; never block render on network. Start with cooperative loop (server.handleClient(), process commands, render when due); move to tasks only if measurements warrant. No delay-based animation. Use unsigned millis subtraction for rollover-safe scheduling. Use watchdog and monitor heap; no unbounded allocation in render loop.

### Display abstraction
```cpp
struct Rgb { uint8_t r,g,b; };
struct FrameView { const Rgb* pixels; uint16_t width,height; };
class IDisplay {
public:
  virtual ~IDisplay() = default;
  virtual bool begin() = 0;
  virtual uint16_t width() const = 0;
  virtual uint16_t height() const = 0;
  virtual bool present(FrameView frame) = 0;
  virtual void blackout() = 0;
};
```
Driver consumes/copies frame synchronously or documents ownership until DMA completion. Logical coordinates are always top-left, x right, y down. Apply physical orientation/mirroring in display adapter only. Validate frame dimensions. Transform order: logical composition → brightness/current cap → physical mapping → output. Avoid double applying brightness/gamma. A separate layout maps face regions to panels, allowing identical/mirrored or independently animated eyes. Use native-resolution artwork variants instead of stretching pixel art by default.

WS2812 serpentine example (top-left origin, first row left-to-right):
```cpp
uint16_t xy(uint8_t x,uint8_t y) {
  return y*16 + ((y & 1) ? 15-x : x);
}
```
Check bounds before calling. Support progressive/serpentine rows or columns, rotations 0/90/180/270 and flips. Provide corner/row/chase diagnostic patterns.

### Minimal bring-up sketch (not full app)
```cpp
#include <Arduino.h>
#include <FastLED.h>
#include <WiFi.h>
#include <WebServer.h>
CRGB leds[256];
WebServer server(80);
void setup() {
  Serial.begin(115200);
  FastLED.addLeds<WS2812B,18,GRB>(leds,256);
  FastLED.setBrightness(25);
  FastLED.setMaxPowerInVoltsAndMilliamps(5,1500);
  FastLED.clear(true);
  WiFi.mode(WIFI_AP);
  WiFi.softAP("Protogen-Setup", "change-this-pass"); // demo only; generate unique production secret
  server.on("/", [](){server.send(200,"text/plain","Protogen online");});
  server.begin();
  leds[0]=CRGB::Green; FastLED.show();
  Serial.println(WiFi.softAPIP());
}
void loop(){server.handleClient();}
```
Do not ship demo password. Actual FastLED current estimator is approximate. Keep physical power protection independent. Test board and library versions before use.

## 7. Expressions, animation and assets
Default expressions: neutral, happy, angry, sad, sleepy, surprised, wink, heart, error. Start with pixel-art single-face or eye-only design suitable for 16×16. Layers: background → eyes/mouth → blink → effects. Use nonblocking timelines with frame durations and loop modes (once, loop, ping-pong). Random blink interval configurable (e.g. 3–7 s); transitions cut or short fade. Color palettes and user tint are optional. Keep an emergency blackout command that overrides every animation and input until explicitly released. On disconnect keep last safe expression; on reboot load validated config and default to low brightness. Manual inputs outrank automatic reactions for a configurable hold period.

### Versioned asset format
```json
{
  "schemaVersion": 1,
  "id": "happy",
  "name": "Happy",
  "variants": [{"width":16,"height":16,"format":"rgb888","file":"happy16.bin","frameCount":2,"durationsMs":[350,150]}],
  "loop":"loop",
  "tags":["default","emotion"]
}
```
Binary RGB888 row-major top-left; exactly width × height × 3 × frameCount bytes. Validate dimensions, length, bounded frame count, durations (e.g. 33–10000 ms), ID format and total storage before acceptance. Optional palette-indexed/RLE later; keep decoder bounded. Use original PNG sources in repo, convert offline with Pillow or browser Canvas. GIF import via bounded browser decoder, flatten transparency against black and export frames; never decode arbitrary large images on ESP32. Add separate 64×32 variants later. Asset upload staged to temp file, validate then rename/commit; never permit path traversal, executable uploads or overwriting built-in recovery assets.

## 8. Web application
Phone connects to `Protogen-XXXX` WPA2 AP and opens `http://192.168.4.1` (default; display actual IP on serial/OLED). QR code for network and URL on setup card. Captive portal optional (DNS redirect), not guaranteed across phones; ordinary URL always works. Phone may warn no internet; choose stay connected. Serve web files from LittleFS; gzip static files with proper headers if implemented. No remote fonts or CDN.

Pages:
- Dashboard: large face buttons, live simulated display, brightness slider, color palette, speed, blink toggle, blackout, connection status.
- Expression library: favorites, thumbnails, rename/duplicate/delete user assets, presets, export/import.
- Pixel editor: 16×16 Canvas grid, pencil, eraser, fill, mirror, palette, undo/redo, frames, durations, onion skin, playback, image import and nearest-neighbor scaling; dimensions obtained from capabilities. Export JSON manifest and RGB binary; future 64×32 editing.
- Performance mode: big touch targets, favorites only, no destructive settings; usable with paws.
- Hardware settings: layout/rotation, brightness ceiling, current budget (admin only), RGB order, diagnostic patterns, panel profile and sensor calibration. Pin changes via validated board profiles, reboot only if necessary.
- Status: firmware version, uptime, free heap, storage, connected clients, FPS, estimated current, errors; measured battery/temperature only when appropriate hardware exists.

Preview: render same asset/animation timing and orientation model as firmware. Firmware authoritative; browser preview is approximate, not physical telemetry. Show offline indicator and reconnect, refresh state on reconnect. Never require a continuous phone connection for animations. Accessible labels, dark theme, high contrast, responsive layout.

## 9. HTTP API v1
| Method/path | Purpose |
|---|---|
| GET /api/v1/capabilities | board, logical dimensions, driver, supported limits/features |
| GET /api/v1/state | authoritative runtime state and revision |
| PATCH /api/v1/state | expression, brightness, tint, speed, blink |
| POST /api/v1/blackout | set/release latched blackout (authenticated) |
| GET /api/v1/expressions | list assets and metadata |
| POST /api/v1/expressions | staged multipart manifest + binary upload |
| GET /api/v1/expressions/{id} | metadata/download |
| DELETE /api/v1/expressions/{id} | delete user asset only, protect active/default assets |
| GET/PATCH /api/v1/config | read/update persistent validated config |
| POST /api/v1/diagnostics | bounded test pattern with timeout |
| GET /api/v1/status | runtime health |
| GET /api/v1/events (optional WS) | state changes and limited telemetry |

Example state patch: `{"expressionId":"happy","brightness":25,"speed":1.0,"blink":true}`. Brightness 0–255, capped by device safety settings; speed 0.25–3.0. Return effective brightness and revision, not merely requested value. Return 400 malformed, 401 unauthorized, 404 missing, 409 conflict, 413 oversized, 422 invalid, 429 rate limited, 507 storage full. Response example `{"ok":false,"error":{"code":"INVALID_ASSET","message":"Frame size mismatch"}}`. For queued mutations either return 202 + command ID and publish completion, or return applied authoritative state; don't claim applied before consumer processes it. MVP poll state ~1–2 Hz; optional WS push 2–5 Hz. Debounce slider events ~100 ms. Restrict upload size and connected clients. Avoid streaming RGB frames continuously over Wi-Fi; optional preview frame endpoint only at limited FPS.

## 10. Persistence and security
NVS Preferences: small settings, schema version, AP credentials, startup face, brightness and caps. LittleFS: built-in web bundle, assets/manifests. Debounce writes and persist only explicit settings changes, not each frame. Validate config on boot; default safe values on corruption; do not auto-format filesystem silently. Recovery button at boot with deliberate long hold; provide minimal fallback page embedded in firmware if FS fails. Back up assets before filesystem upload. Use unique random AP password (>=12 chars) and separate admin pairing secret/session for writes; store secrets outside source control. HTTP is not encrypted end-to-end; WPA protects wireless link but other authorized clients may see traffic; avoid sensitive data. Validate Origin/Host and CSRF token for mutations, no wildcard CORS, rate-limit, restrict asset paths and upload sizes. Never expose unauthenticated OTA; initially use USB updates. Later signed/authenticated OTA with suitable partition and rollback strategy.

## 11. Optional interactions
Event types: button.short, button.long, boop.near, speech.active, remote.expression, timer.blink. Debounce physical button 30–50 ms; long press blackout or mode change (distinct from factory-reset gesture). Optional VL53L0X ToF boop sensor over I2C: distance threshold, hysteresis, cooldown; avoid false triggers. MAX4466 analog microphone: use suitable ADC pin (classic ESP32 ADC1 preferred with Wi-Fi), verify output voltage, amplitude envelope/no raw recording; map speech activity to mouth frames. OLED SSD1306 I2C status: IP, selected face, battery if measured. ESP-NOW remote paw controller later; AP and ESP-NOW must share compatible channel. Sensor failure must not block animation. Optional IMU for head gestures, haptics and ambient light auto brightness; require explicit safe bounds.

## 12. Performance targets
16×16 RGB888 frame = 768 bytes, two buffers = 1536 bytes; 64×32 = 6144 bytes each; two such panels = 12288 bytes/frame. WS2812 serial at 800 kbit/s: 256 × 24 / 800000 ≈ 7.68 ms plus reset; target 25–40 FPS initially. Two 256 chains serialized ~15.36 ms plus reset. HUB75 DMA uses additional memory for bitplanes, descriptors and refresh; not just RGB buffer size. Benchmark with Wi-Fi and uploads; aim animation 25–40 FPS and acceptable HUB75 refresh without visible flicker (measure actual panel). Use fixed buffers and streamed frames, avoid loading full animation library into RAM. Track free/largest heap, frame time, dropped frames and reset reason. Reduce color depth/chain length or choose compatible S3 hardware if DMA memory inadequate.

## 13. P3 HUB75 migration
1. Identify panel resolution, voltage, scan ratio, driver chip, connector and refresh compatibility; P3 alone is insufficient. Typical target 2×64×32, one per side.
2. Choose compatible ESP32 or S3 and DMA library; confirm GPIO count, memory and pin conflicts. Build board-specific HUB75 profile. Some ESP32 variants (e.g. C3) may not support chosen DMA library; replacing board may be required.
3. Use separate regulated 5 V supply distribution sized from panel datasheet/measured current. HUB75 signals R1/G1/B1/R2/G2/B2, A–D (E if required), CLK, LAT, OE; use appropriate logic buffering/level shifting. Do not reuse WS2812 single-data wiring or assume reference repo pinout works. Ground common, fuse branches, test panel independently and prevent visible startup glitches.
4. Implement Hub75Display using DMA library, choose panel chain and scan mapping, configure brightness and refresh, then pass logical RGB frames to driver. Hardware refresh continuous; application FPS separate. Check flicker and thermal conditions.
5. Add native 64×32 expressions and split/mirror layout. API and editor get dimensions dynamically; all non-driver features remain unchanged.
6. Test dual panels (chain or supported independent topology), sensor pin assignments, Wi-Fi load and power cutoffs. Do not assume a single WS2812 software current estimator applies to HUB75; calibrate separately and use conservative limits.

## 14. Build workflow
Install VS Code, PlatformIO, Node LTS and Git. Create firmware project and web subproject; configure Vite relative asset paths and output to staging directory, copy build output into data/ without removing default assets. Use commands from project root after implementing files:
```sh
npm --prefix web ci
npm --prefix web run build
pio run -e ws2812
pio run -e ws2812 -t upload
pio run -e ws2812 -t uploadfs
pio device monitor -b 115200
```
First install dependencies with npm install and commit lockfile; npm ci thereafter. Configure script to stage web output into data/. uploadfs replaces filesystem contents: back up user assets first. Use mock API in browser development for editor; test on physical device for mapping and timing. Keep secrets out of git.

## 15. Roadmap and acceptance criteria
- Phase 0: verify exact board, power and matrix mapping. Single low-brightness pixel and RGB test work with no overheating/reset.
- Phase 1: framebuffer, driver, static expressions and nonblocking blink. Correct orientation and stable animation.
- Phase 2: AP, HTTP API, dashboard and live preview. Phone controls face/brightness with no internet; disconnect does not stop display.
- Phase 3: asset editor/import/export, saved presets, LittleFS validation and recovery. Malformed upload rejected; settings survive reboot.
- Phase 4: button, optional boop/audio/OLED, performance mode, diagnostics. Events obey priority; blackout always wins.
- Phase 5: HUB75 single panel then dual panel, native assets and layout. Same UI/API controls both builds.
- Phase 6: wearable integration, power, ventilation, endurance, secure OTA only if justified.

Tests: mapping bijection (all 256 indices exactly once), all rotations/flips, RGB order, bounds, timing rollover, state reducer priority, animation loop, malformed JSON and binary size, unauthorized writes, upload interruption, storage full, reboot/reconnect, two clients, Wi-Fi loss, high network traffic, sustained animation >=1 h on bench, power brownout/recovery, physical cutoff and measured current/temperature at intended workload. Never test full-white maximum on undersized supply. Confirm safe wearer visibility and ventilation before wearing.

## 16. References
- https://github.com/Protogenboris/Protogen--opensource — inspiration / README overview
- https://fastled.io/docs/ — addressable LED library
- https://github.com/mrcodetastic/ESP32-HUB75-MatrixPanel-DMA — future HUB75 driver
- https://learn.adafruit.com/adafruit-neopixel-uberguide/best-practices — electrical practices
- https://docs.espressif.com/projects/arduino-esp32/en/latest/api/wifi.html — ESP32 Wi-Fi
- https://docs.platformio.org/ — build system
- https://arduinojson.org/ — JSON
- https://github.com/ESP32Async/ESPAsyncWebServer — optional async server
- https://vite.dev/ — frontend build
- https://github.com/wled/WLED — optional reference for LED control patterns, not required dependency
