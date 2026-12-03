<?php
declare(strict_types=1);

/*
 * Browser-based ESP32 installer for the Protogen project.
 *
 * Build files by running protogen/build-installer.bat, or run both PlatformIO
 * targets manually. The manifest offsets match platformio.ini's no_ota.csv.
 *
 * This page intentionally serves only known PlatformIO build artifacts.
 */

$projectRoot = dirname(__DIR__);
$target = $_GET['target'] ?? 'ws2812';
if (!is_string($target) || !in_array($target, ['ws2812', 'hub75'], true)) {
    http_response_code(400);
    exit('Unknown display profile');
}
$profile = $target === 'hub75' ? 'esp32dev-hub75' : 'esp32dev';
$buildRoot = $projectRoot . DIRECTORY_SEPARATOR . '.pio' . DIRECTORY_SEPARATOR . 'build' . DIRECTORY_SEPARATOR . $profile;
$firmwareFile = $buildRoot . DIRECTORY_SEPARATOR . 'firmware.bin';
$filesystemFile = $buildRoot . DIRECTORY_SEPARATOR . 'littlefs.bin';
$latestBuildTime = max(
    is_file($firmwareFile) ? (int) filemtime($firmwareFile) : 0,
    is_file($filesystemFile) ? (int) filemtime($filesystemFile) : 0
);
$buildVersion = $latestBuildTime > 0 ? gmdate('Y.m.d.His', $latestBuildTime) : 'not-built';

function artifactPath(string $name, string $buildRoot): ?string
{
    $allowed = [
        'bootloader' => 'bootloader.bin',
        'partitions' => 'partitions.bin',
        'boot_app0' => 'boot_app0.bin',
        'firmware' => 'firmware.bin',
        'filesystem' => 'littlefs.bin',
    ];
    if (!isset($allowed[$name])) {
        return null;
    }

    $path = $buildRoot . DIRECTORY_SEPARATOR . $allowed[$name];
    if ($name === 'filesystem' && !is_file($path)) {
        $path = $buildRoot . DIRECTORY_SEPARATOR . 'spiffs.bin';
    }
    if ($name === 'boot_app0' && !is_file($path)) {
        $packageRoots = [];
        if (getenv('PLATFORMIO_CORE_DIR')) {
            $packageRoots[] = getenv('PLATFORMIO_CORE_DIR');
        }
        foreach (['USERPROFILE', 'HOME'] as $homeVariable) {
            $home = getenv($homeVariable);
            if ($home) {
                $packageRoots[] = rtrim($home, '\\/') . DIRECTORY_SEPARATOR . '.platformio';
            }
        }
        foreach (array_unique($packageRoots) as $packageRoot) {
            $candidate = $packageRoot . DIRECTORY_SEPARATOR . 'packages' . DIRECTORY_SEPARATOR .
                'framework-arduinoespressif32' . DIRECTORY_SEPARATOR . 'tools' . DIRECTORY_SEPARATOR .
                'partitions' . DIRECTORY_SEPARATOR . 'boot_app0.bin';
            if (is_file($candidate) && is_readable($candidate)) {
                $path = $candidate;
                break;
            }
        }
    }
    return is_file($path) && is_readable($path) ? $path : null;
}

function missingArtifacts(string $buildRoot): array
{
    $missing = [];
    foreach (['bootloader', 'partitions', 'boot_app0', 'firmware', 'filesystem'] as $name) {
        if (artifactPath($name, $buildRoot) === null) {
            $missing[] = $name;
        }
    }
    return $missing;
}

// ESP Web Tools requests this manifest before opening the USB serial port.
if (isset($_GET['manifest'])) {
    header('Content-Type: application/json; charset=utf-8');
    header('Cache-Control: no-store');
    header('X-Content-Type-Options: nosniff');

    $missing = missingArtifacts($buildRoot);
    if ($missing !== []) {
        http_response_code(503);
        echo json_encode([
            'error' => 'Firmware build files are missing.',
            'missing' => $missing,
            'build' => 'Run protogen/build-installer.bat to build firmware and filesystem images.',
        ], JSON_UNESCAPED_SLASHES);
        exit;
    }

    echo json_encode([
        'name' => 'Protogen ESP32 ' . ($target === 'hub75' ? 'HUB75 EXPERIMENTAL' : 'WS2812B'),
        'version' => $buildVersion,
        'home_assistant_domain' => 'esphome',
        'new_install_prompt_erase' => true,
        'builds' => [[
            'chipFamily' => 'ESP32',
            'parts' => [
                ['path' => 'install.php?target=' . $target . '&bin=bootloader', 'offset' => 4096],
                ['path' => 'install.php?target=' . $target . '&bin=partitions', 'offset' => 32768],
                ['path' => 'install.php?target=' . $target . '&bin=boot_app0', 'offset' => 57344],
                ['path' => 'install.php?target=' . $target . '&bin=firmware', 'offset' => 65536],
                // no_ota.csv puts the LittleFS/SPIFFS data partition at 0x210000.
                ['path' => 'install.php?target=' . $target . '&bin=filesystem', 'offset' => 2162688],
            ],
        ]],
    ], JSON_UNESCAPED_SLASHES);
    exit;
}

// Binary endpoint is restricted to the explicit artifact allowlist above.
if (isset($_GET['bin'])) {
    $name = is_string($_GET['bin']) ? $_GET['bin'] : '';
    $path = artifactPath($name, $buildRoot);
    if ($path === null) {
        http_response_code(404);
        header('Content-Type: text/plain; charset=utf-8');
        echo 'Build artifact not found. Build the firmware and filesystem first.';
        exit;
    }
    header('Content-Type: application/octet-stream');
    header('Content-Length: ' . (string) filesize($path));
    header('Content-Disposition: attachment; filename="' . basename($path) . '"');
    header('Cache-Control: no-store');
    header('X-Content-Type-Options: nosniff');
    readfile($path);
    exit;
}

$missing = missingArtifacts($buildRoot);
$ready = $missing === [];
$https = !empty($_SERVER['HTTPS']) && $_SERVER['HTTPS'] !== 'off';
$requestHost = strtolower((string) (parse_url('http://' . ($_SERVER['HTTP_HOST'] ?? ''), PHP_URL_HOST) ?? ''));
$secureContext = $https || in_array($requestHost, ['localhost', '127.0.0.1', '::1'], true);
require_once __DIR__ . '/../site/nav.php';
?><!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="theme-color" content="#10151d">
  <title>Install Protogen <?= $target === 'hub75' ? 'HUB75 experimental' : 'WS2812B' ?> ESP32</title>
  <style>
    :root{color-scheme:dark;font:16px system-ui,sans-serif;background:#10151d;color:#e9f5ff}
    *{box-sizing:border-box}body{max-width:760px;margin:auto;padding:24px}
    h1{color:#67e8f9;margin-bottom:4px}h2{font-size:1.15rem}
    section{background:#1a2330;border:1px solid #2b3d50;border-radius:14px;padding:18px;margin:16px 0}
    p,li{line-height:1.55}small,.muted{color:#aebdcb}
    button{font:inherit;font-weight:700;background:#087e91;color:white;border:0;border-radius:9px;padding:13px 18px;cursor:pointer}
    button:disabled{opacity:.45;cursor:not-allowed}
    a{color:#67e8f9}.notice{border-left:4px solid #fbbf24;padding:10px 14px;background:#30291a;border-radius:6px}
    .ok{border-left-color:#34d399;background:#142820}.error{border-left-color:#fb7185;background:#301c24}
    code{background:#0e141d;border-radius:4px;padding:2px 5px;overflow-wrap:anywhere}
    #status{min-height:1.6em;overflow-wrap:anywhere}.row{display:flex;gap:12px;align-items:center;flex-wrap:wrap}
    @media(max-width:520px){body{padding:14px}section{padding:15px}}
  </style>
  <?= siteNavStyle() ?>
</head>
<body>
  <?= siteNav('installer') ?>
  <h1>PROTOGEN / INSTALLER</h1>
  <small>Choose a display profile before flashing an ESP32 over USB</small>
  <p class="row"><a href="?target=ws2812">WS2812B 16×16 (one or two)</a> ·
    <a href="?target=hub75">HUB75 64×32 (experimental)</a></p>

  <section>
    <h2>Before you start</h2>
    <ul>
      <li>Use Chrome or Microsoft Edge on a computer, with the ESP32 connected over USB.</li>
      <li>Selected: <strong><?= $target === 'hub75' ? 'HUB75 experimental 64×32 / 128×32' : 'WS2812B 16×16 / 32×16' ?></strong>, classic ESP32 DevKit (<code><?= $profile ?></code>), not ESP32-C3/S3.</li>
      <li>Disconnect or externally power the LED matrix safely during firmware installation.</li>
      <li>Flashing replaces the firmware and LittleFS image. Export any custom face first. A full-chip erase also clears saved Wi-Fi network settings and the recovery hotspot password.</li>
    </ul>
    <?php if ($target === 'hub75'): ?>
      <p class="notice error">Experimental: not tested with a real panel. Only standard 64×32, 1/16-scan HUB75 is assumed, with the library's classic ESP32 default GPIO map. Confirm the exact panel, scan type, connector, pins, DMA memory and separately fused power first. The preview is <em>not</em> a wiring test. Do not flash this image to a WS2812B setup.</p>
    <?php else: ?>
      <p class="notice">WS2812B only: one or two 16×16 one-wire panels. Do not use this image for a HUB75/P3 panel.</p>
    <?php endif; ?>
  </section>

  <section>
    <h2>Install</h2>
    <?php if (!$ready): ?>
      <div class="notice error">
        <strong>Installer files have not been built yet.</strong>
        <p>On this computer, run <code><?= htmlspecialchars($projectRoot . DIRECTORY_SEPARATOR . 'build-installer.bat', ENT_QUOTES, 'UTF-8') ?></code>, then reload this page.</p>
        <p class="muted">Missing artifacts: <?= htmlspecialchars(implode(', ', $missing), ENT_QUOTES, 'UTF-8') ?></p>
      </div>
    <?php elseif (!$secureContext): ?>
      <div class="notice error">Web Serial requires HTTPS or localhost. Open this page through an HTTPS site, or test locally at <code>http://localhost/</code>.</div>
    <?php else: ?>
      <div class="notice ok">Firmware and filesystem images are ready. Use a Chromium-based browser and grant serial-port access when prompted.</div>
      <p><esp-web-install-button manifest="install.php?target=<?= $target ?>&amp;manifest=1"></esp-web-install-button></p>
      <p class="muted">If the ESP32 is not detected, hold its BOOT button while connecting, then release it when flashing begins.</p>
    <?php endif; ?>
    <p id="status" role="status" aria-live="polite"></p>
  </section>

  <section>
    <h2>After installation</h2>
    <ol>
      <li>Open a serial monitor at 115200 baud to read the recovery hotspot credentials or saved network IP.</li>
      <li>Connect to the recovery hotspot at <code>http://192.168.4.1/</code>, or use the printed LAN address if a saved network connects.</li>
      <li>Start with low brightness and verify the matrix wiring before wearing.</li>
    </ol>
    <p><a href="<?= ($_SERVER['SCRIPT_NAME'] ?? '') === '/Protogen/install.php' ? 'protogen/README.md' : '../README.md' ?>">Firmware setup and electrical safety notes</a></p>
  </section>
  <script type="module" src="https://unpkg.com/esp-web-tools@10/dist/web/install-button.js?module"></script>
  <script>
    const button=document.querySelector('esp-web-install-button');
    const status=document.getElementById('status');
    if(button){
      button.addEventListener('state-changed',event=>{
        const state=event.detail?.state||'';
        status.textContent=state==='INSTALLING'?'Flashing ESP32… do not disconnect USB.':
          state==='FINISHED'?'Installation finished. Check the serial monitor for the Wi-Fi password.':
          state==='ERROR'?'Installation failed. Check the USB cable, browser, and selected serial port.':'';
      });
    }
  </script>
</body>
</html>
