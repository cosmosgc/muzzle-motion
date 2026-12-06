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

for(const uuid of [service,control,status]){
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
assert.match(build,/jar\.exe" cf build\\app\.jar -C build\\apk-classes com\\muzzlemotion\\mic/,
  'APK must package generated callback/anonymous classes, not just MainActivity.class');
assert.match(build,/javac\.exe".* -d build\\apk-classes /,
  'APK classes must not include stale host-only test classes');
assert.doesNotMatch(dashboard,/Bluetooth music \(A2DP\)|MuzzleMotion-Audio/);
assert.match(dashboard,/Phone mic \(Android app\)/,
  'Wi-Fi phone-mic feature remains available');
console.log('PASS: BLE UUID contract, Android scan/control permissions, reconnect, A2DP removal, Wi-Fi mic retained');
