# Muzzle Motion Mic for Android

This companion app includes BLE face controls and an optional **phone microphone**
mode. BLE controls moods, overlays, mouth style, brightness and boop reactions;
they do not connect as an audio device or affect phone playback. The mic feature
turns microphone input into 16 frequency bands and sends only band levels
(0–100), not raw audio or recordings, to the ESP32 over local Wi‑Fi. It does not
request audio playback focus.
Music may continue on your phone speaker, but Android's routing, noise
suppression and echo handling vary by device; this cannot be guaranteed.

## Install on this Windows workstation

1. Run `build-apk.bat` here. It needs Android SDK Platform 35, Build Tools
   35.0.0 and a JDK. It creates `build/MuzzleMotionMic.apk`, a locally signed
    **debug APK** (not an app-store release). It also creates a versioned
    `build/MuzzleMotionMic-v<version>.apk` to prevent a cached older download
     being mistaken for the latest build, plus a `.apk.sha256` checksum.
     Use `build-apk.bat --no-pause` for unattended builds. Generated class/D8
     folders are cleaned before compiling. The signing key stays in ignored
   `build/`. To update the same installed app later, keep that keystore.
 2. Copy the versioned APK to your phone and install it, or connect a phone by USB and
     run `adb install -r build/MuzzleMotionMic-v1.6.apk`. Android may ask you to permit
    installing an APK from this source. Do not install an untrusted copy.
    Version 1.6 includes the startup crash fix from 1.1: its hand-written
    packaging list omitted Java's generated BLE callback classes. Reinstall
    the newly built APK rather than reusing an older downloaded copy. The
    current version also reads options and device usage from the ESP32 over BLE.
    The app displays its version below the heading; if **ESP32 USAGE · BLE / WI-FI**
    is missing after installation, check that the displayed version is 1.6
    and install the versioned APK rather than an older phone download.
3. Flash the latest ESP32 firmware **and** filesystem image. Open the app and
   tap **Find Muzzle Motion over BLE**; grant nearby-device permission and select
   mood/overlay/brightness controls. Moods, all nine overlays and mouth styles
   are loaded from the ESP32's read-only BLE catalog after connection; no list
    of expressions is hardcoded in the Android app. If reactions were disabled
    in the dashboard, tap **Enable boop reactions** before **Boop ♥**. The app's
    manual boop now bypasses the proximity sensor cooldown. This uses BLE GATT,
    not Bluetooth audio.
    If the catalog reads as `*` or another non-JSON value, reflash the current
    firmware: the first catalog build accidentally sent pointer bytes instead
    of JSON over BLE. The corrected build is served by `install.php`.
    Tap **Refresh ESP32 usage** to read uptime, last reset reason, dynamic heap free/total,
    minimum free since boot, largest allocatable block, firmware/flash sizes,
    frame rate, render time and main-loop active time directly over BLE.
    The loop percentage is a wall-time estimate (including radio task
    preemption), **not** true dual-core CPU utilization. If Android has cached
    an older BLE service list that lacks the usage characteristic, or a BLE
    read fails or remains unanswered for eight seconds, Refresh falls back
    to `GET /api/status` over Wi-Fi using the shared IP field beside Refresh.
    After a timeout it uses Wi-Fi until BLE reconnects, so a late BLE response
    cannot replace a newer reading. Each result shows its source and update
    time; backgrounding the app cancels pending UI updates.
    Connect the phone to the ESP32 hotspot or the same LAN;
    Bluetooth alone is not enough for the fallback. The app never sends Wi-Fi
    credentials. An older firmware without usage fields cannot provide all
    these diagnostics.
   Wi‑Fi remains enabled and its dashboard/API are unchanged.
4. For phone-mic bars, separately select **Phone mic (Android app)** in the
   dashboard's Effects tab. Put your phone on the ESP32 hotspot, or preferably
   put both devices on the same trusted home Wi‑Fi to keep online music available.
5. In the app, enter the device's private IPv4 address (default
   `192.168.4.1`; on home Wi‑Fi read the station IP in the ESP32 serial
   monitor or dashboard Network tab). Tap **Start microphone spectrum**,
   grant mic permission, and leave the app visible. Stop recording before
   leaving the app; it also stops automatically when backgrounded.

The app sends HTTP on the trusted local network; the ESP32 dashboard has no
authentication or TLS. Do not use on an untrusted/shared network or port
forward the controller. Private IPv4 destinations are enforced in the app.
Wi‑Fi credentials are never entered in this app. No cloud service is used.

Host-only algorithm test:

```text
javac -d build/test-classes src/com/muzzlemotion/mic/Spectrum.java src/com/muzzlemotion/mic/TestSpectrum.java
java -ea -cp build/test-classes com.muzzlemotion.mic.TestSpectrum
```
