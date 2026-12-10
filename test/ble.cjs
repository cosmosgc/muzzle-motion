// Static integration contract for the Android BLE controller and ESP32 GATT service.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const path=require('node:path');
const read=file=>fs.readFileSync(path.join(__dirname,'..',file),'utf8');

const firmware=read('src/main.cpp');
const platform=read('platformio.ini');
const app=read('android-mic/src/com/muzzlemotion/mic/MainActivity.java');
const manifest=read('android-mic/AndroidManifest.xml');
const build=read('android-mic/build-apk.bat');
const dashboard=read('data/index.html');
const service='89f1a4b0-32c7-4c1c-9b3e-1d6f70670000';
const control='89f1a4b0-32c7-4c1c-9b3e-1d6f70670001';
const status='89f1a4b0-32c7-4c1c-9b3e-1d6f70670002';
const catalog='89f1a4b0-32c7-4c1c-9b3e-1d6f70670003';
const usage='89f1a4b0-32c7-4c1c-9b3e-1d6f70670004';

for(const uuid of [service,control,status,catalog,usage]){
  assert(firmware.includes(uuid),`firmware UUID ${uuid}`);
  assert(app.includes(uuid),`Android UUID ${uuid}`);
}
assert.match(platform,/NimBLE-Arduino/);
assert.doesNotMatch(platform,/ESP32-A2DP/);
assert.doesNotMatch(firmware,/BluetoothA2DPSink|MuzzleMotion-Audio|syncBluetooth/);
assert.match(firmware,/NimBLEDevice::init\("MuzzleMotion"\)/);
assert.match(firmware,/advertising->addServiceUUID\(BLE_SERVICE_UUID\)/);
assert.match(firmware,/deserializeJson\(d,bleCurrentCommand\)/,
  'BLE commands use the validated shared state-patch handler');
assert.match(firmware,/onDisconnect\(NimBLEServer\*\)/,
  'advertising restarts when the phone disconnects');
assert.match(app,/startScan\(scanCallback\)/);
assert.match(app,/requestMtu\(256\)/);
assert.match(app,/\\"boopNow\\":true/);
assert.match(app,/BLUETOOTH_SCAN/);
assert.match(app,/BLUETOOTH_CONNECT/);
assert.match(firmware,/bleCatalog=service->createCharacteristic\(BLE_CATALOG_UUID,NIMBLE_PROPERTY::READ\)/);
assert.match(firmware,/bleCatalog->setValue\(reinterpret_cast<const uint8_t\*>\(payload\.c_str\(\)\),payload\.length\(\)\)/,
  'NimBLE must receive catalog bytes, not the address of a C string');
assert.match(firmware,/bleStatus->setValue\(reinterpret_cast<const uint8_t\*>\(payload\.c_str\(\)\),payload\.length\(\)\)/,
  'BLE status notifications must contain JSON bytes');
assert.match(firmware,/bleUsage->setCallbacks\(new BleUsageCallbacks\(\)\)/);
assert.match(firmware,/characteristic->setValue\(reinterpret_cast<const uint8_t\*>\(payload\.c_str\(\)\),payload\.length\(\)\)/,
  'BLE usage reads must contain JSON bytes');
for(const key of ['uptimeMs','freeHeap','minFreeHeap','heapSize','largestAlloc',
  'fps','renderMs','loopActivePct','firmwareBytes','flashBytes','resetReason']){
  assert(firmware.includes(`d["${key}"]`),`ESP32 usage ${key}`);
  assert(app.includes(`"${key}"`),`Android usage ${key}`);
}
assert.match(firmware,/bleUsage=service->createCharacteristic\(BLE_USAGE_UUID,NIMBLE_PROPERTY::READ\)/);
assert.match(app,/readCharacteristic\(usage\)/);
assert.match(app,/not total CPU/);
assert.match(app,/if\(connection==null\|\|usage==null\)\{refreshUsageWifi\(\);return;\}/,
  'missing or cached BLE usage characteristic should fall back to Wi-Fi');
assert.match(app,/new URL\("http:\/\/"\+ip\+"\/api\/status"\)/);
assert.match(app,/mainHandler\.postDelayed\(usageTimeout,8000\)/,
  'an unanswered BLE usage read must release the refresh flow');
assert.match(app,/if\(request!=usageRequestId\)return;/,
  'late Wi-Fi responses must not update a stopped or newer request');
assert.match(app,/if\(gatt!=connection\|\|!usageBlePending\)return;/,
  'late BLE usage callbacks must not overwrite Wi-Fi fallback');
assert.match(app,/showUsage\(payload,"Wi-Fi · "\+ip\)/);
assert.match(app,/showUsage\(payload,"BLE"\)/);
assert.match(app,/String ip=privateIp\(address\.getText\(\)\.toString\(\)\)/,
  'Wi-Fi usage must use the same private-IP validation as the phone microphone');
assert.doesNotMatch(firmware,/ble(?:Status|Catalog)->setValue\(\s*payload\.c_str\(\)\s*\)/,
  'single-argument NimBLE setValue(const char*) mistakenly stores pointer bytes');
assert.match(firmware,/advertising->setScanResponse\(true\)/);
assert.match(firmware,/for\(int i=0;i<9;\+\+i\)overlays\.add\(overlayName\(i\)\)/);
assert.match(firmware,/if\(boopRequested\) \{\s*\/\/[^\n]*\s*if\(processingBle\)boopSeen=false;\s*triggerBoop\(millis\(\)\)/,
  'explicit boop must not inherit the proximity sensor cooldown');
const loop=firmware.slice(firmware.indexOf('void loop()'));
const dispatched=loop.indexOf('bleCurrentCommand=""');
const refreshed=loop.indexOf('now=millis()',dispatched);
assert(dispatched>=0&&refreshed>dispatched&&refreshed<loop.indexOf('readSensor(now)'),
  'refresh the clock after BLE dispatch before checking reaction/frame elapsed times');
// Why ordering matters: a boop arriving one tick after the captured loop clock
// looks ~49 days old to unsigned subtraction, even across millis rollover.
for(const captured of [100,0xffffffff]){
  const started=(captured+1)>>>0, current=(started+1)>>>0;
  assert(((captured-started)>>>0)>=1500);
  assert(((current-started)>>>0)<1500);
}
assert.match(app,/getJSONArray\("moods"\)/);
assert.match(app,/getJSONArray\("mouthStyles"\)/);
assert.match(app,/addOptions\(overlaysContainer,overlays,3,"overlay"\)/);
assert.match(app,/connection\.readCharacteristic\(catalog\)/);
const list=source=>[...source.matchAll(/"([^"]+)"/g)].map(m=>m[1]);
const moodSource=firmware.match(/const char\* names\[\] = \{([^}]+)\}/)[1];
const overlaySource=firmware.match(/const char\* const names\[\] = \{([^}]+)\}/)[1];
const mouthSource=firmware.match(/for\(const char\* name:\{([^}]+)\}\)/)[1];
const moods=list(moodSource).slice(0,8),overlays=list(overlaySource),mouthStyles=list(mouthSource);
assert.equal(moods.length,8);
assert.deepEqual(overlays,['none','rain','scanline','sparkles','embers',
  'blush','energy','electric','circuit']);
assert.equal(mouthStyles.length,4);
const catalogBytes=Buffer.byteLength(JSON.stringify({version:1,moods,overlays,mouthStyles}));
assert(catalogBytes<=252,`catalog (${catalogBytes} B) must fit negotiated BLE MTU 255`);
const maxUsage={uptimeMs:4294967295,freeHeap:4294967295,minFreeHeap:4294967295,
  heapSize:4294967295,largestAlloc:4294967295,fps:999.9,renderMs:999.9,
  loopActivePct:100,firmwareBytes:4294967295,flashBytes:4294967295,resetReason:'deep-sleep'};
assert(Buffer.byteLength(JSON.stringify(maxUsage))<=252,
  'BLE usage snapshot must fit the negotiated MTU without truncation');
assert.match(build,/jar\.exe" cf build\\app\.jar -C build\\apk-classes com\\muzzlemotion\\mic/,
  'APK must package generated callback/anonymous classes, not just MainActivity.class');
assert.match(build,/javac\.exe".* -d build\\apk-classes /,
  'APK classes must not include stale host-only test classes');
assert.match(build,/copy \/y build\\MuzzleMotionMic\.apk "build\\MuzzleMotionMic-v%APK_VERSION%\.apk"/,
  'each app version needs a distinct download filename');
assert.match(app,/Android app v/,
  'show the installed app version to distinguish stale downloads');
assert.doesNotMatch(dashboard,/Bluetooth music \(A2DP\)|MuzzleMotion-Audio/);
assert.match(dashboard,/Phone mic \(Android app\)/,
  'Wi-Fi phone-mic feature remains available');
console.log(`PASS: BLE catalog ${moods.length} moods/${overlays.length} overlays/${mouthStyles.length} mouths (${catalogBytes} B), usage diagnostics, manual boop, Android permissions/reconnect, Wi-Fi mic retained`);
