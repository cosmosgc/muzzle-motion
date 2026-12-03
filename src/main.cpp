#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <esp_system.h>
#include "Display.h"
#include "FaceSimulation.h"
#include "TextScroller.h"

// Set to a free, safely wired GPIO for an active-low digital proximity sensor.
// Leave disabled until the actual board and sensor are known.
#ifndef BOOP_PIN
#define BOOP_PIN -1
#endif
#ifndef PROTOGEN_AP_PASSWORD_HEX
#define PROTOGEN_AP_PASSWORD_HEX P
#endif
#define PROTOGEN_STRINGIFY_INNER(value) #value
#define PROTOGEN_STRINGIFY(value) PROTOGEN_STRINGIFY_INNER(value)

constexpr int W = 16, H = 16, COUNT = W * H;
constexpr uint32_t FRAME_MS = 33, REACTION_MS = 1500, MANUAL_HOLD_MS = 4000;
WS2812Display display;
WebServer server(80);
Preferences prefs;
CRGB pixels[COUNT], custom[COUNT];
CRGB sceneFrame[COUNT] = {}, transitionFrame[COUNT] = {};
facefx::Simulation simulation;
facefx::Color smoothPrimary(34,211,238), smoothAccent(244,114,182);
uint8_t disabledPixels[COUNT / 8] = {};
String face = "happy", color = "22d3ee", diagnostic = "none";
String accent = "f472b6", message = "HELLO!";
int brightness = 20, speed = 100;
int transitionMs = 650, textSpeed = 12;
bool autoLook = true, multicolor = true, antialias = true, mirrorX = true;
bool textActive = false, textRepeat = false;
float lookX = 0, lookY = 0, textPosition = W;
uint32_t simulationAt = 0;
int lastScene = 0;
float sceneMix = 1;
bool blackout = false, blink = true, reactions = true, dirty = true;
uint32_t lastFrame = 0;
uint32_t renderMicros = 0, fpsAt = 0, frameCounter = 0;
float measuredFps = 0;
uint32_t reactionStart = 0, manualStart = 0, lastBoop = 0, diagnosticStart = 0;
bool reacting = false, manualHold = false, boopSeen = false, sensorLow = false, sensorLatched = false;
uint32_t sensorChanged = 0;
const char* names[] = {"happy", "neutral", "angry", "sad", "sleepy", "surprised", "wink", "heart", "custom"};

bool validFace(const String& s) { for (auto n : names) if (s == n) return true; return false; }
bool hexColor(const String& s) {
  if (s.length() != 6) return false;
  for (char c : s) if (!isxdigit((unsigned char)c)) return false;
  return true;
}
CRGB rgb(const String& s) { return CRGB(strtoul(s.c_str(), nullptr, 16)); }
void point(int x, int y, CRGB c) { if (x >= 0 && x < W && y >= 0 && y < H) pixels[y * W + x] = c; }
facefx::Color floatColor(const String& value) {
  CRGB c = rgb(value);
  return facefx::Color(c.r, c.g, c.b);
}

// All timing uses elapsed unsigned milliseconds so millis() wraparound is safe.
void triggerBoop(uint32_t now) {
  if (!reactions || blackout || (manualHold && now - manualStart < MANUAL_HOLD_MS) ||
      (boopSeen && now - lastBoop < 2000)) return;
  reacting = true;
  reactionStart = lastBoop = now;
  boopSeen = true;
  dirty = true;
}

void readSensor(uint32_t now) {
#if BOOP_PIN >= 0
  bool low = digitalRead(BOOP_PIN) == LOW;
  if (low != sensorLow) { sensorLow = low; sensorChanged = now; }
  if (low && now - sensorChanged >= 40) {
    // Fire only once per approach; require release before another event.
    if (!sensorLatched) { triggerBoop(now); sensorLatched = true; }
  } else if (!low) {
    // Reset on release; the debounce applies to activation.
    sensorLatched = false;
  }
#else
  (void)now;
#endif
}

void render(uint32_t now) {
  float dt = facefx::clamp((now - simulationAt) / 1000.0f, 0, 0.1f);
  simulationAt = now;
  bool booped = reacting && now - reactionStart < REACTION_MS;
  facefx::Mood mood = facefx::Neutral;
  for (int i = 0; i < 8; ++i) if (face == names[i]) mood = (facefx::Mood)i;
  if (booped) mood = facefx::Heart;
  simulation.update(dt, mood, speed / 100.0f, blink, autoLook, lookX, lookY, transitionMs);
  float colorBlend = transitionMs == 0 ? 1 : 1 - expf(-dt * 3000 / transitionMs);
  smoothPrimary = facefx::mix(smoothPrimary, floatColor(color), colorBlend);
  smoothAccent = facefx::mix(smoothAccent, floatColor(accent), colorBlend);
  // Text is a tool with its own speed, independent of face simulation. Pause while hidden.
  if (textActive && !blackout && diagnostic == "none" && !booped) {
    textPosition -= dt * textSpeed;
    if (textPosition < -(int)message.length() * 6) {
      if (textRepeat) textPosition = W;
      else textActive = false;
    }
  }
  int scene = booped ? 0 : textActive ? 2 : face == "custom" ? 1 : 0;
  if (scene != lastScene) {
    memcpy(transitionFrame, sceneFrame, sizeof sceneFrame);
    sceneMix = 0;
    lastScene = scene;
  }
  sceneMix = transitionMs == 0 ? 1 : facefx::clamp(sceneMix + dt * 1000 / transitionMs);
  float fade = sceneMix * sceneMix * (3 - 2 * sceneMix);
  for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
    int i = y * W + x;
    facefx::Color c;
    if (scene == 1) c = facefx::Color(custom[i].r, custom[i].g, custom[i].b);
    else if (scene == 2) {
      float coverage = textfx::coverage(message.c_str(), message.length(), x, y - (H - 7) / 2,
                                       textPosition, antialias);
      c = multicolor ? facefx::mix(smoothPrimary, smoothAccent, float(x) / (W-1)) : smoothPrimary;
      c = facefx::mix(facefx::Color(), c, coverage);
    } else c = simulation.pixel(x, y, W, H, smoothPrimary, smoothAccent, multicolor, antialias);
    facefx::Color before(transitionFrame[i].r, transitionFrame[i].g, transitionFrame[i].b);
    c = facefx::mix(before, c, fade);
    sceneFrame[i] = CRGB((uint8_t)c.r, (uint8_t)c.g, (uint8_t)c.b);
  }
  fill_solid(pixels, COUNT, CRGB::Black);
  if (blackout) return;
  if (diagnostic != "none") {
    if (diagnostic == "corners") {
      point(0, 0, CRGB::Red); point(W-1, 0, CRGB::Green);
      point(0, H-1, CRGB::Blue); point(W-1, H-1, CRGB::White);
    } else if (diagnostic == "chase") {
      int i = (now / 150) % COUNT;
      point(i % W, i / W, CRGB::Red);
    } else if (diagnostic == "rgb") {
      fill_solid(pixels, COUNT, (now / 750) % 3 == 0 ? CRGB::Red :
                 (now / 750) % 3 == 1 ? CRGB::Green : CRGB::Blue);
    }
    return;
  }
  memcpy(pixels, sceneFrame, sizeof pixels);
}

void state() {
  JsonDocument d;
  d["face"] = face; d["color"] = color; d["brightness"] = brightness;
  d["speed"] = speed; d["blink"] = blink; d["blackout"] = blackout;
  d["reactions"] = reactions;
  d["accent"] = accent; d["multicolor"] = multicolor; d["antialias"] = antialias;
  d["mirrorX"] = mirrorX;
  d["autoLook"] = autoLook; d["lookX"] = lookX; d["lookY"] = lookY;
  d["transitionMs"] = transitionMs;
  d["textActive"] = textActive; d["message"] = message;
  d["textSpeed"] = textSpeed; d["textRepeat"] = textRepeat;
  d["activeFace"] = blackout ? "blackout" :
      diagnostic != "none" ? "diagnostic" :
      reacting && millis() - reactionStart < REACTION_MS ? "boop" :
      textActive ? "text" : face.c_str();
  d["diagnostic"] = diagnostic;
  String out; serializeJson(d, out); server.send(200, "application/json", out);
}
void error(const char* msg) { server.send(400, "text/plain", msg); }
bool body(JsonDocument& d, bool array = false, size_t limit = 1024) {
  if (server.arg("plain").length() > limit || deserializeJson(d, server.arg("plain")) ||
      (array ? !d.is<JsonArray>() : !d.is<JsonObject>())) { error("Invalid JSON"); return false; }
  return true;
}
void update() {
  JsonDocument d; if (!body(d)) return;
  // Reject wrong types before applying anything; malformed patches are atomic.
  JsonObject object = d.as<JsonObject>();
  for (const char* key : {"face", "color", "accent"})
    if (!object[key].isUnbound() && !object[key].is<const char*>()) { error("Expected string"); return; }
  for (const char* key : {"brightness", "speed", "transitionMs"})
    if (!object[key].isUnbound() && !object[key].is<int>()) { error("Expected integer"); return; }
  for (const char* key : {"blink", "blackout", "reactions", "autoLook", "multicolor", "antialias", "mirrorX"})
    if (!object[key].isUnbound() && !object[key].is<bool>()) { error("Expected boolean"); return; }
  for (const char* key : {"lookX", "lookY"})
    if (!object[key].isUnbound() && !object[key].is<float>()) { error("Expected number"); return; }
  String f = d["face"] | face, c = d["color"] | color, a = d["accent"] | accent;
  int b = d["brightness"] | brightness, s = d["speed"] | speed;
  int t = d["transitionMs"] | transitionMs;
  float lx = d["lookX"] | lookX, ly = d["lookY"] | lookY;
  if (!validFace(f) || !hexColor(c) || !hexColor(a) || b < 0 || b > 100 || s < 25 || s > 300 ||
      t < 0 || t > 2000 || !isfinite(lx) || !isfinite(ly) || lx < -1 || lx > 1 || ly < -1 || ly > 1) {
    error("Invalid settings"); return;
  }
  if (!object["face"].isUnbound()) {
    manualStart = millis(); manualHold = true; reacting = false;
    textActive = false; diagnostic = "none";
  }
  face = f; color = c; brightness = b; speed = s;
  accent = a; transitionMs = t; lookX = lx; lookY = ly;
  autoLook = d["autoLook"] | autoLook; multicolor = d["multicolor"] | multicolor;
  antialias = d["antialias"] | antialias;
  mirrorX = d["mirrorX"] | mirrorX;
  display.setMirrorX(mirrorX);
  blink = d["blink"] | blink; blackout = d["blackout"] | blackout;
  reactions = d["reactions"] | reactions;
  if (blackout || !reactions) reacting = false;
  dirty = true; state();
}
void save() {
  prefs.putString("face", face); prefs.putString("color", color);
  prefs.putInt("brightness", brightness); prefs.putInt("speed", speed);
  prefs.putBool("blink", blink); prefs.putBool("reactions", reactions);
  prefs.putString("accent", accent); prefs.putBool("multi", multicolor);
  prefs.putBool("aa", antialias); prefs.putBool("autoLook", autoLook);
  prefs.putBool("mirrorX", mirrorX);
  prefs.putFloat("lookX", lookX); prefs.putFloat("lookY", lookY);
  prefs.putInt("transition", transitionMs);
  server.send(200, "text/plain", "Saved");
}
void textPost() {
  JsonDocument d; if (!body(d)) return;
  JsonObject object = d.as<JsonObject>();
  for (const char* key : {"active", "repeat"})
    if (!object[key].isUnbound() && !object[key].is<bool>()) { error("Expected boolean"); return; }
  if ((!object["message"].isUnbound() && !d["message"].is<const char*>()) ||
      (!object["speed"].isUnbound() && !d["speed"].is<int>())) { error("Invalid text settings"); return; }
  String next = d["message"] | message;
  int rate = d["speed"] | textSpeed;
  if (next.length() < 1 || next.length() > 96 || rate < 2 || rate > 40) {
    error("Use 1-96 ASCII characters and speed 2-40"); return;
  }
  for (unsigned char c : next) if (c < 32 || c > 126) { error("Text supports ASCII only"); return; }
  message = next; textSpeed = rate; textRepeat = d["repeat"] | textRepeat;
  textActive = d["active"] | true;
  if (textActive) {
    textPosition = W; diagnostic = "none"; reacting = false;
    manualStart = millis(); manualHold = true;
  }
  dirty = true; state();
}
void frameGet() {
  static_assert(sizeof(CRGB) == 3, "Preview requires RGB888");
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "application/octet-stream", (const char*)pixels, sizeof pixels);
}
void customGet() {
  JsonDocument d; JsonArray a = d.to<JsonArray>();
  for (auto p : custom) { char h[7]; snprintf(h, sizeof h, "%02x%02x%02x", p.r, p.g, p.b); a.add(h); }
  String out; serializeJson(d, out); server.send(200, "application/json", out);
}
void disabledGet() {
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (int i = 0; i < COUNT; ++i)
    if (disabledPixels[i / 8] & (1U << (i % 8))) a.add(i);
  String out; serializeJson(d, out); server.send(200, "application/json", out);
}
void disabledPost() {
  JsonDocument d;
  if (!body(d, true, 2048)) return;
  if (d.size() > COUNT) { error("Too many pixel indices"); return; }
  uint8_t staged[sizeof disabledPixels] = {};
  for (JsonVariant v : d.as<JsonArray>()) {
    if (!v.is<int>()) { error("Pixel indices must be integers"); return; }
    int index = v.as<int>();
    if (index < 0 || index >= COUNT) { error("Pixel index out of range"); return; }
    staged[index / 8] |= (1U << (index % 8));
  }
  if (prefs.putBytes("disabled", staged, sizeof staged) != sizeof staged) {
    server.send(500, "text/plain", "Could not save disabled pixels");
    return;
  }
  memcpy(disabledPixels, staged, sizeof disabledPixels);
  dirty = true;
  disabledGet();
}
void customPost() {
  JsonDocument d; if (!body(d, true, 4096)) return;
  if (d.size() != COUNT) { error("Expected 256 colors"); return; }
  for (JsonVariant v : d.as<JsonArray>())
    if (!v.is<const char*>() || !hexColor(v.as<String>())) { error("Invalid color"); return; }
  CRGB staged[COUNT]; int i = 0;
  for (JsonVariant v : d.as<JsonArray>()) staged[i++] = rgb(v.as<String>());
  File f = LittleFS.open("/custom.tmp", "w");
  if (!f || f.write((uint8_t*)staged, sizeof staged) != sizeof staged) {
    if (f) f.close();
    LittleFS.remove("/custom.tmp");
    server.send(500, "text/plain", "Storage failed"); return;
  }
  f.close();
  if (!LittleFS.rename("/custom.tmp", "/custom.bin")) {
    server.send(500, "text/plain", "Storage failed"); return;
  }
  memcpy(custom, staged, sizeof custom);
  face = "custom"; textActive = false; diagnostic = "none";
  reacting = false; manualStart = millis(); manualHold = true;
  blackout = false; dirty = true; state();
}
void capabilities() {
  JsonDocument d;
  d["width"] = display.width(); d["height"] = display.height(); d["driver"] = display.type();
  d["sensor"] = BOOP_PIN >= 0 ? "digital-active-low" : "not-configured";
  d["sensorPin"] = BOOP_PIN;
  d["renderer"] = "procedural-2d";
  d["frameFormat"] = "rgb888"; d["textMaxLength"] = 96;
  JsonArray a = d["expressions"].to<JsonArray>();
  for (auto n : names) a.add(n);
  String out; serializeJson(d, out); server.send(200, "application/json", out);
}
void status() {
  JsonDocument d;
  d["uptimeMs"] = millis(); d["freeHeap"] = ESP.getFreeHeap();
  d["fps"] = measuredFps; d["renderMs"] = renderMicros / 1000.0f;
  d["clients"] = WiFi.softAPgetStationNum();
  d["sensorActive"] = BOOP_PIN >= 0 && sensorLow;
  d["ip"] = WiFi.softAPIP().toString();
  String out; serializeJson(d, out); server.send(200, "application/json", out);
}
void diagnostics() {
  JsonDocument d; if (!body(d)) return;
  String mode = d["mode"] | "";
  if (mode != "none" && mode != "corners" && mode != "chase" && mode != "rgb") {
    error("Invalid diagnostic mode"); return;
  }
  diagnostic = mode; diagnosticStart = millis(); dirty = true; state();
}
void testBoop() {
  // An explicit test button is a manual command, not a proximity event.
  manualHold = false;
  boopSeen = false;
  triggerBoop(millis()); state();
}

void setup() {
  Serial.begin(115200);
  display.begin();
  prefs.begin("protogen", false);
  face = prefs.getString("face", "happy"); color = prefs.getString("color", "22d3ee");
  brightness = constrain(prefs.getInt("brightness", 20), 0, 100);
  speed = constrain(prefs.getInt("speed", 100), 25, 300);
  blink = prefs.getBool("blink", true);
  reactions = prefs.getBool("reactions", true);
  accent = prefs.getString("accent", "f472b6");
  if (!hexColor(accent)) accent = "f472b6";
  multicolor = prefs.getBool("multi", true); antialias = prefs.getBool("aa", true);
  mirrorX = prefs.getBool("mirrorX", true);
  display.setMirrorX(mirrorX);
  autoLook = prefs.getBool("autoLook", true);
  lookX = prefs.getFloat("lookX", 0); lookY = prefs.getFloat("lookY", 0);
  if (!isfinite(lookX) || fabsf(lookX) > 1) lookX = 0;
  if (!isfinite(lookY) || fabsf(lookY) > 1) lookY = 0;
  transitionMs = constrain(prefs.getInt("transition", 650), 0, 2000);
  if (prefs.getBytesLength("disabled") == sizeof disabledPixels)
    prefs.getBytes("disabled", disabledPixels, sizeof disabledPixels);
  if (!validFace(face)) face = "happy";
  if (!hexColor(color)) color = "22d3ee";
  fill_solid(custom, COUNT, CRGB::Black);
  if (LittleFS.begin(false)) {
    File f = LittleFS.open("/custom.bin", "r");
    if (f && f.size() == sizeof custom) f.read((uint8_t*)custom, sizeof custom);
    if (f) f.close();
  } else Serial.println("LittleFS unavailable: upload filesystem image");
#if BOOP_PIN >= 0
  pinMode(BOOP_PIN, INPUT_PULLUP);
#endif
  // Use the local build secret when configured; otherwise preserve a random NVS secret.
  String password;
  const char* encodedPassword = PROTOGEN_STRINGIFY(PROTOGEN_AP_PASSWORD_HEX);
  if (encodedPassword[0] == 'P') {
    for (size_t i = 1; encodedPassword[i] && encodedPassword[i + 1]; i += 2) {
      char pair[3] = {encodedPassword[i], encodedPassword[i + 1], '\0'};
      password += (char) strtoul(pair, nullptr, 16);
    }
  }
  if (password.length() < 8) {
    password = prefs.getString("ap-pass", "");
  }
  if (password.length() < 8) {
    char generated[17];
    uint32_t a = esp_random(), b = esp_random();
    snprintf(generated, sizeof generated, "%08lx%08lx", (unsigned long)a, (unsigned long)b);
    password = generated;
    prefs.putString("ap-pass", password);
  }
  WiFi.mode(WIFI_AP);
  String ssid = String("Protogen-") + WiFi.softAPmacAddress().substring(9);
  ssid.replace(":", "");
  if (!WiFi.softAP(ssid.c_str(), password.c_str())) Serial.println("AP start failed");
  Serial.printf("Wi-Fi: %s  Password: %s  URL: http://%s/\n",
                ssid.c_str(), password.c_str(), WiFi.softAPIP().toString().c_str());
  simulation.seed(esp_random());
  simulationAt = millis();
  smoothPrimary = floatColor(color); smoothAccent = floatColor(accent);
  server.on("/", HTTP_GET, []() {
    File f = LittleFS.open("/index.html", "r");
    if (!f) { server.send(503, "text/plain", "Upload LittleFS using uploadfs"); return; }
    server.streamFile(f, "text/html"); f.close();
  });
  server.on("/api/state", HTTP_GET, state);
  server.on("/api/state", HTTP_POST, update);
  server.on("/api/save", HTTP_POST, save);
  server.on("/api/custom", HTTP_GET, customGet);
  server.on("/api/custom", HTTP_POST, customPost);
  server.on("/api/disabled", HTTP_GET, disabledGet);
  server.on("/api/disabled", HTTP_POST, disabledPost);
  server.on("/api/capabilities", HTTP_GET, capabilities);
  server.on("/api/status", HTTP_GET, status);
  server.on("/api/diagnostics", HTTP_POST, diagnostics);
  server.on("/api/boop", HTTP_POST, testBoop);
  server.on("/api/text", HTTP_POST, textPost);
  server.on("/api/blink", HTTP_POST, []() { simulation.blinkNow(); dirty = true; state(); });
  server.on("/api/frame", HTTP_GET, frameGet);
  server.begin();
}

void loop() {
  server.handleClient();
  uint32_t now = millis();
  readSensor(now);
  if (reacting && now - reactionStart >= REACTION_MS) { reacting = false; dirty = true; }
  if (diagnostic != "none" && now - diagnosticStart >= 10000) {
    diagnostic = "none"; dirty = true;
  }
  if (dirty || now - lastFrame >= FRAME_MS) {
    dirty = false; lastFrame = now;
    uint32_t started = micros();
    render(now);
    renderMicros = micros() - started;
    for (int i = 0; i < COUNT; ++i)
      if (disabledPixels[i / 8] & (1U << (i % 8))) pixels[i] = CRGB::Black;
    display.present(pixels, brightness * 255 / 100);
    ++frameCounter;
    if (now - fpsAt >= 1000) {
      measuredFps = frameCounter * 1000.0f / (now - fpsAt);
      frameCounter = 0; fpsAt = now;
    }
  }
  delay(1);
}
