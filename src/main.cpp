#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <esp_system.h>
#include <NimBLEDevice.h>
#ifdef PROTOGEN_HUB75
#include "Hub75Display.h"
#else
#include "Display.h"
#endif
#include "AudioSpectrum.h"
#include "AudioTuning.h"
#include "FaceSimulation.h"
#include "FaceSimulation/PreparedColumn.h"
#include "FaceSimulation/Effects.h"
#include "FaceSimulation/MatrixRain.h"
#include "FaceSimulation/LightOverlays.h"
#include "FaceSimulation/VisorOverlays.h"
#include "FaceSimulation/MoodCycle.h"
#include "FaceSimulation/StudioUpload.h"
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

#ifdef PROTOGEN_HUB75
constexpr int H = 32, PANEL_WIDTH = 64, MAX_COUNT = 4096;
Hub75Display display;
#else
constexpr int H = 16, PANEL_WIDTH = 16, MAX_COUNT = 512;
WS2812Display display;
#endif
constexpr uint32_t FRAME_MS = 33;
WebServer server(80);
Preferences prefs;
CRGB pixels[MAX_COUNT], custom[MAX_COUNT];
CRGB sceneFrame[MAX_COUNT] = {}, transitionFrame[MAX_COUNT] = {};
facefx::Simulation simulation;
facefx::Simulation mouthSimulation;
facefx::MatrixRain rain;
facefx::Scanline scanline;
facefx::LightParticles particles;
facefx::MoodCycle moodCycle;
facefx::MoodCycleSettings moodCycleSettings;
facefx::studio::Project studioProject = {};
facefx::studio::Prepared studioFrame = {};
bool studioLoaded = false;
float eyesClockMs = 0, mouthClockMs = 0;
facefx::Color smoothPrimary(34,211,238), smoothAccent(244,114,182);
uint8_t disabledPixels[MAX_COUNT / 8] = {};
String face = "happy", color = "22d3ee", diagnostic = "none";
String accent = "f472b6", message = "HELLO!";
int brightness = 20, speed = 100;
int transitionMs = 650, textSpeed = 12;
int eyePreset = -1, mouthPreset = -1, eyeSpeed = 100, mouthSpeed = 100;
int overlayMode = 0, overlaySpeed = 100;
int overlayIntensity = 100, mouthStyle = 0, mouthWidth = 100, mouthThickness = 100;
int boopDurationMs = 1500;
bool boopBlush = true;
uint32_t overlayClockMs = 0;
bool autoLook = true, multicolor = true, antialias = true, mirrorX = true;
int panels = 1, layout = 0, aaMode = 1, aaThreshold = 0, shader = 0, audioMode = 0;
int demoLevel = 0;
int sensitivity = 100, bassBoost = 100, smoothing = 72, barPlacement = 0;
struct Expression {
  char name[17];
  uint8_t eyeOpen, jawOpen, wing, jag;
  int8_t tilt, curve;
};
Expression expressions[4] = {
  {"Visor", 90, 0, 50, 65, 0, 70},
  {"Sharp", 75, 0, 85, 85, 65, -35},
  {"Soft", 105, 5, 20, 35, -30, 60},
  {"Fangs", 100, 45, 65, 100, 25, 20}
};
Expression liveExpression = expressions[0];
int expressionSlot = 0;
float micBaseline = 2048, audioLevel = 0;
uint8_t currentBands[audiofx::Bands] = {}, phoneBands[audiofx::Bands] = {};
uint32_t phonePacketAt = 0;
NimBLECharacteristic* bleControl = nullptr;
NimBLECharacteristic* bleStatus = nullptr;
NimBLECharacteristic* bleCatalog = nullptr;
NimBLECharacteristic* bleUsage = nullptr;
portMUX_TYPE bleCommandMux = portMUX_INITIALIZER_UNLOCKED;
char bleCommand[1024] = {};
volatile bool bleCommandPending = false;
String bleCurrentCommand;
bool processingBle = false;
String stationSsid, stationPassword, apName, apPassword;
bool apActive = false, stationTrying = false, networkPending = false, networkForgetPending = false;
uint32_t stationStarted = 0, nextStationAttempt = 0, networkApplyAt = 0;
uint32_t startupAt = 0;
bool textActive = false, textRepeat = false;
float lookX = 0, lookY = 0, textPosition = 16;
uint32_t simulationAt = 0;
int lastScene = 0;
float sceneMix = 1;
bool blackout = false, blink = true, reactions = true, dirty = true;
uint32_t lastFrame = 0;
uint32_t renderMicros = 0, fpsAt = 0, frameCounter = 0;
float measuredFps = 0;
uint32_t loopActivityAt = 0, loopActiveMicros = 0;
// Published in tenths from the Arduino loop; BLE reads happen on another task.
volatile uint32_t usageFpsTenths = 0, usageRenderTenths = 0, usageLoopTenths = 0;
uint32_t reactionStart = 0, lastBoop = 0, diagnosticStart = 0;
bool reacting = false, boopSeen = false, sensorLow = false, sensorLatched = false;
uint32_t sensorChanged = 0;
const char* names[] = {"happy", "neutral", "angry", "sad", "sleepy", "surprised", "wink", "heart", "custom", "sculpt", "studio"};
int width() { return display.width(); }
int count() { return width() * H; }
const char* studioProfile() {
#ifdef PROTOGEN_HUB75
  return width() == 128 ? "hub128" : "hub64";
#else
  return width() == 32 ? "ws32" : "ws16";
#endif
}
uint32_t studioChecksum(const facefx::studio::Project& project) {
  const uint8_t* data=(const uint8_t*)&project;
  uint32_t hash=2166136261u;
  for(size_t i=0;i<sizeof project;++i)hash=(hash^data[i])*16777619u;
  return hash;
}
struct StoredStudio {
  uint32_t magic, checksum;
  facefx::studio::Project project;
};
constexpr uint32_t STUDIO_MAGIC = 0x53545532u;
void loadStudio() {
  File f=LittleFS.open("/studio.bin","r");
  if(!f)return;
  StoredStudio saved = {};
  bool read=f.size()==sizeof saved &&
    f.read((uint8_t*)&saved,sizeof saved)==sizeof saved;
  f.close();
  if(read&&saved.magic==STUDIO_MAGIC&&
     saved.checksum==studioChecksum(saved.project)&&
     facefx::studio::valid(saved.project)) {
    studioProject=saved.project;studioLoaded=true;
  } else Serial.println("Invalid Studio project; built-in face retained");
}
bool studioCompatible() {
  return studioLoaded && studioProject.profile == facefx::studio::profileCode(studioProfile());
}
const char* const BLE_SERVICE_UUID="89f1a4b0-32c7-4c1c-9b3e-1d6f70670000";
const char* const BLE_CONTROL_UUID="89f1a4b0-32c7-4c1c-9b3e-1d6f70670001";
const char* const BLE_STATUS_UUID="89f1a4b0-32c7-4c1c-9b3e-1d6f70670002";
const char* const BLE_CATALOG_UUID="89f1a4b0-32c7-4c1c-9b3e-1d6f70670003";
const char* const BLE_USAGE_UUID="89f1a4b0-32c7-4c1c-9b3e-1d6f70670004";
const char* overlayName(int mode);
const char* resetReasonName() {
  switch(esp_reset_reason()) {
    case ESP_RST_POWERON: return "power-on";
    case ESP_RST_EXT: return "external";
    case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "panic";
    case ESP_RST_INT_WDT: return "int-wdt";
    case ESP_RST_TASK_WDT: return "task-wdt";
    case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "deep-sleep";
    case ESP_RST_BROWNOUT: return "brownout";
    default: return "other";
  }
}
void addUsage(JsonDocument& d) {
  d["uptimeMs"]=millis();
  d["freeHeap"]=ESP.getFreeHeap();
  d["minFreeHeap"]=ESP.getMinFreeHeap();
  d["heapSize"]=ESP.getHeapSize();
  d["largestAlloc"]=ESP.getMaxAllocHeap();
  d["fps"]=usageFpsTenths/10.0f;
  d["renderMs"]=usageRenderTenths/10.0f;
  // Active loop wall-time excludes delay(1), but includes preemption by radio tasks.
  // This is NOT total dual-core CPU utilization.
  d["loopActivePct"]=usageLoopTenths/10.0f;
  d["firmwareBytes"]=ESP.getSketchSize();
  d["flashBytes"]=ESP.getFlashChipSize();
  d["resetReason"]=resetReasonName();
}
void bleReply(bool ok,const char* message) {
  if(!bleStatus)return;
  JsonDocument d;
  d["ok"]=ok;
  if(message&&*message)d["message"]=message;
  d["face"]=face;d["color"]=color;d["accent"]=accent;d["brightness"]=brightness;
  d["overlay"]=overlayName(overlayMode);d["overlaySpeed"]=overlaySpeed;
  d["overlayIntensity"]=overlayIntensity;d["mouthStyle"]=mouthStyle;
  d["mouthWidth"]=mouthWidth;d["mouthThickness"]=mouthThickness;
  d["activeFace"]=reacting?"boop":face.c_str();
  String payload;serializeJson(d,payload);
  // NimBLE's templated setValue(const char*) stores pointer bytes, not text.
  bleStatus->setValue(reinterpret_cast<const uint8_t*>(payload.c_str()),payload.length());
  bleStatus->notify();
}
void fillBleCatalog() {
  JsonDocument d;
  d["version"]=1;
  JsonArray moods=d["moods"].to<JsonArray>();
  for(int i=0;i<8;++i)moods.add(names[i]);
  JsonArray overlays=d["overlays"].to<JsonArray>();
  for(int i=0;i<9;++i)overlays.add(overlayName(i));
  JsonArray mouths=d["mouthStyles"].to<JsonArray>();
  for(const char* name:{"Visor","Fangs","Slit","Legacy"})mouths.add(name);
  String payload;serializeJson(d,payload);
  bleCatalog->setValue(reinterpret_cast<const uint8_t*>(payload.c_str()),payload.length());
}
class BleUsageCallbacks : public NimBLECharacteristicCallbacks {
  void onRead(NimBLECharacteristic* characteristic) override {
    JsonDocument d;
    addUsage(d);
    String payload;serializeJson(d,payload);
    characteristic->setValue(reinterpret_cast<const uint8_t*>(payload.c_str()),payload.length());
  }
};
class BleControlCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* characteristic) override {
    std::string value=characteristic->getValue();
    if(value.empty()||value.size()>=sizeof bleCommand) {
      bleReply(false,"BLE patch must be 1-1023 bytes");return;
    }
    portENTER_CRITICAL(&bleCommandMux);
    memcpy(bleCommand,value.data(),value.size());
    bleCommand[value.size()]='\0';
    bleCommandPending=true;
    portEXIT_CRITICAL(&bleCommandMux);
  }
};
class BleServerEvents : public NimBLEServerCallbacks {
  void onDisconnect(NimBLEServer*) override {
    NimBLEDevice::getAdvertising()->start();
  }
};
void startBleControls() {
  NimBLEDevice::init("MuzzleMotion");
  NimBLEDevice::setMTU(256);
  NimBLEServer* device=NimBLEDevice::createServer();
  device->setCallbacks(new BleServerEvents());
  NimBLEService* service=device->createService(BLE_SERVICE_UUID);
  bleControl=service->createCharacteristic(BLE_CONTROL_UUID,NIMBLE_PROPERTY::WRITE);
  bleStatus=service->createCharacteristic(BLE_STATUS_UUID,
                                           NIMBLE_PROPERTY::READ|NIMBLE_PROPERTY::NOTIFY);
  bleCatalog=service->createCharacteristic(BLE_CATALOG_UUID,NIMBLE_PROPERTY::READ);
  bleUsage=service->createCharacteristic(BLE_USAGE_UUID,NIMBLE_PROPERTY::READ);
  bleControl->setCallbacks(new BleControlCallbacks());
  bleUsage->setCallbacks(new BleUsageCallbacks());
  fillBleCatalog();
  service->start();
  bleReply(true,"Ready");
  NimBLEAdvertising* advertising=NimBLEDevice::getAdvertising();
  advertising->setName("MuzzleMotion");
  advertising->addServiceUUID(BLE_SERVICE_UUID);
  // The 128-bit UUID fills the advertisement; keep the full name in scan response.
  advertising->setScanResponse(true);
  advertising->start();
}
void startHotspot() {
  if (apActive) return;
  WiFi.mode(stationSsid.length() ? WIFI_AP_STA : WIFI_AP);
  apActive = WiFi.softAP(apName.c_str(), apPassword.c_str());
  if (apActive)
    Serial.printf("Recovery hotspot: %s  Password: %s  URL: http://%s/\n",
                  apName.c_str(), apPassword.c_str(), WiFi.softAPIP().toString().c_str());
  else Serial.println("Recovery hotspot failed to start");
}
void beginStation(uint32_t now) {
  if (stationSsid.isEmpty()) return;
  startHotspot(); // keep a recovery route during each connection attempt
  WiFi.disconnect(false, false);
  WiFi.begin(stationSsid.c_str(), stationPassword.c_str());
  stationTrying = true;
  stationStarted = now;
  Serial.printf("Connecting to saved Wi-Fi: %s\n", stationSsid.c_str());
}
void manageNetwork(uint32_t now) {
  if (networkForgetPending && now - networkApplyAt >= 600) {
    networkForgetPending = false;
    WiFi.disconnect(false, false);
    WiFi.mode(WIFI_AP);
    apActive = false;
    startHotspot();
  }
  if (networkForgetPending) return; // let the HTTP response reach the old LAN first
  if (networkPending && now - networkApplyAt >= 600) {
    networkPending = false;
    beginStation(now);
  }
  if (stationSsid.isEmpty()) {
    if (!apActive) startHotspot();
    return;
  }
  if (WiFi.status() == WL_CONNECTED) {
    if (stationTrying || apActive) {
      stationTrying = false;
      if (apActive) {
        WiFi.softAPdisconnect(true);
        apActive = false;
      }
      WiFi.mode(WIFI_STA);
      Serial.printf("Joined Wi-Fi: %s  URL: http://%s/\n",
                    stationSsid.c_str(), WiFi.localIP().toString().c_str());
    }
  } else if (stationTrying && now - stationStarted >= 10000) {
    stationTrying = false;
    WiFi.disconnect(false, false);
    nextStationAttempt = now + 30000;
    startHotspot();
    Serial.println("Wi-Fi connection timed out; recovery hotspot remains available");
  } else if (!stationTrying && !networkPending) {
    startHotspot();
    if ((int32_t)(now - nextStationAttempt) >= 0) {
      nextStationAttempt = now + 30000;
      beginStation(now);
    }
  }
}

bool validFace(const String& s) {
  if (s == "studio" && !studioCompatible()) return false;
  for (auto n : names) if (s == n) return true;
  return false;
}
int moodIndex(const String& name) {
  if (name == "follow") return -1;
  for (int i = 0; i < 8; ++i) if (name == names[i]) return i;
  return -2;
}
const char* moodName(int index) { return index < 0 ? "follow" : names[index]; }
bool hexColor(const String& s) {
  if (s.length() != 6) return false;
  for (char c : s) if (!isxdigit((unsigned char)c)) return false;
  return true;
}
CRGB rgb(const String& s) { return CRGB(strtoul(s.c_str(), nullptr, 16)); }
void point(int x, int y, CRGB c) { if (x >= 0 && x < width() && y >= 0 && y < H) pixels[y * width() + x] = c; }
void overlayPoint(int x, int y, CRGB color, uint8_t alpha) {
  alpha = (uint16_t)alpha * overlayIntensity / 100;
  if (alpha && x >= 0 && x < width() && y >= 0 && y < H)
    pixels[y * width() + x] = blend(pixels[y * width() + x], color, alpha);
}
const char* overlayName(int mode) {
  const char* const names[] = {"none", "rain", "scanline", "sparkles", "embers",
                               "blush", "energy", "electric", "circuit"};
  return mode >= 0 && mode < 9 ? names[mode] : "none";
}
int overlayIndex(const String& name) {
  for (int i = 0; i < 9; ++i) if (name == overlayName(i)) return i;
  return -1;
}
void resetOverlay() {
  overlayClockMs = 0;
  if (overlayMode == 1) rain.reset(width(), esp_random());
  else if (overlayMode == 2) scanline.reset();
  else if (overlayMode == 3 || overlayMode == 4)
    particles.reset(width(), H, esp_random(),
      overlayMode == 3 ? facefx::LightParticles::Sparkles : facefx::LightParticles::Embers);
}
bool moodCyclePaused() {
  return blackout || diagnostic != "none" || textActive || reacting || moodIndex(face)<0;
}
void cycleState(JsonDocument& d) {
  d["autoMood"]=moodCycleSettings.enabled;
  d["moodMinSeconds"]=moodCycleSettings.minSeconds;
  d["moodMaxSeconds"]=moodCycleSettings.maxSeconds;
  d["moodAvoidRepeat"]=moodCycleSettings.avoidRepeat;
  JsonArray weights=d["moodWeights"].to<JsonArray>();
  for(int i=0;i<8;++i)weights.add(moodCycleSettings.weights[i]);
  d["moodPaused"]=moodCyclePaused();
  d["moodRemainingMs"]=moodCycle.remainingMs();
}
facefx::Color floatColor(const String& value) {
  CRGB c = rgb(value);
  return facefx::Color(c.r, c.g, c.b);
}

// All timing uses elapsed unsigned milliseconds so millis() wraparound is safe.
void triggerBoop(uint32_t now) {
  if (!reactions || blackout || diagnostic != "none" ||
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
  int w = width(), n = count();
  uint32_t elapsed=now-simulationAt;
  float dt = facefx::clamp(elapsed / 1000.0f, 0, 0.1f);
  simulationAt = now;
  int nextMood=moodCycle.advance(elapsed,moodCycleSettings,moodIndex(face),moodCyclePaused());
  if(nextMood>=0)face=names[nextMood];
  // Hidden scenes need no expensive geometry/AA/audio capture. The timer pauses.
  if (blackout || diagnostic != "none") {
    fill_solid(pixels, n, CRGB::Black);
    if(blackout)return;
    if(diagnostic=="corners") {
      point(0,0,CRGB::Red);point(w-1,0,CRGB::Green);
      point(0,H-1,CRGB::Blue);point(w-1,H-1,CRGB::White);
    } else if(diagnostic=="chase") {
      int i=(now/150)%n;point(i%w,i/w,CRGB::Red);
    } else if(diagnostic=="rgb") {
      fill_solid(pixels,n,(now/750)%3==0?CRGB::Red:(now/750)%3==1?CRGB::Green:CRGB::Blue);
    }
    return;
  }
  eyesClockMs += dt * speed * eyeSpeed / 10.0f;
  mouthClockMs += dt * speed * mouthSpeed / 10.0f;
  if (studioLoaded) {
    if (studioProject.loop) {
      if (eyesClockMs > 120000) eyesClockMs = fmodf(eyesClockMs,studioProject.duration);
      if (mouthClockMs > 120000) mouthClockMs = fmodf(mouthClockMs,studioProject.duration);
    } else {
      eyesClockMs=fminf(eyesClockMs,studioProject.duration);
      mouthClockMs=fminf(mouthClockMs,studioProject.duration);
    }
  }
  bool booped = reacting && now - reactionStart < (uint32_t)boopDurationMs;
  facefx::Mood mood = facefx::Neutral;
  for (int i = 0; i < 8; ++i) if (face == names[i]) mood = (facefx::Mood)i;
  facefx::Mood eyeMood = eyePreset >= 0 ? (facefx::Mood)eyePreset : mood;
  facefx::Mood mouthMood = mouthPreset >= 0 ? (facefx::Mood)mouthPreset : mood;
  float sculptPose[facefx::ParameterCount] = {
    liveExpression.eyeOpen / 100.0f, liveExpression.curve / 100.0f,
    liveExpression.tilt / 100.0f, liveExpression.jawOpen / 100.0f,
    0, 0, 0.35f, 1.0f - liveExpression.wing / 100.0f
  };
  float wing = face == "sculpt" ? liveExpression.wing / 100.0f : 0.5f;
  float jag = face == "sculpt" ? liveExpression.jag / 100.0f : 0.65f;
  simulation.setStyle(wing,jag);
  mouthSimulation.setStyle(wing,jag);
  simulation.update(dt, eyeMood, speed * eyeSpeed / 10000.0f, blink,
                    autoLook, lookX, lookY, transitionMs,
                    eyePreset < 0 && face == "sculpt" ? sculptPose : nullptr);
  if(eyePreset==mouthPreset && eyeSpeed==mouthSpeed)mouthSimulation=simulation;
  else mouthSimulation.update(dt, mouthMood, speed * mouthSpeed / 10000.0f, blink,
                         autoLook, lookX, lookY, transitionMs,
                         mouthPreset < 0 && face == "sculpt" ? sculptPose : nullptr);
  simulation.setHeartEyes(booped);
  mouthSimulation.setMouthStyle(mouthStyle,mouthWidth/100.0f,mouthThickness/100.0f);
  float colorBlend = transitionMs == 0 ? 1 : 1 - expf(-dt * 3000 / transitionMs);
  smoothPrimary = facefx::mix(smoothPrimary, floatColor(color), colorBlend);
  smoothAccent = facefx::mix(smoothAccent, floatColor(accent), colorBlend);
  // Text is a tool with its own speed, independent of face simulation. Pause while hidden.
  if (textActive && !blackout && diagnostic == "none" && !booped) {
    textPosition -= dt * textSpeed;
    if (textPosition < -(int)message.length() * 6) {
      if (textRepeat) textPosition = w;
      else textActive = false;
    }
  }
  int scene = !booped && face == "custom" ? 1 : 0;
  if (scene != lastScene) {
    memcpy(transitionFrame, sceneFrame, sizeof sceneFrame);
    sceneMix = 0;
    lastScene = scene;
  }
  sceneMix = transitionMs == 0 ? 1 : facefx::clamp(sceneMix + dt * 1000 / transitionMs);
  float fade = sceneMix * sceneMix * (3 - 2 * sceneMix);
  if (studioLoaded && face == "studio") {
    facefx::studio::prepare(studioProject,studioFrame,eyesClockMs,mouthClockMs);
    if(booped)studioFrame.eyesEnabled=false;
  }
  bool studioScene=face=="studio"&&studioLoaded;
  bool procedural=scene!=1&&(!studioScene||booped);
  facefx::PreparedColumn column;
  for (int x = 0; x < w; ++x) {
    if(procedural)column.prepare(simulation,mouthSimulation,x,w,H,
      smoothPrimary,smoothAccent,multicolor,aaMode!=0,panels==2?0:layout);
    for (int y = 0; y < H; ++y) {
      int i = y * w + x;
      facefx::Color c;
      if (scene == 1) c = facefx::Color(custom[i].r, custom[i].g, custom[i].b);
      else if (studioScene) {
        float visorX=(x+0.5f)*(panels==1&&layout?16.0f:32.0f)/w+
                     (panels==1&&layout==2?16.0f:0.0f);
        uint32_t rgb=facefx::studio::pixel(studioFrame,visorX,(y+0.5f)*16.0f/H);
        c=facefx::Color((rgb>>16)&255,(rgb>>8)&255,rgb&255);
        if(booped) {
          c=column.pixel(y,true);
          if(studioFrame.mouthEnabled&&facefx::studio::inside(studioFrame.path[2],visorX,(y+0.5f)*16/H))
            c=facefx::Color((rgb>>16)&255,(rgb>>8)&255,rgb&255);
        }
      } else c = column.pixel(y);
      if (scene != 1) {
        c = facefx::antialias(c, aaMode, aaThreshold / 100.0f);
        if(shader)c = facefx::effect(c, x, y, now, shader);
      }
      if(fade<1) {
        facefx::Color before(transitionFrame[i].r, transitionFrame[i].g, transitionFrame[i].b);
        c = facefx::mix(before, c, fade);
      }
      sceneFrame[i] = CRGB((uint8_t)c.r, (uint8_t)c.g, (uint8_t)c.b);
    }
  }
  memcpy(pixels, sceneFrame, n * sizeof(CRGB));
  // Effects are a bounded procedural pass, with their own clock. Text and
  // audio then draw over them; diagnostics/blackout remain higher priority.
  if (overlayMode == 1) {
    rain.advance((uint32_t)(dt * 1000 * overlaySpeed / 100), H);
    for (int y = 0; y < H; ++y) for (int x = 0; x < w; ++x) {
      uint8_t alpha = rain.strength(x,y);
      overlayPoint(x,y,alpha>200?CRGB(170,255,190):CRGB(0,190,75),alpha);
    }
  } else if (overlayMode == 2) {
    scanline.advance((uint32_t)(dt * 1000 * overlaySpeed / 100), H);
    for (int y = 0; y < H; ++y) {
      uint8_t alpha = scanline.strength(y, H);
      if (alpha) for (int x = 0; x < w; ++x)
        overlayPoint(x, y, CRGB(60, 180, 255), alpha);
    }
  } else if (overlayMode == 3 || overlayMode == 4) {
    particles.advance((uint32_t)(dt * 1000 * overlaySpeed / 100));
    bool sparkle = overlayMode == 3;
    for (int i = 0; i < facefx::LightParticles::Count; ++i) {
      int x = particles.x(i), y = particles.y(i);
      uint8_t alpha = particles.strength(i);
      CRGB color = sparkle ? CRGB(255, 220, 255) : CRGB(255, 100, 18);
      overlayPoint(x, y, color, alpha);
      if (alpha > 80) {
        CRGB halo = sparkle ? CRGB(130, 55, 220) : CRGB(180, 35, 0);
        uint8_t dim = alpha / 5;
        overlayPoint(x - 1, y, halo, dim);
        overlayPoint(x + 1, y, halo, dim);
        overlayPoint(x, y - 1, halo, dim);
        overlayPoint(x, y + 1, halo, dim);
      }
    }
  }
  overlayClockMs=(overlayClockMs+(uint32_t)(dt*1000*overlaySpeed/100))%240000;
  if(overlayMode>=5 || (booped&&boopBlush)) {
    for(int y=0;y<H;++y)for(int x=0;x<w;++x) {
      float px=(x+0.5f)*(panels==1&&layout?16.0f:32.0f)/w+
               (panels==1&&layout==2?16:0);
      float py=(y+0.5f)*16/H;
      if(overlayMode>=5) {
        facefx::OverlayInk ink=facefx::visorOverlay(overlayMode,px,py,overlayClockMs);
        if(overlayMode==5&&booped&&boopBlush)
          pixels[y*w+x]=blend(pixels[y*w+x],CRGB(ink.r,ink.g,ink.b),ink.alpha);
        else overlayPoint(x,y,CRGB(ink.r,ink.g,ink.b),ink.alpha);
      }
      if(booped&&boopBlush&&overlayMode!=5) {
        facefx::OverlayInk ink=facefx::visorOverlay(5,px,py,overlayClockMs);
        // Reaction blush has its own toggle and remains visible with overlay opacity at zero.
        if(ink.alpha)pixels[y*w+x]=blend(pixels[y*w+x],CRGB(ink.r,ink.g,ink.b),ink.alpha);
      }
    }
  }
  if (textActive && !booped) {
    for (int y = 0; y < H; ++y) for (int x = 0; x < w; ++x) {
      float coverage = textfx::coverage(message.c_str(), message.length(), x,
                                         y - (H - 7) / 2, textPosition, aaMode != 0);
      if (coverage <= 0) continue;
      facefx::Color ink = multicolor ?
        facefx::mix(smoothPrimary, smoothAccent, float(x) / (w-1)) : smoothPrimary;
      ink = facefx::effect(ink,x,y,now,shader);
      pixels[y*w+x] = blend(pixels[y*w+x],
                            CRGB((uint8_t)ink.r,(uint8_t)ink.g,(uint8_t)ink.b),
                            (uint8_t)(facefx::clamp(coverage) * 255));
    }
  }
  if (audioMode != 0) {
    uint8_t fresh[audiofx::Bands] = {};
    if (audioMode == 1) {
      // Demo shows a static frequency profile, not a fake travelling wave.
      for (int b = 0; b < audiofx::Bands; ++b)
        fresh[b] = demoLevel * (audiofx::Bands - b) / audiofx::Bands;
    } else if (audioMode == 2) {
      int16_t ordered[audiofx::Samples];
      uint32_t captureAt = micros();
      // Capture one uninterrupted window; collecting short bursts over
      // multiple frames would produce false frequencies at the gaps.
      for (int i = 0; i < audiofx::Samples; ++i) {
        float sample = analogRead(34);
        micBaseline += (sample - micBaseline) * 0.005f;
        ordered[i] =
            (int16_t)constrain((int)((sample - micBaseline) * 16), -32768, 32767);
        delayMicroseconds(100);
      }
      float sampleRate = audiofx::Samples * 1000000.0f / fmaxf(1, micros() - captureAt);
      audiofx::spectrum(ordered, sampleRate, fresh);
    } else if (audioMode == 4 && now - phonePacketAt < 500) {
      memcpy(fresh, phoneBands, sizeof fresh);
    }
    audioLevel = 0;
    for (int b = 0; b < audiofx::Bands; ++b) {
      currentBands[b] = audiofx::tuneBand(fresh[b], currentBands[b], b,
                                         sensitivity, bassBoost, smoothing);
      audioLevel = fmaxf(audioLevel, currentBands[b] / 100.0f);
    }
    for (int x = 0; x < w; ++x) {
      int band = x * audiofx::Bands / w;
      int bar = (currentBands[band] * (H / 2) + 99) / 100;
      for (int j = 0; j < bar; ++j) {
        CRGB c = j < 4 ? CRGB(30, 220, 240) : CRGB(255, 80, 140);
        if (barPlacement == 0 || barPlacement == 2) point(x, H - 1 - j, c);
        if (barPlacement == 1 || barPlacement == 2) point(x, j, c);
      }
    }
  } else { audioLevel = 0; memset(currentBands, 0, sizeof currentBands); }
  // Reveal from the center on boot or explicit replay. Diagnostics override this.
  if (now - startupAt < 1300) {
    float progress = facefx::clamp((now - startupAt) / 1300.0f);
    for (int y = 0; y < H; ++y) for (int x = 0; x < w; ++x)
      if (fabsf(x + 0.5f - w / 2.0f) > progress * w / 2.0f ||
           fabsf(y + 0.5f - H / 2.0f) > progress * H / 2.0f) pixels[y * w + x] = CRGB::Black;
  }
}

void state() {
  JsonDocument d;
  d["face"] = face; d["color"] = color; d["brightness"] = brightness;
  d["speed"] = speed; d["blink"] = blink; d["blackout"] = blackout;
  d["reactions"] = reactions;
  d["accent"] = accent; d["multicolor"] = multicolor; d["antialias"] = antialias;
  d["mirrorX"] = mirrorX;
  d["panels"] = panels; d["layout"] = layout;
  d["aaMode"] = aaMode; d["aaThreshold"] = aaThreshold;
  d["shader"] = shader; d["audioMode"] = audioMode;
  d["eyeMood"] = moodName(eyePreset); d["mouthMood"] = moodName(mouthPreset);
  d["eyeSpeed"] = eyeSpeed; d["mouthSpeed"] = mouthSpeed;
  d["overlay"] = overlayName(overlayMode);
  d["overlaySpeed"] = overlaySpeed;
  d["overlayIntensity"]=overlayIntensity;
  d["mouthStyle"]=mouthStyle;d["mouthWidth"]=mouthWidth;d["mouthThickness"]=mouthThickness;
  d["boopDurationMs"]=boopDurationMs;d["boopBlush"]=boopBlush;
  cycleState(d);
  d["demoLevel"] = demoLevel;
  d["sensitivity"] = sensitivity; d["bassBoost"] = bassBoost;
  d["smoothing"] = smoothing; d["barPlacement"] = barPlacement;
  d["expressionSlot"] = expressionSlot;
  d["eyeOpen"] = liveExpression.eyeOpen; d["eyeTilt"] = liveExpression.tilt;
  d["jawCurve"] = liveExpression.curve; d["jawOpen"] = liveExpression.jawOpen;
  d["eyeWing"] = liveExpression.wing; d["jawJag"] = liveExpression.jag;
  d["autoLook"] = autoLook; d["lookX"] = lookX; d["lookY"] = lookY;
  d["transitionMs"] = transitionMs;
  d["textActive"] = textActive; d["message"] = message;
  d["textSpeed"] = textSpeed; d["textRepeat"] = textRepeat;
  d["activeFace"] = blackout ? "blackout" :
      diagnostic != "none" ? "diagnostic" :
      reacting && millis() - reactionStart < (uint32_t)boopDurationMs ? "boop" :
      textActive ? "text" : face.c_str();
  d["diagnostic"] = diagnostic;
  d["studioLoaded"] = studioLoaded;
  d["studioCompatible"] = studioCompatible();
  String out; serializeJson(d, out); server.send(200, "application/json", out);
}
void error(const char* msg) {
  if(processingBle){bleReply(false,msg);return;}
  server.send(400, "text/plain", msg);
}
bool body(JsonDocument& d, bool array, size_t limit);
void expressionGet() {
  JsonDocument d;
  JsonArray slots = d["slots"].to<JsonArray>();
  for (int i = 0; i < 4; ++i) {
    JsonObject item = slots.add<JsonObject>();
    item["slot"] = i; item["name"] = expressions[i].name;
    item["eyeOpen"] = expressions[i].eyeOpen; item["eyeTilt"] = expressions[i].tilt;
    item["jawCurve"] = expressions[i].curve; item["jawOpen"] = expressions[i].jawOpen;
    item["eyeWing"] = expressions[i].wing; item["jawJag"] = expressions[i].jag;
  }
  String out; serializeJson(d, out); server.send(200, "application/json", out);
}
void expressionPost() {
  JsonDocument d; if (!body(d, false, 512)) return;
  JsonObject obj = d.as<JsonObject>();
  for (const char* key : {"slot", "eyeOpen", "eyeTilt", "jawCurve", "jawOpen", "eyeWing", "jawJag"})
    if (!obj[key].is<int>()) { error("Expression requires integer settings"); return; }
  if (!obj["name"].is<const char*>()) { error("Expression name required"); return; }
  int slot = d["slot"].as<int>(), open = d["eyeOpen"].as<int>(), tilt = d["eyeTilt"].as<int>();
  int curve = d["jawCurve"].as<int>(), jaw = d["jawOpen"].as<int>();
  int wing = d["eyeWing"].as<int>(), jag = d["jawJag"].as<int>();
  String name = d["name"].as<String>();
  if (slot < 0 || slot > 3 || open < 10 || open > 140 || tilt < -100 || tilt > 100 ||
      curve < -100 || curve > 100 || jaw < 0 || jaw > 100 ||
      wing < 0 || wing > 100 || jag < 0 || jag > 100 ||
      name.isEmpty() || name.length() > 16) { error("Invalid expression preset"); return; }
  for (unsigned char c : name) if (c < 32 || c > 126) { error("Use a printable ASCII name"); return; }
  Expression next = {};
  name.toCharArray(next.name, sizeof next.name);
  next.eyeOpen = open; next.tilt = tilt; next.curve = curve;
  next.jawOpen = jaw; next.wing = wing; next.jag = jag;
  char key[8]; snprintf(key, sizeof key, "expr%d", slot);
  if (prefs.putBytes(key, &next, sizeof next) != sizeof next) {
    server.send(500, "text/plain", "Could not save preset"); return;
  }
  expressions[slot] = next;
  if (slot == expressionSlot) { liveExpression = next; dirty = true; }
  // A saved startup face must follow edits to its preset even if Save startup
  // settings was pressed before the preset was updated.
  if (slot == prefs.getInt("exprSlot", 0))
    prefs.putBytes("liveExpr", &next, sizeof next);
  expressionGet();
}
void networkGet() {
  JsonDocument d;
  d["ssid"] = stationSsid;
  d["mode"] = networkPending || stationTrying ? "connecting" :
              WiFi.status() == WL_CONNECTED ? "station" : "hotspot";
  d["ip"] = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() :
            WiFi.softAPIP().toString();
  d["hotspot"] = apActive ? apName : "";
  d["bluetooth"] = "BLE controls";
  String out; serializeJson(d, out); server.send(200, "application/json", out);
}
void networkPost() {
  JsonDocument d; if (!body(d, false, 1024)) return;
  JsonObject obj = d.as<JsonObject>();
  if (!obj["forget"].isUnbound()) {
    if (!obj["forget"].is<bool>() || !d["forget"].as<bool>()) { error("Invalid forget option"); return; }
    stationSsid = ""; stationPassword = "";
    prefs.remove("wifiSsid"); prefs.remove("wifiPass");
    stationTrying = networkPending = false;
    networkForgetPending = true; networkApplyAt = millis();
    networkGet(); return;
  }
  if (!obj["ssid"].is<const char*>() || !obj["password"].is<const char*>()) {
    error("SSID and password are required"); return;
  }
  String ssid = d["ssid"].as<String>(), password = d["password"].as<String>();
  if (ssid.length() < 1 || ssid.length() > 32 ||
      !(password.isEmpty() || (password.length() >= 8 && password.length() <= 63)) ||
      ssid.indexOf('\n') >= 0 || ssid.indexOf('\r') >= 0) {
    error("Use a 1-32 byte SSID and an empty or 8-63 character password"); return;
  }
  if (prefs.putString("wifiSsid", ssid) == 0 ||
      prefs.putString("wifiPass", password) != password.length()) {
    server.send(500, "text/plain", "Could not save network credentials"); return;
  }
  stationSsid = ssid; stationPassword = password;
  networkPending = true; networkForgetPending = false; networkApplyAt = millis();
  networkGet();
}
bool body(JsonDocument& d, bool array = false, size_t limit = 1024) {
  if (server.arg("plain").length() > limit || deserializeJson(d, server.arg("plain")) ||
      (array ? !d.is<JsonArray>() : !d.is<JsonObject>())) { error("Invalid JSON"); return false; }
  return true;
}
void studioGet() {
  if (!studioLoaded) { server.send(404,"text/plain","No Studio project uploaded"); return; }
  JsonDocument d;
  facefx::studio::writeJson(d,studioProject);
  String out; serializeJson(d,out);server.send(200,"application/json",out);
}
void studioPost() {
  JsonDocument d;
  if (!body(d,false,8192)) return;
  StoredStudio stored = {};
  if (!facefx::studio::readJson(d,stored.project,studioProfile())) {
    error("Invalid Studio v2 project, profile, keyframes or geometry"); return;
  }
  stored.magic=STUDIO_MAGIC;
  stored.checksum=studioChecksum(stored.project);
  File file=LittleFS.open("/studio.tmp","w");
  if (!file || file.write((const uint8_t*)&stored,sizeof stored)!=sizeof stored) {
    if (file) file.close();
    LittleFS.remove("/studio.tmp");
    server.send(500,"text/plain","Could not store Studio project");return;
  }
  file.close();
  if (!LittleFS.rename("/studio.tmp","/studio.bin")) {
    LittleFS.remove("/studio.tmp");
    server.send(500,"text/plain","Could not replace Studio project");return;
  }
  studioProject=stored.project;studioLoaded=true;
  eyesClockMs=mouthClockMs=0;
  // Uploading stages a project; selecting "studio" is a separate action.
  studioGet();
}
void studioDelete() {
  if(LittleFS.exists("/studio.bin")&&!LittleFS.remove("/studio.bin")) {
    server.send(500,"text/plain","Could not remove Studio project");return;
  }
  studioLoaded=false;
  if(face=="studio"){face="happy";moodCycle.restart(moodCycleSettings);}
  eyesClockMs=mouthClockMs=0;
  dirty=true;state();
}
void audioPost() {
  if (audioMode != 4) {
    server.send(409, "text/plain", "Select phone mic audio mode first"); return;
  }
  JsonDocument d; if (!body(d, true, 128)) return;
  if (d.size() != audiofx::Bands) { error("Expected 16 frequency bands"); return; }
  uint8_t staged[audiofx::Bands];
  int i = 0;
  for (JsonVariant value : d.as<JsonArray>()) {
    if (!value.is<int>() || value.as<int>() < 0 || value.as<int>() > 100) {
      error("Bands must be integers from 0 to 100"); return;
    }
    staged[i++] = value.as<int>();
  }
  memcpy(phoneBands, staged, sizeof phoneBands);
  phonePacketAt = millis();
  server.send(200, "application/json", "{\"ok\":true}");
}
void update() {
  JsonDocument d;
  if(processingBle) {
    if(deserializeJson(d,bleCurrentCommand)){error("Invalid JSON patch");return;}
    if(!d.is<JsonObject>()){error("Expected settings object");return;}
  } else if (!body(d,false,2048)) return;
  // Reject wrong types before applying anything; malformed patches are atomic.
  JsonObject object = d.as<JsonObject>();
  for (const char* key : {"face", "color", "accent", "eyeMood", "mouthMood", "overlay"})
    if (!object[key].isUnbound() && !object[key].is<const char*>()) { error("Expected string"); return; }
  for (const char* key : {"brightness", "speed", "transitionMs", "panels", "layout",
                          "aaMode", "aaThreshold", "shader", "audioMode", "demoLevel",
                          "sensitivity", "bassBoost", "smoothing", "barPlacement",
                          "expressionSlot", "eyeOpen", "eyeTilt", "jawCurve", "jawOpen", "eyeWing", "jawJag",
                          "eyeSpeed", "mouthSpeed", "overlaySpeed", "overlayIntensity",
                          "mouthStyle", "mouthWidth", "mouthThickness", "boopDurationMs",
                          "moodMinSeconds", "moodMaxSeconds"})
    if (!object[key].isUnbound() && !object[key].is<int>()) { error("Expected integer"); return; }
  for (const char* key : {"blink", "blackout", "reactions", "autoLook", "multicolor", "antialias", "mirrorX",
                          "autoMood", "moodAvoidRepeat", "boopBlush", "boopNow"})
    if (!object[key].isUnbound() && !object[key].is<bool>()) { error("Expected boolean"); return; }
  for (const char* key : {"lookX", "lookY"})
    if (!object[key].isUnbound() && !object[key].is<float>()) { error("Expected number"); return; }
  String f = d["face"] | face, c = d["color"] | color, a = d["accent"] | accent;
  int b = d["brightness"] | brightness, s = d["speed"] | speed;
  int t = d["transitionMs"] | transitionMs;
  int nextPanels = d["panels"] | panels, nextLayout = d["layout"] | layout;
  int nextAA = d["aaMode"] | aaMode, nextThreshold = d["aaThreshold"] | aaThreshold;
  int nextShader = d["shader"] | shader, nextAudio = d["audioMode"] | audioMode;
  int nextDemo = d["demoLevel"] | demoLevel;
  int nextSensitivity = d["sensitivity"] | sensitivity, nextBass = d["bassBoost"] | bassBoost;
  int nextSmoothing = d["smoothing"] | smoothing, nextPlacement = d["barPlacement"] | barPlacement;
  int nextSlot = d["expressionSlot"] | expressionSlot;
  int nextEye = object["eyeMood"].isUnbound() ? eyePreset : moodIndex(d["eyeMood"].as<String>());
  int nextMouth = object["mouthMood"].isUnbound() ? mouthPreset : moodIndex(d["mouthMood"].as<String>());
  int nextEyeSpeed = d["eyeSpeed"] | eyeSpeed, nextMouthSpeed = d["mouthSpeed"] | mouthSpeed;
  String nextOverlay = d["overlay"] | overlayName(overlayMode);
  int nextOverlayMode = overlayIndex(nextOverlay);
  int nextOverlaySpeed = d["overlaySpeed"] | overlaySpeed;
  int nextIntensity=d["overlayIntensity"]|overlayIntensity;
  int nextMouthStyle=d["mouthStyle"]|mouthStyle;
  int nextWidth=d["mouthWidth"]|mouthWidth, nextThickness=d["mouthThickness"]|mouthThickness;
  int nextBoopDuration=d["boopDurationMs"]|boopDurationMs;
  int nextMin=d["moodMinSeconds"]|(int)moodCycleSettings.minSeconds;
  int nextMax=d["moodMaxSeconds"]|(int)moodCycleSettings.maxSeconds;
  if(nextMin<5||nextMax>3600||nextMin>nextMax) {error("Mood interval must be 5-3600 seconds, min <= max");return;}
  facefx::MoodCycleSettings nextCycle=moodCycleSettings;
  nextCycle.minSeconds=nextMin;nextCycle.maxSeconds=nextMax;
  nextCycle.enabled=d["autoMood"]|nextCycle.enabled;
  nextCycle.avoidRepeat=d["moodAvoidRepeat"]|nextCycle.avoidRepeat;
  if(!object["moodWeights"].isUnbound()) {
    JsonArray weights=d["moodWeights"].as<JsonArray>();
    if(weights.isNull()||weights.size()!=8){error("Expected eight mood weights");return;}
    for(int i=0;i<8;++i) {
      if(!weights[i].is<int>()||weights[i].as<int>()<0||weights[i].as<int>()>100) {
        error("Mood weights must be integers 0-100");return;
      }
      nextCycle.weights[i]=weights[i].as<int>();
    }
  }
  if(!nextCycle.valid()){error("At least one mood weight must be positive");return;}
  Expression nextExpr = nextSlot >= 0 && nextSlot < 4 && nextSlot != expressionSlot ?
                        expressions[nextSlot] : liveExpression;
  int nextOpen = d["eyeOpen"] | (int)nextExpr.eyeOpen, nextTilt = d["eyeTilt"] | (int)nextExpr.tilt;
  int nextCurve = d["jawCurve"] | (int)nextExpr.curve, nextJaw = d["jawOpen"] | (int)nextExpr.jawOpen;
  int nextWing = d["eyeWing"] | (int)nextExpr.wing, nextJag = d["jawJag"] | (int)nextExpr.jag;
  float lx = d["lookX"] | lookX, ly = d["lookY"] | lookY;
  if (!validFace(f) || (f == "studio" && nextPanels != panels) ||
      !hexColor(c) || !hexColor(a) || b < 0 || b > 100 || s < 25 || s > 300 ||
      t < 0 || t > 2000 || nextPanels < 1 || nextPanels > 2 ||
      nextLayout < 0 || nextLayout > 2 || nextAA < 0 || nextAA > 2 ||
      nextThreshold < 0 || nextThreshold > 90 || nextShader < 0 || nextShader > 3 ||
      nextAudio < 0 || nextAudio > 4 || nextAudio == 3 || nextDemo < 0 || nextDemo > 100 ||
      nextSensitivity < 25 || nextSensitivity > 300 || nextBass < 0 || nextBass > 200 ||
      nextSmoothing < 0 || nextSmoothing > 95 || nextPlacement < 0 || nextPlacement > 2 ||
      nextSlot < 0 || nextSlot > 3 || nextOpen < 10 || nextOpen > 140 ||
      nextTilt < -100 || nextTilt > 100 || nextCurve < -100 || nextCurve > 100 ||
      nextJaw < 0 || nextJaw > 100 || nextWing < 0 || nextWing > 100 ||
       nextJag < 0 || nextJag > 100 ||
       nextEye < -1 || nextMouth < -1 ||
       nextEyeSpeed < 25 || nextEyeSpeed > 300 ||
       nextMouthSpeed < 25 || nextMouthSpeed > 300 ||
        nextOverlayMode < 0 ||
        nextOverlaySpeed < 25 || nextOverlaySpeed > 300 ||
        nextIntensity<0||nextIntensity>100||nextMouthStyle<0||nextMouthStyle>3||
        nextWidth<65||nextWidth>120||nextThickness<50||nextThickness>150||
        nextBoopDuration<500||nextBoopDuration>5000||
      !isfinite(lx) || !isfinite(ly) || lx < -1 || lx > 1 || ly < -1 || ly > 1) {
    error("Invalid settings"); return;
  }
  if (!object["face"].isUnbound()) {
    reacting = false;
    textActive = false; diagnostic = "none";
  }
  bool resetCycle=!object["face"].isUnbound()||
    nextCycle.enabled!=moodCycleSettings.enabled||nextMin!=moodCycleSettings.minSeconds||
    nextMax!=moodCycleSettings.maxSeconds||!object["moodWeights"].isUnbound()||
    nextCycle.avoidRepeat!=moodCycleSettings.avoidRepeat;
  moodCycleSettings=nextCycle;
  if(resetCycle) {
    moodCycle.restart(moodCycleSettings);
    simulationAt=millis(); // don't charge time preceding an explicit restart
  }
  if (f == "studio" && face != "studio") eyesClockMs=mouthClockMs=0;
  face = f; color = c; brightness = b; speed = s;
  bool resized = nextPanels != panels;
  if (resized) {
    panels = nextPanels; display.setPanels(panels);
    memset(sceneFrame, 0, sizeof sceneFrame);
    memset(transitionFrame, 0, sizeof transitionFrame);
    textPosition = width();
  }
  layout = nextLayout; aaMode = nextAA; aaThreshold = nextThreshold;
  shader = nextShader; audioMode = nextAudio; demoLevel = nextDemo;
  eyePreset = nextEye; mouthPreset = nextMouth;
  eyeSpeed = nextEyeSpeed; mouthSpeed = nextMouthSpeed;
  bool resetEffect = nextOverlayMode != overlayMode || resized;
  overlayMode = nextOverlayMode;
  if (resetEffect) resetOverlay();
  overlaySpeed = nextOverlaySpeed;
  overlayIntensity=nextIntensity;
  mouthStyle=nextMouthStyle;mouthWidth=nextWidth;mouthThickness=nextThickness;
  boopDurationMs=nextBoopDuration;boopBlush=d["boopBlush"]|boopBlush;
  sensitivity = nextSensitivity; bassBoost = nextBass;
  smoothing = nextSmoothing; barPlacement = nextPlacement;
  expressionSlot = nextSlot;
  nextExpr.eyeOpen = nextOpen; nextExpr.tilt = nextTilt; nextExpr.curve = nextCurve;
  nextExpr.jawOpen = nextJaw; nextExpr.wing = nextWing; nextExpr.jag = nextJag;
  liveExpression = nextExpr;
  antialias = aaMode != 0;
  accent = a; transitionMs = t; lookX = lx; lookY = ly;
  autoLook = d["autoLook"] | autoLook; multicolor = d["multicolor"] | multicolor;
  if (!object["antialias"].isUnbound() && object["aaMode"].isUnbound())
    aaMode = (d["antialias"] | true) ? 1 : 0;
  antialias = aaMode != 0;
  mirrorX = d["mirrorX"] | mirrorX;
  display.setMirrorX(mirrorX);
  blink = d["blink"] | blink; blackout = d["blackout"] | blackout;
  reactions = d["reactions"] | reactions;
  if (blackout || !reactions) reacting = false;
  bool boopRequested=d["boopNow"]|false;
  if(boopRequested) {
    // BLE manual boops bypass the sensor cooldown; Wi-Fi state patches stay unchanged.
    if(processingBle)boopSeen=false;
    triggerBoop(millis());
  }
  dirty = true;
  if(processingBle)bleReply(!boopRequested||reacting,
                            boopRequested?(reacting?"Boop":
                              !reactions?"Reactions off":blackout?"Blackout":"Diagnostics"):"Updated");
  else state();
}
void save() {
  prefs.putString("face", face); prefs.putString("color", color);
  prefs.putInt("brightness", brightness); prefs.putInt("speed", speed);
  prefs.putBool("blink", blink); prefs.putBool("reactions", reactions);
  prefs.putString("accent", accent); prefs.putBool("multi", multicolor);
  prefs.putBool("aa", antialias); prefs.putBool("autoLook", autoLook);
  prefs.putBool("mirrorX", mirrorX);
  prefs.putInt("panels", panels); prefs.putInt("layout", layout);
  prefs.putInt("aaMode", aaMode); prefs.putInt("aaThreshold", aaThreshold);
  prefs.putInt("shader", shader); prefs.putInt("audioMode", audioMode);
  prefs.putInt("eyeMood",eyePreset); prefs.putInt("mouthMood",mouthPreset);
  prefs.putInt("eyeRate",eyeSpeed); prefs.putInt("mouthRate",mouthSpeed);
  prefs.putInt("overlay",overlayMode); prefs.putInt("overlayRate",overlaySpeed);
  prefs.putInt("overlayAlpha",overlayIntensity);
  prefs.putInt("mouthStyle",mouthStyle);prefs.putInt("mouthWidth",mouthWidth);
  prefs.putInt("mouthThick",mouthThickness);
  prefs.putInt("boopMs",boopDurationMs);prefs.putBool("boopBlush",boopBlush);
  prefs.putBool("autoMood",moodCycleSettings.enabled);
  prefs.putBool("moodNoRepeat",moodCycleSettings.avoidRepeat);
  prefs.putInt("moodMin",moodCycleSettings.minSeconds);prefs.putInt("moodMax",moodCycleSettings.maxSeconds);
  prefs.putBytes("moodWeights",moodCycleSettings.weights,sizeof moodCycleSettings.weights);
  prefs.putInt("demoLevel", demoLevel);
  prefs.putInt("sensitivity", sensitivity); prefs.putInt("bassBoost", bassBoost);
  prefs.putInt("smoothing", smoothing); prefs.putInt("barPlace", barPlacement);
  prefs.putInt("exprSlot", expressionSlot);
  prefs.putBytes("liveExpr", &liveExpression, sizeof liveExpression);
  prefs.putString("message", message); prefs.putInt("textSpeed", textSpeed);
  prefs.putBool("textRepeat", textRepeat);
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
    textPosition = width(); diagnostic = "none"; reacting = false;
  }
  dirty = true; state();
}
void frameGet() {
  static_assert(sizeof(CRGB) == 3, "Preview requires RGB888");
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "application/octet-stream", (const char*)pixels, count() * sizeof(CRGB));
}
void customGet() {
  JsonDocument d; JsonArray a = d.to<JsonArray>();
  for (int i = 0; i < count(); ++i) {
    CRGB p = custom[i]; char h[7]; snprintf(h, sizeof h, "%02x%02x%02x", p.r, p.g, p.b); a.add(h);
  }
  String out; serializeJson(d, out); server.send(200, "application/json", out);
}
void disabledGet() {
  JsonDocument d;
  JsonArray a = d.to<JsonArray>();
  for (int i = 0; i < count(); ++i)
    if (disabledPixels[i / 8] & (1U << (i % 8))) a.add(i);
  String out; serializeJson(d, out); server.send(200, "application/json", out);
}
void disabledPost() {
  JsonDocument d;
  if (!body(d, true, MAX_COUNT * 5 + 64)) return;
  if (d.size() > count()) { error("Too many pixel indices"); return; }
  uint8_t staged[sizeof disabledPixels] = {};
  for (JsonVariant v : d.as<JsonArray>()) {
    if (!v.is<int>()) { error("Pixel indices must be integers"); return; }
    int index = v.as<int>();
    if (index < 0 || index >= count()) { error("Pixel index out of range"); return; }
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
  JsonDocument d; if (!body(d, true, MAX_COUNT * 9 + 64)) return;
  if (d.size() != count()) { error("Wrong number of colors for current panel count"); return; }
  for (JsonVariant v : d.as<JsonArray>())
    if (!v.is<const char*>() || !hexColor(v.as<String>())) { error("Invalid color"); return; }
  CRGB* staged = (CRGB*)malloc(count() * sizeof(CRGB));
  if (!staged) { server.send(503, "text/plain", "Insufficient memory for artwork"); return; }
  int i = 0;
  for (JsonVariant v : d.as<JsonArray>()) staged[i++] = rgb(v.as<String>());
  File f = LittleFS.open("/custom.tmp", "w");
  if (!f || f.write((uint8_t*)staged, count() * sizeof(CRGB)) != count() * sizeof(CRGB)) {
    if (f) f.close();
    free(staged);
    LittleFS.remove("/custom.tmp");
    server.send(500, "text/plain", "Storage failed"); return;
  }
  f.close();
  if (!LittleFS.rename("/custom.tmp", "/custom.bin")) {
    free(staged);
    server.send(500, "text/plain", "Storage failed"); return;
  }
  memcpy(custom, staged, count() * sizeof(CRGB));
  free(staged);
  face = "custom"; textActive = false; diagnostic = "none";
  reacting = false;
  blackout = false; dirty = true; state();
}
void capabilities() {
  JsonDocument d;
  d["width"] = display.width(); d["height"] = display.height(); d["driver"] = display.type();
  d["sensor"] = BOOP_PIN >= 0 ? "digital-active-low" : "not-configured";
  d["sensorPin"] = BOOP_PIN;
  d["renderer"] = "procedural-2d";
  d["maxPanels"] = 2; d["panelWidth"] = PANEL_WIDTH; d["micPin"] = 34;
  d["audioBands"] = audiofx::Bands;
  d["frameFormat"] = "rgb888"; d["textMaxLength"] = 96;
  d["studioVersion"] = 2;d["studioMaxFrames"] = facefx::studio::MaxFrames;
  d["studioMaxEyePoints"] = facefx::studio::MaxEyePoints;
  d["studioMaxMouthPoints"] = facefx::studio::MaxPoints;
  JsonArray a = d["expressions"].to<JsonArray>();
  for (auto n : names) a.add(n);
  String out; serializeJson(d, out); server.send(200, "application/json", out);
}
void status() {
  JsonDocument d;
  d["uptimeMs"] = millis(); d["freeHeap"] = ESP.getFreeHeap();
  d["fps"] = measuredFps; d["renderMs"] = renderMicros / 1000.0f;
  d["minFreeHeap"] = ESP.getMinFreeHeap();
  d["heapSize"] = ESP.getHeapSize(); d["largestAlloc"] = ESP.getMaxAllocHeap();
  d["loopActivePct"] = usageLoopTenths / 10.0f;
  d["firmwareBytes"] = ESP.getSketchSize(); d["flashBytes"] = ESP.getFlashChipSize();
  d["resetReason"] = resetReasonName();
  d["studioLoaded"] = studioLoaded;
  d["studioCompatible"] = studioCompatible();
  d["clients"] = WiFi.softAPgetStationNum();
  d["sensorActive"] = BOOP_PIN >= 0 && sensorLow;
  d["audioLevel"] = audioLevel;
  d["phoneMicActive"] = audioMode == 4 && millis() - phonePacketAt < 500;
  d["bleControls"] = true;
  d["ip"] = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() :
            WiFi.softAPIP().toString();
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
  boopSeen = false;
  triggerBoop(millis()); state();
}

void setup() {
  Serial.begin(115200);
  display.begin();
  prefs.begin("protogen", false);
  face = prefs.getString("face", "happy"); color = prefs.getString("color", "22d3ee");
  face.reserve(16); // timed mood switches reuse storage, including "surprised"
  brightness = constrain(prefs.getInt("brightness", 20), 0, 100);
  speed = constrain(prefs.getInt("speed", 100), 25, 300);
  blink = prefs.getBool("blink", true);
  reactions = prefs.getBool("reactions", true);
  accent = prefs.getString("accent", "f472b6");
  if (!hexColor(accent)) accent = "f472b6";
  multicolor = prefs.getBool("multi", true); antialias = prefs.getBool("aa", true);
  mirrorX = prefs.getBool("mirrorX", true);
  panels = constrain(prefs.getInt("panels", 1), 1, 2);
  display.setPanels(panels);
  layout = constrain(prefs.getInt("layout", 0), 0, 2);
  aaMode = constrain(prefs.getInt("aaMode", antialias ? 1 : 0), 0, 2);
  antialias = aaMode != 0;
  aaThreshold = constrain(prefs.getInt("aaThreshold", 0), 0, 90);
  shader = constrain(prefs.getInt("shader", 0), 0, 3);
  eyePreset = constrain(prefs.getInt("eyeMood", -1), -1, 7);
  mouthPreset = constrain(prefs.getInt("mouthMood", -1), -1, 7);
  eyeSpeed = constrain(prefs.getInt("eyeRate", 100), 25, 300);
  mouthSpeed = constrain(prefs.getInt("mouthRate", 100), 25, 300);
  overlayMode = constrain(prefs.getInt("overlay", 0), 0, 8);
  overlaySpeed = constrain(prefs.getInt("overlayRate", 100), 25, 300);
  overlayIntensity=constrain(prefs.getInt("overlayAlpha",100),0,100);
  mouthStyle=constrain(prefs.getInt("mouthStyle",0),0,3);
  mouthWidth=constrain(prefs.getInt("mouthWidth",100),65,120);
  mouthThickness=constrain(prefs.getInt("mouthThick",100),50,150);
  boopDurationMs=constrain(prefs.getInt("boopMs",1500),500,5000);
  boopBlush=prefs.getBool("boopBlush",true);
  moodCycleSettings.enabled=prefs.getBool("autoMood",false);
  moodCycleSettings.avoidRepeat=prefs.getBool("moodNoRepeat",true);
  moodCycleSettings.minSeconds=constrain(prefs.getInt("moodMin",15),5,3600);
  moodCycleSettings.maxSeconds=constrain(prefs.getInt("moodMax",45),5,3600);
  if(prefs.getBytesLength("moodWeights")==sizeof moodCycleSettings.weights)
    prefs.getBytes("moodWeights",moodCycleSettings.weights,sizeof moodCycleSettings.weights);
  if(!moodCycleSettings.valid())moodCycleSettings=facefx::MoodCycleSettings();
  audioMode = constrain(prefs.getInt("audioMode", 0), 0, 4);
  if(audioMode==3)audioMode=0; // retire A2DP without activating playback routing
  demoLevel = constrain(prefs.getInt("demoLevel", 0), 0, 100);
  sensitivity = constrain(prefs.getInt("sensitivity", 100), 25, 300);
  bassBoost = constrain(prefs.getInt("bassBoost", 100), 0, 200);
  smoothing = constrain(prefs.getInt("smoothing", 72), 0, 95);
  barPlacement = constrain(prefs.getInt("barPlace", 0), 0, 2);
  for (int i = 0; i < 4; ++i) {
    char key[8]; snprintf(key, sizeof key, "expr%d", i);
    Expression restored;
    if (prefs.getBytesLength(key) == sizeof restored &&
        prefs.getBytes(key, &restored, sizeof restored) == sizeof restored &&
        restored.name[16] == 0 && restored.name[0] &&
        restored.eyeOpen >= 10 && restored.eyeOpen <= 140 &&
        restored.tilt >= -100 && restored.tilt <= 100 &&
        restored.curve >= -100 && restored.curve <= 100 &&
        restored.jawOpen <= 100 && restored.wing <= 100 && restored.jag <= 100)
      expressions[i] = restored;
  }
  expressionSlot = constrain(prefs.getInt("exprSlot", 0), 0, 3);
  liveExpression = expressions[expressionSlot];
  Expression savedLive;
  if (prefs.getBytesLength("liveExpr") == sizeof savedLive &&
      prefs.getBytes("liveExpr", &savedLive, sizeof savedLive) == sizeof savedLive &&
      savedLive.name[16] == 0 && savedLive.name[0] &&
      savedLive.eyeOpen >= 10 && savedLive.eyeOpen <= 140 &&
      savedLive.tilt >= -100 && savedLive.tilt <= 100 &&
      savedLive.curve >= -100 && savedLive.curve <= 100 &&
      savedLive.jawOpen <= 100 && savedLive.wing <= 100 && savedLive.jag <= 100)
    liveExpression = savedLive;
  message = prefs.getString("message", "HELLO!");
  if (message.length() < 1 || message.length() > 96) message = "HELLO!";
  for (unsigned char c : message)
    if (c < 32 || c > 126) { message = "HELLO!"; break; }
  textSpeed = constrain(prefs.getInt("textSpeed", 12), 2, 40);
  textRepeat = prefs.getBool("textRepeat", false);
  display.setMirrorX(mirrorX);
  autoLook = prefs.getBool("autoLook", true);
  lookX = prefs.getFloat("lookX", 0); lookY = prefs.getFloat("lookY", 0);
  if (!isfinite(lookX) || fabsf(lookX) > 1) lookX = 0;
  if (!isfinite(lookY) || fabsf(lookY) > 1) lookY = 0;
  transitionMs = constrain(prefs.getInt("transition", 650), 0, 2000);
  size_t maskSize = prefs.getBytesLength("disabled");
  if (maskSize == sizeof disabledPixels || maskSize == 32)
    prefs.getBytes("disabled", disabledPixels, maskSize);
  if (!hexColor(color)) color = "22d3ee";
  fill_solid(custom, MAX_COUNT, CRGB::Black);
  if (LittleFS.begin(false)) {
    File f = LittleFS.open("/custom.bin", "r");
    if (f && (f.size() == PANEL_WIDTH * H * sizeof(CRGB) || f.size() == sizeof custom))
      f.read((uint8_t*)custom, f.size());
    if (f) f.close();
    loadStudio();
  } else Serial.println("LittleFS unavailable: upload filesystem image");
  if (!validFace(face)) face = "happy";
#if BOOP_PIN >= 0
  pinMode(BOOP_PIN, INPUT_PULLUP);
#endif
  analogReadResolution(12);
  pinMode(34, INPUT);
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
  apPassword = password;
  WiFi.mode(WIFI_AP_STA);
  apName = String("Protogen-") + WiFi.softAPmacAddress().substring(9);
  apName.replace(":", "");
  stationSsid = prefs.getString("wifiSsid", "");
  stationPassword = prefs.getString("wifiPass", "");
  if (stationSsid.length() > 32 || (stationPassword.length() != 0 &&
      (stationPassword.length() < 8 || stationPassword.length() > 63))) {
    stationSsid = ""; stationPassword = "";
  }
  startHotspot();
  if (stationSsid.length()) beginStation(millis());
  else WiFi.mode(WIFI_AP);
  uint32_t simulationSeed = esp_random();
  simulation.seed(simulationSeed);
  mouthSimulation.seed(simulationSeed);
  resetOverlay();
  moodCycle.seed(esp_random());moodCycle.restart(moodCycleSettings);
  simulationAt = millis();
  startupAt = simulationAt;
  loopActivityAt = simulationAt;
  smoothPrimary = floatColor(color); smoothAccent = floatColor(accent);
  server.on("/", HTTP_GET, []() {
    File f = LittleFS.open("/index.html", "r");
    if (!f) { server.send(503, "text/plain", "Upload LittleFS using uploadfs"); return; }
    server.streamFile(f, "text/html"); f.close();
  });
  server.on("/api/state", HTTP_GET, state);
  server.on("/api/state", HTTP_POST, update);
  server.on("/api/studio", HTTP_GET, studioGet);
  server.on("/api/studio", HTTP_POST, studioPost);
  server.on("/api/studio", HTTP_DELETE, studioDelete);
  server.on("/api/save", HTTP_POST, save);
  server.on("/api/custom", HTTP_GET, customGet);
  server.on("/api/custom", HTTP_POST, customPost);
  server.on("/api/disabled", HTTP_GET, disabledGet);
  server.on("/api/disabled", HTTP_POST, disabledPost);
  server.on("/api/capabilities", HTTP_GET, capabilities);
  server.on("/api/status", HTTP_GET, status);
  server.on("/api/network", HTTP_GET, networkGet);
  server.on("/api/network", HTTP_POST, networkPost);
  server.on("/api/audio", HTTP_POST, audioPost);
  server.on("/api/expressions", HTTP_GET, expressionGet);
  server.on("/api/expressions", HTTP_POST, expressionPost);
  server.on("/api/diagnostics", HTTP_POST, diagnostics);
  server.on("/api/boop", HTTP_POST, testBoop);
  server.on("/api/startup", HTTP_POST, []() { startupAt = millis(); dirty = true; state(); });
  server.on("/api/text", HTTP_POST, textPost);
  server.on("/api/blink", HTTP_POST, []() { simulation.blinkNow(); mouthSimulation.blinkNow(); dirty = true; state(); });
  server.on("/api/frame", HTTP_GET, frameGet);
  server.begin();
  startBleControls();
}

void loop() {
  uint32_t activeStarted=micros();
  server.handleClient();
  uint32_t now = millis();
  manageNetwork(now);
  char command[sizeof bleCommand];
  bool hasBleCommand=false;
  portENTER_CRITICAL(&bleCommandMux);
  if(bleCommandPending) {
    memcpy(command,bleCommand,sizeof command);
    bleCommandPending=false;
    hasBleCommand=true;
  }
  portEXIT_CRITICAL(&bleCommandMux);
  if(hasBleCommand) {
    bleCurrentCommand=command;
    processingBle=true;
    update();
    processingBle=false;
    bleCurrentCommand="";
  }
  // Commands may start a reaction or reset simulationAt using a newer millis().
  // Refresh before elapsed-time subtraction to avoid unsigned underflow.
  now=millis();
  readSensor(now);
  if (reacting && now - reactionStart >= (uint32_t)boopDurationMs) { reacting = false; dirty = true; }
  if (diagnostic != "none" && now - diagnosticStart >= 10000) {
    diagnostic = "none"; dirty = true;
  }
  if (dirty || now - lastFrame >= FRAME_MS) {
    dirty = false; lastFrame = now;
    uint32_t started = micros();
    render(now);
    renderMicros = micros() - started;
    usageRenderTenths=(renderMicros+50)/100;
    // The mask clips the composed face, but diagnostic patterns and blackout
    // are intentional final overrides.
    if (!blackout && diagnostic == "none")
      for (int i = 0; i < count(); ++i)
        if (disabledPixels[i / 8] & (1U << (i % 8))) pixels[i] = CRGB::Black;
    display.present(pixels, brightness * 255 / 100);
    ++frameCounter;
    if (now - fpsAt >= 1000) {
      measuredFps = frameCounter * 1000.0f / (now - fpsAt);
      usageFpsTenths=(uint32_t)(measuredFps*10+0.5f);
      frameCounter = 0; fpsAt = now;
    }
  }
  loopActiveMicros+=micros()-activeStarted;
  uint32_t activityNow=millis(), activityElapsed=activityNow-loopActivityAt;
  if(activityElapsed>=1000) {
    usageLoopTenths=(uint32_t)fminf(1000.0f,
      loopActiveMicros*1000.0f/(activityElapsed*1000.0f));
    loopActiveMicros=0;loopActivityAt=activityNow;
  }
  delay(1);
}
